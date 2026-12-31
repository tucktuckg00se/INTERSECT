#pragma once

// Processor tests for undoing changes to the kit: the samples load again in the background, and
// every slice has to come back on its own sample, in its own place.
// Part of IntersectProcessorTests state; each one throws when it fails.
namespace KitUndoTests
{
void removedSampleGetsItsSlicesBack();
void removedGroupGetsItsSlicesBack();
void slicesWaitForTheirSample();
void quickUndoAndRedo();
void editsWhileTheSampleLoads();
void relinkKeepsSlicePositions();
void addingAFileOverAnUndo();
void removingEverything();
}
