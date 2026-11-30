// Processor-level tests: the real IntersectProcessor, driven the way a host and the editor drive it.
//
//   IntersectProcessorTests state    save/restore round trip, every saved-state fixture, kit edits while playing
//   IntersectProcessorTests stress   restores (preset/project loads) while audio is rendering
//
// The main thread is the message thread. Fixtures live in tests/fixtures (see extract_state.py).

#include "PluginProcessor.h"
#include "audio/SliceEdits.h"
#include "state/SessionState.h"
#include "ui/TimelineMap.h"
#include "audio/GroupMix.h"
#include "audio/KitExport.h"
#include "ui/GroupUi.h"
#include "params/ParamIds.h"
#include "ui/SetBpmCallout.h"
#include "audio/GrainEngine.h"

#include <atomic>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>
#include <random>
#include <thread>
#include <utility>
#include <vector>

namespace
{
constexpr double kRate = 48000.0;
constexpr int kBlock = 256;

void require (bool condition, const std::string& message)
{
    if (! condition)
        throw std::runtime_error (message);
}

juce::File writeSine (const juce::File& file, int numFrames)
{
    juce::AudioBuffer<float> buffer (2, numFrames);
    for (int i = 0; i < numFrames; ++i)
    {
        const auto value = 0.5f * (float) std::sin (juce::MathConstants<double>::twoPi * i / 109.0);
        buffer.setSample (0, i, value);
        buffer.setSample (1, i, value);
    }

    file.deleteFile();
    std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (file);
    const auto options = juce::AudioFormatWriterOptions{}.withSampleRate (kRate).withNumChannels (2).withBitsPerSample (16);
    auto writer = juce::WavAudioFormat().createWriterFor (stream, options);
    require (writer != nullptr, "could not write test wav");
    writer->writeFromAudioSampleBuffer (buffer, 0, numFrames);
    return file;
}

// One second at each level, so the output shows which half (slice) is playing.
juce::File writeTwoLevels (const juce::File& file, float firstLevel, float secondLevel)
{
    const int half = (int) kRate;
    juce::AudioBuffer<float> buffer (2, half * 2);
    for (int i = 0; i < half * 2; ++i)
    {
        const auto level = i < half ? firstLevel : secondLevel;
        const auto value = level * (float) std::sin (juce::MathConstants<double>::twoPi * i / 109.0);
        buffer.setSample (0, i, value);
        buffer.setSample (1, i, value);
    }

    file.deleteFile();
    std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (file);
    const auto options = juce::AudioFormatWriterOptions{}.withSampleRate (kRate).withNumChannels (2).withBitsPerSample (16);
    auto writer = juce::WavAudioFormat().createWriterFor (stream, options);
    require (writer != nullptr, "could not write test wav");
    writer->writeFromAudioSampleBuffer (buffer, 0, half * 2);
    return file;
}

struct TempDir
{
    juce::File dir = juce::File::getSpecialLocation (juce::File::tempDirectory)
                         .getNonexistentChildFile ("intersect-processor-test", {});
    TempDir()  { dir.createDirectory(); }
    ~TempDir() { dir.deleteRecursively(); }
};

// A processor plus what a host does around it: prepare, render blocks, run the message thread.
struct Host
{
    IntersectProcessor processor;
    juce::AudioBuffer<float> buffer;
    juce::MidiBuffer midi;

    Host()
    {
        processor.setRateAndBufferSizeDetails (kRate, kBlock);
        processor.prepareToPlay (kRate, kBlock);
        buffer.setSize (processor.getTotalNumOutputChannels(), kBlock);
    }

    ~Host() { processor.releaseResources(); }

    void renderBlock()
    {
        buffer.clear();
        processor.processBlock (buffer, midi);
        midi.clear();
    }

    // Render blocks and run the message loop until done() holds (sample loads land in processBlock).
    template <typename Done>
    void runUntil (Done done, const std::string& what, juce::uint32 timeoutMs = 10000)
    {
        const auto start = juce::Time::getMillisecondCounter();
        while (! done())
        {
            renderBlock();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (1);
            require (juce::Time::getMillisecondCounter() - start < timeoutMs, "timed out waiting for " + what);
        }
    }

    const IntersectProcessor::UiSliceSnapshot& ui() const { return processor.getUiSliceSnapshot(); }

    void push (IntersectProcessor::CommandType type, int a = 0, int b = 0, float value = 0.0f)
    {
        IntersectProcessor::Command cmd;
        cmd.type = type;
        cmd.intParam1 = a;
        cmd.intParam2 = b;
        cmd.floatParam1 = value;
        processor.pushCommand (cmd);
    }

    void setSliceParam (int slice, int field, float value)
    {
        IntersectProcessor::Command cmd;
        cmd.type = IntersectProcessor::CmdSetSliceParam;
        cmd.sliceIdx = slice;
        cmd.intParam1 = field;
        cmd.floatParam1 = value;
        processor.pushCommand (cmd);
    }

    void toggleLock (int slice, uint64_t lockBit)
    {
        IntersectProcessor::Command cmd;
        cmd.type = IntersectProcessor::CmdToggleLock;
        cmd.sliceIdx = slice;
        cmd.lockBitParam = lockBit;
        processor.pushCommand (cmd);
    }

    juce::MemoryBlock save()
    {
        juce::MemoryBlock block;
        processor.getStateInformation (block);
        return block;
    }

    void restore (const juce::MemoryBlock& block)
    {
        processor.setStateInformation (block.getData(), (int) block.getSize());
    }

    // Loads one generated file and adds slices; returns the session sample id.
    int loadKit (const juce::File& wav, int numSlices)
    {
        processor.loadFilesAsync ({ wav }, false);
        runUntil ([&] { return ui().sampleLoaded && ui().numSessionSamples == 1; }, "the sample to load");

        const int length = ui().sampleNumFrames;
        for (int i = 0; i < numSlices; ++i)
            push (IntersectProcessor::CmdCreateSlice, length * i / numSlices, length * (i + 1) / numSlices);
        runUntil ([&] { return ui().numSlices == numSlices; }, "the slices");
        return ui().sessionSamples[0].sampleId;
    }
};

float sampleBpm (const IntersectProcessor::UiSliceSnapshot& ui, int sampleId)
{
    return ui.sampleParamsFor (sampleId).getField (IntersectProcessor::FieldBpm);
}

// Saved states must match byte for byte; on a mismatch, say where they part.
void requireSameBytes (const juce::MemoryBlock& actual, const juce::MemoryBlock& expected, const std::string& what)
{
    if (actual == expected)
        return;

    const auto size = juce::jmin (actual.getSize(), expected.getSize());
    size_t at = 0;
    while (at < size && actual[at] == expected[at])
        ++at;
    if (const auto dumpDir = juce::SystemStats::getEnvironmentVariable ("INTERSECT_TEST_DUMP_DIR", {}); dumpDir.isNotEmpty())
    {
        juce::File (dumpDir).getChildFile ("actual.bin").replaceWithData (actual.getData(), actual.getSize());
        juce::File (dumpDir).getChildFile ("expected.bin").replaceWithData (expected.getData(), expected.getSize());
    }
    throw std::runtime_error (what + " (" + std::to_string (actual.getSize()) + " vs " + std::to_string (expected.getSize())
                              + " bytes, first difference at byte " + std::to_string (at) + ")");
}

// Characterisation: the exact bytes today's code saves pin the file format through refactors.
// INTERSECT_UPDATE_EXPECTED=1 rewrites tests/fixtures/expected/ instead of comparing; do that
// only on purpose (a deliberate format change), never to make a failing test pass.
void requireExpectedBytes (const juce::MemoryBlock& actual, const juce::String& expectedName, const std::string& what)
{
    const auto file = juce::File (INTERSECT_TEST_FIXTURES_DIR).getChildFile ("expected").getChildFile (expectedName);
    if (juce::SystemStats::getEnvironmentVariable ("INTERSECT_UPDATE_EXPECTED", {}) == "1")
    {
        file.getParentDirectory().createDirectory();
        require (file.replaceWithData (actual.getData(), actual.getSize()), "could not write " + expectedName.toStdString());
        return;
    }

    juce::MemoryBlock expected;
    require (file.loadFileAsData (expected), what + ": no " + expectedName.toStdString() + " (generate it with INTERSECT_UPDATE_EXPECTED=1)");
    requireSameBytes (actual, expected, what + " saves the bytes in expected/" + expectedName.toStdString());
}

// Replaces every copy of `from` (a temp folder path) in a saved state, so it compares across runs.
// JUCE strings are null-terminated with no length prefix, so the length may change.
juce::MemoryBlock replacePath (const juce::MemoryBlock& state, const juce::String& from, const juce::String& to)
{
    std::string bytes (static_cast<const char*> (state.getData()), state.getSize());
    const auto fromUtf8 = from.toStdString();
    const auto toUtf8 = to.toStdString();
    for (auto at = bytes.find (fromUtf8); at != std::string::npos; at = bytes.find (fromUtf8, at + toUtf8.size()))
        bytes.replace (at, fromUtf8.size(), toUtf8);
    return juce::MemoryBlock (bytes.data(), bytes.size());
}

bool wasRejected (const IntersectProcessor::UiSliceSnapshot& ui)
{
    return ui.hasStatusMessage && ui.statusMessage.toString().contains ("Unsupported");
}

void stateRoundTrips()
{
    TempDir temp;
    const auto wav = writeSine (temp.dir.getChildFile ("loop.wav"), (int) kRate * 2);

    Host a;
    const int sampleId = a.loadKit (wav, 2);
    a.push (IntersectProcessor::CmdSetSampleParam, sampleId, IntersectProcessor::FieldBpm, 128.0f);
    a.runUntil ([&] { return juce::exactlyEqual (sampleBpm (a.ui(), sampleId), 128.0f); }, "the BPM edit");
    const auto saved = a.save();

    Host b;
    b.restore (saved);
    b.runUntil ([&] { return b.ui().sampleLoaded && b.ui().numSessionSamples == 1 && b.ui().numSlices == 2; },
                "the restored kit");

    require (! wasRejected (b.ui()), "the state was rejected");
    require (b.ui().sessionSamples[0].sampleId == sampleId, "sample id kept");
    require (b.ui().sessionSamples[0].fileName.toString() == "loop.wav", "file name kept");
    require (juce::exactlyEqual (sampleBpm (b.ui(), sampleId), 128.0f), "sample BPM kept");
    for (int i = 0; i < 2; ++i)
    {
        const auto& before = a.ui().slices[(size_t) i];
        const auto& after = b.ui().slices[(size_t) i];
        require (after.startSample == before.startSample && after.endSample == before.endSample,
                 "slice " + std::to_string (i) + " bounds kept");
        require (after.midiNote == before.midiNote, "slice " + std::to_string (i) + " note kept");
        require (after.sampleId == before.sampleId, "slice " + std::to_string (i) + " owner kept");
    }
    requireSameBytes (b.save(), saved, "saving the restored kit gives the same bytes");
}

// Every fixture loads (its samples are missing, so they come back as placeholders), keeps its
// slices, and a re-save loads back to a kit that saves to the same bytes.
void fixturesLoad()
{
    const juce::File dir (INTERSECT_TEST_FIXTURES_DIR);
    auto files = dir.findChildFiles (juce::File::findFiles, false, "*.bin");
    require (! files.isEmpty(), "no fixtures in " + dir.getFullPathName().toStdString());
    files.sort();

    for (const auto& file : files)
    {
        const auto name = file.getFileName().toStdString();
        const auto info = juce::JSON::parse (file.withFileExtension ("json"));
        const int numSlices = juce::jmin ((int) info["numSlices"], SliceManager::kMaxSlices);
        const int numSamples = info["numSamples"];
        require (numSamples > 0, name + ": sidecar json missing or empty");

        juce::MemoryBlock blob;
        require (file.loadFileAsData (blob), name + ": could not read");

        const auto loaded = [numSlices, numSamples] (const Host& host)
        {
            return host.ui().numSessionSamples == numSamples && host.ui().numSlices == numSlices;
        };
        const auto waitFor = [&] (Host& host, const std::string& what)
        {
            try
            {
                host.runUntil ([&] { return loaded (host) || wasRejected (host.ui()); }, what);
            }
            catch (const std::exception& e)
            {
                throw std::runtime_error (std::string (e.what()) + " (has " + std::to_string (host.ui().numSessionSamples)
                                          + " sample(s), " + std::to_string (host.ui().numSlices) + " slice(s); expected "
                                          + std::to_string (numSamples) + ", " + std::to_string (numSlices) + ")");
            }
        };

        Host host;
        host.restore (blob);
        waitFor (host, name + " to load");
        require (! wasRejected (host.ui()), name + " was rejected");
        require (host.ui().numMissingSessionSamples == numSamples, name + ": every sample is a placeholder");

        const auto resaved = host.save();
        requireExpectedBytes (resaved, file.getFileName(), name);
        Host again;
        again.restore (resaved);
        waitFor (again, name + " re-saved, to load");
        require (! wasRejected (again.ui()), name + " re-saved was rejected");
        requireSameBytes (again.save(), resaved, name + ": re-saving is stable");
        std::cout << "  " << name << ": " << numSamples << " sample(s), " << numSlices << " slice(s)\n";
    }
}

// A kit using most of the format: two real samples, slice overrides (with their locks),
// per-sample params, root note and selection. Saved bytes must match expected/rich-kit.bin.
void richKitSavesExpectedBytes()
{
    TempDir temp;
    const auto first = writeSine (temp.dir.getChildFile ("first.wav"), (int) kRate);
    const auto second = writeSine (temp.dir.getChildFile ("second.wav"), (int) kRate / 2);

    Host host;
    const int firstId = host.loadKit (first, 3);
    host.processor.addFilesToKit ({ second });
    host.runUntil ([&] { return host.ui().numSessionSamples == 2; }, "the second sample");
    const int secondId = host.ui().sessionSamples[1].sampleId;

    host.push (IntersectProcessor::CmdSetSampleParam, firstId, IntersectProcessor::FieldBpm, 96.0f);
    host.push (IntersectProcessor::CmdSetSampleParam, secondId, IntersectProcessor::FieldPitch, -5.0f);
    host.setSliceParam (0, IntersectProcessor::FieldPitch, 7.0f);
    host.setSliceParam (2, IntersectProcessor::FieldBpm, 140.0f);
    host.push (IntersectProcessor::CmdSetRootNote, 48);
    host.push (IntersectProcessor::CmdSelectSlice, 1);
    host.runUntil ([&]
    {
        const auto& ui = host.ui();
        return ui.rootNote == 48 && ui.selectedSlice == 1 && juce::exactlyEqual (ui.slices[2].bpm, 140.0f)
            && juce::exactlyEqual (sampleBpm (ui, firstId), 96.0f);
    }, "the edits");

    const auto folder = temp.dir.getFullPathName() + "/";
    requireExpectedBytes (replacePath (host.save(), folder, "/kit/"), "rich-kit.bin", "rich kit");
}

// Every slice field set through CmdSetSliceParam, out-of-range values (clamping), a value equal to
// the sample's own (which clears that field's lock) and lock toggles, pinned byte for byte by
// expected/slice-fields.bin. Guards the slice-edit code when it moves.
void sliceFieldEditsSaveExpectedBytes()
{
    TempDir temp;
    const auto wav = writeSine (temp.dir.getChildFile ("fields.wav"), (int) kRate * 2);

    Host host;
    host.loadKit (wav, 3);
    using P = IntersectProcessor;
    const std::vector<std::pair<int, float>> everyField {
        { P::FieldBpm, 140.0f }, { P::FieldPitch, 3.0f }, { P::FieldAlgorithm, 1.0f }, { P::FieldRepitchMode, 1.0f },
        { P::FieldAttack, 0.05f }, { P::FieldDecay, 0.3f }, { P::FieldSustain, 0.6f }, { P::FieldRelease, 0.4f },
        { P::FieldMuteGroup, 3.0f }, { P::FieldMidiNote, 50.0f }, { P::FieldStretchEnabled, 1.0f }, { P::FieldTonality, 400.0f },
        { P::FieldFormant, 2.0f }, { P::FieldFormantComp, 1.0f }, { P::FieldGrainMode, 1.0f }, { P::FieldVolume, -6.0f },
        { P::FieldReleaseTail, 1.0f }, { P::FieldReverse, 1.0f }, { P::FieldOutputBus, 2.0f }, { P::FieldLoop, 1.0f },
        { P::FieldOneShot, 1.0f }, { P::FieldCentsDetune, 12.0f }, { P::FieldFilterEnabled, 1.0f }, { P::FieldFilterType, 2.0f },
        { P::FieldFilterSlope, 1.0f }, { P::FieldFilterCutoff, 2000.0f }, { P::FieldFilterReso, 30.0f }, { P::FieldFilterDrive, 20.0f },
        { P::FieldFilterKeyTrack, 50.0f }, { P::FieldFilterEnvAttack, 0.1f }, { P::FieldFilterEnvDecay, 0.2f },
        { P::FieldFilterEnvSustain, 0.5f }, { P::FieldFilterEnvRelease, 0.3f }, { P::FieldFilterEnvAmount, 12.0f },
        { P::FieldFilterAsym, 25.0f }, { P::FieldCrossfade, 10.0f }, { P::FieldLoopStart, 500.0f }, { P::FieldLoopLength, 4000.0f },
        { P::FieldHighNote, 55.0f }, { P::FieldSliceRootNote, 52.0f },
    };
    int pushed = 0;
    const auto settle = [&host, &pushed]
    {
        if (++pushed % 8 == 0)
            host.renderBlock();   // keep well inside the command FIFO
    };

    for (const auto& [field, value] : everyField)
    {
        host.setSliceParam (0, field, value);
        settle();
    }

    // Slice 1: out-of-range values, then a value equal to the sample's own (unlocks that field).
    const float sampleBpm = host.ui().sampleParamsFor (host.ui().slices[1].sampleId).getField (P::FieldBpm);
    for (const auto& [field, value] : std::vector<std::pair<int, float>> {
             { P::FieldPitch, 99.0f }, { P::FieldVolume, 100.0f }, { P::FieldMuteGroup, 999.0f },
             { P::FieldFilterCutoff, 1.0e6f }, { P::FieldMidiNote, 200.0f }, { P::FieldBpm, 180.0f }, { P::FieldBpm, sampleBpm } })
    {
        host.setSliceParam (1, field, value);
        settle();
    }

    // Slice 2: locks switched on (copying the sample's value) and one switched on and off again.
    for (const uint64_t bit : { (uint64_t) kLockPitch, (uint64_t) kLockAttack, (uint64_t) kLockFilterCutoff,
                                (uint64_t) kLockVolume, (uint64_t) kLockVolume })
    {
        host.toggleLock (2, bit);
        settle();
    }

    int blocks = 0;
    host.runUntil ([&] { return ++blocks > 8; }, "the edits");
    require (host.ui().slices[0].crossfadePct > 9.0f && (host.ui().slices[2].lockMask & kLockPitch) != 0, "the edits landed");
    requireExpectedBytes (replacePath (host.save(), temp.dir.getFullPathName() + "/", "/kit/"), "slice-fields.bin", "slice field edits");
}

// The slice commands that create or reshape slices: set bounds, duplicate, split into equal parts
// and chop at transients. Pinned byte for byte by expected/slice-commands.bin.
void sliceCommandsSaveExpectedBytes()
{
    TempDir temp;
    const auto wav = writeSine (temp.dir.getChildFile ("commands.wav"), (int) kRate * 4);

    Host host;
    host.loadKit (wav, 3);   // 0-1.33 s, 1.33-2.67 s, 2.67-4 s
    const auto run = [&host] (IntersectProcessor::Command cmd, int expectedSlices, const char* what)
    {
        host.processor.pushCommand (cmd);
        host.runUntil ([&] { return host.ui().numSlices == expectedSlices; }, what);
    };
    const auto make = [] (IntersectProcessor::CommandType type, int slice)
    {
        IntersectProcessor::Command cmd;
        cmd.type = type;
        cmd.sliceIdx = slice;
        return cmd;
    };

    auto bounds = make (IntersectProcessor::CmdSetSliceBounds, -1);
    bounds.intParam1 = 0;
    bounds.intParam2 = 1000;
    bounds.positions[0] = 50000;
    bounds.numPositions = 1;
    host.processor.pushCommand (bounds);
    host.runUntil ([&] { return host.ui().slices[0].startSample == 1000 && host.ui().slices[0].endSample == 50000; }, "new bounds");

    run (make (IntersectProcessor::CmdDuplicateSlice, 0), 4, "the duplicate");
    auto split = make (IntersectProcessor::CmdSplitSlice, 1);
    split.intParam1 = 3;
    run (split, 6, "the split");
    auto chop = make (IntersectProcessor::CmdTransientChop, 0);
    chop.positions[0] = 10000;
    chop.positions[1] = 30000;
    chop.numPositions = 2;
    run (chop, 8, "the transient chop");

    requireExpectedBytes (replacePath (host.save(), temp.dir.getFullPathName() + "/", "/kit/"), "slice-commands.bin", "slice commands");
}

// SliceEdits on its own: values, lock bits (the sample's own value unlocks), clamping, and the
// MIDI-map rebuild flag for note fields.
void sliceEditsOnTheirOwn()
{
    using P = ParamFieldIds;
    const auto sample = SampleParams::factoryDefaults();
    Slice s;
    s.midiNote = s.highNote = s.sliceRootNote = 36;

    require (! SliceEdits::setField (s, sample, P::FieldPitch, 3.0f) && juce::exactlyEqual (s.pitchSemitones, 3.0f)
             && (s.lockMask & kLockPitch) != 0, "a different value sets the field and its lock");
    SliceEdits::setField (s, sample, P::FieldPitch, sample.pitchSemitones);
    require ((s.lockMask & kLockPitch) == 0, "the sample's own value clears the lock");
    SliceEdits::setField (s, sample, P::FieldBpm, sample.bpm + 5.0e-5f);
    require ((s.lockMask & kLockBpm) == 0, "within 1e-4 of the sample's value counts as equal");

    SliceEdits::setField (s, sample, P::FieldOutputBus, 99.0f);
    require (s.outputBus == kMaxOutputBuses - 1 && (s.lockMask & kLockOutputBus) != 0, "output bus is clamped and locked");
    SliceEdits::setField (s, sample, P::FieldFilterType, 9.0f);
    require (s.filterType == 3, "filter type is clamped");

    require (SliceEdits::setField (s, sample, P::FieldMidiNote, 50.0f), "a note change asks for a MIDI map rebuild");
    require (s.midiNote == 50 && s.highNote == 50 && s.sliceRootNote == 50, "a single-note slice moves as a whole");
    require (SliceEdits::setField (s, sample, P::FieldHighNote, 40.0f) && s.highNote == 50, "the high note can't go below the low note");
    SliceEdits::setField (s, sample, P::FieldHighNote, 60.0f);
    require (! SliceEdits::setField (s, sample, P::FieldSliceRootNote, 70.0f) && s.sliceRootNote == 60,
             "the root note stays inside the range and needs no rebuild");

    s.attackSec = 0.9f;
    SliceEdits::copySampleParam (s, sample, kLockAttack);
    require (juce::exactlyEqual (s.attackSec, sample.attackSec), "switching a lock on copies the sample's value");
}

// A damaged state is rejected before anything is applied, and says why. (It used to reset the
// root note and the slice count, then fail silently.)
void damagedStateChangesNothing()
{
    TempDir temp;
    const auto other = writeSine (temp.dir.getChildFile ("other.wav"), (int) kRate);
    const auto mine = writeSine (temp.dir.getChildFile ("mine.wav"), (int) kRate);

    Host source;
    source.loadKit (other, 3);
    auto damaged = source.save();
    damaged.setSize (damaged.getSize() / 2);   // cut off mid-way, as a broken project file would be

    Host host;
    host.loadKit (mine, 2);
    host.push (IntersectProcessor::CmdSetRootNote, 48);
    host.runUntil ([&] { return host.ui().rootNote == 48; }, "the root note");
    const auto before = host.save();

    host.restore (damaged);
    host.runUntil ([&] { return wasRejected (host.ui()) || host.ui().hasStatusMessage; }, "the restore to finish");
    for (int i = 0; i < 4; ++i)
        host.renderBlock();

    require (host.ui().hasStatusMessage && host.ui().statusMessage.toString().contains ("damaged"), "says the data is damaged");
    require (host.ui().numSlices == 2 && host.ui().rootNote == 48, "the kit is untouched");
    requireSameBytes (host.save(), before, "the kit saves exactly as before");
}

// A slice's loop survives saving and reopening a project whose sample is missing. The missing
// file comes back as a 2 s placeholder, so a slice past its end is parked at a stub of absolute
// bounds; the next load used to clamp the loop to that stub, losing it even after a relink.
void missingSampleKeepsLoopPoints()
{
    TempDir temp;
    const auto wav = writeSine (temp.dir.getChildFile ("long.wav"), (int) kRate * 5);

    Host host;
    host.processor.loadFilesAsync ({ wav }, false);
    host.runUntil ([&] { return host.ui().sampleLoaded; }, "the sample to load");
    host.push (IntersectProcessor::CmdCreateSlice, (int) kRate * 3, (int) kRate * 4);
    host.runUntil ([&] { return host.ui().numSlices == 1; }, "the slice");
    host.setSliceParam (0, IntersectProcessor::FieldLoopStart, 1000.0f);
    host.setSliceParam (0, IntersectProcessor::FieldLoopLength, 2000.0f);
    host.runUntil ([&] { return host.ui().slices[0].loopStartOffset == 1000 && host.ui().slices[0].loopLength == 2000; },
                   "the loop edit");
    const auto saved = host.save();
    require (wav.deleteFile(), "could not delete the sample");

    const auto reopen = [] (const juce::MemoryBlock& state, Host& into)
    {
        into.restore (state);
        into.runUntil ([&] { return into.ui().numMissingSessionSamples == 1 && into.ui().numSlices == 1; },
                       "the project with its missing sample");
    };
    Host missing;
    reopen (saved, missing);
    require (missing.ui().slices[0].parked, "the slice past the placeholder is parked");

    Host reopened;
    reopen (missing.save(), reopened);
    require (reopened.ui().slices[0].loopStartOffset == 1000 && reopened.ui().slices[0].loopLength == 2000,
             "the loop is kept (got " + std::to_string (reopened.ui().slices[0].loopStartOffset) + "+"
                 + std::to_string (reopened.ui().slices[0].loopLength) + ")");
}

// MIDI in -> audio out: a slice's note plays that slice, and note-off ends it after the release.
void notesPlayTheirSlices()
{
    TempDir temp;
    const auto wav = writeTwoLevels (temp.dir.getChildFile ("levels.wav"), 0.5f, 0.1f);

    Host host;
    host.loadKit (wav, 2);   // slice 0 = the loud second, slice 1 = the quiet one
    const int loudNote = host.ui().slices[0].midiNote;
    const int quietNote = host.ui().slices[1].midiNote;
    require (loudNote != quietNote, "the slices have their own notes");

    const auto rms = [&host] (int blocks)
    {
        double sum = 0.0;
        for (int b = 0; b < blocks; ++b)
        {
            host.renderBlock();
            for (int i = 0; i < host.buffer.getNumSamples(); ++i)
                sum += (double) host.buffer.getSample (0, i) * host.buffer.getSample (0, i);
        }
        return std::sqrt (sum / (blocks * host.buffer.getNumSamples()));
    };

    require (rms (8) < 1.0e-4, "silent before any note");

    host.midi.addEvent (juce::MidiMessage::noteOn (1, loudNote, 1.0f), 0);
    const auto loud = rms (40);   // about 0.2 s of the slice
    host.midi.addEvent (juce::MidiMessage::noteOff (1, loudNote), 0);
    rms (20);                     // past the 20 ms release
    require (rms (8) < 1.0e-4, "silent after note-off");

    host.midi.addEvent (juce::MidiMessage::noteOn (1, quietNote, 1.0f), 0);
    const auto quiet = rms (40);

    require (loud > 0.1, "the first note plays (rms " + std::to_string (loud) + ")");
    require (quiet > 0.01 && quiet < loud * 0.5,
             "the second note plays the quieter slice (rms " + std::to_string (quiet) + " vs " + std::to_string (loud) + ")");
}

// Adding, removing, undoing and redoing samples while voices play. RealtimeSanitizer builds
// (-DINTERSECT_SANITIZE=realtime) also check that none of it allocates, frees or locks in processBlock.
void kitEditsWhilePlaying()
{
    TempDir temp;
    const auto first = writeSine (temp.dir.getChildFile ("first.wav"), (int) kRate);
    const auto second = writeSine (temp.dir.getChildFile ("second.wav"), (int) kRate / 2);

    Host host;
    host.loadKit (first, 2);
    const auto playNotes = [&host]
    {
        for (int note = 36; note < 38; ++note)
            host.midi.addEvent (juce::MidiMessage::noteOn (1, note, 0.8f), 0);
    };

    playNotes();
    host.processor.addFilesToKit ({ second });
    host.runUntil ([&] { return host.ui().numSessionSamples == 2; }, "the second sample to be added");
    const int secondId = host.ui().sessionSamples[1].sampleId;
    require (host.ui().sessionSamples[1].fileName.toString() == "second.wav", "added at the end");

    playNotes();
    host.processor.deleteSessionSampleAsync (secondId);
    host.runUntil ([&] { return host.ui().numSessionSamples == 1; }, "the second sample to be removed");
    require (host.ui().numSlices == 2, "the first sample keeps its slices");
    require (host.ui().sessionSamples[0].fileName.toString() == "first.wav", "the first sample stays");

    playNotes();
    host.push (IntersectProcessor::CmdUndo);
    host.runUntil ([&] { return host.ui().numSessionSamples == 2; }, "undo to bring the sample back");
    require (host.ui().sessionSamples[1].sampleId == secondId, "undo brings back the same sample");

    playNotes();
    host.push (IntersectProcessor::CmdRedo);
    host.runUntil ([&] { return host.ui().numSessionSamples == 1; }, "redo to remove it again");
    require (host.ui().numSlices == 2, "redo keeps the first sample's slices");
}

// A host restore or preset load while audio plays must not race the audio thread. The audio
// thread does what JUCE's plug-in wrappers do around each block: take the callback lock and
// skip processBlock while suspended. Run under TSan to see races; plain builds only catch crashes.
void restoreWhilePlaying()
{
    TempDir temp;
    const auto wav = writeSine (temp.dir.getChildFile ("loop.wav"), (int) kRate);

    Host host;
    host.loadKit (wav, 4);
    const auto saved = host.save();

    std::atomic<bool> stop { false };
    std::atomic<int> blocks { 0 };
    std::thread audio ([&]
    {
        juce::AudioBuffer<float> buffer (host.processor.getTotalNumOutputChannels(), kBlock);
        juce::MidiBuffer midi;
        for (int n = 0; ! stop.load(); ++n)
        {
            midi.clear();
            if (n % 8 == 0)
                for (int note = 36; note < 40; ++note)
                    midi.addEvent (juce::MidiMessage::noteOn (1, note, 0.8f), 0);

            {
                const juce::ScopedLock lock (host.processor.getCallbackLock());
                if (host.processor.isSuspended())
                    buffer.clear();
                else
                    host.processor.processBlock (buffer, midi);
            }
            blocks.fetch_add (1);
        }
    });

    for (int i = 0; i < 100; ++i)
    {
        host.restore (saved);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (2);
    }

    stop = true;
    audio.join();
    require (blocks.load() > 0, "the audio thread rendered");
}
}

// A save (or a DAW autosave) while edits are being applied on the audio thread must see whole
// edits. The audio thread renders and applies a stream of slice edits while this thread saves
// repeatedly; every save must read back. Run under TSan to see whether the save reads engine
// state the audio thread is writing.
void saveWhileEditing()
{
    TempDir temp;
    const auto wav = writeSine (temp.dir.getChildFile ("edits.wav"), (int) kRate);

    Host host;
    host.loadKit (wav, 8);

    std::atomic<bool> stop { false };
    std::thread audio ([&]
    {
        juce::AudioBuffer<float> buffer (host.processor.getTotalNumOutputChannels(), kBlock);
        juce::MidiBuffer midi;
        while (! stop.load())
        {
            const juce::ScopedLock lock (host.processor.getCallbackLock());
            if (host.processor.isSuspended())
                buffer.clear();
            else
                host.processor.processBlock (buffer, midi);
        }
    });

    for (int i = 0; i < 150; ++i)
    {
        host.setSliceParam (i % 8, IntersectProcessor::FieldPitch, (float) (i % 25) - 12.0f);
        host.setSliceParam (i % 8, IntersectProcessor::FieldVolume, -(float) (i % 13));
        const auto saved = host.save();
        const auto read = StateFormat::read (saved.getData(), saved.getSize());
        require (read.state.has_value() && read.state->slices.size() == 8, "save " + std::to_string (i) + " reads back with every slice");
        juce::Thread::sleep (1);
    }

    stop = true;
    audio.join();
}

// --- Sample groups ---------------------------------------------------------------------------

juce::File writeTone (const juce::File& file, int numFrames, double period, float level)
{
    juce::AudioBuffer<float> buffer (2, numFrames);
    for (int i = 0; i < numFrames; ++i)
    {
        const auto value = level * (float) std::sin (juce::MathConstants<double>::twoPi * i / period);
        buffer.setSample (0, i, value);
        buffer.setSample (1, i, value);
    }

    file.deleteFile();
    std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (file);
    const auto options = juce::AudioFormatWriterOptions{}.withSampleRate (kRate).withNumChannels (2).withBitsPerSample (24);
    auto writer = juce::WavAudioFormat().createWriterFor (stream, options);
    require (writer != nullptr, "could not write test wav");
    writer->writeFromAudioSampleBuffer (buffer, 0, numFrames);
    return file;
}

void pushGroup (Host& host, IntersectProcessor::CommandType type, int sampleId,
                std::initializer_list<int> ids = {}, int value = 0, float level = 0.0f)
{
    IntersectProcessor::Command cmd;
    cmd.type = type;
    cmd.intParam1 = sampleId;
    cmd.intParam2 = value;
    cmd.floatParam1 = level;
    for (int id : ids)
        cmd.positions[(size_t) cmd.numPositions++] = id;
    host.processor.pushCommand (cmd);
}

// Loads the files as one kit; returns their session sample ids in kit order.
std::vector<int> loadSamples (Host& host, const std::vector<juce::File>& files)
{
    host.processor.loadFilesAsync (files, false);
    host.runUntil ([&] { return host.ui().sampleLoaded && host.ui().numSessionSamples == (int) files.size(); },
                   "the samples to load");
    std::vector<int> ids;
    for (int i = 0; i < (int) files.size(); ++i)
        ids.push_back (host.ui().sessionSamples[(size_t) i].sampleId);
    return ids;
}

int slicesOf (const IntersectProcessor::UiSliceSnapshot& ui, int sampleId)
{
    int count = 0;
    for (int i = 0; i < ui.numSlices; ++i)
        if (ui.slices[(size_t) i].sampleId == sampleId)
            ++count;
    return count;
}

// How much of a tone (period in frames, phase 0 at the note) a channel holds: 1 = all of it.
double correlation (const std::vector<float>& out, double period, int skip)
{
    double dot = 0.0, outEnergy = 0.0, refEnergy = 0.0;
    for (int i = skip; i < (int) out.size(); ++i)
    {
        const double ref = std::sin (juce::MathConstants<double>::twoPi * i / period);
        dot += out[(size_t) i] * ref;
        outEnergy += (double) out[(size_t) i] * out[(size_t) i];
        refEnergy += ref * ref;
    }
    return outEnergy > 0.0 ? std::abs (dot) / std::sqrt (outEnergy * refEnergy) : 0.0;
}

// Plays `note` from the start of a block and returns `channel` for `blocks` blocks, then lets it end.
std::vector<float> playNote (Host& host, int note, int channel = 0, int blocks = 18)
{
    std::vector<float> out;
    host.midi.addEvent (juce::MidiMessage::noteOn (1, note, 1.0f), 0);
    for (int b = 0; b < blocks; ++b)
    {
        host.renderBlock();
        for (int i = 0; i < host.buffer.getNumSamples(); ++i)
            out.push_back (host.buffer.getSample (channel, i));
    }
    host.midi.addEvent (juce::MidiMessage::noteOff (1, note), 0);
    for (int b = 0; b < 20; ++b)
        host.renderBlock();
    return out;
}

void groupSlicesPlayTheirMembers()
{
    TempDir temp;
    const int frames = (int) kRate;
    const auto a = writeTone (temp.dir.getChildFile ("a.wav"), frames, 109.0, 0.4f);
    const auto b = writeTone (temp.dir.getChildFile ("b.wav"), frames, 61.0, 0.4f);

    Host host;
    const auto ids = loadSamples (host, { a, b });
    host.push (IntersectProcessor::CmdCreateSlice, 0, frames);
    host.runUntil ([&] { return host.ui().numSlices == 1; }, "the slice");
    pushGroup (host, IntersectProcessor::CmdGroupCreate, ids[0], { ids[1] });
    host.runUntil ([&] { return host.ui().sampleGroups.count == 1; }, "the group");
    const int note = host.ui().slices[0].midiNote;
    constexpr int skip = 512;

    auto out = playNote (host, note);
    require (correlation (out, 109.0, skip) > 0.6 && correlation (out, 61.0, skip) > 0.6,
             "a group slice plays both members (" + std::to_string (correlation (out, 109.0, skip)) + ", "
             + std::to_string (correlation (out, 61.0, skip)) + ")");

    pushGroup (host, IntersectProcessor::CmdSetMemberMute, ids[1], {}, 1);
    out = playNote (host, note);
    require (correlation (out, 109.0, skip) > 0.95 && correlation (out, 61.0, skip) < 0.1,
             "muting member 2 for the group leaves member 1");

    host.setSliceParam (0, IntersectProcessor::FieldMemberMask, 2.0f);   // only member 2, though muted
    out = playNote (host, note);
    require (correlation (out, 61.0, skip) > 0.95 && correlation (out, 109.0, skip) < 0.1,
             "a slice's own members replace the group mutes");

    host.toggleLock (0, kLockMembers);   // back to the group mix
    pushGroup (host, IntersectProcessor::CmdSetMemberMute, ids[1], {}, 0);
    pushGroup (host, IntersectProcessor::CmdSetMemberGain, ids[0], {}, 0, -100.0f);
    out = playNote (host, note);
    require (correlation (out, 61.0, skip) > 0.95 && correlation (out, 109.0, skip) < 0.1,
             "levels come from the group: member 1 at -100 dB is silent");
}

void groupEditsKeepSlicesRight()
{
    TempDir temp;
    const int n = (int) kRate;
    const auto a = writeTone (temp.dir.getChildFile ("a.wav"), n, 109.0, 0.4f);
    const auto b = writeTone (temp.dir.getChildFile ("b.wav"), n, 61.0, 0.4f);
    const auto c = writeTone (temp.dir.getChildFile ("c.wav"), n + 1, 83.0, 0.4f);        // one frame longer: joins
    const auto d = writeTone (temp.dir.getChildFile ("d.wav"), n - 1000, 47.0, 0.4f);     // 21 ms shorter: refused

    Host host;
    const auto ids = loadSamples (host, { a, b, c, d });
    host.push (IntersectProcessor::CmdCreateSlice, 0, n / 2);
    host.push (IntersectProcessor::CmdCreateSlice, n / 2, n);
    host.push (IntersectProcessor::CmdCreateSlice, n + 100, n + 2000);   // on b
    host.runUntil ([&] { return host.ui().numSlices == 3; }, "the slices");

    pushGroup (host, IntersectProcessor::CmdGroupCreate, ids[0], { ids[1], ids[3] });
    for (int i = 0; i < 4; ++i)
        host.renderBlock();
    require (host.ui().sampleGroups.count == 0 && host.ui().numSlices == 3,
             "a different-length sample refuses the whole group");

    pushGroup (host, IntersectProcessor::CmdGroupCreate, ids[0], { ids[1] });
    host.runUntil ([&] { return host.ui().sampleGroups.count == 1; }, "the group");
    require (host.ui().numSlices == 2 && slicesOf (host.ui(), ids[0]) == 2, "b's own slice went; a's are the group's");

    pushGroup (host, IntersectProcessor::CmdGroupAddMembers, ids[1], { ids[2] });
    host.runUntil ([&] { return host.ui().sampleGroups.groups[0].numMembers == 3; }, "c to join (1 frame longer)");

    host.setSliceParam (0, IntersectProcessor::FieldMemberMask, 4.0f);   // slice 1 plays member 3 (c) only
    pushGroup (host, IntersectProcessor::CmdGroupRemoveMember, ids[1]);
    host.runUntil ([&] { return host.ui().sampleGroups.groups[0].numMembers == 2; }, "b to leave");
    {
        const auto& ui = host.ui();
        require (ui.slices[0].memberMask == 2u && (ui.slices[0].lockMask & kLockMembers) != 0,
                 "c moved from member 3 to member 2 in the slice's own list");
        require (slicesOf (ui, ids[1]) == 2 && ui.numSlices == 4, "b left with a copy of the group's 2 slices");
        for (int i = 0; i < ui.numSlices; ++i)
            if (ui.slices[(size_t) i].sampleId == ids[1])
                require ((ui.slices[(size_t) i].lockMask & kLockMembers) == 0, "b's copies are ordinary slices");
    }

    pushGroup (host, IntersectProcessor::CmdGroupRemoveMember, ids[0]);   // the anchor; leaves a group of one
    host.runUntil ([&] { return host.ui().sampleGroups.count == 0; }, "the group to end");
    require (slicesOf (host.ui(), ids[2]) == 2 && slicesOf (host.ui(), ids[0]) == 2 && host.ui().numSlices == 6,
             "c took over the group's slices and a left with a copy");

    host.push (IntersectProcessor::CmdUndo);
    host.runUntil ([&] { return host.ui().sampleGroups.count == 1 && host.ui().numSlices == 4; }, "the undo");
    require (host.ui().sampleGroups.groups[0].memberIds[0] == ids[0], "undo brings the anchor back");

    pushGroup (host, IntersectProcessor::CmdUngroup, ids[2]);
    host.runUntil ([&] { return host.ui().sampleGroups.count == 0; }, "the ungroup");
    require (slicesOf (host.ui(), ids[0]) == 2 && slicesOf (host.ui(), ids[2]) == 2 && host.ui().numSlices == 6,
             "ungroup gives every member a copy of the slices");
}

void groupedKitSavesExpectedBytes()
{
    TempDir temp;
    const int n = (int) kRate;
    const auto a = writeTone (temp.dir.getChildFile ("drums.wav"), n, 109.0, 0.4f);
    const auto b = writeTone (temp.dir.getChildFile ("bass.wav"), n, 61.0, 0.4f);
    const auto c = writeTone (temp.dir.getChildFile ("song.wav"), n, 83.0, 0.4f);

    Host host;
    const auto ids = loadSamples (host, { a, b, c });
    host.push (IntersectProcessor::CmdCreateSlice, 0, n / 2);
    host.push (IntersectProcessor::CmdCreateSlice, n / 2, n);
    host.runUntil ([&] { return host.ui().numSlices == 2; }, "the slices");
    pushGroup (host, IntersectProcessor::CmdGroupCreate, ids[0], { ids[1] });
    pushGroup (host, IntersectProcessor::CmdSetMemberGain, ids[1], {}, 0, -6.0f);
    pushGroup (host, IntersectProcessor::CmdSetMemberOutput, ids[1], {}, 1);
    pushGroup (host, IntersectProcessor::CmdSetMemberMute, ids[0], {}, 1);
    host.setSliceParam (1, IntersectProcessor::FieldMemberMask, 1.0f);
    host.runUntil ([&]
    {
        const auto& ui = host.ui();
        return ui.sampleGroups.count == 1 && (ui.slices[1].lockMask & kLockMembers) != 0 && ui.sampleGroups.groups[0].mutedMask == 1u;
    }, "the group edits");

    const auto saved = host.save();
    const auto folder = temp.dir.getFullPathName() + "/";
    requireExpectedBytes (replacePath (saved, folder, "/kit/"), "grouped-kit.bin", "grouped kit");

    Host restored;
    restored.restore (saved);
    restored.runUntil ([&] { return restored.ui().sampleLoaded && restored.ui().numSessionSamples == 3; }, "the restore");
    requireSameBytes (restored.save(), saved, "a restored grouped kit saves the same bytes");
}

void missingMembersStillPlay()
{
    TempDir temp;
    const int n = (int) kRate;
    const auto a = writeTone (temp.dir.getChildFile ("a.wav"), n, 109.0, 0.4f);
    const auto b = writeTone (temp.dir.getChildFile ("b.wav"), n, 61.0, 0.4f);

    juce::MemoryBlock saved;
    {
        Host host;
        const auto ids = loadSamples (host, { a, b });
        host.push (IntersectProcessor::CmdCreateSlice, 0, n);
        pushGroup (host, IntersectProcessor::CmdGroupCreate, ids[0], { ids[1] });
        host.runUntil ([&] { return host.ui().sampleGroups.count == 1 && host.ui().numSlices == 1; }, "the group");
        saved = host.save();
    }

    require (a.deleteFile(), "could not delete the anchor's file");
    {
        Host host;
        host.restore (saved);
        host.runUntil ([&] { return host.ui().numSessionSamples == 2 && host.ui().numMissingSessionSamples == 1; },
                       "the restore with a missing anchor");
        require (host.ui().sampleGroups.count == 1, "the group survives a missing member");
        require (! host.ui().slices[0].parked, "the group's slices stay playable while a member is there");
        const auto out = playNote (host, host.ui().slices[0].midiNote);
        require (correlation (out, 61.0, 512) > 0.95, "the remaining member plays");
    }

    require (b.deleteFile(), "could not delete the other file");
    {
        Host host;
        host.restore (saved);
        host.runUntil ([&] { return host.ui().numSessionSamples == 2 && host.ui().numMissingSessionSamples == 2; },
                       "the restore with every member missing");
        require (host.ui().slices[0].parked, "with every member missing, the slices park");
    }
}

void memberOutputsGetTheirOwnVoices()
{
    TempDir temp;
    const int n = (int) kRate;
    const auto a = writeTone (temp.dir.getChildFile ("a.wav"), n, 109.0, 0.4f);
    const auto b = writeTone (temp.dir.getChildFile ("b.wav"), n, 61.0, 0.4f);

    Host host;
    host.processor.releaseResources();
    auto layout = host.processor.getBusesLayout();
    layout.outputBuses.set (1, juce::AudioChannelSet::stereo());
    require (host.processor.setBusesLayout (layout), "could not enable output 2");
    host.processor.prepareToPlay (kRate, kBlock);
    host.buffer.setSize (host.processor.getTotalNumOutputChannels(), kBlock);

    const auto ids = loadSamples (host, { a, b });
    host.push (IntersectProcessor::CmdCreateSlice, 0, n);
    pushGroup (host, IntersectProcessor::CmdGroupCreate, ids[0], { ids[1] });
    pushGroup (host, IntersectProcessor::CmdSetMemberOutput, ids[1], {}, 1);
    host.runUntil ([&] { return host.ui().sampleGroups.count == 1 && host.ui().numSlices == 1; }, "the group");

    const int note = host.ui().slices[0].midiNote;
    host.midi.addEvent (juce::MidiMessage::noteOn (1, note, 1.0f), 0);
    std::vector<float> main, second;
    for (int block = 0; block < 18; ++block)
    {
        host.renderBlock();
        for (int i = 0; i < host.buffer.getNumSamples(); ++i)
        {
            main.push_back (host.buffer.getSample (0, i));
            second.push_back (host.buffer.getSample (2, i));
        }
    }
    require (correlation (main, 109.0, 512) > 0.95 && correlation (second, 61.0, 512) > 0.95,
             "each member plays on its own output");
}

void slicesOnOneNoteDoNotCutEachOther()
{
    TempDir temp;
    const int half = (int) kRate;
    juce::AudioBuffer<float> buffer (2, half * 2);
    for (int i = 0; i < half * 2; ++i)
    {
        const double period = i < half ? 109.0 : 61.0;
        const auto value = 0.4f * (float) std::sin (juce::MathConstants<double>::twoPi * (i % half) / period);
        buffer.setSample (0, i, value);
        buffer.setSample (1, i, value);
    }
    const auto file = temp.dir.getChildFile ("halves.wav");
    {
        std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (file);
        const auto options = juce::AudioFormatWriterOptions{}.withSampleRate (kRate).withNumChannels (2).withBitsPerSample (24);
        auto writer = juce::WavAudioFormat().createWriterFor (stream, options);
        require (writer != nullptr, "could not write test wav");
        writer->writeFromAudioSampleBuffer (buffer, 0, half * 2);
    }

    Host host;
    const int id = host.loadKit (file, 2);
    host.push (IntersectProcessor::CmdSetSampleParam, id, IntersectProcessor::FieldMuteGroup, 1.0f);
    const int note = host.ui().slices[0].midiNote;
    host.setSliceParam (1, IntersectProcessor::FieldMidiNote, (float) note);
    host.runUntil ([&] { return host.ui().slices[1].midiNote == note; }, "both slices on one note");

    const auto out = playNote (host, note);
    require (correlation (out, 109.0, 512) > 0.5 && correlation (out, 61.0, 512) > 0.5,
             "two slices on one note in one mute group both play");
}

void timelineHidesGroupMembers()
{
    TempDir temp;
    const int n = (int) kRate;
    const auto a = writeTone (temp.dir.getChildFile ("a.wav"), n, 109.0, 0.4f);
    const auto b = writeTone (temp.dir.getChildFile ("b.wav"), n, 61.0, 0.4f);
    const auto c = writeTone (temp.dir.getChildFile ("c.wav"), n / 2, 83.0, 0.4f);

    Host host;
    const auto ids = loadSamples (host, { a, b, c });
    const int cStart = host.ui().sessionSamples[2].startSample;
    pushGroup (host, IntersectProcessor::CmdGroupCreate, ids[0], { ids[1] });
    host.runUntil ([&] { return host.ui().sampleGroups.count == 1; }, "the group");

    const TimelineMap map (host.ui(), 2 * n + n / 2);
    require (map.getTotalFrames() == n + n / 2, "the timeline leaves out the hidden member");
    require (map.getSegments().size() == 2 && map.getSegments()[0].isGroup, "a group slot and the standalone sample");
    require (map.kitToTimeline (n + 100) == 100, "a member's frame is drawn in its group's slot");
    require (map.timelineToKit (n + 5) == cStart + 5, "the sample after the group follows it on the timeline");
    require (map.segmentFor (ids[1]) == &map.getSegments()[0], "a member shows in its group's slot");

    const auto view = map.viewFor (1.0f, 0.0f, 300);
    require (view.length == n + n / 2 && map.kitToPixel (view, cStart) == map.timelineToPixel (view, n),
             "pixels follow the timeline");
}

void removingAGroupRemovesItsSamples()
{
    TempDir temp;
    const int n = (int) kRate;
    const auto a = writeTone (temp.dir.getChildFile ("a.wav"), n, 109.0, 0.4f);
    const auto b = writeTone (temp.dir.getChildFile ("b.wav"), n, 61.0, 0.4f);
    const auto c = writeTone (temp.dir.getChildFile ("c.wav"), n / 2, 83.0, 0.4f);

    Host host;
    const auto ids = loadSamples (host, { a, b, c });
    host.push (IntersectProcessor::CmdCreateSlice, 0, n / 2);
    pushGroup (host, IntersectProcessor::CmdGroupCreate, ids[0], { ids[1] });
    host.runUntil ([&] { return host.ui().sampleGroups.count == 1 && host.ui().numSlices == 1; }, "the group");

    host.processor.deleteSessionSamplesAsync ({ ids[0], ids[1] });
    host.runUntil ([&] { return host.ui().numSessionSamples == 1; }, "the group's samples to go");
    require (host.ui().sessionSamples[0].sampleId == ids[2] && host.ui().sampleGroups.count == 0 && host.ui().numSlices == 0,
             "removing a group removes its samples and slices in one step");

    host.push (IntersectProcessor::CmdUndo);
    host.runUntil ([&] { return host.ui().numSessionSamples == 3 && host.ui().sampleGroups.count == 1; }, "the undo");
    require (host.ui().numSlices == 1, "one undo brings the group back");
}

void groupMixReadsTheMembers()
{
    TempDir temp;
    const int n = (int) kRate;
    const auto a = writeTone (temp.dir.getChildFile ("a.wav"), n, 109.0, 0.4f);
    const auto b = writeTone (temp.dir.getChildFile ("b.wav"), n, 61.0, 0.4f);

    Host host;
    const auto ids = loadSamples (host, { a, b });
    pushGroup (host, IntersectProcessor::CmdGroupCreate, ids[0], { ids[1] });
    pushGroup (host, IntersectProcessor::CmdSetMemberGain, ids[1], {}, 0, -6.0f);
    host.runUntil ([&] { return host.ui().sampleGroups.count == 1 && host.ui().sampleGroups.groups[0].gainDb[1] < -5.0f; },
                   "the group");

    const auto snapshot = host.processor.sampleData.getSnapshot();
    const auto mix = GroupMix::at (host.ui().sampleGroups, snapshot->sessionSamples, snapshot->buffer, 1000);
    require (mix.isActive() && mix.numTaps == 2, "the group's slot reads both members");
    const float half = std::pow (10.0f, -6.0f / 20.0f);
    for (int frame : { 100, 4321, 30000 })
    {
        const float expected = snapshot->buffer.getSample (0, frame) + half * snapshot->buffer.getSample (0, n + frame);
        require (std::abs (mix.sample (0, frame) - expected) < 1.0e-5f, "the mix is the members at their levels");
    }
    require (! GroupMix::at (host.ui().sampleGroups, snapshot->sessionSamples, snapshot->buffer, n + 10).covers (n + 10),
             "a hidden member's own frames are not a group slot");
}

void lazyChopPlaysTheGroupMix()
{
    TempDir temp;
    const int n = (int) kRate;
    const auto a = writeTone (temp.dir.getChildFile ("a.wav"), n, 109.0, 0.4f);
    const auto b = writeTone (temp.dir.getChildFile ("b.wav"), n, 61.0, 0.4f);

    Host host;
    const auto ids = loadSamples (host, { a, b });
    pushGroup (host, IntersectProcessor::CmdGroupCreate, ids[0], { ids[1] });
    host.runUntil ([&] { return host.ui().sampleGroups.count == 1; }, "the group");
    host.processor.selectedSessionSampleId.store (ids[0]);

    host.push (IntersectProcessor::CmdLazyChopStart);
    host.renderBlock();
    const auto out = playNote (host, 60);   // the first note starts the preview from the group's start
    require (correlation (out, 109.0, 512) > 0.5 && correlation (out, 61.0, 512) > 0.5,
             "LAZY on a group plays its members' mix");
    host.push (IntersectProcessor::CmdLazyChopStop);
    host.renderBlock();
}

void duplicateSampleCopiesSettingsAndSlices()
{
    TempDir temp;
    const int n = (int) kRate;
    const auto a = writeTone (temp.dir.getChildFile ("a.wav"), n, 109.0, 0.4f);
    const auto b = writeTone (temp.dir.getChildFile ("b.wav"), n, 61.0, 0.4f);

    Host host;
    const auto ids = loadSamples (host, { a, b });
    host.push (IntersectProcessor::CmdCreateSlice, 0, n / 2);
    host.push (IntersectProcessor::CmdCreateSlice, n / 2, n);
    host.push (IntersectProcessor::CmdSetSampleParam, ids[0], IntersectProcessor::FieldBpm, 96.0f);
    host.runUntil ([&] { return host.ui().numSlices == 2 && juce::exactlyEqual (sampleBpm (host.ui(), ids[0]), 96.0f); }, "the kit");

    host.processor.duplicateSessionSampleAsync (ids[0]);
    host.runUntil ([&] { return host.ui().numSessionSamples == 3 && host.ui().numSlices == 4; }, "the copy");
    const int copy = host.ui().sessionSamples[2].sampleId;
    require (slicesOf (host.ui(), copy) == 2 && juce::exactlyEqual (sampleBpm (host.ui(), copy), 96.0f),
             "the copy has the sample's settings and a copy of its slices");
    require (host.ui().slices[2].midiNote != host.ui().slices[0].midiNote, "the copies are on new keys");

    // A group member's copy plays standalone with the group's slices and settings.
    pushGroup (host, IntersectProcessor::CmdGroupCreate, ids[0], { ids[1] });
    host.runUntil ([&] { return host.ui().sampleGroups.count == 1; }, "the group");
    host.processor.duplicateSessionSampleAsync (ids[1]);
    host.runUntil ([&] { return host.ui().numSessionSamples == 4; }, "the member's copy");
    const int memberCopy = host.ui().sessionSamples[3].sampleId;
    require (slicesOf (host.ui(), memberCopy) == 2 && juce::exactlyEqual (sampleBpm (host.ui(), memberCopy), 96.0f)
                 && host.ui().sampleGroups.groups[0].numMembers == 2,
             "a member's copy gets the group's slices and settings; the group is unchanged");
}

void stemsInGroupModeBecomeAGroup()
{
    TempDir temp;
    const int n = (int) kRate;
    const auto song = writeTone (temp.dir.getChildFile ("song.wav"), n, 97.0, 0.4f);
    const auto vocals = writeTone (temp.dir.getChildFile ("vocals.wav"), n, 109.0, 0.4f);
    const auto drums = writeTone (temp.dir.getChildFile ("drums.wav"), n + 3, 61.0, 0.4f);   // a few frames long

    Host host;
    const auto ids = loadSamples (host, { song });
    host.push (IntersectProcessor::CmdCreateSlice, 0, n / 2);
    host.push (IntersectProcessor::CmdCreateSlice, n / 2, n);
    host.runUntil ([&] { return host.ui().numSlices == 2; }, "the source's slices");

    host.processor.addStemsToKit (ids[0], { vocals, drums }, { "vocals", "drums" }, true);
    host.runUntil ([&] { return host.ui().numSessionSamples == 3 && host.ui().sampleGroups.count == 1; }, "the stems");
    const auto& group = host.ui().sampleGroups.groups[0];
    const int anchor = host.ui().sessionSamples[1].sampleId;
    require (group.numMembers == 2 && group.anchorId() == anchor, "the stems are a group, the first stem first");
    require (slicesOf (host.ui(), anchor) == 2 && slicesOf (host.ui(), ids[0]) == 2,
             "the group starts with a copy of the source's slices; the source keeps its own");
    require (host.ui().sessionSamples[1].stemParentId == ids[0], "the stems remember their source");

    host.processor.addStemsToKit (ids[0], { vocals }, { "vocals" }, true);
    host.runUntil ([&] { return host.ui().numSessionSamples == 4; }, "one stem");
    require (host.ui().sampleGroups.count == 1, "one stem in Group mode is a plain sample");
}

// The header's status line: every message clears itself after a few seconds ("MIDI saved to..."
// used to stay until something replaced it), except progress messages, which wait for their result.
void statusMessagesClearThemselves()
{
    using Status = IntersectProcessor::UiStatusMessage;
    Status info;
    info.source = Status::Source::generic;
    info.shownAtMs = 1000;
    require (! info.hasExpired (1000 + Status::kShowMs - 1), "an info message shows for a few seconds");
    require (info.hasExpired (1000 + Status::kShowMs), "an info message clears itself");

    auto warning = info;
    warning.isWarning = true;
    require (warning.hasExpired (1000 + Status::kShowMs), "a warning clears itself");

    auto progress = info;
    progress.source = Status::Source::progress;
    require (! progress.hasExpired (1000 + 60 * Status::kShowMs), "a progress message waits for its result");

    require (! Status {}.hasExpired (1000000), "no message: nothing to clear");
}

// SET BPM (#64): bars of any time signature, or one 1/N note, as a length in 4/4 bars.
void setBpmLengthsReadRight()
{
    const auto near = [] (float a, float b) { return std::abs (a - b) < 1.0e-6f; };
    const auto barLength = [] (int num, int den, int bars)
    {
        SetBpmLength length;
        length.sigNumerator = num;
        length.sigDenominator = den;
        length.bars = bars;
        return length.inFourFourBars();
    };
    const auto noteLength = [] (int den)
    {
        SetBpmLength length;
        length.mode = SetBpmLength::Mode::note;
        length.noteDenominator = den;
        return length.inFourFourBars();
    };

    require (near (SetBpmLength {}.inFourFourBars(), 1.0f), "it opens on 1 bar of 4/4");
    require (near (barLength (4, 4, 16), 16.0f), "16 bars of 4/4");
    require (near (barLength (7, 8, 1), 0.875f), "a bar of 7/8 is 3.5 beats");
    require (near (barLength (2, 3, 1), 2.0f / 3.0f), "2/3 of a bar");
    require (near (barLength (6, 8, 2), 1.5f), "2 bars of 6/8");
    require (near (noteLength (4), 0.25f) && near (noteLength (16), 0.0625f), "1/4 and 1/16 notes");
    require (near (noteLength (6), 1.0f / 6.0f) && near (noteLength (3), 1.0f / 3.0f), "triplets: 1/6 and 1/3");
    require (barLength (0, 4, 1) == 0.0f && barLength (4, 0, 1) == 0.0f && barLength (4, 4, 0) == 0.0f
                 && noteLength (0) == 0.0f, "an empty or zero number is no length");
    require (barLength (4, 4, SetBpmLength::kMaxBars + 1) == 0.0f && noteLength (SetBpmLength::kMaxNoteDenominator + 1) == 0.0f,
             "numbers past the field limits are no length");

    // What SET applies: 1 s measured as a 1/6 note is 2/3 of a beat per second = 40 BPM.
    require (near (GrainEngine::calcStretchBpm (0, 48000, noteLength (6), 48000.0), 40.0f), "1/6 note over 1 s = 40 BPM");
}

void groupLengthsReadRight()
{
    require (GroupUi::formatLength (7937998, 44100.0) == "3:00.0", "a stem a few frames short of 3 minutes reads 3:00.0");
    require (GroupUi::formatLength (44100 * 65, 44100.0) == "1:05.0", "minutes and seconds");
    require (GroupUi::formatLength (4410, 44100.0) == "0:00.1", "tenths");
}

void shiftPreviewPlaysTheGroupMix()
{
    TempDir temp;
    const int n = (int) kRate;
    const auto a = writeTone (temp.dir.getChildFile ("a.wav"), n, 109.0, 0.4f);
    const auto b = writeTone (temp.dir.getChildFile ("b.wav"), n, 61.0, 0.4f);

    Host host;
    const auto ids = loadSamples (host, { a, b });
    pushGroup (host, IntersectProcessor::CmdGroupCreate, ids[0], { ids[1] });
    host.runUntil ([&] { return host.ui().sampleGroups.count == 1; }, "the group");
    host.processor.selectedSessionSampleId.store (ids[0]);

    const auto capture = [&host] (int blocks)
    {
        std::vector<float> out;
        for (int i = 0; i < blocks; ++i)
        {
            host.renderBlock();
            for (int s = 0; s < host.buffer.getNumSamples(); ++s)
                out.push_back (host.buffer.getSample (0, s));
        }
        return out;
    };

    host.processor.shiftPreviewRequest.store (109 * 61);   // both tones start a cycle here
    const auto out = capture (18);
    require (correlation (out, 109.0, 512) > 0.5 && correlation (out, 61.0, 512) > 0.5,
             "Shift+click in a group previews its members' mix");

    // From near the group's end it stops there, instead of running on into b's own audio.
    host.processor.shiftPreviewRequest.store (-1);
    capture (20);
    host.processor.shiftPreviewRequest.store (n - 1000);
    const auto tail = capture (30);
    double late = 0.0;
    for (size_t i = 4000; i < tail.size(); ++i)
        late += (double) tail[i] * tail[i];
    require (late < 1.0e-6, "the preview stops at the group's end");
}

// Group edits while notes play, as when a player plays a group slice from a keyboard and tries
// mute combinations: random member masks, lock toggles, mutes, levels, outputs, membership changes
// and undo/redo on the message thread while another thread renders random notes on the group's
// slices. The kit, the group and the UI scale must survive, and the output must stay finite. Run
// under ASan/UBSan, TSan (tests/tsan.supp) and RTSan.
void groupEditsWhilePlaying()
{
    TempDir temp;
    const int n = (int) kRate * 20;
    const std::vector<juce::File> files {
        writeTone (temp.dir.getChildFile ("drums.wav"), n, 61.0, 0.3f),
        writeTone (temp.dir.getChildFile ("bass.wav"), n + 1, 97.0, 0.3f),      // stems can run a frame long
        writeTone (temp.dir.getChildFile ("vocals.wav"), n + 3, 109.0, 0.3f),
        writeTone (temp.dir.getChildFile ("other.wav"), n - 2, 83.0, 0.3f),
    };

    Host host;
    const auto ids = loadSamples (host, files);
    for (int s = 0; s < 16; ++s)
        host.push (IntersectProcessor::CmdCreateSlice, s * (n / 16), (s + 1) * (n / 16));
    pushGroup (host, IntersectProcessor::CmdGroupCreate, ids[0], { ids[1], ids[2], ids[3] });
    host.runUntil ([&] { return host.ui().sampleGroups.count == 1 && host.ui().numSlices == 16; }, "the group");
    const float scaleBefore = host.processor.apvts.getRawParameterValue (ParamIds::uiScale)->load();

    std::atomic<bool> stop { false };
    std::atomic<bool> nonFinite { false };
    std::atomic<int> blocks { 0 };
    std::thread audio ([&]
    {
        juce::AudioBuffer<float> buffer (host.processor.getTotalNumOutputChannels(), kBlock);
        juce::MidiBuffer midi;
        std::mt19937 rng (7);
        while (! stop.load())
        {
            midi.clear();
            for (int e = 0; e < 2; ++e)
            {
                const int note = 36 + (int) (rng() % 16);
                if (rng() % 3 == 0)
                    midi.addEvent (juce::MidiMessage::noteOff (1, note), (int) (rng() % kBlock));
                else
                    midi.addEvent (juce::MidiMessage::noteOn (1, note, 0.8f), (int) (rng() % kBlock));
            }
            {
                const juce::ScopedLock lock (host.processor.getCallbackLock());
                if (host.processor.isSuspended())
                    buffer.clear();
                else
                    host.processor.processBlock (buffer, midi);
            }
            for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
                for (int i = 0; i < buffer.getNumSamples(); ++i)
                    if (! std::isfinite (buffer.getSample (ch, i)))
                        nonFinite = true;
            blocks.fetch_add (1);
        }
    });

    std::mt19937 rng (11);
    const auto pick = [&rng] (int count) { return (int) (rng() % (uint32_t) count); };
    int duplicates = 0;
    for (int i = 0; i < 2500; ++i)
    {
        const auto& ui = host.ui();
        const auto* group = ui.sampleGroups.count > 0 ? &ui.sampleGroups.groups[0] : nullptr;
        const int slice = ui.numSlices > 0 ? pick (ui.numSlices) : -1;
        const int member = group != nullptr ? group->memberIds[(size_t) pick (group->numMembers)] : ids[(size_t) pick (4)];

        switch (pick (12))
        {
            case 0: case 1: case 2:   // an in-slice M or a MEMBERS row
                if (slice >= 0)
                    GroupUi::setSliceMembers (host.processor, slice, 1u + (uint32_t) pick (15));
                break;
            case 3:                   // Group mix on/off
                if (slice >= 0)
                {
                    IntersectProcessor::Command cmd;
                    cmd.type = IntersectProcessor::CmdToggleLock;
                    cmd.sliceIdx = slice;
                    cmd.lockBitParam = kLockMembers;
                    host.processor.pushCommand (cmd);
                }
                break;
            case 4: case 5:           // a lane header's M
                pushGroup (host, IntersectProcessor::CmdSetMemberMute, member, {}, pick (2));
                break;
            case 6:                   // a level drag
                pushGroup (host, IntersectProcessor::CmdSetMemberGain, member, {}, 0, -60.0f + (float) pick (66));
                break;
            case 7:                   // MIX OUT
                pushGroup (host, IntersectProcessor::CmdSetMemberOutput, member, {}, pick (5) - 1);
                break;
            case 8:                   // two slices on one key
                if (slice >= 0)
                    host.setSliceParam (slice, IntersectProcessor::FieldMidiNote, (float) (36 + pick (16)));
                break;
            case 9:                   // membership changes
                if (group != nullptr && group->numMembers > 2 && pick (2) == 0)
                    pushGroup (host, IntersectProcessor::CmdGroupRemoveMember, group->memberIds[(size_t) (1 + pick (group->numMembers - 1))]);
                else if (group != nullptr && group->numMembers < 4)
                {
                    for (int id : ids)
                        if (group->indexOf (id) < 0 && ui.sampleGroups.groupWith (id) == nullptr)
                        {
                            pushGroup (host, IntersectProcessor::CmdGroupAddMembers, group->anchorId(), { id });
                            break;
                        }
                }
                else if (group != nullptr && pick (4) == 0)
                    pushGroup (host, IntersectProcessor::CmdUngroup, group->anchorId());
                else if (group == nullptr)
                    pushGroup (host, IntersectProcessor::CmdGroupCreate, ids[0], { ids[1], ids[2], ids[3] });
                break;
            case 10:
                host.push (pick (2) == 0 ? IntersectProcessor::CmdUndo : IntersectProcessor::CmdRedo);
                break;
            default:
                if (duplicates < 2 && i % 500 == 250)
                {
                    host.processor.duplicateSessionSampleAsync (ids[(size_t) pick (4)]);
                    ++duplicates;
                }
                break;
        }

        // What the editor does with every snapshot: the timeline, the group mix, the members played.
        {
            const auto& snap = host.ui();
            if (const auto sample = host.processor.sampleData.getSnapshot())
            {
                const TimelineMap map (snap, sample->buffer.getNumSamples());
                require (map.getTotalFrames() > 0 && map.getTotalFrames() <= sample->buffer.getNumSamples(), "the timeline stays inside the kit");
                const auto view = map.viewFor (1.0f, 0.0f, 400);
                require (std::isfinite (view.framesPerPixel()), "the view stays finite");
                const auto mix = GroupMix::at (snap.sampleGroups, sample->sessionSamples, sample->buffer, n / 2);
                if (mix.covers (n / 2))
                    require (std::isfinite (mix.sample (0, n / 2)), "the group mix stays finite");
            }
            for (int s = 0; s < snap.numSlices; ++s)
                if (const auto* g = snap.sampleGroups.groupAnchoredBy (snap.slices[(size_t) s].sampleId))
                    require ((GroupUi::membersPlayed (*g, snap.slices[(size_t) s]) & ~g->allMembersMask()) == 0,
                             "a slice plays only its group's members");
            require (snap.numSessionSamples >= 4, "the kit keeps its samples (step " + std::to_string (i) + ")");
        }
        juce::MessageManager::getInstance()->runDispatchLoopUntil (1);
    }

    // Let the duplicates land, then stop.
    const auto start = juce::Time::getMillisecondCounter();
    while (host.ui().numSessionSamples < 4 + duplicates && juce::Time::getMillisecondCounter() - start < 20000)
        juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
    stop = true;
    audio.join();

    require (blocks.load() > 100, "the audio thread rendered");
    require (! nonFinite.load(), "the output stayed finite");
    // An UNDO can take a copy back out (and a copy asked for while one loads is refused), so the
    // count may fall short of 4 + duplicates; the four originals must all be there.
    const int count = host.ui().numSessionSamples;
    require (count >= 4 && count <= 4 + duplicates, "the kit has its samples (" + std::to_string (count) + ")");
    for (int id : ids)
        require (GroupUi::findSample (host.ui(), id) != nullptr, "every original sample is still in the kit");
    require (juce::exactlyEqual (host.processor.apvts.getRawParameterValue (ParamIds::uiScale)->load(), scaleBefore),
             "the UI scale didn't change");
    for (int g = 0; g < host.ui().sampleGroups.count; ++g)
        for (int m = 0; m < host.ui().sampleGroups.groups[(size_t) g].numMembers; ++m)
            require (GroupUi::findSample (host.ui(), host.ui().sampleGroups.groups[(size_t) g].memberIds[(size_t) m]) != nullptr,
                     "every member is in the kit");
}

// --- Sample-lane exports (AUDIO, SLICES) ------------------------------------------------------

// AUDIO on a group hands over the members' own files: muted and missing members stay out
// (it used to be one mixdown named after the first stem, which looked like a single stem).
void groupAudioExportListsTheMembers()
{
    SampleGroup group;
    for (int id : { 11, 12, 13, 14 })
        group.addMember (id);
    group.mutedMask = 2u;   // member 2 (12) muted

    std::vector<SampleData::SessionSample> samples (4);
    for (int i = 0; i < 4; ++i)
        samples[(size_t) i].sampleId = 11 + i;
    samples[3].availability = SampleData::SessionSample::Availability::missing;   // 14

    require (KitExport::groupMembersToExport (group, samples) == std::vector<int> { 11, 13 },
             "the unmuted members that have a file, in member order");
    group.mutedMask = 0b0101u;
    require (KitExport::groupMembersToExport (group, samples) == std::vector<int> { 12 }, "mutes follow the group");
}

// A stems group's exports are named after its source ("song"), not after the first stem.
void stemsGroupKnowsItsSource()
{
    TempDir temp;
    const int n = (int) kRate;
    const auto song = writeTone (temp.dir.getChildFile ("song.wav"), n, 97.0, 0.4f);
    const auto vocals = writeTone (temp.dir.getChildFile ("song_vocals.wav"), n, 109.0, 0.4f);
    const auto drums = writeTone (temp.dir.getChildFile ("song_drums.wav"), n, 61.0, 0.4f);
    const auto other = writeTone (temp.dir.getChildFile ("other.wav"), n, 47.0, 0.4f);

    Host host;
    const auto ids = loadSamples (host, { song });
    host.processor.addStemsToKit (ids[0], { vocals, drums }, { "vocals", "drums" }, true);
    host.runUntil ([&] { return host.ui().numSessionSamples == 3 && host.ui().sampleGroups.count == 1; }, "the stems");
    {
        const auto& ui = host.ui();
        const auto* source = GroupUi::stemSource (ui, ui.sampleGroups.groups[0]);
        require (source != nullptr && source->sampleId == ids[0], "the stems group's source is the song");
        require (GroupUi::groupName (ui, ui.sampleGroups.groups[0]).startsWith ("STEMS"), "and it is called STEMS");
    }

    host.processor.loadFilesAsync ({ other }, true);
    host.runUntil ([&] { return host.ui().numSessionSamples == 4; }, "another sample");
    const int otherId = host.ui().sessionSamples[3].sampleId;
    pushGroup (host, IntersectProcessor::CmdGroupAddMembers, host.ui().sampleGroups.groups[0].anchorId(), { otherId });
    host.runUntil ([&] { return host.ui().sampleGroups.groups[0].numMembers == 3; }, "a non-stem member");
    {
        const auto& ui = host.ui();
        require (GroupUi::stemSource (ui, ui.sampleGroups.groups[0]) == nullptr, "a group with another sample has no stem source");
        require (GroupUi::groupName (ui, ui.sampleGroups.groups[0]).startsWith ("GROUP"), "and it is called GROUP");
    }
}

// SLICES (#65): one WAV per slice holding the slice's own frames, numbered like the slice lane.
void sliceExportWritesEachSlice()
{
    require (KitExport::sliceFileName ("break", 3, 9) == "break_03.wav", "two digits at least");
    require (KitExport::sliceFileName ("break", 7, 128) == "break_007.wav", "as many digits as the highest number");

    TempDir temp;
    const int n = (int) kRate;
    Host host;
    host.loadKit (writeTone (temp.dir.getChildFile ("break.wav"), n, 109.0, 0.4f), 3);
    const auto& ui = host.ui();
    const int sampleId = ui.sessionSamples[0].sampleId;
    const auto kit = host.processor.sampleData.getSnapshot();

    const auto spans = KitExport::slicesOf (ui.slices.data(), ui.numSlices, sampleId);
    require (spans.size() == 3, "every slice");
    require (KitExport::slicesOf (ui.slices.data(), ui.numSlices, sampleId + 99).empty(),
             "another sample's slices aren't this one's");

    const auto files = KitExport::sliceFiles (spans, 3, ui.sampleGroups, kit->sessionSamples, true);
    require (files.size() == 3, "one file per slice");
    for (int i = 0; i < 3; ++i)
    {
        const auto& s = ui.slices[(size_t) i];
        const auto& f = files[(size_t) i];
        require (f.number == i + 1 && f.fileName == KitExport::sliceFileName ("break", i + 1, 3),
                 "numbered like the slice lane");
        require (f.sampleId == sampleId && f.start == s.startSample && f.end == s.endSample, "the slice's own frames");
    }

    const auto written = KitExport::writeSliceFiles (temp.dir, files, *kit);
    require (written.size() == 3 && written[0].getFileName() == "break_01.wav" && written[2].getFileName() == "break_03.wav",
             "break_01.wav to break_03.wav");
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (written[1]));
    const int length = files[1].end - files[1].start;
    require (reader != nullptr && (int) reader->lengthInSamples == length && reader->numChannels == 2
                 && juce::approximatelyEqual (reader->sampleRate, kRate),
             "a readable stereo WAV of the slice at the kit's rate");
    juce::AudioBuffer<float> back (2, length);
    reader->read (&back, 0, length, 0, true, true);
    for (int frame : { 0, 500, length - 1 })
        require (std::abs (back.getSample (1, frame) - kit->buffer.getSample (1, files[1].start + frame)) < 1.0e-5f,
                 "24-bit copy of the slice's audio");

    // Dragging one slice out of the slice lane: the same file SLICES writes for it.
    const auto one = KitExport::sliceFiles ({ spans[1] }, 3, ui.sampleGroups, kit->sessionSamples, true);
    require (one.size() == 1 && one[0].fileName == "break_02.wav" && one[0].start == files[1].start
                 && one[0].end == files[1].end,
             "one slice: break_02.wav, same frames");
}

// A group slice exports one file per member it plays, each the member's own frames, without the
// group's levels (dragging a stems-group slice used to drop one mixed file).
void sliceExportOfAGroupGivesEachMember()
{
    TempDir temp;
    const int n = (int) kRate;
    const auto a = writeTone (temp.dir.getChildFile ("a.wav"), n, 109.0, 0.4f);
    const auto b = writeTone (temp.dir.getChildFile ("b.wav"), n, 61.0, 0.4f);

    Host host;
    const auto ids = loadSamples (host, { a, b });
    host.push (IntersectProcessor::CmdCreateSlice, 0, n / 2);
    host.push (IntersectProcessor::CmdCreateSlice, n / 2, n);
    host.runUntil ([&] { return host.ui().numSlices == 2; }, "the slices");
    pushGroup (host, IntersectProcessor::CmdGroupCreate, ids[0], { ids[1] });
    pushGroup (host, IntersectProcessor::CmdSetMemberGain, ids[1], {}, 0, -6.0f);
    host.runUntil ([&] { return host.ui().sampleGroups.count == 1 && host.ui().sampleGroups.groups[0].gainDb[1] < -5.0f; },
                   "the group");
    host.setSliceParam (0, IntersectProcessor::FieldMemberMask, 2.0f);   // slice 1 plays member 2 (b) only
    host.runUntil ([&] { return (host.ui().slices[0].lockMask & kLockMembers) != 0; }, "slice 1's own members");

    const auto kit = host.processor.sampleData.getSnapshot();
    const auto spans = KitExport::slicesOf (host.ui().slices.data(), host.ui().numSlices, ids[0]);
    require (spans.size() == 2, "the group's slices");
    const auto files = KitExport::sliceFiles (spans, 2, host.ui().sampleGroups, kit->sessionSamples, true);
    require (files.size() == 3 && files[0].fileName == "a_02.wav" && files[1].fileName == "b_01.wav"
                 && files[2].fileName == "b_02.wav",
             "a_02, b_01, b_02: member by member, only what each slice plays");

    const int aStart = kit->sessionSamples[0].startFrame, bStart = kit->sessionSamples[1].startFrame;
    require (files[0].sampleId == ids[0] && files[0].start == aStart + n / 2 && files[0].end == aStart + n,
             "a's part of slice 2");
    require (files[1].sampleId == ids[1] && files[1].start == bStart && files[1].end == bStart + n / 2,
             "b's part of slice 1, from b's own frames");

    const auto written = KitExport::writeSliceFiles (temp.dir, files, *kit);
    require (written.size() == 3, "three files");
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (written[1]));
    require (reader != nullptr && (int) reader->lengthInSamples == n / 2, "b_01.wav is the slice's length");
    juce::AudioBuffer<float> back (2, n / 2);
    reader->read (&back, 0, n / 2, 0, true, true);
    for (int frame : { 100, 4321 })
        require (std::abs (back.getSample (0, frame) - kit->buffer.getSample (0, bStart + frame)) < 1.0e-5f,
                 "b as it is, not at its -6 dB level");

    pushGroup (host, IntersectProcessor::CmdSetMemberMute, ids[0], {}, 1);
    host.runUntil ([&] { return host.ui().sampleGroups.groups[0].mutedMask == 1u; }, "a muted");
    const auto muted = KitExport::sliceFiles (spans, 2, host.ui().sampleGroups, kit->sessionSamples, true);
    require (muted.size() == 2 && muted[0].fileName == "b_01.wav" && muted[1].fileName == "b_02.wav",
             "a muted member is left out of the slices that follow the group");
}

// Slice file names: each member's own file name; a repeated name gets _2; missing members stay out.
void sliceFileNamesForMembers()
{
    std::vector<SampleData::SessionSample> samples (4);
    const char* names[] = { "kick.wav", "KICK.flac", "my song.wav", "gone.wav" };
    for (int i = 0; i < 4; ++i)
    {
        auto& s = samples[(size_t) i];
        s.sampleId = 21 + i;
        s.fileName = names[i];
        s.startFrame = i * 1000;
        s.numFrames = 1000;
    }
    samples[3].availability = SampleData::SessionSample::Availability::missing;

    SampleGroupTable groups;
    auto& group = groups.groups[0];
    for (int id : { 21, 22, 23, 24 })
        group.addMember (id);
    groups.count = 1;

    const std::vector<KitExport::SliceSpan> spans { { 4, 21, 100, 300, false, 0u } };
    const auto safe = KitExport::sliceFiles (spans, 12, groups, samples, true);
    require (safe.size() == 3, "every member but the missing one");
    require (safe[0].fileName == "kick_04.wav" && safe[1].fileName == "KICK_2_04.wav", "a repeated name gets _2");
    require (safe[2].fileName == "my_song_04.wav" && safe[2].start == 2100 && safe[2].end == 2300,
             "safe names for temp files; the member's own frames");
    const auto legal = KitExport::sliceFiles (spans, 12, groups, samples, false);
    require (legal.size() == 3 && legal[2].fileName == "my song_04.wav", "legal names for a folder you pick");
}

int main (int argc, char* argv[])
{
    const juce::ScopedJuceInitialiser_GUI juceInit;
    const juce::String group = argc > 1 ? argv[1] : "state";

    int failed = 0;
    int passed = 0;
    const auto run = [&] (const char* name, auto test)
    {
        try
        {
            test();
            ++passed;
            std::cout << "PASS " << name << '\n';
        }
        catch (const std::exception& error)
        {
            ++failed;
            std::cerr << "FAIL " << name << ": " << error.what() << '\n';
        }
    };

    if (group == "state")
    {
        run ("state round trip", stateRoundTrips);
        run ("saved-state fixtures load", fixturesLoad);
        run ("a rich kit saves the expected bytes", richKitSavesExpectedBytes);
        run ("slice field edits save the expected bytes", sliceFieldEditsSaveExpectedBytes);
        run ("slice edits on their own", sliceEditsOnTheirOwn);
        run ("slice commands save the expected bytes", sliceCommandsSaveExpectedBytes);
        run ("a damaged state changes nothing", damagedStateChangesNothing);
        run ("a missing sample keeps its slices' loops", missingSampleKeepsLoopPoints);
        run ("notes play their slices, note-off ends them", notesPlayTheirSlices);
        run ("add, remove, undo and redo samples while playing", kitEditsWhilePlaying);
        run ("group slices play their members", groupSlicesPlayTheirMembers);
        run ("group edits keep the slices right", groupEditsKeepSlicesRight);
        run ("a grouped kit saves the expected bytes", groupedKitSavesExpectedBytes);
        run ("missing members: the rest still plays", missingMembersStillPlay);
        run ("member outputs get their own voices", memberOutputsGetTheirOwnVoices);
        run ("slices on one note don't cut each other", slicesOnOneNoteDoNotCutEachOther);
        run ("the timeline hides group members", timelineHidesGroupMembers);
        run ("removing a group removes its samples", removingAGroupRemovesItsSamples);
        run ("the group mix reads the members", groupMixReadsTheMembers);
        run ("LAZY plays a group's mix", lazyChopPlaysTheGroupMix);
        run ("duplicate sample copies settings and slices", duplicateSampleCopiesSettingsAndSlices);
        run ("stems in Group mode become a group", stemsInGroupModeBecomeAGroup);
        run ("Shift+click previews a group's mix", shiftPreviewPlaysTheGroupMix);
        run ("group lengths read right", groupLengthsReadRight);
        run ("status messages clear themselves", statusMessagesClearThemselves);
        run ("SET BPM lengths read right", setBpmLengthsReadRight);
        run ("AUDIO on a group lists its members' files", groupAudioExportListsTheMembers);
        run ("a stems group knows its source", stemsGroupKnowsItsSource);
        run ("SLICES writes each slice", sliceExportWritesEachSlice);
        run ("SLICES on a group gives each member", sliceExportOfAGroupGivesEachMember);
        run ("slice file names for members", sliceFileNamesForMembers);
    }
    else if (group == "stress")
    {
        run ("restore while audio renders", restoreWhilePlaying);
        run ("save while editing", saveWhileEditing);
        run ("group edits while notes play", groupEditsWhilePlaying);
    }
    else
    {
        std::cerr << "unknown test group: " << group << " (state, stress)\n";
        return 2;
    }

    std::cout << passed << " passed, " << failed << " failed\n";
    return failed == 0 ? 0 : 1;
}
