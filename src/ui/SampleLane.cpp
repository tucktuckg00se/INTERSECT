#include "SampleLane.h"
#include "SampleEdges.h"
#include "IntersectLookAndFeel.h"
#include "Callout.h"
#include "ChipIcons.h"
#include "ExternalFileDrag.h"
#include "FlatCell.h"
#include "browser/BrowserTypes.h"
#include "GroupUi.h"
#include "TimelineMap.h"
#include "../PluginProcessor.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace
{
juce::Font nameFont() { return IntersectLookAndFeel::makeFont (8.5f, true); }

float measureTextWidth (const juce::Font& font, const juce::String& text)
{
    juce::GlyphArrangement glyphs;
    glyphs.addLineOfText (font, text, 0.0f, 0.0f);
    return glyphs.getBoundingBox (0, -1, true).getWidth();
}

bool isStemJobRunningForSample (const IntersectProcessor::UiSliceSnapshot& ui, int sampleId)
{
    return ui.stemJobSourceSampleId == sampleId
           && ui.stemJobState != StemJobState::idle
           && ui.stemJobState != StemJobState::completed
           && ui.stemJobState != StemJobState::failed
           && ui.stemJobState != StemJobState::cancelled;
}
}

SampleLane::SampleLane (IntersectProcessor& p) : processor (p) {}

juce::Colour SampleLane::blockColour (const VisibleSample& sample)
{
    // The same as the other bars; the selected sample's block is lighter.
    const auto& theme = getTheme();
    return sample.selected ? theme.surface2.interpolatedWith (theme.surface4, 0.6f) : theme.surface2;
}

juce::Colour SampleLane::textColour (const VisibleSample& sample)
{
    return FlatCell::readableOn (blockColour (sample), getTheme().text2);
}

juce::Colour SampleLane::tintedColour (const VisibleSample& sample)
{
    return FlatCell::readableOn (blockColour (sample), textColour (sample).interpolatedWith (sample.colour, 0.5f));
}

SampleLane::~SampleLane() = default;

std::vector<SampleLane::VisibleSample> SampleLane::buildVisibleSamples() const
{
    std::vector<VisibleSample> out;
    const auto sampleSnap = processor.sampleData.getSnapshot();
    if (sampleSnap == nullptr)
        return out;

    const int numFrames = sampleSnap->buffer.getNumSamples();
    if (numFrames <= 0 || getWidth() <= 0)
        return out;

    const auto& ui = processor.getUiSliceSnapshot();
    const TimelineMap map (ui, numFrames);
    const auto view = map.viewFor (processor, getWidth());
    const int w = getWidth();
    const int selectedId = ui.selectedSessionSampleId;

    out.reserve ((size_t) ui.numSessionSamples);
    for (int i = 0; i < ui.numSessionSamples; ++i)
    {
        // Grouped samples show as their group's one block, where the anchor sits.
        const auto& sample = ui.sessionSamples[(size_t) i];
        const auto* segment = map.segmentFor (sample.sampleId);
        if (segment == nullptr || segment->sampleId != sample.sampleId)
            continue;
        int x1 = map.timelineToPixel (view, segment->timelineStart);
        int x2 = map.timelineToPixel (view, segment->timelineStart + segment->numFrames);
        x1 = juce::jlimit (0, w, x1);
        x2 = juce::jlimit (0, w, x2);
        if (x2 - x1 < 2)
            continue;

        const auto* group = ui.sampleGroups.groupAnchoredBy (sample.sampleId);
        VisibleSample visible;
        visible.sampleId = sample.sampleId;
        visible.index = i;
        visible.x1 = x1;
        visible.x2 = x2;
        visible.selected = sample.sampleId == selectedId;
        visible.isGroup = group != nullptr;
        visible.missing = sample.isPlaceholder() && group == nullptr;
        visible.colour = visible.missing ? getTheme().color5 : getTheme().text0;
        visible.label = visible.missing ? "! " + sample.fileName.toString()
                      : visible.isGroup ? GroupUi::groupName (ui, *group)
                                        : sample.fileName.toString();
        visible.jobRunning = ! visible.isGroup && isStemJobRunningForSample (ui, sample.sampleId);
        layoutChips (visible, getHeight(), (int) std::ceil (measureTextWidth (nameFont(), visible.label)) + (visible.isGroup ? 20 : 9));
        out.push_back (std::move (visible));
    }

    return out;
}

void SampleLane::layoutChips (VisibleSample& v, int laneHeight, int nameWidth)
{
    // Cells as high as the block, from its right edge: remove, the tool, the exports.
    const int blockW = v.x2 - v.x1;
    const juce::Rectangle<int> inner { v.x1, 0, blockW, juce::jmax (1, laneHeight - 1) };
    constexpr int chipW = 19;   // odd widths, so an icon sits on whole pixels
    const int deleteW = blockW < 90 ? 13 : 15;
    const auto chipEndingAt = [&] (int right, int width) { return inner.withX (right - width).withWidth (width); };

    // The three kinds of button stand apart, with a line in the middle of each space and half a space
    // after the last one. That shrinks before the name loses its room or a button drops out.
    constexpr int maxGap = 13, nameRoom = 60;
    const int chips = v.missing ? 0 : v.jobRunning ? 1 : 4;
    const int spaces = v.missing ? 0 : v.jobRunning ? 1 : 2;
    const int spare = blockW - juce::jmin (nameWidth, nameRoom) - deleteW - chipW * chips;
    int gap = juce::jlimit (1, maxGap, (2 * spare + 1) / (2 * spaces + 1));
    gap -= 1 - gap % 2;   // odd: the line sits in the middle

    v.deleteBounds = chipEndingAt (v.x2 - gap / 2, deleteW).getIntersection (inner);
    if (v.missing)
        return;   // only removal applies; clicking the block relinks it

    const auto lineLeftOf = [&] (const juce::Rectangle<int>& chip)
    {
        return inner.withX (chip.getX() - gap / 2 - 1).withWidth (1).withSizeKeepingCentre (1, ChipIcons::kSize);
    };

    auto& tool = v.isGroup ? v.mixBounds : v.stemsBounds;   // CANCEL takes STEMS' place while it runs
    tool = chipEndingAt (v.x2 - gap / 2 - deleteW - gap, chipW);
    const auto exportsLine = lineLeftOf (tool);
    const int exportsRight = tool.getX() - gap;
    tool = tool.getIntersection (inner);
    if (! tool.isEmpty())
        v.lines[0] = lineLeftOf (v.deleteBounds);
    if (v.jobRunning)
        return;

    // As many exports as fit: MIDI stays longest, then AUDIO, then SLICES. Laid out left to right.
    // Only MIDI may take the space the name needs.
    constexpr int nameW = 26;
    const auto fitting = [&] (int width) { return juce::jlimit (0, 3, width / chipW); };
    const int exportsW = exportsRight - inner.getX();
    const int fit = juce::jmax (fitting (exportsW - nameW), juce::jmin (1, fitting (exportsW)));
    if (fit > 0)
        v.lines[1] = exportsLine;
    juce::Rectangle<int>* const exports[] = { &v.audioBounds, &v.slicesBounds, &v.midiBounds };
    const bool shown[] = { fit >= 2, fit >= 3, fit >= 1 };
    int right = exportsRight;
    for (int i = 2; i >= 0; --i)
    {
        if (! shown[i])
            continue;
        *exports[i] = chipEndingAt (right, chipW);
        right -= chipW;
    }
}

int SampleLane::hitTestSample (juce::Point<int> pos) const
{
    const auto visible = buildVisibleSamples();
    for (const auto& sample : visible)
        if (sample.x1 <= pos.x && pos.x < sample.x2 && pos.y >= 0 && pos.y < getHeight())
            return sample.sampleId;
    return -1;
}

void SampleLane::paint (juce::Graphics& g)
{
    g.fillAll (getTheme().surface0);

    const auto visible = buildVisibleSamples();
    const auto& ui = processor.getUiSliceSnapshot();
    const int h = getHeight();

    g.setColour (getTheme().surface3.withAlpha (0.78f));
    g.drawHorizontalLine (0, 0.0f, (float) getWidth());

    for (int pass = 0; pass < 2; ++pass)
    {
        const bool drawSelected = (pass == 1);
        for (const auto& sample : visible)
        {
            if (sample.selected != drawSelected)
                continue;

            g.setColour (blockColour (sample));
            g.fillRect (sample.x1, 0, sample.x2 - sample.x1, h);
        }
    }

    std::array<int, 64> labelOrder {};
    int labelOrderCount = 0;
    for (int i = 0; i < (int) visible.size() && i < (int) labelOrder.size(); ++i)
    {
        int pos = labelOrderCount;
        while (pos > 0 && visible[(size_t) labelOrder[(size_t) (pos - 1)]].x1 > visible[(size_t) i].x1)
        {
            labelOrder[(size_t) pos] = labelOrder[(size_t) (pos - 1)];
            --pos;
        }
        labelOrder[(size_t) pos] = i;
        ++labelOrderCount;
    }

    std::array<int, 64> labelEnds {};
    int labelEndCount = 0;
    g.setFont (nameFont());

    for (int oi = 0; oi < labelOrderCount; ++oi)
    {
        const auto& sample = visible[(size_t) labelOrder[(size_t) oi]];
        const int blockW = sample.x2 - sample.x1;
        if (blockW <= 14)
            continue;

        juce::String label = blockW < 42 ? juce::String (sample.index + 1) : sample.label;
        const int labelW = juce::roundToInt (std::ceil (measureTextWidth (g.getCurrentFont(), label))) + 6;
        int labelX = sample.x1 + 3;
        for (int li = 0; li < labelEndCount; ++li)
        {
            const int end = labelEnds[(size_t) li];
            if (labelX < end)
                labelX = end + 1;
        }

        int buttonsLeft = sample.deleteBounds.getX();
        for (const auto* chip : { &sample.audioBounds, &sample.slicesBounds, &sample.midiBounds,
                                  &sample.mixBounds, &sample.stemsBounds })
            if (! chip->isEmpty())
                buttonsLeft = juce::jmin (buttonsLeft, chip->getX());
        const int maxLabelRight = juce::jmin (buttonsLeft - 2, getWidth());
        const int availableLabelW = juce::jmax (1, maxLabelRight - labelX - 2);
        // The selected sample's name is plain; the others are quieter.
        const auto labelColour = sample.selected ? textColour (sample).withAlpha (0.9f) : tintedColour (sample);
        if (availableLabelW >= 8 && sample.isGroup)
        {
            // The group icon: two overlapping squares.
            const auto icon = juce::Rectangle<float> ((float) labelX, (float) h * 0.5f - 4.0f, 8.0f, 8.0f);
            g.setColour (labelColour);
            g.drawRect (icon.withSize (5.5f, 5.5f), 1.0f);
            g.drawRect (icon.translated (2.5f, 2.5f).withSize (5.5f, 5.5f), 1.0f);
            labelX += 11;
        }
        if (availableLabelW >= 8)
        {
            g.setColour (labelColour);
            g.drawFittedText (label, labelX, 0, availableLabelW, h, juce::Justification::centredLeft, 1, 1.0f);
            if (labelEndCount < (int) labelEnds.size())
                labelEnds[(size_t) labelEndCount++] = labelX + juce::jmin (labelW, availableLabelW);
        }
    }

    // The chips: icons straight on the sample's block. The one under the mouse lights up.
    for (const auto& sample : visible)
    {
        const auto drawChip = [&] (const juce::Rectangle<int>& bounds, ChipIcons::Icon icon)
        {
            if (bounds.getWidth() < 6)
                return;
            const bool hovered = bounds == hoveredChip;
            if (hovered)
            {
                g.setColour (textColour (sample).withAlpha (0.14f));
                g.fillRect (bounds);
            }
            ChipIcons::draw (g, icon, bounds, hovered ? textColour (sample) : tintedColour (sample));
        };

        g.setColour (tintedColour (sample).withAlpha (0.45f));
        for (const auto& line : sample.lines)
            g.fillRect (line);
        drawChip (sample.audioBounds, ChipIcons::Icon::audio);
        drawChip (sample.slicesBounds, ChipIcons::Icon::slices);
        drawChip (sample.midiBounds, ChipIcons::Icon::midi);
        drawChip (sample.mixBounds, ChipIcons::Icon::mix);
        drawChip (sample.stemsBounds, sample.jobRunning ? ChipIcons::Icon::cancel : ChipIcons::Icon::stems);
        drawChip (sample.deleteBounds, ChipIcons::Icon::remove);
    }

    // Draw stem separation progress bar on the source sample
    {
        const auto stemState = ui.stemJobState;
        if (stemState == StemJobState::preparing
            || stemState == StemJobState::separating
            || stemState == StemJobState::writing)
        {
            for (const auto& sample : visible)
            {
                if (sample.sampleId == ui.stemJobSourceSampleId)
                {
                    const int blockW = sample.x2 - sample.x1;
                    const int barH = 3;
                    const int fillW = juce::jmax (1, juce::roundToInt (ui.stemJobProgress * (float) blockW));
                    g.setColour (getTheme().accent.withAlpha (0.4f));
                    g.fillRect (sample.x1, h - barH, blockW, barH);
                    g.setColour (getTheme().accent.withAlpha (0.9f));
                    g.fillRect (sample.x1, h - barH, fillW, barH);
                    break;
                }
            }
        }
    }

    if (visible.empty() && showEmptyHint)
    {
        g.setColour (getTheme().text0.withAlpha (0.9f));
        g.setFont (IntersectLookAndFeel::makeFont (8.5f));
        g.drawText ("Kit is empty - double-click a file below, or drag it here, to add it",
                    getLocalBounds().reduced (8, 0), juce::Justification::centred, true);
    }

    if (browserDragHover)
    {
        g.setColour (getTheme().accent.withAlpha (0.12f));
        g.fillRect (getLocalBounds());
        g.setColour (getTheme().accent.withAlpha (0.9f));
        g.drawRect (getLocalBounds(), 1);
        if (visible.empty())
        {
            g.setFont (IntersectLookAndFeel::makeFont (8.5f, true));
            g.drawText ("Drop to add to the kit", getLocalBounds(), juce::Justification::centred, false);
        }
    }

    g.setColour (getTheme().surface3.withAlpha (0.8f));
    g.drawHorizontalLine (h - 1, 0.0f, (float) getWidth());

    if (const auto snap = processor.sampleData.getSnapshot(); snap != nullptr && ! visible.empty())
    {
        const TimelineMap map (ui, snap->buffer.getNumSamples());
        SampleEdges::paint (g, *this, map, map.viewFor (processor, getWidth()), h - 1, fullViewBelow);
    }

    if (dragging && dragTargetIndex >= 0)
    {
        int insertX = getWidth() - 1;
        if (dragTargetIndex < (int) visible.size())
            insertX = visible[(size_t) dragTargetIndex].x1;
        g.setColour (getTheme().accent.withAlpha (0.95f));
        g.fillRect (insertX - 1, 1, 3, juce::jmax (1, h - 2));
    }
}

void SampleLane::mouseDown (const juce::MouseEvent& e)
{
    const auto visible = buildVisibleSamples();
    const auto pos = e.getPosition();
    const int hitId = hitTestSample (pos);
    const auto it = std::find_if (visible.begin(), visible.end(),
                                  [hitId] (const VisibleSample& sample) { return sample.sampleId == hitId; });

    if (onInteraction != nullptr)
        onInteraction();

    if (it != visible.end() && e.mods.isPopupMenu())
    {
        processor.selectedSessionSampleId.store (hitId, std::memory_order_relaxed);
        processor.markUiSnapshotDirty();
        const juce::Rectangle<int> block (it->x1, 0, it->x2 - it->x1, getHeight());
        const auto area = juce::Rectangle<int> (pos.x, 0, 1, getHeight()).getIntersection (block);
        if (it->isGroup && onGroupMenuRequested != nullptr)
            onGroupMenuRequested (hitId, area);
        else if (! it->isGroup && onSampleMenuRequested != nullptr)
            onSampleMenuRequested (hitId, area);
        repaint();
        return;
    }

    if (it != visible.end() && it->mixBounds.contains (pos))
    {
        if (onGroupMixRequested != nullptr)
            onGroupMixRequested (hitId, it->mixBounds);
        return;
    }

    if (it != visible.end() && it->deleteBounds.contains (pos))
    {
        processor.selectedSessionSampleId.store (hitId, std::memory_order_relaxed);
        processor.markUiSnapshotDirty();
        requestRemoveSample (hitId, e.mods.isShiftDown());
        repaint();
        return;
    }

    if (it != visible.end())
    {
        for (const auto chip : { ExportChip::audio, ExportChip::slices, ExportChip::midi })
        {
            if (! boundsOf (*it, chip).contains (pos))
                continue;
            processor.selectedSessionSampleId.store (hitId, std::memory_order_relaxed);
            processor.markUiSnapshotDirty();
            chipPress = { hitId, chip, false };
            repaint();
            return;
        }
    }

    if (it != visible.end() && it->stemsBounds.contains (pos))
    {
        processor.selectedSessionSampleId.store (hitId, std::memory_order_relaxed);
        processor.markUiSnapshotDirty();
        repaint();

        const auto& ui = processor.getUiSliceSnapshot();
        const bool jobRunning = isStemJobRunningForSample (ui, hitId);

        if (jobRunning)
        {
            processor.cancelStemSeparation();
        }
        else if (onStemViewRequested != nullptr)
        {
            onStemViewRequested (hitId);
        }
        return;
    }

    dragSampleId = hitId;
    dragStartX = e.x;
    dragTargetIndex = -1;
    dragging = false;

    if (dragSampleId >= 0)
    {
        processor.selectedSessionSampleId.store (dragSampleId, std::memory_order_relaxed);
        processor.markUiSnapshotDirty();
        repaint();
    }
}

void SampleLane::mouseDrag (const juce::MouseEvent& e)
{
    if (chipPress.sampleId >= 0)
    {
        if (chipPress.dragStarted || e.getDistanceFromDragStart() < 4)
            return;

        chipPress.dragStarted = true;
        juce::Array<juce::File> files;
        switch (chipPress.chip)
        {
            case ExportChip::audio:
                if (getAudioFilesForDrag != nullptr)
                    files = getAudioFilesForDrag (chipPress.sampleId);
                break;
            case ExportChip::slices:
                if (getSliceFilesForDrag != nullptr)
                    files = getSliceFilesForDrag (chipPress.sampleId);
                break;
            case ExportChip::midi:
                if (getMidiFileForDrag != nullptr)
                    files.add (getMidiFileForDrag (chipPress.sampleId));
                break;
            case ExportChip::none:
                break;
        }
        files.removeIf ([] (const juce::File& file) { return ! file.existsAsFile(); });
        if (! files.isEmpty())
            ExternalFileDrag::start (*this, files);
        return;
    }

    if (dragSampleId < 0)
        return;

    if (! dragging && std::abs (e.x - dragStartX) > 4)
        dragging = true;
    if (! dragging)
        return;

    const auto visible = buildVisibleSamples();
    dragTargetIndex = (int) visible.size();
    for (const auto& sample : visible)
    {
        if (e.x < (sample.x1 + sample.x2) / 2)
        {
            dragTargetIndex = sample.index;
            break;
        }
    }
    repaint();
}

void SampleLane::mouseUp (const juce::MouseEvent& e)
{
    if (chipPress.sampleId >= 0)
    {
        const auto press = chipPress;
        chipPress = {};

        const auto visible = buildVisibleSamples();
        const auto it = std::find_if (visible.begin(), visible.end(),
                                      [&press] (const VisibleSample& s) { return s.sampleId == press.sampleId; });
        if (press.dragStarted || it == visible.end() || ! boundsOf (*it, press.chip).contains (e.getPosition()))
            return;

        const auto& onSave = press.chip == ExportChip::midi     ? onMidiSaveRequested
                           : press.chip == ExportChip::slices ? onSlicesSaveRequested
                                                              : onAudioSaveRequested;
        if (onSave != nullptr)
            onSave (press.sampleId);
        return;
    }

    if (dragging && dragSampleId >= 0 && dragTargetIndex >= 0)
        processor.reorderSessionSampleAsync (dragSampleId, dragTargetIndex);
    else if (! dragging && dragSampleId >= 0 && onRelinkRequested != nullptr)
    {
        const auto visible = buildVisibleSamples();
        const int sampleId = dragSampleId;
        const auto it = std::find_if (visible.begin(), visible.end(),
                                      [sampleId] (const VisibleSample& s) { return s.sampleId == sampleId; });
        if (it != visible.end() && it->missing)
            onRelinkRequested (sampleId);
    }

    dragSampleId = -1;
    dragTargetIndex = -1;
    dragging = false;
    repaint();
}

void SampleLane::mouseMove (const juce::MouseEvent& e)
{
    juce::Rectangle<int> under;
    for (const auto& sample : buildVisibleSamples())
        for (const auto* chip : { &sample.audioBounds, &sample.slicesBounds, &sample.midiBounds,
                                  &sample.mixBounds, &sample.stemsBounds, &sample.deleteBounds })
            if (chip->contains (e.getPosition()))
                under = *chip;
    if (std::exchange (hoveredChip, under) != under)
        repaint();
}

void SampleLane::mouseExit (const juce::MouseEvent&)
{
    if (! std::exchange (hoveredChip, {}).isEmpty())
        repaint();
}

juce::String SampleLane::getTooltip()
{
    // The chips are icons, so each one names what it does; the docs explain the rest.
    const auto pos = getMouseXYRelative();
    const auto& ui = processor.getUiSliceSnapshot();
    for (const auto& sample : buildVisibleSamples())
    {
        const auto* group = sample.isGroup ? ui.sampleGroups.groupAnchoredBy (sample.sampleId) : nullptr;
        if (sample.audioBounds.contains (pos))
            return group == nullptr                          ? "Export audio"
                 : GroupUi::stemSource (ui, *group) != nullptr ? "Export stems"
                                                               : "Export samples";
        if (sample.slicesBounds.contains (pos))
            return "Export slices";
        if (sample.midiBounds.contains (pos))
            return "Export MIDI";
        if (sample.mixBounds.contains (pos))
            return "Group mix";
        if (sample.stemsBounds.contains (pos))
            return sample.jobRunning ? "Cancel stem separation" : "Separate stems";
        if (sample.deleteBounds.contains (pos))
            return group != nullptr ? "Remove group" : "Remove sample";
        if (sample.missing && sample.x1 <= pos.x && pos.x < sample.x2)
            return "Relink missing file";
    }
    return {};
}

juce::Rectangle<int> SampleLane::boundsOf (const VisibleSample& sample, ExportChip chip)
{
    switch (chip)
    {
        case ExportChip::audio:  return sample.audioBounds;
        case ExportChip::slices: return sample.slicesBounds;
        case ExportChip::midi:   return sample.midiBounds;
        case ExportChip::none:  break;
    }
    return {};
}

void SampleLane::requestRemoveSample (int sampleId, bool skipConfirm)
{
    if (sampleId < 0)
        return;

    // A group's block stands for all its samples: removing it removes the group.
    if (processor.getUiSliceSnapshot().sampleGroups.groupAnchoredBy (sampleId) != nullptr && onGroupRemoveRequested != nullptr)
    {
        const auto visible = buildVisibleSamples();
        const auto it = std::find_if (visible.begin(), visible.end(),
                                      [sampleId] (const VisibleSample& sample) { return sample.sampleId == sampleId; });
        onGroupRemoveRequested (sampleId, it != visible.end() && ! it->deleteBounds.isEmpty() ? it->deleteBounds : getLocalBounds(),
                                skipConfirm);
        return;
    }

    if (skipConfirm)
    {
        processor.deleteSessionSampleAsync (sampleId);
        repaint();
        return;
    }

    // Ask at the sample's X (or its block, or the whole lane when it is too narrow to show one).
    const auto visible = buildVisibleSamples();
    const auto it = std::find_if (visible.begin(), visible.end(),
                                  [sampleId] (const VisibleSample& sample) { return sample.sampleId == sampleId; });
    auto anchor = getLocalBounds();
    juce::String name;
    if (it != visible.end())
    {
        anchor = ! it->deleteBounds.isEmpty() ? it->deleteBounds
                                              : juce::Rectangle<int> (it->x1, 0, it->x2 - it->x1, getHeight());
        name = it->label;
    }
    // Keep the question mark visible: shorten long names before they reach the two-line message.
    if (name.length() > 44)
        name = name.substring (0, 42).trimEnd() + "...";

    showConfirmCallout (*this, anchor,
                        name.isNotEmpty() ? "Remove \"" + name + "\" from the kit?" : juce::String ("Remove this sample from the kit?"),
                        "REMOVE",
                        [safe = juce::Component::SafePointer<SampleLane> (this), sampleId]
                        {
                            if (safe != nullptr)
                            {
                                safe->processor.deleteSessionSampleAsync (sampleId);
                                safe->repaint();
                            }
                        });
}

void SampleLane::setShowEmptyHint (bool shouldShow)
{
    showEmptyHint = shouldShow;
    repaint();
}

void SampleLane::setFullViewBelow (bool isBelow)
{
    fullViewBelow = isBelow;
    repaint();
}

bool SampleLane::isInterestedInDragSource (const SourceDetails& details)
{
    return Browser::isBrowserDrag (details.description.toString());
}

void SampleLane::itemDragEnter (const SourceDetails&)
{
    browserDragHover = true;
    repaint();
}

void SampleLane::itemDragExit (const SourceDetails&)
{
    browserDragHover = false;
    repaint();
}

void SampleLane::itemDropped (const SourceDetails& details)
{
    browserDragHover = false;
    repaint();

    const auto files = Browser::parseDragDescription (details.description.toString());
    if (! files.empty() && onFilesDropped != nullptr)
        onFilesDropped (files);
}
