#include "WaveformRefresh.h"
#include "SampleLane.h"
#include "ScrollZoomBar.h"
#include "SliceLane.h"
#include "WaveformView.h"

WaveformRefresh::WaveformRefresh (IntersectProcessor& p, WaveformView& wave, SliceLane& slices, SampleLane& samples,
                                  ScrollZoomBar& scroll)
    : processor (p), waveform (wave), sliceLane (slices), sampleLane (samples), scrollBar (scroll),
      screenRefresh (&wave, [this] (double seconds) { onRefresh (seconds); })
{
}

double WaveformRefresh::getScreenHz() const
{
    const auto* display = juce::Desktop::getInstance().getDisplays().getDisplayForRect (waveform.getScreenBounds());
    return display != nullptr ? display->verticalFrequencyHz.value_or (0.0) : 0.0;
}

juce::String WaveformRefresh::describeRate() const
{
    if (rate == RefreshRate::kStandard)
        return "The waveform is redrawn 30 times a second, 60 while playing or dragging";

    const double screenHz = getScreenHz();
    if (screenHz <= 0.0)
        return rate == RefreshRate::kScreen ? "The waveform is redrawn every time the screen refreshes"
                                            : "The waveform is redrawn at most this many times a second";

    const int most = juce::roundToInt (screenHz);
    const int shown = juce::roundToInt (screenHz / FramePacer::refreshesPerFrame (screenHz, rate));
    if (rate == RefreshRate::kScreen || shown == rate)
        return "The waveform is redrawn up to " + juce::String (shown) + " times a second";
    if (rate > most)
        return "Shown at " + juce::String (shown) + ", the most this screen can do";
    return "Shown at " + juce::String (shown) + ", which moves evenly on this " + juce::String (most) + " Hz screen";
}

WaveformRefresh::Fade WaveformRefresh::selectedFade (const IntersectProcessor::UiSliceSnapshot& ui)
{
    if (ui.selectedSlice < 0 || ui.selectedSlice >= ui.numSlices)
        return {};
    const auto& slice = ui.slices[(size_t) ui.selectedSlice];
    if (! slice.active)
        return {};

    const auto& sample = ui.sampleParamsFor (slice.sampleId);
    const float crossfade = (slice.lockMask & kLockCrossfade) != 0 ? slice.crossfadePct : sample.crossfadePct;
    const int loopMode = (slice.lockMask & kLockLoop) != 0 ? slice.loopMode : sample.loopMode;
    if (crossfade <= 0.0f || loopMode == 0)
        return {};

    const bool pingPong = loopMode == 2;   // looks the same in both directions
    return { true, pingPong, ! pingPong && ((slice.lockMask & kLockReverse) != 0 ? slice.reverse : sample.reverse), crossfade };
}

void WaveformRefresh::onRefresh (double now)
{
    if (! waveform.isShowing())
        return;

    int wanted = rate;
    if (rate == RefreshRate::kStandard)
        wanted = waveform.isInteracting() || scrollBar.isDraggingNow() || waveform.isPlaying() ? 60 : 30;

    pacer.drawingTook (waveform.getLastPaintSeconds());   // nearly all of a frame's time
    if (pacer.isDue (now, wanted > 0 ? getScreenHz() : 0.0, wanted) && redrawWhatChanged())
        pacer.frameDrawn (now);
}

bool WaveformRefresh::redrawWhatChanged()
{
    const auto& ui = processor.getUiSliceSnapshot();
    const auto version = processor.getUiSliceSnapshotVersion();
    const float zoom = processor.zoom.load(), scroll = processor.scroll.load();
    const auto fade = selectedFade (ui);
    const bool draggingScroll = scrollBar.isDraggingNow();
    const bool interacting = waveform.isInteracting() || draggingScroll;
    const bool previewing = waveform.hasActiveSlicePreview();

    const bool viewChanged = version != lastSnapshotVersion || zoom != lastZoom || scroll != lastScroll;
    const bool lanesChanged = viewChanged || previewing || wasPreviewing;
    const bool waveformChanged = lanesChanged || interacting || wasInteracting || ! (fade == lastFade);

    lastSnapshotVersion = version;
    lastZoom = zoom;
    lastScroll = scroll;
    lastFade = fade;
    wasInteracting = interacting;
    wasPreviewing = previewing;

    if (lanesChanged)
        sliceLane.repaint();
    if (viewChanged)
        sampleLane.repaint();
    if (viewChanged || draggingScroll)
        scrollBar.repaint();

    if (waveformChanged)
    {
        waveform.repaintAll();
        return true;
    }
    return waveform.repaintPlayheads();
}
