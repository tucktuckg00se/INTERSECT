#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include <array>
#include <memory>

class IntersectProcessor;

class SampleLane : public juce::Component,
                   public juce::DragAndDropTarget,
                   public juce::TooltipClient
{
public:
    explicit SampleLane (IntersectProcessor& p);
    ~SampleLane() override;
    std::function<void()> onInteraction;
    /** Files dragged here from the browser. */
    std::function<void (const std::vector<juce::File>&)> onFilesDropped;
    /** STEMS was clicked on a sample with no job running: the editor opens (or closes) the stem view. */
    std::function<void (int sampleId)> onStemViewRequested;
    // The export chips (ExportActions): a drag asks for the files to hand to the drop target
    // (none: nothing to drag, already explained in the status line); a click asks to save them.
    /** AUDIO: a sample's audio file, or a group's member files. */
    std::function<juce::Array<juce::File> (int sampleId)> getAudioFilesForDrag;
    std::function<void (int sampleId)> onAudioSaveRequested;
    /** SLICES: one WAV per slice. */
    std::function<juce::Array<juce::File> (int sampleId)> getSliceFilesForDrag;
    std::function<void (int sampleId)> onSlicesSaveRequested;
    /** MIDI: a .mid of the slices. */
    std::function<juce::File (int sampleId)> getMidiFileForDrag;
    std::function<void (int sampleId)> onMidiSaveRequested;
    /** A missing sample's chip was clicked: relink it. */
    std::function<void (int sampleId)> onRelinkRequested;
    /** Right-click on a standalone sample / a group block: the group menus (GroupActions). */
    std::function<void (int sampleId, juce::Rectangle<int> area)> onSampleMenuRequested;
    std::function<void (int anchorId, juce::Rectangle<int> area)> onGroupMenuRequested;
    /** MIX on a group block. */
    std::function<void (int anchorId, juce::Rectangle<int> area)> onGroupMixRequested;
    /** X on a group block, or Delete with it selected: remove the group and its samples. */
    std::function<void (int anchorId, juce::Rectangle<int> area, bool skipConfirm)> onGroupRemoveRequested;

    /** While browsing, an empty lane explains how to add files. */
    void setShowEmptyHint (bool shouldShow);
    /** With a full view (FILES, STEMS, SET) under the lane, the lines between samples end at the lane. */
    void setFullViewBelow (bool isBelow);
    /** Removes a session sample from the kit. Asks first with a small menu at the sample's X
        unless skipConfirm (Shift held). Every remove path (X, Delete key, DEL) comes through here. */
    void requestRemoveSample (int sampleId, bool skipConfirm);

    bool isInterestedInDragSource (const SourceDetails& details) override;
    void itemDragEnter (const SourceDetails& details) override;
    void itemDragExit (const SourceDetails& details) override;
    void itemDropped (const SourceDetails& details) override;

    void paint (juce::Graphics& g) override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseUp (const juce::MouseEvent& e) override;
    void mouseMove (const juce::MouseEvent& e) override;
    void mouseExit (const juce::MouseEvent& e) override;
    juce::String getTooltip() override;

private:
    struct VisibleSample
    {
        int sampleId = 0;
        int index = 0;
        int x1 = 0;
        int x2 = 0;
        bool selected = false;
        bool missing = false;   // placeholder awaiting relink: no AUDIO, SLICES, MIDI or STEMS
        bool isGroup = false;   // a group's block (sampleId = its anchor): MIX instead of STEMS
        bool jobRunning = false;   // STEMS is running on it: CANCEL in STEMS' place, no exports
        juce::Colour colour;
        juce::String label;
        juce::Rectangle<int> audioBounds;
        juce::Rectangle<int> slicesBounds;
        juce::Rectangle<int> midiBounds;
        juce::Rectangle<int> stemsBounds;
        juce::Rectangle<int> mixBounds;
        juce::Rectangle<int> deleteBounds;
        std::array<juce::Rectangle<int>, 2> lines;   // between the exports, the tool and remove
    };

    /** The export chips: a click saves a file, a drag hands it to the OS. */
    enum class ExportChip { none, audio, slices, midi };
    struct ChipPress
    {
        int sampleId = -1;
        ExportChip chip = ExportChip::none;
        bool dragStarted = false;
    };

    std::vector<VisibleSample> buildVisibleSamples() const;
    /** Places a block's chips: the exports (AUDIO, SLICES, MIDI), its tool (STEMS, or MIX on a
        group), then remove, with a line between the three. A narrow block closes the space around
        the lines, then drops SLICES, then AUDIO, then MIDI. */
    static void layoutChips (VisibleSample& sample, int laneHeight, int nameWidth);
    static juce::Colour blockColour (const VisibleSample& sample);
    /** Text on a block: plain, and quieter (grey, or the warning colour while the sample is missing). */
    static juce::Colour textColour (const VisibleSample& sample);
    static juce::Colour tintedColour (const VisibleSample& sample);
    int hitTestSample (juce::Point<int> pos) const;
    static juce::Rectangle<int> boundsOf (const VisibleSample& sample, ExportChip chip);

    IntersectProcessor& processor;
    ChipPress chipPress;
    juce::Rectangle<int> hoveredChip;
    int dragSampleId = -1;
    int dragStartX = 0;
    int dragTargetIndex = -1;
    bool dragging = false;
    bool browserDragHover = false;
    bool showEmptyHint = false;
    bool fullViewBelow = false;
};
