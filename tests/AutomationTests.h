#pragma once

// Processor tests for DAW automation per sample (params/SampleAutomation) and for held notes that
// follow their sample's settings. Part of IntersectProcessorTests state; each throws when it fails.
namespace AutomationTests
{
void parameterListIsPinned();
void numbersStick();
void groupsHaveOneNumber();
void hostMovesTheRightSample();
void knobTellsTheHost();
void undoAndTheHost();
void restoreShowsItsValues();
void saveHasTheLastValues();
void heldNotesFollow();
void heldNotesDoNotClick();
void undoOfAddKeepsGroups();
}
