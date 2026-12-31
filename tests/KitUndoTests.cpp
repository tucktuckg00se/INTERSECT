#include "KitUndoTests.h"
#include "ProcessorTestHost.h"

using namespace ProcessorTest;
using P = IntersectProcessor;

namespace
{
constexpr int kToneA = 109, kToneB = 61, kToneC = 83;   // periods in frames, so each sample is told apart by its tone

// Three samples of different lengths, two slices each. The first of the two starts where a period of
// its tone does (for correlation()), and none is at its sample's start.
struct ThreeSamples
{
    TempDir temp;
    Host host;
    std::vector<int> ids;
    int length[3] = { (int) kRate, (int) kRate / 2, (int) kRate * 3 / 4 };

    ThreeSamples()
    {
        ids = loadSamples (host, { writeTone (temp.dir.getChildFile ("a.wav"), length[0], kToneA, 0.4f),
                                   writeTone (temp.dir.getChildFile ("b.wav"), length[1], kToneB, 0.4f),
                                   writeTone (temp.dir.getChildFile ("c.wav"), length[2], kToneC, 0.4f) });
        int start = 0, count = 0;
        const int period[] = { kToneA, kToneB, kToneC };
        for (const int n : length)
        {
            host.push (P::CmdCreateSlice, start + 40 * period[count / 2], start + n / 3);
            host.push (P::CmdCreateSlice, start + n / 2, start + n - 500);
            count += 2;
            host.runUntil ([&] { return host.ui().numSlices == count; }, "the slices");
            start += n;
        }
    }

    void remove (std::vector<int> sampleIds)
    {
        const int left = host.ui().numSessionSamples - (int) sampleIds.size();
        host.processor.deleteSessionSamplesAsync (sampleIds);
        host.runUntil ([&] { return host.ui().numSessionSamples == left; }, "the sample to go");
    }

    void waitForSamples (int count)
    {
        host.runUntil ([&] { return host.ui().numSessionSamples == count; }, "the samples to load");
    }
};

// Which sample each slice is on, where, and on which note.
std::string layout (const P::UiSliceSnapshot& ui)
{
    std::string text;
    for (int i = 0; i < ui.numSlices; ++i)
    {
        const auto& s = ui.slices[(size_t) i];
        int sampleStart = -1;
        for (int k = 0; k < ui.numSessionSamples; ++k)
            if (ui.sessionSamples[(size_t) k].sampleId == s.sampleId)
                sampleStart = ui.sessionSamples[(size_t) k].startSample;
        text += "[sample " + std::to_string (s.sampleId) + ": " + std::to_string (s.startInSample) + "-" + std::to_string (s.endInSample)
                + ", in the kit " + std::to_string (s.startSample - sampleStart) + "-" + std::to_string (s.endSample - sampleStart)
                + ", note " + std::to_string (s.midiNote) + (s.parked ? ", waiting" : "") + "] ";
    }
    return text;
}

void requireLayout (Host& host, const std::string& expected, const std::string& what)
{
    const auto now = layout (host.ui());
    require (now == expected, what + "\n    expected " + expected + "\n    got      " + now);
}
}

void KitUndoTests::removedSampleGetsItsSlicesBack()
{
    for (int removed = 0; removed < 3; ++removed)
    {
        ThreeSamples kit;
        auto& host = kit.host;
        const auto before = layout (host.ui());
        const std::string which = "sample " + std::to_string (removed + 1);

        kit.remove ({ kit.ids[(size_t) removed] });
        require (host.ui().numSlices == 4, which + "'s slices go with it");
        const auto without = layout (host.ui());

        host.push (P::CmdUndo);
        kit.waitForSamples (3);
        requireLayout (host, before, "undo puts " + which + "'s slices back where they were");

        const int tones[] = { kToneA, kToneB, kToneC };
        const auto out = playNote (host, host.ui().slices[(size_t) removed * 2].midiNote, 0, 10);
        require (correlation (out, tones[removed], 500) > 0.9, which + " plays on its own note again");

        host.push (P::CmdRedo);
        kit.waitForSamples (2);
        requireLayout (host, without, "redo removes " + which + " again");

        host.push (P::CmdUndo);
        kit.waitForSamples (3);
        requireLayout (host, before, "a second undo brings " + which + " back too");
    }
}

void KitUndoTests::removedGroupGetsItsSlicesBack()
{
    TempDir temp;
    Host host;
    const int n = (int) kRate / 2;
    const auto ids = loadSamples (host, { writeTone (temp.dir.getChildFile ("a.wav"), n / 2, kToneA, 0.4f),
                                          writeTone (temp.dir.getChildFile ("b.wav"), n, kToneB, 0.4f),
                                          writeTone (temp.dir.getChildFile ("c.wav"), n, kToneC, 0.4f) });
    host.push (P::CmdCreateSlice, 1000, 5000);
    host.push (P::CmdCreateSlice, n / 2 + 3000, n / 2 + 9000);
    pushGroup (host, P::CmdGroupCreate, ids[1], { ids[2] });
    host.runUntil ([&] { return host.ui().sampleGroups.count == 1 && host.ui().numSlices == 2; }, "the group");
    const auto before = layout (host.ui());

    // The group as a whole, then only the sample its slices are stored on.
    for (const auto& removed : { std::vector<int> { ids[1], ids[2] }, std::vector<int> { ids[1] } })
    {
        host.processor.deleteSessionSamplesAsync (removed);
        host.runUntil ([&] { return host.ui().numSessionSamples == 3 - (int) removed.size(); }, "the samples to go");
        host.push (P::CmdUndo);
        host.runUntil ([&] { return host.ui().numSessionSamples == 3; }, "the undo");
        requireLayout (host, before, "undo puts the group's slices back");
        require (host.ui().sampleGroups.count == 1, "undo brings the group back");
    }
}

// Until the removed sample has loaded again its slices must not sound: the kit has other audio there.
void KitUndoTests::slicesWaitForTheirSample()
{
    ThreeSamples kit;
    auto& host = kit.host;
    const auto before = layout (host.ui());
    const int note = host.ui().slices[2].midiNote;
    host.push (P::CmdSelectSlice, 2);
    host.runUntil ([&] { return host.ui().selectedSlice == 2; }, "the selection");
    kit.remove ({ kit.ids[1] });

    // Only blocks, no message loop, so the reload can't start yet.
    host.push (P::CmdUndo);
    host.renderBlock();
    require (host.ui().numSlices == 6 && host.ui().numSessionSamples == 2, "the slices are back, the sample is still loading");
    const auto out = playNote (host, note, 0, 6);
    for (const float value : out)
        require (value == 0.0f, "a slice without its sample is silent");
    const auto other = playNote (host, host.ui().slices[4].midiNote, 0, 10);
    require (correlation (other, kToneC, 500) > 0.9, "the other samples keep playing");

    kit.waitForSamples (3);
    requireLayout (host, before, "the slices are back in place");
    require (host.ui().selectedSlice == 2, "the slice is selected again");
}

void KitUndoTests::quickUndoAndRedo()
{
    ThreeSamples kit;
    auto& host = kit.host;
    host.push (P::CmdCreateSlice, 200, 4200);
    host.runUntil ([&] { return host.ui().numSlices == 7; }, "one more slice");
    const auto before = layout (host.ui());
    kit.remove ({ kit.ids[1] });
    const auto without = layout (host.ui());

    // Undo, undo, redo and redo, each before the samples of the one before have loaded.
    for (const auto command : { P::CmdUndo, P::CmdUndo, P::CmdRedo })
    {
        host.push (command);
        host.renderBlock();
    }
    kit.waitForSamples (3);
    requireLayout (host, before, "undo, undo, redo");

    host.push (P::CmdRedo);
    kit.waitForSamples (2);
    requireLayout (host, without, "redo to the removal");
}

// Edits made while the sample loads take undo steps too; those have to know the sample is coming back.
void KitUndoTests::editsWhileTheSampleLoads()
{
    ThreeSamples kit;
    auto& host = kit.host;
    const auto before = layout (host.ui());
    kit.remove ({ kit.ids[1] });

    host.push (P::CmdUndo);
    host.renderBlock();
    for (const int start : { 100, 900 })
    {
        host.push (P::CmdCreateSlice, start, start + 6000);
        host.renderBlock();
    }
    kit.waitForSamples (3);
    require (host.ui().numSlices == 8, "both new slices are there");

    for (int i = 0; i < 2; ++i)
    {
        host.push (P::CmdUndo);
        host.runUntil ([&] { return host.ui().numSlices == 7 - i; }, "the undo");
        for (int b = 0; b < 200; ++b)   // and its reload
        {
            host.renderBlock();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (1);
        }
    }
    require (host.ui().numSessionSamples == 3, "all three samples are there");
    requireLayout (host, before, "undoing both edits leaves the kit as it was");
}

// A sample relinked to a shorter file cuts its slices short; undo brings back the file and the cut parts.
void KitUndoTests::relinkKeepsSlicePositions()
{
    ThreeSamples kit;
    auto& host = kit.host;
    const auto before = layout (host.ui());
    const auto shorter = writeTone (kit.temp.dir.getChildFile ("short.wav"), 9000, kToneB, 0.4f);

    host.processor.relinkSessionSamplesAsync ({ { kit.ids[1], shorter } });
    host.runUntil ([&] { return host.ui().sessionSamples[1].numFrames == 9000; }, "the shorter file");
    host.push (P::CmdUndo);
    host.runUntil ([&] { return host.ui().sessionSamples[1].numFrames == kit.length[1]; }, "the undo");
    requireLayout (host, before, "undoing a relink");
}

// An undo whose samples never land, because a file added in between takes over: the slices of the
// sample that stays away must not end up on another one.
void KitUndoTests::addingAFileOverAnUndo()
{
    ThreeSamples kit;
    auto& host = kit.host;
    const auto before = layout (host.ui());
    kit.remove ({ kit.ids[1] });
    const auto without = layout (host.ui());

    host.push (P::CmdUndo);
    host.renderBlock();
    host.processor.enqueueUiUndoSnapshot();   // what ADD does
    host.processor.loadFilesAsync ({ writeTone (kit.temp.dir.getChildFile ("d.wav"), 9000, kToneA, 0.4f) }, true);
    host.runUntil ([&] { return host.ui().sessionSamples[2].numFrames == 9000; }, "the added file");
    requireLayout (host, without, "the other samples keep their slices, and only theirs");

    host.push (P::CmdUndo);
    host.runUntil ([&] { return host.ui().numSessionSamples == 3 && host.ui().sessionSamples[1].sampleId == kit.ids[1]; }, "the undo");
    requireLayout (host, before, "undoing the add brings all three back");
}

// Removing every sample empties the kit, so undo starts from nothing.
void KitUndoTests::removingEverything()
{
    ThreeSamples kit;
    auto& host = kit.host;
    const auto before = layout (host.ui());
    host.processor.deleteSessionSamplesAsync (kit.ids);
    host.runUntil ([&] { return host.ui().numSessionSamples == 0; }, "the empty kit");
    host.push (P::CmdUndo);
    kit.waitForSamples (3);
    requireLayout (host, before, "undo brings everything back");
}
