#pragma once

// What the processor tests share: the real IntersectProcessor driven like a host does (Host), small
// generated WAVs, and helpers that load kits, push group edits, play notes and measure what came out.

#include "PluginProcessor.h"

#include <cmath>
#include <initializer_list>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace ProcessorTest
{
constexpr double kRate = 48000.0;
constexpr int kBlock = 256;

inline void require (bool condition, const std::string& message)
{
    if (! condition)
        throw std::runtime_error (message);
}

inline juce::File writeWav (const juce::File& file, const juce::AudioBuffer<float>& buffer, int bits)
{
    file.deleteFile();
    std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (file);
    const auto options = juce::AudioFormatWriterOptions{}.withSampleRate (kRate)
                             .withNumChannels (buffer.getNumChannels()).withBitsPerSample (bits);
    auto writer = juce::WavAudioFormat().createWriterFor (stream, options);
    require (writer != nullptr, "could not write test wav");
    writer->writeFromAudioSampleBuffer (buffer, 0, buffer.getNumSamples());
    return file;
}

inline juce::File writeSine (const juce::File& file, int numFrames)
{
    juce::AudioBuffer<float> buffer (2, numFrames);
    for (int i = 0; i < numFrames; ++i)
    {
        const auto value = 0.5f * (float) std::sin (juce::MathConstants<double>::twoPi * i / 109.0);
        buffer.setSample (0, i, value);
        buffer.setSample (1, i, value);
    }

    return writeWav (file, buffer, 16);
}

// One second at each level, so the output shows which half (slice) is playing.
inline juce::File writeTwoLevels (const juce::File& file, float firstLevel, float secondLevel)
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

    return writeWav (file, buffer, 16);
}

struct TempDir
{
    // A name of its own: test programs run side by side, and one must not delete another's files.
    juce::File dir = juce::File::getSpecialLocation (juce::File::tempDirectory)
                         .getChildFile ("intersect-processor-test-" + juce::Uuid().toString());
    TempDir()  { dir.createDirectory(); }
    ~TempDir() { dir.deleteRecursively(); }
};

// A processor plus what a host does around it: prepare, render blocks, run the message thread.
struct Host
{
    // On the heap, as in a host: it's bigger than a Windows thread's whole stack (1 MB).
    const std::unique_ptr<IntersectProcessor> owned = std::make_unique<IntersectProcessor>();
    IntersectProcessor& processor = *owned;
    juce::AudioBuffer<float> buffer;
    juce::MidiBuffer midi;
    bool rendering = false;   // inside processBlock right now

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
        rendering = true;
        processor.processBlock (buffer, midi);
        rendering = false;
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

inline juce::File writeTone (const juce::File& file, int numFrames, double period, float level)
{
    juce::AudioBuffer<float> buffer (2, numFrames);
    for (int i = 0; i < numFrames; ++i)
    {
        const auto value = level * (float) std::sin (juce::MathConstants<double>::twoPi * i / period);
        buffer.setSample (0, i, value);
        buffer.setSample (1, i, value);
    }

    return writeWav (file, buffer, 24);
}

inline void pushGroup (Host& host, IntersectProcessor::CommandType type, int sampleId,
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
inline std::vector<int> loadSamples (Host& host, const std::vector<juce::File>& files)
{
    host.processor.loadFilesAsync (files, false);
    host.runUntil ([&] { return host.ui().sampleLoaded && host.ui().numSessionSamples == (int) files.size(); },
                   "the samples to load");
    std::vector<int> ids;
    for (int i = 0; i < (int) files.size(); ++i)
        ids.push_back (host.ui().sessionSamples[(size_t) i].sampleId);
    return ids;
}

inline int slicesOf (const IntersectProcessor::UiSliceSnapshot& ui, int sampleId)
{
    int count = 0;
    for (int i = 0; i < ui.numSlices; ++i)
        if (ui.slices[(size_t) i].sampleId == sampleId)
            ++count;
    return count;
}

// How much of a tone (period in frames, phase 0 at the note) a channel holds: 1 = all of it.
inline double correlation (const std::vector<float>& out, double period, int skip)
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
inline std::vector<float> playNote (Host& host, int note, int channel = 0, int blocks = 18)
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
} // namespace ProcessorTest
