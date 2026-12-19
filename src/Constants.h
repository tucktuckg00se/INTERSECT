#pragma once

constexpr int kMinSliceLengthSamples = 64;
constexpr int kMidiNoteCount = 128;
constexpr int kMaxMidiNote = kMidiNoteCount - 1;
constexpr int kDefaultRootNote = 36;
constexpr int kMaxOutputBuses = 16;
constexpr int kMaxMuteGroups = 32;

constexpr float kMinFilterCutoffHz = 20.0f;
constexpr float kMaxFilterCutoffHz = 20000.0f;

enum class RepitchMode : int
{
    Linear = 0,
    Cubic = 1,
    Sinc = 2,
};

/** TAIL: what a note does at the end of its slice. Saved as 0-2; v0.20 and earlier read End as On. */
enum class TailMode : int
{
    Off = 0,   // stops there
    On = 1,    // rings on past it while it releases
    End = 2,   // plays on to the end of its sample (its start in reverse)
};
