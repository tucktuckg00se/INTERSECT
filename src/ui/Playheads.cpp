#include "Playheads.h"
#include "IntersectLookAndFeel.h"
#include <algorithm>
#include <utility>

bool Playheads::arePlaying() const
{
    const auto& positions = processor->voicePool.voicePositions;
    return processor->lazyChop.isActive()
        || std::any_of (positions.begin(), positions.end(),
                        [] (const std::atomic<float>& pos) { return pos.load (std::memory_order_relaxed) > 0.0f; });
}

bool Playheads::update()
{
    Shown now;
    const auto& pool = processor->voicePool;
    const auto& lazyChop = processor->lazyChop;
    const int previewIdx = LazyChopEngine::getPreviewVoiceIndex();

    for (int i = 0; i < VoicePool::kMaxVoices; ++i)
    {
        const float pos = pool.voicePositions[(size_t) i].load (std::memory_order_relaxed);
        if (pos > 0.0f)
            now.add (pos, i == previewIdx && lazyChop.isActive() ? getTheme().color5 : getTheme().accent.withAlpha (0.7f));
        if (pos > 0.0f && i == previewIdx && lazyChop.isActive() && lazyChop.isPlaying() && lazyChop.getChopPos() >= 0)
        {
            now.chopStart = lazyChop.getChopPos();
            now.chopHead = pos;
        }
    }

    // Where a crossfaded loop of the selected slice reads its other end
    const auto& ui = processor->getUiSliceSnapshot();
    const int sel = ui.selectedSlice;
    if (sel >= 0 && sel < ui.numSlices && ui.slices[(size_t) sel].active && ! ui.slices[(size_t) sel].parked)
        for (int i = 0; i < VoicePool::kMaxVoices; ++i)
        {
            const float pos = pool.xfadeSourcePositions[(size_t) i].load (std::memory_order_relaxed);
            if (pos > 0.0f && pool.getVoice (i).sliceIdx == sel)
                now.add (pos, ui.slices[(size_t) sel].colour);
        }

    return ! (std::exchange (shown, now) == now);
}

bool Playheads::addChangesSince (const Playheads& previous, const TimelineMap& map, const TimelineMap::View& view, int height,
                                 std::vector<juce::Rectangle<int>>& parts) const
{
    if (previous.shown.chopStart != shown.chopStart)
        return false;

    const auto add = [&] (float a, float b)
    {
        // A playhead covers one pixel, or parts of two.
        const float left = juce::jmax (0.0f, map.kitToExactPixel (view, juce::jmin (a, b)));
        const float right = juce::jmin ((float) view.width, map.kitToExactPixel (view, juce::jmax (a, b)) + 1.0f);
        if (right > left)
            parts.push_back (juce::Rectangle<float>::leftTopRightBottom (left, 0.0f, right, (float) height)
                                 .getSmallestIntegerContainer());
    };
    for (const auto* list : { &previous.shown, &shown })
        for (int i = 0; i < list->count; ++i)
            add (list->playheads[(size_t) i].frame, list->playheads[(size_t) i].frame);
    if (shown.chopStart >= 0)
        add (previous.shown.chopHead, shown.chopHead);   // the shading behind it grows
    return true;
}

void Playheads::paint (juce::Graphics& g, const TimelineMap& map, const TimelineMap::View& view, int height) const
{
    for (int i = 0; i < shown.count; ++i)
    {
        const auto& playhead = shown.playheads[(size_t) i];
        g.setColour (playhead.colour);
        g.fillRect (juce::Rectangle<float> (map.kitToExactPixel (view, playhead.frame), 0.0f, 1.0f, (float) height));
    }
}

void Playheads::paintLazyChop (juce::Graphics& g, const TimelineMap& map, const TimelineMap::View& view, int height) const
{
    if (shown.chopStart < 0)
        return;

    const float x1 = map.kitToExactPixel (view, juce::jmin ((double) shown.chopStart, (double) shown.chopHead));
    const float x2 = map.kitToExactPixel (view, juce::jmax ((double) shown.chopStart, (double) shown.chopHead));
    if (x2 > x1)
    {
        g.setColour (getTheme().color5.withAlpha (0.15f));
        g.fillRect (juce::Rectangle<float>::leftTopRightBottom (x1, 0.0f, x2, (float) height));
        g.setColour (getTheme().color5.withAlpha (0.5f));
        g.drawVerticalLine (map.kitToPixel (view, shown.chopStart), 0.0f, (float) height);
    }
}
