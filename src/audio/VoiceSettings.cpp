#include "VoiceSettings.h"
#include "VoiceFilter.h"
#include "../params/SampleParamTable.h"

#include "signalsmith-stretch.h"

namespace
{
using Values = VoiceFollow::Values;
constexpr float kRampSeconds = 0.01f;   // also the shortest: a longer audio block ramps over the whole block

// One line per followed setting, in VoiceFollow::Setting order.
constexpr std::array<uint64_t, VoiceFollow::count> kLocks {
    kLockVolume, kLockPitch, kLockCentsDetune,
    kLockFilterCutoff, kLockFilterReso, kLockFilterDrive, kLockFilterAsym, kLockFilterEnvAmount };

Values valuesOf (const Slice& s) noexcept
{
    return { s.volume, s.pitchSemitones, s.centsDetune,
             s.filterCutoff, s.filterReso, s.filterDrive, s.filterAsym, s.filterEnvAmount };
}

Values valuesOf (const VoiceStartParams& p) noexcept
{
    return { p.sampleVolume, p.samplePitch, p.sampleCentsDetune,
             p.sampleFilterCutoff, p.sampleFilterReso, p.sampleFilterDrive, p.sampleFilterAsym, p.sampleFilterEnvAmount };
}

Values valuesOf (const SampleParams& p) noexcept
{
    return { p.volumeDb, p.pitchSemitones, p.centsDetune,
             p.filterCutoffHz, p.filterReso, p.filterDrive, p.filterAsym, p.filterEnvAmount };
}

// The slice's own value where it has one, else the sample's.
Values resolve (const VoiceFollow& follow, const Values& sample) noexcept
{
    Values out {};
    for (size_t i = 0; i < out.size(); ++i)
        out[i] = (follow.sliceLocks & kLocks[i]) != 0 ? follow.sliceValues[i] : sample[i];
    return out;
}

float dbToGain (float dB) noexcept
{
    if (dB <= -100.0f) return 0.0f;
    return std::pow (10.0f, dB / 20.0f);
}

bool differs (const Values& a, const Values& b, VoiceFollow::Setting setting) noexcept
{
    return ! juce::exactlyEqual (a[setting], b[setting]);
}
} // namespace

VoiceStartParams VoiceSettings::startParams (const SampleParams& sampleLevel, int rootNote, int note,
                                             float velocity, float dawBpm)
{
    VoiceStartParams params;
    params.note = note;
    params.velocity = velocity;
    params.sampleBpm = sampleLevel.bpm;
    params.samplePitch = sampleLevel.pitchSemitones;
    params.sampleAlgorithm = sampleLevel.algorithm;
    params.sampleRepitchMode = sampleLevel.repitchMode;
    params.sampleAttackSec = sampleLevel.attackSec;
    params.sampleDecaySec = sampleLevel.decaySec;
    params.sampleSustain = sampleLevel.sustain;
    params.sampleReleaseSec = sampleLevel.releaseSec;
    params.sampleMuteGroup = sampleLevel.muteGroup;
    params.sampleStretch = sampleLevel.stretchEnabled;
    params.dawBpm = dawBpm;
    params.sampleTonality = sampleLevel.tonalityHz;
    params.sampleFormant = sampleLevel.formantSemitones;
    params.sampleFormantComp = sampleLevel.formantComp;
    params.sampleGrainMode = sampleLevel.grainMode;
    params.sampleVolume = sampleLevel.volumeDb;
    params.sampleTailMode = sampleLevel.tailMode;
    params.sampleReverse = sampleLevel.reverse;
    params.sampleLoopMode = sampleLevel.loopMode;
    params.sampleOneShot = sampleLevel.oneShot;
    params.sampleCentsDetune = sampleLevel.centsDetune;
    params.sampleFilterEnabled = sampleLevel.filterEnabled;
    params.sampleFilterType = sampleLevel.filterType;
    params.sampleFilterSlope = sampleLevel.filterSlope;
    params.sampleFilterCutoff = sampleLevel.filterCutoffHz;
    params.sampleFilterReso = sampleLevel.filterReso;
    params.sampleFilterDrive = sampleLevel.filterDrive;
    params.sampleFilterAsym = sampleLevel.filterAsym;
    params.sampleFilterKeyTrack = sampleLevel.filterKeyTrack;
    params.sampleFilterEnvAttackSec = sampleLevel.filterEnvAttackSec;
    params.sampleFilterEnvDecaySec = sampleLevel.filterEnvDecaySec;
    params.sampleFilterEnvSustain = sampleLevel.filterEnvSustain;
    params.sampleFilterEnvReleaseSec = sampleLevel.filterEnvReleaseSec;
    params.sampleFilterEnvAmount = sampleLevel.filterEnvAmount;
    params.sampleCrossfadePct = sampleLevel.crossfadePct;
    params.sampleOutputBus = sampleLevel.outputBus;
    params.rootNote = rootNote;
    return params;
}

void VoiceSettings::startFollowing (Voice& v, const Slice& slice, const VoiceStartParams& params)
{
    v.follow = {};
    v.follow.sampleId = slice.sampleId;
    v.follow.sliceLocks = slice.lockMask;
    v.follow.sliceValues = valuesOf (slice);
    const auto& values = v.follow.values = resolve (v.follow, valuesOf (params));

    v.volume = dbToGain (values[VoiceFollow::gainDb]);
    v.filterCutoff    = values[VoiceFollow::cutoff];
    v.filterReso      = values[VoiceFollow::reso];
    v.filterDrive     = values[VoiceFollow::drive];
    v.filterAsym      = values[VoiceFollow::asym];
    v.filterEnvAmount = values[VoiceFollow::envAmount];
    VoiceFilter::cacheSaturationConstants (v);
}

float VoiceSettings::notePitch (const Voice& v) noexcept
{
    const float pitch = v.follow.values[VoiceFollow::pitch] + v.follow.values[VoiceFollow::tune] / 100.0f;
    return pitch + v.follow.keyTranspose;
}

void VoiceSettings::follow (Voice& v, const SampleParams& sampleLevel, int rampSamples) noexcept
{
    const auto wanted = resolve (v.follow, valuesOf (sampleLevel));
    const auto before = v.follow.values;
    if (wanted == before)
        return;
    v.follow.values = wanted;

    if (differs (wanted, before, VoiceFollow::gainDb))
        v.follow.gain.start (v.volume, dbToGain (wanted[VoiceFollow::gainDb]), rampSamples);

    // Repitch with STRETCH on takes its speed from the tempo, so PITCH and TUNE do nothing there.
    if (! v.follow.tempoSetsSpeed
        && (differs (wanted, before, VoiceFollow::pitch) || differs (wanted, before, VoiceFollow::tune)))
    {
        const float semitones = notePitch (v);
        if (v.stretchActive)
        {
            v.stretchPitchSemis = semitones;   // the engine crossfades between its own blocks
            v.stretcher->setTransposeSemitones (semitones, v.follow.tonalityLimit);
        }
        else if (v.bungeeActive)
            v.bungeePitch = std::pow (2.0, (double) semitones / 12.0);
        else
            v.follow.speed.start (v.speed, (double) std::pow (2.0f, semitones / 12.0f), rampSamples);
    }

    if (v.filterEnabled)
        VoiceFilter::startRamp (v, rampSamples);
}

void VoicePool::followSampleParams (const SampleParamTable& table, int blockSamples) noexcept
{
    const int rampSamples = juce::jmax (1, blockSamples, (int) (kRampSeconds * (float) sampleRate));
    for (auto& v : voices)
        if (v.active && v.follow.sampleId >= 0)
            if (const auto* params = table.find (v.follow.sampleId))
                VoiceSettings::follow (v, *params, rampSamples);
}
