#include "SliceLane.h"
#include "SampleEdges.h"
#include "FlatCell.h"
#include "TimelineMap.h"
#include "IntersectLookAndFeel.h"
#include "WaveformView.h"
#include "ExternalFileDrag.h"
#include "../PluginProcessor.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace
{
float measureTextWidth (const juce::Font& font, const juce::String& text)
{
    juce::GlyphArrangement glyphs;
    glyphs.addLineOfText (font, text, 0.0f, 0.0f);
    return glyphs.getBoundingBox (0, -1, true).getWidth();
}
}

SliceLane::SliceLane (IntersectProcessor& p) : processor (p) {}

void SliceLane::paint (juce::Graphics& g)
{
    g.fillAll (getTheme().surface0);

    auto sampleSnap = processor.sampleData.getSnapshot();
    int numFrames = sampleSnap ? sampleSnap->buffer.getNumSamples() : 0;
    if (numFrames <= 0)
        return;

    const auto& ui = processor.getUiSliceSnapshot();
    const TimelineMap map (ui, numFrames);
    const auto view = map.viewFor (processor, getWidth());

    int sel = ui.selectedSlice;
    int num = ui.numSlices;
    int w = getWidth();
    int h = getHeight();
    int previewIdx = -1;
    int previewStart = 0;
    int previewEnd = 0;
    const bool hasPreview = waveformView != nullptr
        && waveformView->getActiveSlicePreview (previewIdx, previewStart, previewEnd);

    // Collect visible slice info without per-frame heap allocations.
    struct SliceInfo { int idx = 0; int x1 = 0; int x2 = 0; bool selected = false; juce::Colour col; bool ownMembers = false; };
    std::array<SliceInfo, SliceManager::kMaxSlices> visibleSlices {};
    int visibleCount = 0;

    for (int i = 0; i < num; ++i)
    {
        const auto& s = ui.slices[(size_t) i];
        if (! s.active || s.parked) continue;
        int startSample = s.startSample;
        int endSample = s.endSample;
        if (hasPreview && i == previewIdx)
        {
            startSample = previewStart;
            endSample = previewEnd;
        }

        int x1 = map.kitToPixel (view, startSample);
        int x2 = map.kitToPixel (view, endSample);
        x1 = std::max (0, x1);
        x2 = std::min (w, x2);
        if (x2 - x1 < 2) continue;

        const bool ownMembers = (s.lockMask & kLockMembers) != 0 && ui.sampleGroups.groupAnchoredBy (s.sampleId) != nullptr;
        if (visibleCount < SliceManager::kMaxSlices)
            visibleSlices[(size_t) visibleCount++] = { i, x1, x2, (i == sel), s.colour, ownMembers };
    }

    // Pass 1: Draw non-selected first, selected last (z-order) without sorting. The selected slice has its full
    // colour, like its handles on the waveform. It covers the line along the bottom, so they join up. The others
    // fade halfway into the background, on dark and light themes alike.
    const auto barColour = [] (const SliceInfo& si) { return si.selected ? si.col : getTheme().surface0.interpolatedWith (si.col, 0.5f); };
    const SliceInfo* selectedSlice = nullptr;
    for (int pass = 0; pass < 2; ++pass)
    {
        const bool drawSelected = (pass == 1);
        if (drawSelected)
        {
            g.setColour (getTheme().surface3.withAlpha (0.8f));
            g.drawHorizontalLine (h - 1, 0.0f, (float) w);
        }
        for (int i = 0; i < visibleCount; ++i)
        {
            const auto& si = visibleSlices[(size_t) i];
            if (si.selected != drawSelected)
                continue;

            int sw = si.x2 - si.x1;
            if (si.selected)
                selectedSlice = &si;
            g.setColour (barColour (si));
            g.fillRect (si.x1, 0, sw, h);

            // A group slice with its own members: a corner in the accent colour (member dots wouldn't fit at 16).
            if (si.ownMembers && sw >= 6)
            {
                juce::Path corner;
                const float r = (float) si.x2, t = 0.0f, size = juce::jmin (7.0f, (float) sw - 1.0f);
                corner.addTriangle (r - size, t, r, t, r, t + size);
                g.setColour (FlatCell::accentMarkOn (barColour (si)));
                g.fillPath (corner);
            }
        }
    }

    // Build left-to-right label order by x position using insertion sort on indices.
    std::array<int, SliceManager::kMaxSlices> labelOrder {};
    int labelOrderCount = 0;
    for (int i = 0; i < visibleCount; ++i)
    {
        int pos = labelOrderCount;
        while (pos > 0 && visibleSlices[(size_t) labelOrder[(size_t) (pos - 1)]].x1 > visibleSlices[(size_t) i].x1)
        {
            labelOrder[(size_t) pos] = labelOrder[(size_t) (pos - 1)];
            --pos;
        }
        labelOrder[(size_t) pos] = i;
        ++labelOrderCount;
    }

    std::array<int, SliceManager::kMaxSlices> labelEnds {};
    int labelEndCount = 0;
    for (int oi = 0; oi < labelOrderCount; ++oi)
    {
        const auto& si = visibleSlices[(size_t) labelOrder[(size_t) oi]];
        int sw = si.x2 - si.x1;
        if (sw > 14)
        {
            juce::String label = juce::String (si.idx + 1);
            g.setFont (IntersectLookAndFeel::makeFont (12.0f, true));
            int labelW = juce::roundToInt (std::ceil (measureTextWidth (g.getCurrentFont(), label))) + 6;
            int labelX = si.x1 + 3;
            for (int li = 0; li < labelEndCount; ++li)
            {
                int end = labelEnds[(size_t) li];
                if (labelX < end)
                    labelX = end + 1;
            }
            if (labelX + labelW <= si.x2 && labelX + labelW < w)
            {
                // On the selected slice's bright bar: the theme's darkest or lightest, whichever reads best. An
                // overlapping slice's number can sit there too.
                const bool onSelected = selectedSlice != nullptr && labelX < selectedSlice->x2 && labelX + labelW > selectedSlice->x1;
                // Elsewhere it has its slice's colour, unless that would vanish on the bar (yellow on a white theme).
                const bool vanishes = FlatCell::contrast (si.col, barColour (si)) < 1.5f;
                g.setColour (! onSelected ? (vanishes ? getTheme().text2 : si.col).withAlpha (0.7f)
                                          : FlatCell::readableOn (selectedSlice->col, selectedSlice->col).withAlpha (si.selected ? 1.0f : 0.6f));
                g.drawText (label, labelX, 0, labelW, h, juce::Justification::centredLeft);
                if (labelEndCount < SliceManager::kMaxSlices)
                    labelEnds[(size_t) labelEndCount++] = labelX + labelW;
            }
        }
    }

    SampleEdges::paint (g, *this, map, view);
}

std::vector<int> SliceLane::slicesAt (int x) const
{
    std::vector<int> found;
    auto sampleSnap = processor.sampleData.getSnapshot();
    const int numFrames = sampleSnap ? sampleSnap->buffer.getNumSamples() : 0;
    if (numFrames <= 0)
        return found;

    const auto& ui = processor.getUiSliceSnapshot();
    const TimelineMap map (ui, numFrames);
    const auto view = map.viewFor (processor, getWidth());
    for (int i = 0; i < ui.numSlices; ++i)
    {
        const auto& s = ui.slices[(size_t) i];
        if (! s.active || s.parked) continue;

        const int x1 = map.kitToPixel (view, s.startSample);
        const int x2 = map.kitToPixel (view, s.endSample);
        if (x >= x1 && x < x2)
            found.push_back (i);
    }
    return found;
}

void SliceLane::selectSlice (int sliceIdx)
{
    IntersectProcessor::Command cmd;
    cmd.type = IntersectProcessor::CmdSelectSlice;
    cmd.intParam1 = sliceIdx;
    processor.pushCommand (cmd);
}

int SliceLane::toWaveformX (int x) const
{
    return waveformView->getLocalPoint (this, juce::Point<int> (x, 0)).x;
}

void SliceLane::mouseDown (const juce::MouseEvent& e)
{
    if (onInteraction != nullptr)
        onInteraction();

    pressedSlice = -1;
    cycleOnRelease = false;
    dragStarted = false;
    movingSlice = false;

    const auto overlapping = slicesAt (e.x);
    if (overlapping.empty())
        return;

    // The selected slice stays selected while it's pressed, so a drag gets that one.
    const int current = processor.getUiSliceSnapshot().selectedSlice;
    cycleOnRelease = std::find (overlapping.begin(), overlapping.end(), current) != overlapping.end();
    pressedSlice = cycleOnRelease ? current : overlapping.front();
    if (! cycleOnRelease)
        selectSlice (pressedSlice);
}

void SliceLane::mouseDrag (const juce::MouseEvent& e)
{
    if (movingSlice)
    {
        waveformView->dragSliceMove (toWaveformX (e.x));
        return;
    }
    if (pressedSlice < 0 || dragStarted || ! e.mods.isLeftButtonDown() || e.getDistanceFromDragStart() < 4)
        return;

    dragStarted = true;   // once per press, even if the drag is refused
    if (e.mods.isShiftDown())
    {
        dragOutFiles();
        return;
    }
    movingSlice = waveformView != nullptr
        && waveformView->beginSliceMove (pressedSlice, toWaveformX (e.getMouseDownX()));
    if (movingSlice)
        waveformView->dragSliceMove (toWaveformX (e.x));
}

void SliceLane::dragOutFiles()
{
    if (getSliceFilesForDrag == nullptr)
        return;
    auto files = getSliceFilesForDrag (pressedSlice);
    files.removeIf ([] (const juce::File& file) { return ! file.existsAsFile(); });
    if (! files.isEmpty())
        ExternalFileDrag::start (*this, files);
}

void SliceLane::mouseUp (const juce::MouseEvent& e)
{
    if (movingSlice)
        waveformView->finishSliceMove();
    else if (cycleOnRelease && ! dragStarted)
    {
        // Clicking the selected slice again cycles to the next one under the pointer.
        const auto overlapping = slicesAt (e.getMouseDownX());
        auto it = std::find (overlapping.begin(), overlapping.end(), pressedSlice);
        if (it != overlapping.end())
            selectSlice (++it == overlapping.end() ? overlapping.front() : *it);
    }

    pressedSlice = -1;
    cycleOnRelease = false;
    dragStarted = false;
    movingSlice = false;
}

juce::String SliceLane::getTooltip()
{
    return slicesAt (getMouseXYRelative().x).empty() ? juce::String() : juce::String ("Drag to move, Shift+drag to export");
}
