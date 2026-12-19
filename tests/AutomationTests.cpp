#include "AutomationTests.h"
#include "ProcessorTestHost.h"
#include "params/SampleAutomation.h"

#include <set>

using namespace ProcessorTest;
using P = IntersectProcessor;

namespace
{
constexpr double kTone = 109.0;   // frames per cycle

// Hears what a DAW hears: value changes and gestures, by parameter id.
struct Daw final : juce::AudioProcessorListener
{
    explicit Daw (Host& h) : host (h) { host.processor.addListener (this); }
    ~Daw() override { host.processor.removeListener (this); }

    void audioProcessorParameterChanged (juce::AudioProcessor*, int index, float) override { log.push_back ("set " + idOf (index)); }
    void audioProcessorParameterChangeGestureBegin (juce::AudioProcessor*, int index) override { log.push_back ("begin " + idOf (index)); }
    void audioProcessorParameterChangeGestureEnd (juce::AudioProcessor*, int index) override { log.push_back ("end " + idOf (index)); }
    void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails&) override
    {
        ++projectChanges;
        calledFromAudio = calledFromAudio || host.rendering;
    }

    std::string idOf (int index) const
    {
        return dynamic_cast<juce::AudioProcessorParameterWithID*> (host.processor.getParameters()[index])->paramID.toStdString();
    }

    int count (const std::string& event) const { return (int) std::count (log.begin(), log.end(), event); }

    Host& host;
    std::vector<std::string> log;
    int projectChanges = 0;
    bool calledFromAudio = false;
};

juce::RangedAudioParameter& parameter (Host& host, int number, int field)
{
    auto* p = host.processor.sampleAutomation.getParameter (number, field);
    require (p != nullptr, "no such automation parameter");
    return *p;
}

// As a DAW plays a lane: the value arrives before the block it belongs to.
void automate (Host& host, int number, int field, float value)
{
    auto& p = parameter (host, number, field);
    p.setValueNotifyingHost (p.convertTo0to1 (value));
}

float shown (Host& host, int number, int field)
{
    const auto& p = parameter (host, number, field);
    return p.convertFrom0to1 (p.getValue());
}

float setting (Host& host, int sampleId, int field) { return host.ui().sampleParamsFor (sampleId).getField (field); }
bool near (float a, float b, float within = 0.02f) { return std::abs (a - b) <= within; }

// Blocks plus the message thread, for `ms`: the 20 Hz timer gets its turns.
void runFor (Host& host, int ms)
{
    const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) ms;
    while (juce::Time::getMillisecondCounter() < end)
    {
        host.renderBlock();
        juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
    }
}

std::vector<int> loadTones (Host& host, const TempDir& temp, int count)
{
    std::vector<juce::File> files;
    for (int i = 0; i < count; ++i)
        files.push_back (writeTone (temp.dir.getChildFile ("tone" + juce::String (i) + ".wav"), 4800, kTone, 0.4f));
    return loadSamples (host, files);
}

std::vector<int> numbersInOrder (Host& host)
{
    std::vector<int> out;
    for (int i = 0; i < host.ui().numSessionSamples; ++i)
        out.push_back (host.ui().sessionSamples[(size_t) i].automationNumber);
    return out;
}

void requireNumbers (Host& host, const std::vector<int>& expected, const std::string& when)
{
    const auto numbers = numbersInOrder (host);
    std::string text;
    for (int n : numbers)
        text += std::to_string (n) + " ";
    require (numbers == expected, when + ": numbers are " + text);
}

// How loud a tone is between two frames, whatever its phase: about its amplitude. Measured in short
// pieces, because a stretch engine's pitch is a hair off and drifts out of phase over a long one.
double toneLevel (const std::vector<float>& out, double period, int from, int to)
{
    constexpr int kPiece = 10 * kBlock;
    double total = 0.0;
    int pieces = 0;
    for (; from + kPiece <= to; from += kPiece, ++pieces)
    {
        double s = 0.0, c = 0.0;
        for (int i = from; i < from + kPiece; ++i)
        {
            const double angle = juce::MathConstants<double>::twoPi * i / period;
            s += out[(size_t) i] * std::sin (angle);
            c += out[(size_t) i] * std::cos (angle);
        }
        total += 2.0 * std::sqrt (s * s + c * c) / kPiece;
    }
    return total / pieces;
}

// Holds a note and calls `change` after 60 of the 180 blocks (0.32 s of 0.96 s).
template <typename Change>
std::vector<float> holdNote (Host& host, Change change)
{
    std::vector<float> out;
    host.midi.addEvent (juce::MidiMessage::noteOn (1, 36, 1.0f), 0);
    for (int b = 0; b < 180; ++b)
    {
        if (b == 60)
            change();
        host.renderBlock();
        for (int i = 0; i < kBlock; ++i)
            out.push_back (host.buffer.getSample (0, i));
    }
    host.midi.addEvent (juce::MidiMessage::noteOff (1, 36), 0);
    for (int b = 0; b < 20; ++b)
        host.renderBlock();
    return out;
}

constexpr int kBefore = 40 * kBlock, kChange = 60 * kBlock, kAfter = 110 * kBlock, kEnd = 180 * kBlock;
} // namespace

// Ids, names, order and ranges are saved in DAW projects, so they're pinned in a file. After release
// that file may only grow at its end (INTERSECT_UPDATE_EXPECTED=1 rewrites it).
void AutomationTests::parameterListIsPinned()
{
    Host host;
    juce::String list;
    std::set<juce::String> ids;
    for (auto* base : host.processor.getParameters())
    {
        auto* p = dynamic_cast<juce::RangedAudioParameter*> (base);
        require (p != nullptr && ids.insert (p->paramID).second, "every parameter has an id of its own");
        const auto& range = p->getNormalisableRange();
        list << p->paramID << " | " << p->getName (64) << " | " << range.start << " to " << range.end << " " << p->getLabel()
             << " | half " << juce::String (range.convertFrom0to1 (0.5f), 2)
             << " | default " << p->getText (p->getDefaultValue(), 32) << " | "
             << (p->isAutomatable() ? p->getAllValueStrings().joinIntoString ("/") : juce::String ("not automatable")) << "\n";
    }
    require (ids.size() == 36 + 16 * 34, "36 older parameters and 16 x 34 new ones, not " + std::to_string (ids.size()));
    require (dynamic_cast<juce::AudioProcessorParameterWithID*> (host.processor.getParameters()[0])->paramID == "defaultBpm", "the older ones come first");

    const auto file = juce::File (INTERSECT_TEST_FIXTURES_DIR).getChildFile ("expected/parameters.txt");
    if (juce::SystemStats::getEnvironmentVariable ("INTERSECT_UPDATE_EXPECTED", {}) == "1")
        file.replaceWithText (list, false, false, "\n");
    require (file.loadFileAsString().replace ("\r\n", "\n") == list, "the parameter list differs from expected/parameters.txt");
}

void AutomationTests::numbersStick()
{
    TempDir temp;
    Host host;
    const auto ids = loadTones (host, temp, 18);
    requireNumbers (host, { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 0, 0 }, "18 samples");

    host.processor.reorderSessionSampleAsync (ids[0], 3);
    host.runUntil ([&] { return host.ui().sessionSamples[0].sampleId == ids[1]; }, "the reorder");
    require (host.ui().automationNumberOf (ids[0]) == 1 && host.ui().automationNumberOf (ids[1]) == 2, "reordering keeps the numbers");

    host.processor.deleteSessionSampleAsync (ids[4]);
    host.runUntil ([&] { return host.ui().numSessionSamples == 17; }, "the removal");
    require (host.ui().automationNumberOf (ids[5]) == 6, "removing a sample keeps the others' numbers");
    require (host.ui().automationNumberOf (ids[16]) == 5 && host.ui().automationNumberOf (ids[17]) == 0, "the next sample in line takes the free number");

    host.push (P::CmdUndo);
    host.runUntil ([&] { return host.ui().numSessionSamples == 18; }, "the undo");
    require (host.ui().automationNumberOf (ids[4]) == 5 && host.ui().automationNumberOf (ids[16]) == 0, "undo brings the numbers back");

    const auto saved = host.save();
    Host other;
    other.restore (saved);
    other.runUntil ([&] { return other.ui().numSessionSamples == 18 && other.ui().sampleLoaded; }, "the saved kit");
    require (other.ui().automationNumberOf (ids[0]) == 1 && other.ui().automationNumberOf (ids[17]) == 0
                 && other.ui().sessionSamples[0].automationNumber == 2, "a saved project keeps its numbers");
}

void AutomationTests::groupsHaveOneNumber()
{
    TempDir temp;
    Host host;
    const auto ids = loadTones (host, temp, 4);
    pushGroup (host, P::CmdGroupCreate, ids[1], { ids[2], ids[3] });
    host.runUntil ([&] { return host.ui().sampleGroups.groupWith (ids[2]) != nullptr; }, "the group");
    requireNumbers (host, { 1, 2, 0, 0 }, "a group of three");

    // The anchor leaves: the group keeps its number, the one that left gets a free one.
    pushGroup (host, P::CmdGroupRemoveMember, ids[1]);
    host.runUntil ([&] { return host.ui().sampleGroups.groupWith (ids[1]) == nullptr; }, "the anchor to leave");
    requireNumbers (host, { 1, 3, 2, 0 }, "after the anchor left");

    pushGroup (host, P::CmdUngroup, ids[2]);
    host.runUntil ([&] { return host.ui().sampleGroups.groupWith (ids[2]) == nullptr; }, "ungroup");
    requireNumbers (host, { 1, 3, 2, 4 }, "ungrouped");
}

void AutomationTests::hostMovesTheRightSample()
{
    TempDir temp;
    Host host;
    const auto ids = loadTones (host, temp, 3);
    host.processor.selectedSessionSampleId.store (ids[0]);
    runFor (host, 60);

    automate (host, 2, P::FieldPitch, 7.0f);
    automate (host, 3, P::FieldAlgorithm, 1.0f);
    runFor (host, 100);
    require (near (setting (host, ids[1], P::FieldPitch), 7.0f), "Sample 2's pitch moves");
    require (near (setting (host, ids[2], P::FieldAlgorithm), 1.0f), "Sample 3's algorithm moves");
    require (near (setting (host, ids[0], P::FieldPitch), 0.0f), "the selected sample stays as it was");

    // Moved around: the parameter still belongs to the same sample.
    host.processor.reorderSessionSampleAsync (ids[1], 0);
    host.runUntil ([&] { return host.ui().sessionSamples[0].sampleId == ids[1]; }, "the reorder");
    automate (host, 2, P::FieldPitch, -3.0f);
    runFor (host, 100);
    require (near (setting (host, ids[1], P::FieldPitch), -3.0f) && near (setting (host, ids[0], P::FieldPitch), 0.0f), "after a reorder too");

    // Every setting arrives in its own units, end to end.
    for (int field : SampleParams::fieldIds())
    {
        if (field == P::FieldOutputBus)
            continue;
        const auto range = SampleParams::fieldRange (field);
        for (float value : { range.getEnd(), range.getStart() })
        {
            automate (host, 1, field, value);
            host.renderBlock();
            runFor (host, 40);
            require (near (setting (host, ids[0], field), value, 0.001f * range.getLength()), "field " + std::to_string (field) + " gets " + std::to_string (value)
                         + ", not " + std::to_string (setting (host, ids[0], field)));
        }
    }
}

void AutomationTests::knobTellsTheHost()
{
    TempDir temp;
    Host host;
    const auto ids = loadTones (host, temp, 2);
    runFor (host, 100);
    Daw daw (host);
    runFor (host, 200);
    require (daw.log.empty(), "nothing moves, nothing is said: " + (daw.log.empty() ? std::string() : daw.log[0]));

    // A knob drag: one gesture, every value at once, and the DAW's late echoes don't pull it back.
    for (float value : { 1000.0f, 1500.0f, 2000.0f })
    {
        host.push (P::CmdSetSampleParam, ids[1], P::FieldFilterCutoff, value);
        require (near (shown (host, 2, P::FieldFilterCutoff), value, 1.0f), "the parameter moves with the knob");
        host.renderBlock();
    }
    daw.log.erase (std::remove (daw.log.begin(), daw.log.end(), "set sample2_filterCutoff"), daw.log.end());
    require (daw.log == std::vector<std::string> { "begin sample2_filterCutoff" }, "one open gesture");
    automate (host, 2, P::FieldFilterCutoff, 1500.0f);
    runFor (host, 20);
    require (near (setting (host, ids[1], P::FieldFilterCutoff), 2000.0f, 1.0f), "an echo during the drag changes nothing");
    runFor (host, 400);
    require (daw.count ("end sample2_filterCutoff") == 1, "the gesture ends");
    require (near (shown (host, 2, P::FieldFilterCutoff), 2000.0f, 1.0f), "the DAW ends up with the knob's value");
    require (daw.projectChanges > 0 && ! daw.calledFromAudio, "the DAW hears that the project changed, but not from the audio thread");

    // A change the knobs had no part in: told without a gesture.
    daw.log.clear();
    host.push (P::CmdBeginGesture);
    host.push (P::CmdSetSampleParam, ids[0], P::FieldBpm, 99.0f);
    runFor (host, 400);
    daw.log.clear();
    host.push (P::CmdUndo);
    runFor (host, 400);
    require (near (shown (host, 1, P::FieldBpm), 120.0f) && daw.count ("set sample1_bpm") == 1 && daw.log.size() == 1, "undo is told once, without a gesture");

    // The DAW's own moves are never sent back to it.
    daw.log.clear();
    for (int i = 0; i < 30; ++i)
    {
        automate (host, 1, P::FieldVolume, -20.0f + (float) i * 0.5f);
        runFor (host, 10);
    }
    runFor (host, 200);
    require (daw.count ("set sample1_gain") == 30 && daw.log.size() == 30, "30 moves, nothing sent back: " + std::to_string (daw.log.size()));
}

void AutomationTests::undoAndTheHost()
{
    TempDir temp;
    Host host;
    const auto ids = loadTones (host, temp, 1);
    const auto edit = [&] (int field, float value)
    {
        host.push (P::CmdBeginGesture);
        host.push (P::CmdSetSampleParam, ids[0], field, value);
        runFor (host, 400);
    };
    edit (P::FieldPitch, 5.0f);
    for (int i = 0; i < 100; ++i)   // a moving lane
    {
        automate (host, 1, P::FieldVolume, -30.0f + (float) i * 0.2f);
        host.renderBlock();
    }
    runFor (host, 100);

    host.push (P::CmdUndo);
    runFor (host, 200);
    require (near (setting (host, ids[0], P::FieldPitch), 0.0f), "one undo reaches the last edit: the lane made no undo steps");
    require (near (setting (host, ids[0], P::FieldVolume), -10.2f), "undo leaves what the DAW moves alone");

    // Once you take the knob, it's yours again and undo covers it.
    edit (P::FieldVolume, -3.0f);
    host.push (P::CmdUndo);
    runFor (host, 200);
    require (near (setting (host, ids[0], P::FieldVolume), -10.2f), "undo of your own edit, " + std::to_string (setting (host, ids[0], P::FieldVolume)));
    require (near (shown (host, 1, P::FieldVolume), -10.2f), "and the DAW hears it");
}

void AutomationTests::restoreShowsItsValues()
{
    TempDir temp;
    Host host;
    const auto ids = loadTones (host, temp, 2);
    host.push (P::CmdSetSampleParam, ids[1], P::FieldFilterCutoff, 640.0f);
    host.push (P::CmdSetSampleParam, ids[0], P::FieldAlgorithm, 2.0f);
    runFor (host, 300);

    Host other;
    other.restore (host.save());   // no block, no message loop: a DAW reads the values right away
    require (near (shown (other, 2, P::FieldFilterCutoff), 640.0f, 0.1f) && near (shown (other, 1, P::FieldAlgorithm), 2.0f), "the values are there at once");
    require (near (shown (other, 1, P::FieldFilterCutoff), 8200.0f, 1.0f), "and the others are at their defaults");

    Daw daw (other);
    runFor (other, 400);
    require (daw.log.empty(), "nothing more to say after loading: " + (daw.log.empty() ? std::string() : daw.log[0]));
}

void AutomationTests::saveHasTheLastValues()
{
    TempDir temp;
    Host host;
    const auto ids = loadTones (host, temp, 1);
    runFor (host, 50);
    juce::Thread::sleep (80);   // audio stopped
    automate (host, 1, P::FieldPitch, 9.0f);

    Host other;
    other.restore (host.save());
    require (near (shown (other, 1, P::FieldPitch), 9.0f), "a value set while audio is off is saved");
    host.renderBlock();
    host.runUntil ([&] { return near (setting (host, ids[0], P::FieldPitch), 9.0f); }, "the value to arrive");
}

void AutomationTests::heldNotesFollow()
{
    TempDir temp;
    const auto wav = writeTone (temp.dir.getChildFile ("long.wav"), (int) kRate * 4, kTone, 0.4f);
    const char* names[] = { "Repitch", "Signalsmith", "Bungee" };
    for (int algorithm = 0; algorithm < 3; ++algorithm)
    {
        const std::string name = names[algorithm];
        Host host;
        const int id = host.loadKit (wav, 1);
        host.push (P::CmdSetSampleParam, id, P::FieldAlgorithm, (float) algorithm);
        runFor (host, 300);

        auto out = holdNote (host, [&] { automate (host, 1, P::FieldPitch, 12.0f); });
        require (toneLevel (out, kTone, kBefore, kChange) > 0.3, name + ": the note starts at its pitch");
        require (toneLevel (out, kTone / 2.0, kAfter, kEnd) > 0.3 && toneLevel (out, kTone, kAfter, kEnd) < 0.05, name + ": PITCH moves it an octave up, "
                     + std::to_string (toneLevel (out, kTone / 2.0, kAfter, kEnd)));
        const auto started = holdNote (host, [] {});
        require (near ((float) toneLevel (out, kTone / 2.0, kAfter, kEnd), (float) toneLevel (started, kTone / 2.0, kAfter, kEnd), 0.01f), name + ": as loud as a note that starts there");
        automate (host, 1, P::FieldPitch, 0.0f);

        out = holdNote (host, [&] { automate (host, 1, P::FieldVolume, -20.0f); });
        require (near ((float) toneLevel (out, kTone, kAfter, kEnd), 0.04f, 0.005f), name + ": GAIN takes it down 20 dB, " + std::to_string (toneLevel (out, kTone, kAfter, kEnd)));

        // The SAMPLE tab does the same.
        out = holdNote (host, [&] { host.push (P::CmdSetSampleParam, id, P::FieldVolume, 0.0f); });
        require (toneLevel (out, kTone, kBefore, kChange) < 0.05 && toneLevel (out, kTone, kAfter, kEnd) > 0.3, name + ": so does the knob");
        runFor (host, 300);

        // A slice with its own value stays.
        host.setSliceParam (0, P::FieldVolume, -6.0f);
        out = holdNote (host, [&] { automate (host, 1, P::FieldVolume, -60.0f); });
        require (near ((float) toneLevel (out, kTone, kAfter, kEnd), 0.2f, 0.02f), name + ": a slice's own GAIN stays, " + std::to_string (toneLevel (out, kTone, kAfter, kEnd)));
        host.toggleLock (0, kLockVolume);
        automate (host, 1, P::FieldVolume, 0.0f);

        // The filter: opened to closed. Its ON switch is read at the next note.
        automate (host, 1, P::FieldFilterEnabled, 1.0f);
        automate (host, 1, P::FieldFilterSlope, 1.0f);
        automate (host, 1, P::FieldFilterCutoff, 18000.0f);
        out = holdNote (host, [&] { automate (host, 1, P::FieldFilterCutoff, 60.0f); automate (host, 1, P::FieldFilterEnabled, 0.0f); });
        require (toneLevel (out, kTone, kBefore, kChange) > 0.3 && toneLevel (out, kTone, kAfter, kEnd) < 0.02, name + ": CUT closes on the held note, "
                     + std::to_string (toneLevel (out, kTone, kAfter, kEnd)));
    }

    // With STRETCH on, Repitch takes its speed from the tempo: PITCH does nothing to it, held or not.
    Host host;
    const int id = host.loadKit (wav, 1);
    host.push (P::CmdSetSampleParam, id, P::FieldStretchEnabled, 1.0f);
    runFor (host, 300);
    const auto out = holdNote (host, [&] { automate (host, 1, P::FieldPitch, 12.0f); });
    require (toneLevel (out, kTone, kAfter, kEnd) > 0.3, "Repitch with STRETCH keeps its tempo");
}

void AutomationTests::heldNotesDoNotClick()
{
    TempDir temp;
    const auto wav = writeTone (temp.dir.getChildFile ("long.wav"), (int) kRate * 4, kTone, 0.4f);
    Host host;
    const int id = host.loadKit (wav, 1);
    host.push (P::CmdSetSampleParam, id, P::FieldFilterEnabled, 1.0f);
    host.push (P::CmdSetSampleParam, id, P::FieldFilterDrive, 10.0f);
    runFor (host, 300);

    // A click is a jump from one sample to the next that the steady tone doesn't have.
    const auto biggestStep = [] (const std::vector<float>& out, int from, int to)
    {
        float step = 0.0f;
        for (int i = from + 1; i < to; ++i)
            step = std::max (step, std::abs (out[(size_t) i] - out[(size_t) i - 1]));
        return step;
    };
    struct Move { int field; float from, to; };
    for (const auto& move : { Move { P::FieldVolume, 0.0f, -100.0f }, Move { P::FieldVolume, -100.0f, 0.0f },
                              Move { P::FieldFilterCutoff, 18000.0f, 200.0f }, Move { P::FieldFilterCutoff, 200.0f, 18000.0f },
                              Move { P::FieldFilterReso, 0.0f, 60.0f }, Move { P::FieldFilterDrive, 10.0f, 100.0f },
                              Move { P::FieldFilterAsym, 0.0f, 100.0f } })
    {
        automate (host, 1, move.field, move.from);
        const auto out = holdNote (host, [&] { automate (host, 1, move.field, move.to); });
        const float steady = std::max (biggestStep (out, kBefore, kChange), biggestStep (out, kAfter, kEnd));
        const float during = biggestStep (out, kChange - 1, kAfter);
        require (during < steady * 1.35f, "field " + std::to_string (move.field) + " from " + std::to_string (move.from) + " to " + std::to_string (move.to)
                     + ": step " + std::to_string (during) + " against " + std::to_string (steady));
        automate (host, 1, move.field, SampleParams::factoryDefaults().getField (move.field));
        automate (host, 1, P::FieldFilterDrive, 10.0f);
    }
}

void AutomationTests::undoOfAddKeepsGroups()
{
    TempDir temp;
    Host host;
    const auto ids = loadTones (host, temp, 2);
    pushGroup (host, P::CmdGroupCreate, ids[0], { ids[1] });
    host.runUntil ([&] { return host.ui().sampleGroups.groupWith (ids[1]) != nullptr; }, "the group");
    host.processor.addFilesToKit ({ writeTone (temp.dir.getChildFile ("extra.wav"), 4800, kTone, 0.4f) });
    host.runUntil ([&] { return host.ui().numSessionSamples == 3; }, "the added file");
    host.push (P::CmdUndo);
    host.runUntil ([&] { return host.ui().numSessionSamples == 2; }, "the undo");
    require (host.ui().sampleGroups.groupWith (ids[1]) != nullptr, "the group is still there");
}
