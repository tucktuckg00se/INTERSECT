#include "SampleToolTests.h"
#include "ProcessorTestHost.h"
#include "audio/Slice.h"
#include "ui/SampleTools.h"

using namespace ProcessorTest;
using P = IntersectProcessor;

namespace
{
constexpr double kToneA = 109.0;   // periods in frames, so each sample is told apart by its tone
constexpr double kToneB = 61.0;
constexpr const char* kAlgorithms[] = { "Repitch", "Signalsmith", "Bungee" };
constexpr float kTailOff = (float) TailMode::Off, kTailOn = (float) TailMode::On, kTailEnd = (float) TailMode::End;

// How loud a tone is between two frames, whatever its phase: about its amplitude.
double toneLevel (const std::vector<float>& out, double period, int from, int to)
{
    double s = 0.0, c = 0.0;
    for (int i = from; i < to; ++i)
    {
        const double angle = juce::MathConstants<double>::twoPi * i / period;
        s += out[(size_t) i] * std::sin (angle);
        c += out[(size_t) i] * std::cos (angle);
    }
    return 2.0 * std::sqrt (s * s + c * c) / (to - from);
}

std::string levelText (double level) { return " (level " + std::to_string (level) + ")"; }

void setSample (Host& host, int sampleId, int field, float value)
{
    host.push (P::CmdSetSampleParam, sampleId, field, value);
}

// The processor's timer makes the engines a kit needs (StretchEngines) soon after ALGO changes.
void setAlgorithm (Host& host, int sampleId, int algorithm)
{
    setSample (host, sampleId, P::FieldAlgorithm, (float) algorithm);
    host.renderBlock();
    juce::MessageManager::getInstance()->runDispatchLoopUntil (120);
}

void setSlice (Host& host, int slice, int field, float value)
{
    host.setSliceParam (slice, field, value);
}

// One file: `half` frames of the first tone, then `half` frames of the second.
juce::File writeTwoTones (const juce::File& file, int half)
{
    juce::AudioBuffer<float> buffer (2, half * 2);
    for (int i = 0; i < half * 2; ++i)
        for (int ch = 0; ch < 2; ++ch)
            buffer.setSample (ch, i, 0.4f * (float) std::sin (juce::MathConstants<double>::twoPi * i / (i < half ? kToneA : kToneB)));
    return writeWav (file, buffer, 24);
}

// Turns on outputs 2 to `count`, as a DAW does.
void enableOutputs (Host& host, int count)
{
    host.processor.releaseResources();
    auto layout = host.processor.getBusesLayout();
    for (int bus = 1; bus < count; ++bus)
        layout.outputBuses.set (bus, juce::AudioChannelSet::stereo());
    require (host.processor.setBusesLayout (layout), "could not enable the outputs");
    host.processor.prepareToPlay (kRate, kBlock);
    host.buffer.setSize (host.processor.getTotalNumOutputChannels(), kBlock);
}

double outputLevel (Host& host, int note, int output, double tone)
{
    const auto out = playNote (host, note, output * 2);
    return toneLevel (out, tone, 1000, (int) out.size());
}

int addSlice (Host& host, int start, int end)
{
    const int index = host.ui().numSlices;
    host.push (P::CmdCreateSlice, start, end);
    host.runUntil ([&] { return host.ui().numSlices == index + 1; }, "the slice");
    return host.ui().slices[(size_t) index].midiNote;
}
}

// TAIL lets a note ring on past its slice, but only to the end of its own sample: the samples of a
// kit sit next to each other in one buffer, and the tail used to run on into the next one.
void SampleToolTests::tailsStayInTheirSample()
{
    TempDir temp;
    const int n = (int) kRate / 2;
    const auto a = writeTone (temp.dir.getChildFile ("a.wav"), n, kToneA, 0.4f);
    const auto b = writeTone (temp.dir.getChildFile ("b.wav"), n, kToneB, 0.4f);

    for (int algorithm = 0; algorithm < 3; ++algorithm)
    {
        Host host;
        const auto ids = loadSamples (host, { a, b });
        const int note = addSlice (host, n / 2, n);
        setAlgorithm (host, ids[0], algorithm);
        setSample (host, ids[0], P::FieldReleaseTail, kTailOn);
        setSample (host, ids[0], P::FieldRelease, 1000.0f);

        const auto out = playNote (host, note, 0, 130);
        const double own = toneLevel (out, kToneA, 2000, n / 2 - 4000);
        const double next = toneLevel (out, kToneB, n / 2 + 4000, n / 2 + 12000);
        require (own > 0.3, std::string (kAlgorithms[algorithm]) + ": the slice plays" + levelText (own));
        require (next < 0.01, std::string (kAlgorithms[algorithm]) + ": the tail stops at its sample's end" + levelText (next));
    }
}

// A tail that reaches the end of its sample has nothing left to play: it must not start over from
// the slice's end.
void SampleToolTests::tailsEndOnce()
{
    TempDir temp;
    const int n = (int) kRate / 2;
    const int tail = 2400;
    const auto a = writeTone (temp.dir.getChildFile ("a.wav"), n, kToneA, 0.4f);

    for (int algorithm = 0; algorithm < 3; ++algorithm)
    {
        Host host;
        const auto ids = loadSamples (host, { a });
        const int note = addSlice (host, n / 2, n - tail);
        setAlgorithm (host, ids[0], algorithm);
        setSample (host, ids[0], P::FieldReleaseTail, kTailOn);
        setSample (host, ids[0], P::FieldRelease, 1000.0f);

        const auto out = playNote (host, note, 0, 130);
        const double after = toneLevel (out, kToneA, n / 2 + 4000, n / 2 + 12000);
        require (after < 0.02, std::string (kAlgorithms[algorithm]) + ": the tail plays once" + levelText (after));
    }
}

// FADE reads the audio outside the loop to blend its seam: before the loop going forward, after it
// in reverse, both for ping-pong. At a sample's edge that used to be the neighbouring sample.
void SampleToolTests::fadesStayInTheirSample()
{
    TempDir temp;
    const int n = (int) kRate / 8;
    const auto silent = writeTone (temp.dir.getChildFile ("silent.wav"), n, kToneA, 0.0f);
    const auto loud = writeTone (temp.dir.getChildFile ("loud.wav"), n, kToneB, 0.4f);

    struct Case { const char* name; bool silentFirst; float loop, reverse; };
    for (const auto& c : { Case { "forward loop", false, 1.0f, 0.0f }, Case { "reverse loop", true, 1.0f, 1.0f } })
    {
        for (int algorithm = 0; algorithm < 3; ++algorithm)
        {
            Host host;
            const auto ids = loadSamples (host, c.silentFirst ? std::vector<juce::File> { silent, loud }
                                                              : std::vector<juce::File> { loud, silent });
            const int slot = c.silentFirst ? 0 : 1;
            const int note = addSlice (host, n * slot, n * (slot + 1));
            setAlgorithm (host, ids[(size_t) slot], algorithm);
            setSample (host, ids[(size_t) slot], P::FieldLoop, c.loop);
            setSample (host, ids[(size_t) slot], P::FieldReverse, c.reverse);
            setSample (host, ids[(size_t) slot], P::FieldCrossfade, 50.0f);

            const auto out = playNote (host, note, 0, 100);
            const double neighbour = toneLevel (out, kToneB, 0, (int) out.size());
            require (neighbour < 0.005, std::string (c.name) + ", " + kAlgorithms[algorithm]
                                            + ": the fade stays in its sample" + levelText (neighbour));
        }
    }
}

// The rule the engine and the waveform share (audio/Slice.h), on a slice 300-500 of a sample 100-900.
void SampleToolTests::playBounds()
{
    const auto check = [] (const PlayBounds& b, int start, int end, int loopStart, int loopEnd, const char* what)
    {
        require (b.start == start && b.end == end && b.loopStart == loopStart && b.loopEnd == loopEnd,
                 std::string (what) + ": " + std::to_string (b.start) + "-" + std::to_string (b.end)
                     + ", loop " + std::to_string (b.loopStart) + "-" + std::to_string (b.loopEnd));
    };
    const auto resolve = [] (TailMode tail, bool reverse, int loopStart, int loopLength)
    {
        return resolvePlayBounds (300, 500, 100, 900, (int) tail, reverse, loopStart, loopLength);
    };

    check (resolve (TailMode::Off, false, 0, 0), 300, 500, 300, 500, "a slice plays and loops itself");
    check (resolve (TailMode::Off, true, 0, 0), 300, 500, 300, 500, "also in reverse");
    check (resolve (TailMode::On, false, 0, 0), 300, 500, 300, 500, "TAIL ON only matters in the release");
    check (resolve (TailMode::Off, false, 50, 100), 300, 500, 350, 450, "its own loop");
    check (resolve (TailMode::Off, false, 999, 999), 300, 500, 499, 500, "its own loop stays inside the slice");
    check (resolve (TailMode::End, false, 0, 0), 300, 900, 300, 900, "TAIL END runs on to the sample's end");
    check (resolve (TailMode::End, true, 0, 0), 100, 500, 100, 500, "and back to its start in reverse");
    check (resolve (TailMode::End, false, 50, 0), 300, 900, 350, 900, "a loop start of its own");
    check (resolve (TailMode::End, false, 0, 100), 300, 900, 300, 400, "a loop length of its own wins");
    check (resolve (TailMode::End, true, 0, 100), 100, 500, 300, 400, "in reverse too");
}

// TAIL on END plays on to the end of the slice's own sample, or back to its start in reverse.
void SampleToolTests::tailEndRunsOn()
{
    TempDir temp;
    const int half = (int) kRate / 4;
    const auto two = writeTwoTones (temp.dir.getChildFile ("two.wav"), half);
    const auto next = writeTone (temp.dir.getChildFile ("next.wav"), half * 2, 37.0, 0.4f);

    for (int algorithm = 0; algorithm < 3; ++algorithm)
    {
        const auto what = [algorithm] (const char* text, double level) { return std::string (kAlgorithms[algorithm]) + ": " + text + levelText (level); };
        for (const bool reverse : { false, true })
        {
            // Between two other samples, so running past either edge is heard.
            Host host;
            const auto ids = loadSamples (host, { next, two, next });
            const int first = half * 2;   // where the two-tone sample starts in the kit
            const int note = reverse ? addSlice (host, first + half * 3 / 2, first + half * 2)
                                     : addSlice (host, first, first + half / 2);
            setAlgorithm (host, ids[1], algorithm);
            setSample (host, ids[1], P::FieldReverse, reverse ? 1.0f : 0.0f);
            const double near = reverse ? kToneB : kToneA, far = reverse ? kToneA : kToneB;
            const int blocks = half * 3 / kBlock;

            auto out = playNote (host, note, 0, blocks);
            double level = toneLevel (out, far, half + 3000, half * 2 - 3000);
            require (level < 0.01, what (reverse ? "reverse, OFF: the note stops at its slice" : "OFF: the note stops at its slice", level));

            setSample (host, ids[1], P::FieldReleaseTail, kTailEnd);
            out = playNote (host, note, 0, blocks);
            level = toneLevel (out, near, 2000, half - 3000);
            require (level > 0.3, what (reverse ? "reverse: it starts at its slice" : "it starts at its slice", level));
            level = toneLevel (out, far, half + 3000, half * 2 - 3000);
            require (level > 0.3, what (reverse ? "reverse: it runs on to the sample's start" : "it runs on to the sample's end", level));
            level = toneLevel (out, 37.0, half * 2, (int) out.size());
            require (level < 0.01, what (reverse ? "reverse: and stops there" : "and stops there", level));
            require (host.ui().slices[0].endSample - host.ui().slices[0].startSample == half / 2, "the slice keeps its edges");
        }
    }
}

void SampleToolTests::tailEndLoops()
{
    TempDir temp;
    const int half = (int) kRate / 8;
    const auto two = writeTwoTones (temp.dir.getChildFile ("two.wav"), half);

    for (int algorithm = 0; algorithm < 3; ++algorithm)
    {
        Host host;
        const auto ids = loadSamples (host, { two });
        const int note = addSlice (host, half / 2, half * 3 / 4);
        setAlgorithm (host, ids[0], algorithm);
        setSample (host, ids[0], P::FieldLoop, 1.0f);
        setSample (host, ids[0], P::FieldReleaseTail, kTailEnd);

        // One lap: half a half of tone A, then the whole second half.
        const int lap = half * 3 / 2;
        const int blocks = lap * 2 / kBlock;
        auto out = playNote (host, note, 0, blocks);
        const double later = toneLevel (out, kToneB, lap + half / 2 + 1500, (int) out.size() - 1500);
        require (later > 0.25, std::string (kAlgorithms[algorithm]) + ": the loop runs to the sample's end, twice" + levelText (later));

        setSlice (host, 0, P::FieldLoopLength, (float) (half / 8));
        out = playNote (host, note, 0, blocks);
        const double beyond = toneLevel (out, kToneB, 3000, (int) out.size());
        require (beyond < 0.02, std::string (kAlgorithms[algorithm]) + ": a loop length of its own wins" + levelText (beyond));
    }
}

// One slice can have its own TAIL, on top of its sample's.
void SampleToolTests::tailEndPerSlice()
{
    TempDir temp;
    const int half = (int) kRate / 4;
    const auto two = writeTwoTones (temp.dir.getChildFile ("two.wav"), half);

    Host host;
    const auto ids = loadSamples (host, { two });
    const int first = addSlice (host, 0, half / 2), second = addSlice (host, half / 4, half / 2);
    const auto runsOn = [&] (int note)
    {
        const auto out = playNote (host, note, 0, half * 3 / kBlock);
        return toneLevel (out, kToneB, half + 3000, half * 3 / 2) > 0.3;
    };
    const auto locked = [&] { host.renderBlock(); return (host.ui().slices[0].lockMask & kLockReleaseTail) != 0; };

    setSlice (host, 0, P::FieldReleaseTail, kTailEnd);
    require (runsOn (first) && ! runsOn (second) && locked(), "END on one slice leaves the others alone");

    setSample (host, ids[0], P::FieldReleaseTail, kTailEnd);
    setSlice (host, 0, P::FieldReleaseTail, kTailOff);
    require (! runsOn (first) && runsOn (second) && locked(), "a slice can opt out of the sample's END");

    setSlice (host, 0, P::FieldReleaseTail, kTailEnd);
    require (runsOn (first) && ! locked(), "the sample's own value clears the slice's");

    setSlice (host, 0, P::FieldReleaseTail, 99.0f);
    require (! locked(), "values past END are clamped");
}

void SampleToolTests::sampleOutCoversItsSlices()
{
    TempDir temp;
    const int n = (int) kRate;
    const auto a = writeTone (temp.dir.getChildFile ("a.wav"), n, kToneA, 0.4f);

    Host host;
    enableOutputs (host, 3);
    const auto ids = loadSamples (host, { a });
    const int first = addSlice (host, 0, n / 2);
    const int second = addSlice (host, n / 2, n);

    setSample (host, ids[0], P::FieldOutputBus, 1.0f);
    for (const int note : { first, second })
        require (outputLevel (host, note, 1, kToneA) > 0.3 && outputLevel (host, note, 0, kToneA) < 0.001,
                 "every slice plays on the sample's output");

    setSlice (host, 0, P::FieldOutputBus, 2.0f);
    require (outputLevel (host, first, 2, kToneA) > 0.3 && outputLevel (host, first, 1, kToneA) < 0.001,
             "a slice with its own OUT keeps it");
    require (outputLevel (host, second, 1, kToneA) > 0.3, "the others stay on the sample's");

    setSlice (host, 0, P::FieldOutputBus, 0.0f);
    require (outputLevel (host, first, 0, kToneA) > 0.3, "a slice can go back to output 1 on its own");

    setSlice (host, 0, P::FieldOutputBus, 1.0f);
    host.renderBlock();
    require ((host.ui().slices[0].lockMask & kLockOutputBus) == 0, "the sample's own value clears the slice's");
}

void SampleToolTests::groupFollowsTheSampleOut()
{
    TempDir temp;
    const int n = (int) kRate;
    const auto a = writeTone (temp.dir.getChildFile ("a.wav"), n, kToneA, 0.4f);
    const auto b = writeTone (temp.dir.getChildFile ("b.wav"), n, kToneB, 0.4f);

    Host host;
    enableOutputs (host, 3);
    const auto ids = loadSamples (host, { a, b });
    const int note = addSlice (host, 0, n);
    pushGroup (host, P::CmdGroupCreate, ids[0], { ids[1] });
    host.runUntil ([&] { return host.ui().sampleGroups.count == 1; }, "the group");

    setSample (host, ids[0], P::FieldOutputBus, 1.0f);
    require (outputLevel (host, note, 1, kToneA) > 0.3 && outputLevel (host, note, 1, kToneB) > 0.3
                 && outputLevel (host, note, 0, kToneA) < 0.001, "both members follow the group's OUT");

    pushGroup (host, P::CmdSetMemberOutput, ids[1], {}, 2);
    require (outputLevel (host, note, 1, kToneA) > 0.3 && outputLevel (host, note, 2, kToneB) > 0.3
                 && outputLevel (host, note, 1, kToneB) < 0.01, "a member with its own output keeps it");
}

void SampleToolTests::sliceWholeSampleAddsOne()
{
    TempDir temp;
    const int n = (int) kRate / 2;
    const auto a = writeTone (temp.dir.getChildFile ("a.wav"), n, kToneA, 0.4f);
    const auto b = writeTone (temp.dir.getChildFile ("b.wav"), n, kToneB, 0.4f);

    Host host;
    const auto ids = loadSamples (host, { a, b });
    host.push (P::CmdSetRootNote, 0);   // room for 128 notes
    addSlice (host, n, n + n / 2);

    SampleTools::sliceWholeSample (host.processor, ids[1]);
    host.runUntil ([&] { return host.ui().numSlices == 2; }, "the whole-sample slice");
    const auto& added = host.ui().slices[1];
    require (added.sampleId == ids[1] && added.startSample == n && added.endSample == n * 2, "it covers its own sample");
    require (host.ui().selectedSlice == 1, "it is selected");
    require (host.ui().slices[0].endSample == n + n / 2, "the other slice stays");

    host.push (P::CmdSelectSlice, 0);
    host.runUntil ([&] { return host.ui().selectedSlice == 0; }, "the first slice");
    SampleTools::sliceWholeSample (host.processor, ids[1]);
    host.runUntil ([&] { return host.ui().selectedSlice == 1; }, "the existing slice");
    require (host.ui().numSlices == 2, "a second one isn't added");

    for (int i = host.ui().numSlices; i < SliceManager::kMaxSlices; ++i)
    {
        host.push (P::CmdCreateSlice, i * 10, i * 10 + 200);
        host.renderBlock();
    }
    host.runUntil ([&] { return host.ui().numSlices == SliceManager::kMaxSlices; }, "a full kit");
    SampleTools::sliceWholeSample (host.processor, ids[0]);
    host.runUntil ([&] { return host.ui().hasStatusMessage; }, "the message");
    require (host.ui().statusMessage.toString().contains ("128"), "a full kit says why nothing was added");
}

void SampleToolTests::outAndTailAreSaved()
{
    TempDir temp;
    const auto a = writeTone (temp.dir.getChildFile ("a.wav"), (int) kRate, kToneA, 0.4f);

    Host host;
    const auto ids = loadSamples (host, { a });
    const auto params = [&ids] (const Host& h) { return h.ui().sampleParamsFor (ids[0]); };
    addSlice (host, 0, 5000);
    addSlice (host, 5000, 10000);

    setSample (host, ids[0], P::FieldOutputBus, 99.0f);
    host.renderBlock();
    require (params (host).outputBus == kMaxOutputBuses - 1, "OUT is clamped to the last output");
    setSample (host, ids[0], P::FieldOutputBus, 4.0f);
    setSample (host, ids[0], P::FieldReleaseTail, kTailOn);
    setSlice (host, 1, P::FieldReleaseTail, kTailEnd);
    host.renderBlock();

    const auto check = [&] (const Host& h, const char* what)
    {
        const auto& slices = h.ui().slices;
        require (params (h).outputBus == 4 && params (h).tailMode == (int) TailMode::On, std::string (what) + ": the sample's OUT and TAIL");
        require (slices[1].tailMode == (int) TailMode::End && (slices[1].lockMask & kLockReleaseTail) != 0
                     && (slices[0].lockMask & kLockReleaseTail) == 0, std::string (what) + ": one slice's own TAIL");
    };
    check (host, "before saving");

    Host other;
    other.restore (host.save());
    other.runUntil ([&] { return other.ui().sampleLoaded && other.ui().numSlices == 2; }, "the restored kit");
    check (other, "restored");
}

// A drag moves the slice live, so a second undo snapshot taken before the mouse is released would hold the
// moved slice, and the first undo would do nothing.
void SampleToolTests::slowMoveIsOneUndoStep()
{
    TempDir temp;
    Host host;
    host.loadKit (writeTone (temp.dir.getChildFile ("a.wav"), (int) kRate * 2, kToneA, 0.4f), 4);
    auto& p = host.processor;
    const int start = host.ui().slices[1].startSample, end = host.ui().slices[1].endSample;

    // What WaveformView does for a drag, here for one second.
    const int blocks = (int) kRate / kBlock;
    p.liveDragBoundsStart.store (start);
    p.liveDragBoundsEnd.store (end);
    p.liveDragOwner.store (1);
    p.liveDragSliceIdx.store (1);
    host.push (P::CmdBeginGesture);
    for (int i = 1; i <= blocks; ++i)
    {
        p.liveDragBoundsStart.store (start + i * 10);
        p.liveDragBoundsEnd.store (end + i * 10);
        host.renderBlock();
    }
    const int moved = start + blocks * 10;
    P::Command cmd;
    cmd.type = P::CmdSetSliceBounds;
    cmd.intParam1 = 1;
    cmd.intParam2 = moved;
    cmd.positions[0] = end + blocks * 10;
    cmd.numPositions = 1;
    p.pushCommand (cmd);
    p.liveDragSliceIdx.store (-1);
    p.liveDragOwner.store (0);
    for (int i = 0; i < 4; ++i)
        host.renderBlock();
    require (host.ui().slices[1].startSample == moved, "the slice is where it was dropped");

    host.push (P::CmdUndo);
    for (int i = 0; i < 4; ++i)
        host.renderBlock();
    require (host.ui().slices[1].startSample == start && host.ui().slices[1].endSample == end, "one undo puts it back");
}
