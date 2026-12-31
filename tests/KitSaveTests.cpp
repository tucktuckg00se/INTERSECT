#include "KitSaveTests.h"
#include "ProcessorTestHost.h"
#include "state/SessionState.h"

using namespace ProcessorTest;
using P = IntersectProcessor;

namespace
{
SessionState read (const juce::MemoryBlock& saved)
{
    auto result = StateFormat::read (saved.getData(), saved.getSize());
    require (result.state.has_value(), "the saved project can be read");
    return *result.state;
}

void requireSame (const juce::MemoryBlock& got, const juce::MemoryBlock& expected, const std::string& what)
{
    require (got == expected, what + " (" + std::to_string (got.getSize()) + " bytes, expected " + std::to_string (expected.getSize()) + ")");
}
}

// Hosts save whenever they like, also right after opening a project (its samples load in the background).
void KitSaveTests::savingWhileLoadingKeepsTheKit()
{
    TempDir temp;
    Host a;
    const auto ids = loadSamples (a, { writeTone (temp.dir.getChildFile ("a.wav"), 40000, 109, 0.4f),
                                       writeTone (temp.dir.getChildFile ("b.wav"), 40000, 61, 0.4f),
                                       writeTone (temp.dir.getChildFile ("c.wav"), 30000, 83, 0.4f) });
    a.push (P::CmdSetSampleParam, ids[1], P::FieldBpm, 93.0f);
    a.push (P::CmdCreateSlice, 5000, 20000);
    a.push (P::CmdCreateSlice, 81000, 95000);
    pushGroup (a, P::CmdGroupCreate, ids[0], { ids[1] });
    a.runUntil ([&] { return a.ui().numSlices == 2 && a.ui().sampleGroups.count == 1; }, "the slices and the group");
    const auto saved = a.save();

    Host b;
    b.restore (saved);
    const auto whileLoading = b.save();   // no block has run, so nothing has landed yet
    require (read (whileLoading).sessionSamples.size() == 3,
             "saving while the samples load keeps all three (got " + std::to_string (read (whileLoading).sessionSamples.size()) + ")");
    requireSame (whileLoading, saved, "the same project as before");

    // Files added to an empty kit, saved before they landed
    Host c;
    c.processor.loadFilesAsync ({ temp.dir.getChildFile ("a.wav"), temp.dir.getChildFile ("b.wav") }, false);
    require (read (c.save()).sessionSamples.size() == 2, "both new files are saved");
}

void KitSaveTests::removedLastSampleStaysGone()
{
    TempDir temp;
    Host a;
    const int id = a.loadKit (writeTone (temp.dir.getChildFile ("only.wav"), 40000, 109, 0.4f), 2);
    a.processor.deleteSessionSampleAsync (id);
    a.runUntil ([&] { return ! a.ui().sampleLoaded && a.ui().numSessionSamples == 0; }, "the sample to go");
    const auto state = read (a.save());
    require (state.sessionSamples.empty() && state.filePath.isEmpty(),
             "the emptied kit is saved without it (got \"" + state.filePath.toStdString() + "\")");
}
