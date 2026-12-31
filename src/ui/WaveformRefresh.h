#pragma once
#include "FramePacer.h"
#include "../PluginProcessor.h"
#include <juce_gui_basics/juce_gui_basics.h>

class SampleLane;
class ScrollZoomBar;
class SliceLane;
class WaveformView;

/** Redraws the waveform and the lanes and scroll bar that move with it, in step with the screen and only when
    something on them has changed. While notes play, only the playheads are redrawn. */
class WaveformRefresh
{
public:
    WaveformRefresh (IntersectProcessor&, WaveformView&, SliceLane&, SampleLane&, ScrollZoomBar&);

    /** One of RefreshRate::kChoices. */
    void setRate (int newRate) noexcept { rate = newRate; }
    int getRate() const noexcept { return rate; }

    /** What the setting comes down to on the screen the plugin is on now (one line, for the settings page). */
    juce::String describeRate() const;

private:
    // What the fade triangles of the selected slice depend on; the slice inherits these from its own sample.
    struct Fade
    {
        bool visible = false, pingPong = false, reverse = false;
        float crossfadePct = 0.0f;
        bool operator== (const Fade&) const = default;
    };
    static Fade selectedFade (const IntersectProcessor::UiSliceSnapshot&);

    void onRefresh (double now);
    /** False when nothing had changed. */
    bool redrawWhatChanged();
    double getScreenHz() const;

    IntersectProcessor& processor;
    WaveformView& waveform;
    SliceLane& sliceLane;
    SampleLane& sampleLane;
    ScrollZoomBar& scrollBar;

    FramePacer pacer;
    int rate = RefreshRate::kStandard;
    float lastZoom = -1.0f, lastScroll = -1.0f;
    uint32_t lastSnapshotVersion = 0;
    Fade lastFade;
    bool wasInteracting = false, wasPreviewing = false;

    juce::VBlankAttachment screenRefresh;   // last, so it stops first
};
