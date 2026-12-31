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

namespace
{
juce::File copyMp3 (const juce::File& to)
{
    const auto from = juce::File (INTERSECT_TEST_FIXTURES_DIR).getChildFile ("audio/pulse-44khz.mp3");
    require (from.copyFileTo (to), "could not copy the test MP3");
    return to;
}

juce::MemoryBlock write (const SessionState& state)
{
    juce::MemoryBlock block;
    juce::MemoryOutputStream out (block, false);
    StateFormat::write (state, out);
    out.flush();
    return block;
}

const SampleData::SessionSample& sampleWithId (const SessionState& state, int id)
{
    for (const auto& sample : state.sessionSamples)
        if (sample.sampleId == id)
            return sample;
    throw std::runtime_error ("the sample is in the saved project");
}

// What is saved, and what was loaded: 22050 samples when exact, more with the silence that older versions kept.
void requireReading (Host& host, int id, Mp3Reading expected, const std::string& when)
{
    const auto saved = sampleWithId (read (host.save()), id).mp3Reading;
    require (saved == expected, "read " + std::to_string ((int) saved) + " instead of " + std::to_string ((int) expected) + " after " + when);
    const auto kit = host.processor.sampleData.getSnapshot();
    for (const auto& sample : kit->sessionSamples)
        if (sample.sampleId == id && ! sample.isPlaceholder())
            require ((sample.sourceNumFrames == 22050) == (expected == Mp3Reading::exact),
                     std::to_string (sample.sourceNumFrames) + " samples long after " + when);
}
}

// A sample from an older project keeps its reader whatever happens to the kit; new ones are exact.
void KitSaveTests::mp3sKeepHowTheyAreRead()
{
    constexpr auto older = Mp3Reading::olderWindows, exact = Mp3Reading::exact;
    TempDir temp;
    const auto mp3 = copyMp3 (temp.dir.getChildFile ("old.mp3"));
    const auto wav = writeTone (temp.dir.getChildFile ("b.wav"), 30000, 61, 0.4f);

    Host a;
    const auto ids = loadSamples (a, { mp3, wav });
    const int id = ids[0];
    requireReading (a, id, exact, "adding it");
    auto state = read (a.save());
    state.sessionSamples[0].mp3Reading = older;
    state.sessionSamples[0].filePath = state.filePath = temp.dir.getChildFile ("gone.mp3").getFullPathName();
    state.sessionSamples[0].fileName = state.fileName = "gone.mp3";
    const auto saved = write (state);

    Host b;
    const auto wait = [&b] (int numSamples, const std::string& what)
    {
        b.runUntil ([&] { return b.ui().numSessionSamples == numSamples && b.processor.sampleData.getSnapshot() != nullptr; }, what);
    };
    b.restore (saved);
    requireSame (b.save(), saved, "saved while it loads");
    wait (2, "the older project");
    requireReading (b, id, older, "opening it without the file");

    b.processor.relinkSessionSamplesAsync ({ { id, mp3 } });
    b.runUntil ([&] { return b.ui().numMissingSessionSamples == 0; }, "relinking");
    requireReading (b, id, older, "relinking");

    b.processor.addFilesToKit ({ mp3 });
    wait (3, "adding the same file");
    requireReading (b, id, older, "adding the same file");
    requireReading (b, b.ui().sessionSamples[2].sampleId, exact, "adding it anew");

    b.processor.duplicateSessionSampleAsync (id);
    wait (4, "the duplicate");
    requireReading (b, b.ui().sessionSamples[3].sampleId, older, "Duplicate");

    b.push (P::CmdUndo);
    wait (3, "undo");
    requireReading (b, id, older, "undo");
    b.push (P::CmdRedo);
    wait (4, "redo");
    requireReading (b, b.ui().sessionSamples[3].sampleId, older, "redo");

    b.processor.reorderSessionSampleAsync (id, 3);
    b.runUntil ([&] { return b.ui().sessionSamples[3].sampleId == id; }, "reordering");
    requireReading (b, id, older, "reordering");

    b.processor.deleteSessionSampleAsync (ids[1]);
    wait (3, "the removal");
    requireReading (b, id, older, "removing another sample");

    b.processor.prepareToPlay (44100.0, kBlock);
    b.runUntil ([&] { return std::abs (b.processor.sampleData.getSnapshot()->decodedSampleRate - 44100.0) < 1.0; }, "the new sample rate");
    requireReading (b, id, older, "another sample rate");
}

// Older projects don't say how their MP3s are read; the saved path tells which system they are from.
void KitSaveTests::olderProjectsMp3s()
{
    TempDir temp;
    Host a;
    const int id = a.loadKit (copyMp3 (temp.dir.getChildFile ("old.mp3")), 1);
    auto state = read (a.save());

    const auto withoutReading = [] (const SessionState& from)
    {
        // The value's id becomes one nobody knows, which every version skips
        auto block = write (from);
        const int known = P::FieldMp3Reading, unknown = 54321;
        int replaced = 0;
        for (size_t i = 0; i + 8 <= block.getSize(); ++i)
            if (juce::ByteOrder::littleEndianInt (block.begin() + i) == (juce::uint32) known
                && juce::ByteOrder::littleEndianInt (block.begin() + i - 8) == (juce::uint32) P::FieldAutomationNumber)
            {
                block.copyFrom (&unknown, (int) i, 4);
                ++replaced;
            }
        require (replaced == 1, "the value is saved once");
        return block;
    };

    const auto readingFrom = [&] (const juce::String& path)
    {
        state.filePath = state.sessionSamples[0].filePath = path;
        return sampleWithId (read (withoutReading (state)), id).mp3Reading;
    };
    require (readingFrom ("C:\\loops\\old.mp3") == Mp3Reading::olderWindows, "a path from Windows");
    require (readingFrom ("/Users/ana/old.mp3") == Mp3Reading::olderMac, "a path from a Mac");
    require (readingFrom ("/home/ana/old.mp3") == Mp3Reading::olderLinux, "a path from Linux");

    // Saving it again stores what was worked out, so that it stays right once it's relinked
    Host b;
    b.restore (withoutReading ([&] { state.filePath = state.sessionSamples[0].filePath = "/Users/ana/old.mp3"; return state; }()));
    b.runUntil ([&] { return b.ui().numMissingSessionSamples == 1; }, "the project from a Mac");
    b.processor.relinkSessionSamplesAsync ({ { id, temp.dir.getChildFile ("old.mp3") } });
    b.runUntil ([&] { return b.ui().sampleLoaded && b.ui().numMissingSessionSamples == 0; }, "relinking");
    require (sampleWithId (read (b.save()), id).mp3Reading == Mp3Reading::olderMac, "it still counts as a Mac's");
}
