#pragma once

#include "VoicePool.h"

struct SampleParams;

// What a note takes from its sample and its slice. Most settings are read once, when the note starts
// (VoicePool::startVoice). GAIN, PITCH, TUNE and the filter's CUT, RESO, DRIVE, ASYM and AMT keep
// following the sample while the note sounds (VoicePool::followSampleParams), unless the slice has its
// own value. Both use the rules in this file, so they can't drift apart.
namespace VoiceSettings
{
/** A sample's settings for starting a note. */
VoiceStartParams startParams (const SampleParams& sampleLevel, int rootNote, int note, float velocity, float dawBpm);

/** Note-on: sets the voice's gain and filter values, and what it follows from here on. */
void startFollowing (Voice& voice, const Slice& slice, const VoiceStartParams& params);

/** The note's pitch in semitones: PITCH, TUNE and, when the note range counts, its key. */
float notePitch (const Voice& voice) noexcept;

/** Moves a sounding voice to its sample's current settings, over `rampSamples` so nothing clicks. */
void follow (Voice& voice, const SampleParams& sampleLevel, int rampSamples) noexcept;

/** The voice's gain for the next sample. */
inline float nextGain (Voice& v) noexcept
{
    auto& ramp = v.follow.gain;
    if (ramp.left > 0)
        v.volume = --ramp.left == 0 ? ramp.target : v.volume + ramp.step;
    return v.volume;
}

/** A Repitch voice's speed for the next sample. */
inline double nextSpeed (Voice& v) noexcept
{
    auto& ramp = v.follow.speed;
    if (ramp.left > 0)
        v.speed = --ramp.left == 0 ? ramp.target : v.speed + ramp.step;
    return v.speed;
}
} // namespace VoiceSettings
