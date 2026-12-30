#pragma once

// Processor tests for how a sample's slices play as a whole: tails and fades that stay inside their
// own sample, TAIL on END, a whole sample's output, one slice over a whole sample, and moving a slice.
// Part of IntersectProcessorTests state; each one throws when it fails.
namespace SampleToolTests
{
void tailsStayInTheirSample();
void tailsEndOnce();
void fadesStayInTheirSample();
void playBounds();
void tailEndRunsOn();
void tailEndLoops();
void tailEndPerSlice();
void sampleOutCoversItsSlices();
void groupFollowsTheSampleOut();
void sliceWholeSampleAddsOne();
void outAndTailAreSaved();
void slowMoveIsOneUndoStep();
}
