#pragma once

// Helpers shared by the files that implement IntersectProcessor (PluginProcessor.cpp,
// ProcessorCommands.cpp, ProcessorHandOffs.cpp). Not part of the processor's interface.

#include "Constants.h"
#include "audio/SampleData.h"
#include "audio/VoicePool.h"
#include "params/SampleParams.h"

namespace ProcessorInternal
{
constexpr int kMidiEditMinSliceLength = kMinSliceLengthSamples;

/** A session sample's file for a reload, with its path exactly as saved: a missing sample from another
    system (one below C: on Linux, say) isn't a path here, and juce::File would put it below the
    current folder. */
inline juce::File keptFile (const juce::String& path)
{
    return juce::File::createFileWithoutCheckingPath (path);
}

inline PreviewStretchParams makePreviewStretchParams (const SampleParams& sampleLevel,
                                               float dawBpm,
                                               double sampleRate,
                                               const SampleData* sample)
{
    PreviewStretchParams params;
    params.stretchEnabled = sampleLevel.stretchEnabled;
    params.algorithm = sampleLevel.algorithm;
    params.repitchMode = sampleLevel.repitchMode;
    params.bpm = sampleLevel.bpm;
    params.pitch = sampleLevel.pitchSemitones;
    params.dawBpm = dawBpm;
    params.tonality = sampleLevel.tonalityHz;
    params.formant = sampleLevel.formantSemitones;
    params.formantComp = sampleLevel.formantComp;
    params.grainMode = sampleLevel.grainMode;
    params.sampleRate = sampleRate;
    params.sample = sample;
    return params;
}
}
