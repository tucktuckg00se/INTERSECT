#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "SetBpmCallout.h"
#include "../Constants.h"
#include "../params/SampleParams.h"
#include "SliceMembersButton.h"
#include <array>
#include <functional>
#include <vector>

class IntersectProcessor;
struct Slice;

class SignalChainBar : public juce::Component
{
public:
    explicit SignalChainBar (IntersectProcessor& p);

    enum class Module
    {
        TimePitch = 0,
        Filter,
        Amp,
        Playback,
    };

    void paint (juce::Graphics& g) override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseMove (const juce::MouseEvent& e) override;
    void mouseExit (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseUp (const juce::MouseEvent& e) override;
    void mouseDoubleClick (const juce::MouseEvent& e) override;

    void markLayoutDirty() { layoutDirty = true; }
    /** Whether something it shows has changed since it was last drawn. */
    bool needsRepaint() const;
    bool isExpanded() const { return expanded; }
    float getDesiredHeight() const;
    std::function<void()> onHeightChanged;
    int middleCOctave = 4;

private:
    /** Which level the signal chain edits: the selected session sample's own parameters, or the
        selected slice's overrides. (Plugin-level values such as VOICES live in the context row.) */
    enum class Scope
    {
        Sample,
        Slice,
    };

    enum class CellKind
    {
        Param,
        Tab,
        SetBpm,
        NoteRangeToggle,
    };

    enum class DragMapping
    {
        Linear,
        FilterCutoff,
    };

    enum class TabTarget
    {
        None,
        Sample,
        Slice,
    };

    struct Cell
    {
        CellKind kind = CellKind::Param;
        TabTarget tabTarget = TabTarget::None;
        Module module = Module::TimePitch;
        juce::Rectangle<int> bounds;
        juce::Rectangle<int> overrideBounds;
        juce::String label;
        juce::String valueText;
        juce::String pluginParamId;   // plugin-level APVTS param (e.g. VOICES); empty for sample/slice cells
        int fieldId = -1;
        uint64_t lockBit = 0;
        DragMapping dragMapping = DragMapping::Linear;
        float currentValue = 0.0f;
        float minVal = 0.0f;
        float maxVal = 1.0f;
        float step = 1.0f;
        float displayScale = 1.0f;
        float displayOffset = 0.0f;
        float dragPerPixel = 0.0f;
        int choiceCount = 0;
        int textDecimals = 0;
        bool isBoolean = false;
        bool isChoice = false;
        bool isReadOnly = false;
        bool isLocked = false;
        bool isEnabled = true;
        bool isActive = false;
        bool isHeaderControl = false;
        bool isContextInline = false;
        bool isVisuallyDimmed = false;
        bool drawTrailingDivider = false;
        bool isSliceScopeCell = false;
    };

    struct ModuleLayout
    {
        Module module = Module::TimePitch;
        juce::String name;
        juce::Colour titleColour;
        juce::Rectangle<int> bounds;
        juce::Rectangle<int> headerBounds;
        juce::Rectangle<int> bodyBounds;
        int overrideCount = 0;
        float referenceWidth = 0.0f;
    };

    struct LayoutInput
    {
        SampleParams globals;   // sample-level values this strip shows / slices inherit from
        int paramSampleId = -1; // session sample those values belong to
        const Slice* selectedSlice = nullptr;
        int numSlices = 0;
        int selectedSliceIndex = -1;
        int rootNote = kDefaultRootNote;
        int sampleNumFrames = 0;
        bool sampleLoaded = false;
        bool sampleMissing = false;
        bool hasValidSlice = false;
        bool sliceScope = false;
        float sampleRate = 44100.0f;
        int middleCOctave = 4;
    };

    void rebuildLayout();
    void rebuildModuleStrip (const LayoutInput& input,
                             const juce::Rectangle<int>& stripBounds,
                             std::array<ModuleLayout, 4>& targetModules);
    void rebuildContextBar (const LayoutInput& input);
    void rebuildTimePitchModule (const LayoutInput& input,
                                 const std::pair<juce::Rectangle<int>, juce::Rectangle<int>>& rows,
                                 const ModuleLayout& moduleLayout);
    void rebuildFilterModule (const LayoutInput& input,
                              const std::pair<juce::Rectangle<int>, juce::Rectangle<int>>& rows,
                              const ModuleLayout& moduleLayout);
    void rebuildAmpModule (const LayoutInput& input,
                           const std::pair<juce::Rectangle<int>, juce::Rectangle<int>>& rows,
                           float referenceWidth);
    void rebuildPlaybackModule (const LayoutInput& input,
                                const std::pair<juce::Rectangle<int>, juce::Rectangle<int>>& rows,
                                float referenceWidth);
    void syncScopeFromSelection();
    bool isSliceScopeActive() const;

    float storedToDisplay (const Cell& cell, float storedValue) const;
    float displayToStored (const Cell& cell, float displayValue) const;
    float clampStoredValue (const Cell& cell, float storedValue) const;
    float clampDisplayValue (const Cell& cell, float displayValue) const;
    float storedToInteraction (const Cell& cell, float storedValue) const;
    float interactionToStored (const Cell& cell, float interactionValue) const;
    float clampInteractionValue (const Cell& cell, float interactionValue) const;

    void addTabCell (const juce::Rectangle<int>& bounds,
                     const juce::String& text,
                     TabTarget target,
                     bool isActive,
                     bool isEnabled);
    void addParamCell (const Cell& cell);

    void drawTabCell (juce::Graphics& g, const Cell& cell) const;
    /** SET BPM, the filter's OFF / ON and NOTE / RANGE. */
    static bool isSmallBox (const Cell& cell);
    void drawSmallBoxCell (juce::Graphics& g, const Cell& cell) const;
    void drawParamCell (juce::Graphics& g, const Cell& cell) const;

    void toggleBooleanCell (const Cell& cell);
    void cycleChoiceCell (const Cell& cell);
    void applyCellValue (const Cell& cell, float storedValue, bool oneShot);
    void clearSliceOverride (uint64_t lockBit);

    enum class EditLevel { Slice, Sample, Plugin };
    EditLevel levelFor (const Cell& cell) const;
    void placeKitMetrics (juce::Rectangle<int>& row);
    void addVoicesContextCell (const juce::Rectangle<int>& bounds);
    void beginPluginGesture (const Cell& cell);
    void endPluginGesture();

    void dismissTextEditor();
    void showSetBpmPopup (bool sliceScope, juce::Rectangle<int> anchorArea);
    /** The span SET BPM measures and the timeline rate; false when there is nothing to measure.
        Shared by the popover's preview and applySetBpm so the two can't disagree. */
    bool measureSetBpmSpan (bool sliceScope, int& startSample, int& endSample, double& sampleRate) const;
    float previewSetBpm (bool sliceScope, float bars) const;
    void applySetBpm (bool sliceScope, float bars);
    void showTextEditor (const Cell& cell);
    void showRootEditor();

    int countModuleOverrides (const ModuleLayout& module, uint64_t lockMask) const;
    int countEffectiveModuleOverrides (Module module, const Slice& slice, const SampleParams& globals) const;
    int countAllOverrides (uint64_t lockMask) const;
    int countAllEffectiveOverrides (const Slice& slice, const SampleParams& globals) const;

    IntersectProcessor& processor;
    SliceMembersButton membersButton;   // MEMBERS on the bottom row, for group slices
    juce::String sampleName() const;   // GROUP or SAMPLE
    Scope scope = Scope::Sample;
    bool lastHadValidSlice = false;
    SetBpmLength lastSetBpmLength;   // SET BPM opens on the length used last (1 bar of 4/4 at first)
    int activeDragCell = -1;
    int dragStartY = 0;
    float dragStartInteractionValue = 0.0f;
    juce::String activePluginParamId;
    bool pluginGestureActive = false;
    bool pluginGestureBaselineCaptured = false;

    juce::Rectangle<int> contextBounds;
    juce::Rectangle<int> contextInfoBounds;
    juce::Rectangle<int> contextStatusBounds;

    juce::Rectangle<int> contextSlicesBounds;
    juce::Rectangle<int> contextRootBounds;
    juce::Rectangle<int> contextVoicesBounds;
    juce::Rectangle<int> moduleStripBounds;
    juce::Rectangle<int> globalStripBounds;
    juce::Rectangle<int> sliceStripBounds;
    juce::Rectangle<int> separatorBounds;
    juce::Rectangle<int> expandToggleBounds;
    juce::String contextTitle;
    juce::String contextSubtitle;
    juce::String contextStatus;

    bool expanded = false;
    bool draggingRoot = false;
    int rootDragStartY = 0;
    float rootDragStartValue = (float) kDefaultRootNote;

    std::vector<Cell> cells;
    juce::Rectangle<int> hoveredBox;   // the small box under the mouse
    std::array<ModuleLayout, 4> modules {};
    std::array<ModuleLayout, 4> sliceModules {};
    std::unique_ptr<juce::TextEditor> textEditor;

    // Layout cache: rebuild only when inputs have changed.
    bool layoutDirty = true;
    int paintedVoices = -1;
    uint32_t lastSnapshotVersion = 0;
    juce::Rectangle<int> lastBounds;
    void resized() override { layoutDirty = true; }

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SignalChainBar)
};
