#pragma once

#include "GroupUi.h"

/** The loop the waveform draws for a slice: what a note will loop (resolvePlayBounds, the engine's
    own rule), or the handles' preview while one is dragged. Message thread. */
struct LoopDisplayState
{
    bool active = false;
    int mode = 0;
    bool reverse = false;
    int startSample = 0;
    int endSample = 0;
    // The slice's own sample: a fade can't reach outside it.
    int ownStart = 0;
    int ownEnd = 0;
};

inline LoopDisplayState resolveLoopDisplayState (const IntersectProcessor::UiSliceSnapshot& ui,
                                                 const Slice& slice,
                                                 int sliceStartSample,
                                                 int sliceEndSample,
                                                 bool usePreview = false,
                                                 int previewStartSample = 0,
                                                 int previewEndSample = 0)
{
    LoopDisplayState state;
    const auto& sampleLevel = ui.sampleParamsFor (slice.sampleId);
    const int boundedSliceEnd = juce::jmax (sliceStartSample + 1, sliceEndSample);

    state.mode = (slice.lockMask & kLockLoop) != 0 ? slice.loopMode : sampleLevel.loopMode;
    state.reverse = (slice.lockMask & kLockReverse) != 0 ? slice.reverse : sampleLevel.reverse;
    if (state.mode == 0)
        return state;

    state.active = true;
    const auto* own = GroupUi::findSample (ui, slice.sampleId);
    state.ownStart = own != nullptr ? own->startSample : sliceStartSample;
    state.ownEnd = own != nullptr ? own->startSample + own->numFrames : boundedSliceEnd;

    if (usePreview)
    {
        state.startSample = juce::jlimit (sliceStartSample, boundedSliceEnd - 1, previewStartSample);
        state.endSample = juce::jlimit (state.startSample + 1, boundedSliceEnd, previewEndSample);
        return state;
    }

    const auto bounds = resolvePlayBounds (sliceStartSample, boundedSliceEnd, state.ownStart, state.ownEnd,
                                           (slice.lockMask & kLockReleaseTail) != 0 ? slice.tailMode : sampleLevel.tailMode,
                                           state.reverse,
                                           (slice.lockMask & kLockLoopStart) != 0 ? slice.loopStartOffset : 0,
                                           (slice.lockMask & kLockLoopLength) != 0 ? slice.loopLength : 0);
    state.startSample = bounds.loopStart;
    state.endSample = juce::jmax (bounds.loopStart + 1, bounds.loopEnd);
    return state;
}
