#pragma once
#include "IntersectLookAndFeel.h"
#include "TimelineMap.h"

/** The line where one sample ends and the next begins. It runs from the sample lane down through the
    slice lane and the waveform, so the samples stay apart without colours of their own. */
namespace SampleEdges
{
/** Paints the lines over what `owner` has drawn so far. From `gapTop` down, each sits in a gap that keeps
    horizontal lines and bright waveforms off it. With `stopAtGap` they end there instead, on the horizontal
    line that `owner` draws at `gapTop`. */
inline void paint (juce::Graphics& g, const juce::Component& owner, const TimelineMap& map,
                   const TimelineMap::View& view, int gapTop = 0, bool stopAtGap = false)
{
    constexpr int minWidth = 10;   // a narrower sample keeps the gap's space for itself

    // All edges are on whole screen pixels, counted from the window's corner. At sizes like 157 % they would
    // otherwise be soft, and what's underneath would show through.
    const float scale = juce::jmax (0.01f, g.getInternalContext().getPhysicalPixelScaleFactor());
    const auto corner = owner.getLocalPoint (owner.getTopLevelComponent(), juce::Point<float>());
    const auto pixel = [scale] (float position, float origin) { return std::floor ((position - origin) * scale + 0.01f); };
    const auto fill = [&g, scale, corner] (float left, float top, float right, float bottom)
    {
        g.fillRect (juce::Rectangle<float>::leftTopRightBottom (left / scale + corner.x, top / scale + corner.y,
                                                                right / scale + corner.x, bottom / scale + corner.y));
    };
    const float line = juce::jmax (1.0f, std::round (scale));   // also the width of the gap on each side
    const float top = pixel (-1.0f, corner.y), bottom = pixel ((float) owner.getHeight() + 1.0f, corner.y);   // clipped to owner
    const float gapStart = gapTop <= 0 ? top : pixel ((float) gapTop, corner.y);

    for (const auto& segment : map.getSegments())
    {
        const int x = map.timelineToPixel (view, segment.timelineStart);
        if (segment.timelineStart <= view.start || x <= 0 || x >= view.width)
            continue;
        const auto* previous = map.segmentAt (segment.timelineStart - 1);
        const int start = previous == nullptr ? 0 : map.timelineToPixel (view, previous->timelineStart);
        const int end = map.timelineToPixel (view, segment.timelineStart + segment.numFrames);
        const float left = pixel ((float) x, corner.x);
        if (! stopAtGap && juce::jmin (x - start, end - x) >= minWidth)
        {
            g.setColour (getTheme().surface0);
            fill (left - line, gapStart, left + 2.0f * line, bottom);
        }
        g.setColour (getTheme().text0.withAlpha (0.25f));
        fill (left, top, left + line, stopAtGap ? gapStart : bottom);
    }
}
}
