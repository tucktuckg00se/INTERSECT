#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "WaveformCache.h"
#include "GroupLanes.h"
#include "Playheads.h"

class IntersectProcessor;

class WaveformView : public juce::Component,
                     public juce::FileDragAndDropTarget,
                     public juce::DragAndDropTarget,
                     private juce::Timer
{
public:
    explicit WaveformView (IntersectProcessor& p);
    std::function<void()> onInteraction;
    // RELINK on a missing-sample placeholder slot (sampleId), or a file dropped onto one.
    std::function<void (int sampleId)> onRelinkRequested;
    std::function<void (int sampleId, const juce::File& file)> onRelinkFileDropped;

    void paint (juce::Graphics& g) override;
    void paintOverChildren (juce::Graphics& g) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseUp (const juce::MouseEvent& e) override;
    void mouseDoubleClick (const juce::MouseEvent& e) override;
    void mouseMove (const juce::MouseEvent& e) override;
    void mouseEnter (const juce::MouseEvent& e) override;
    void mouseExit (const juce::MouseEvent& e) override;
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override;
    void modifierKeysChanged (const juce::ModifierKeys& mods) override;

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;
    bool isInterestedInDragSource (const juce::DragAndDropTarget::SourceDetails& dragSourceDetails) override;
    void itemDropped (const juce::DragAndDropTarget::SourceDetails& dragSourceDetails) override;

    void rebuildCacheIfNeeded();
    bool hasActiveSlicePreview() const noexcept;
    bool getActiveSlicePreview (int& sliceIdx, int& startSample, int& endSample) const;
    bool isInteracting() const noexcept;

    // How WaveformRefresh redraws it. The playheads only move with these two calls, so what's on screen is
    // always known and the strips around them are enough.
    bool isPlaying() const { return playheads.arePlaying(); }
    void repaintAll();
    /** Redraws where the playheads were and where they are now. False when they haven't moved. */
    bool repaintPlayheads();
    /** How long the last drawing took. */
    double getLastPaintSeconds() const noexcept { return lastPaintSeconds; }

    /** Moving a slice, also from its block in the slice lane. `x` is in this view's pixels; false when the
        slice can't be moved now (missing sample, or MIDI is editing a slice). One undo step. */
    bool beginSliceMove (int sliceIdx, int x);
    void dragSliceMove (int x);
    void finishSliceMove();

    void setSliceDrawMode (bool active);
    bool isSliceDrawModeActive() const noexcept { return sliceDrawMode; }
    void showOverlayHint (const juce::String& text, int durationMs, bool stickyUntilAction = false);
    void clearOverlayHint();

    /** The group lane controls drawn over the waveform (the editor wires their callbacks). */
    GroupLaneControls& getGroupControls() noexcept { return groupControls; }

    bool altModeActive = false;
    bool shiftPreviewActive = false;
    std::vector<int> transientPreviewPositions;

private:
    void loadDroppedFiles (const juce::StringArray& paths, int dropX);

    // A missing-sample placeholder's slot on screen and its RELINK button (may be empty when
    // the slot is too narrow to fit one).
    struct PlaceholderSlot
    {
        int sampleId = 0;
        juce::Rectangle<int> bounds;
        juce::Rectangle<int> relinkButton;
    };
    std::vector<PlaceholderSlot> getPlaceholderSlots (const SampleData::SnapshotPtr& sampleSnap) const;
    const PlaceholderSlot* findPlaceholderAt (const std::vector<PlaceholderSlot>& slots, int x) const;
    void paintPlaceholders (juce::Graphics& g, const SampleData::SnapshotPtr& sampleSnap);
    // The timeline (group members hidden) and the part of it on screen; frames in and out of the
    // view's conversions are kit frames.
    struct ViewState
    {
        TimelineMap map;
        TimelineMap::View view;
        int numFrames = 0;            // kit buffer frames
        float samplesPerPixel = 1.0f;
        bool valid = false;
    };

    enum DragMode
    {
        None,
        DragEdgeLeft,
        DragEdgeRight,
        DragLoopLeft,
        DragLoopRight,
        DrawSlice,
        MoveSlice,
        DuplicateSlice
    };

    enum class HoveredHandle { None, SliceLeft, SliceRight, LoopLeft, LoopRight };
    HoveredHandle hoveredHandle = HoveredHandle::None;

    int pixelToSample (int px) const;
    int sampleToPixel (int sample) const;
    ViewState buildViewState (const SampleData::SnapshotPtr& sampleSnap) const;
    /** A drag of a slice's edges or of the whole slice: heard and drawn live, stored on release. */
    bool beginBoundsDrag (DragMode newMode, int sliceIdx);
    void publishDragBounds();
    void commitDragBounds();
    void endDrag();
    void syncAltStateFromMods (const juce::ModifierKeys& mods);
    void timerCallback() override;

    void paintBackground (juce::Graphics& g);
    void drawWaveform (juce::Graphics& g);
    void drawSlices (juce::Graphics& g);
    void drawFadeRegions (juce::Graphics& g);
    void paintDrawSlicePreview (juce::Graphics& g);
    void paintTransientMarkers (juce::Graphics& g);
    void paintOverlayHint (juce::Graphics& g);

    // Aggregates all cache-invalidation inputs; rebuild is skipped when unchanged.
    struct CacheKey
    {
        int visibleStart = 0, visibleLen = 0, width = 0, numFrames = 0, timelineFrames = 0;
        uint64_t layout = 0;      // a hash of where the visible slots sit (changes when groups do)
        const void* samplePtr = nullptr;
        bool operator== (const CacheKey&) const = default;
    };

    IntersectProcessor& processor;
    Playheads playheads { processor };
    std::vector<juce::Rectangle<int>> changedParts;   // kept between frames, so playing doesn't allocate
    double paintStart = 0.0, lastPaintSeconds = 0.0;
    WaveformCache cache;
    GroupLanePainter groupLanes;
    GroupLaneControls groupControls;
    CacheKey prevCacheKey;
    bool sliceDrawMode = false;
    mutable ViewState cachedPaintViewState;   // valid only between paint() start and end
    mutable bool paintViewStateActive = false; // true only during paint(); guards cachedPaintViewState

    DragMode dragMode = None;
    int dragSliceIdx = -1;
    int drawStart = 0;
    int drawEnd = 0;
    bool drawStartedFromAlt = false;
    int dragOffset = 0;    // for MoveSlice: offset from mouse to slice start
    int dragSliceLen = 0;  // for MoveSlice: original slice length
    int dragPreviewStart = 0; // for edge/move drags: preview start sample
    int dragPreviewEnd = 0;   // for edge/move drags: preview end sample
    int dragLoopPreviewStart = 0;
    int dragLoopPreviewEnd = 0;
    int ghostStart = 0;    // for DuplicateSlice: ghost overlay start sample
    int ghostEnd   = 0;    // for DuplicateSlice: ghost overlay end sample

    // Middle-mouse drag (scroll+zoom like ScrollZoomBar)
    bool midDragging = false;
    float midDragStartZoom = 1.0f;
    float midDragAnchorFrac = 0.0f;
    float midDragAnchorPixelFrac = 0.0f;
    int   midDragStartX = 0;
    int   midDragStartY = 0;

    juce::String overlayHintText;
    bool overlayHintSticky = false;
    double waylandHintHideTimeMs = 0.0;
};
