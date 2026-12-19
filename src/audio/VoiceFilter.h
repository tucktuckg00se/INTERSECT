#pragma once

#include "Voice.h"
#include "../Constants.h"

#include <cmath>
#include <juce_core/juce_core.h>

// A voice's filter: drive (with its DC blocker), then one or two state-variable stages. The
// coefficients, and any move to new settings, are worked out every kCoeffUpdateInterval samples.
namespace VoiceFilter
{
constexpr int kCoeffUpdateInterval = 32;

inline void cacheSaturationConstants (Voice& v)
{
    if (v.filterDrive <= 0.0f)
    {
        v.filterDriveGain = 0.0f;
        v.satBias = v.satOffset = 0.0f;
        v.satNorm = 1.0f;
        v.dcBlockerActive = false;
        return;
    }
    const float driveNorm = juce::jlimit (0.0f, 1.0f, v.filterDrive / 100.0f);
    const float asymNorm  = juce::jlimit (0.0f, 1.0f, v.filterAsym / 100.0f);
    const float gain = 1.0f + driveNorm * 12.0f;
    const float bias = asymNorm * 0.5f;

    v.filterDriveGain = gain;
    v.satBias   = bias;
    v.satOffset = std::tanh (bias * gain);
    const float pos = std::abs (std::tanh ((1.0f + bias) * gain) - v.satOffset);
    const float neg = std::abs (std::tanh ((-1.0f + bias) * gain) - v.satOffset);
    v.satNorm   = juce::jmax (1e-6f, juce::jmax (pos, neg));
    v.dcBlockerActive = asymNorm > 0.0f;
}

inline float saturateSample (float x, const Voice& v)
{
    if (v.filterDriveGain <= 0.0f)
        return x;
    return (std::tanh ((x + v.satBias) * v.filterDriveGain) - v.satOffset) / v.satNorm;
}

inline float resonancePercentToQ (float resonancePercent)
{
    const float norm = juce::jlimit (0.0f, 1.0f, resonancePercent / 100.0f);
    constexpr float kMinQ = 0.7071f;
    constexpr float kMaxQ = 12.0f;
    return kMinQ * std::pow (kMaxQ / kMinQ, norm);
}

inline float cutoffNow (const Voice& v, float sampleRate)
{
    const float keyTrackedCutoff = v.filterCutoff * v.filterKeyTrackRatio;
    const float envLevel = v.filterEnvelope.getLevel();
    const float cutoff = keyTrackedCutoff * std::exp2f (v.filterEnvAmount * envLevel / 12.0f);
    return juce::jlimit (kMinFilterCutoffHz, sampleRate * 0.49f, cutoff);
}

/** A sounding note heads for new filter settings (v.follow.values), one step per coefficient update. */
inline void startRamp (Voice& v, int rampSamples) noexcept
{
    const auto& to = v.follow.values;
    const int updates = juce::jmax (1, rampSamples / kCoeffUpdateInterval);
    v.follow.filterUpdatesLeft = updates;
    const std::array<float, 5> from { v.filterCutoff, v.filterReso, v.filterDrive, v.filterAsym, v.filterEnvAmount };
    for (size_t i = 0; i < from.size(); ++i)
        v.follow.filterSteps[i] = (to[VoiceFollow::cutoff + i] - from[i]) / (float) updates;

    // CUT moves by equal ratios: even steps in Hz would open a low filter almost at once.
    v.follow.filterSteps[0] = std::pow (to[VoiceFollow::cutoff] / juce::jmax (1.0f, v.filterCutoff), 1.0f / (float) updates);
}

inline void advanceRamp (Voice& v) noexcept
{
    const bool last = --v.follow.filterUpdatesLeft == 0;
    const auto& to = v.follow.values;
    const auto& step = v.follow.filterSteps;
    const auto move = [&] (float& value, size_t i) { value = last ? to[VoiceFollow::cutoff + i] : value + step[i]; };
    v.filterCutoff = last ? to[VoiceFollow::cutoff] : v.filterCutoff * step[0];
    move (v.filterReso, 1);
    move (v.filterDrive, 2);
    move (v.filterAsym, 3);
    move (v.filterEnvAmount, 4);
    if (! juce::exactlyEqual (step[2], 0.0f) || ! juce::exactlyEqual (step[3], 0.0f))
        cacheSaturationConstants (v);
}

inline void process (Voice& v, float sampleRate, float& inOutL, float& inOutR)
{
    if (! v.filterEnabled)
        return;

    if (--v.filterCoeffCounter <= 0)
    {
        v.filterCoeffCounter = kCoeffUpdateInterval;
        if (v.follow.filterUpdatesLeft > 0)
            advanceRamp (v);
        const float q = resonancePercentToQ (v.filterReso);
        const float cutoff = cutoffNow (v, sampleRate);
        v.filterCoeffs = SvfFilter::computeCoeffs (cutoff, q, sampleRate);
    }

    inOutL = saturateSample (inOutL, v);
    inOutR = saturateSample (inOutR, v);

    if (v.dcBlockerActive)
    {
        float outL = inOutL - v.dcPrevInL + v.dcCoeffR * v.dcPrevOutL;
        v.dcPrevInL = inOutL;  v.dcPrevOutL = outL;  inOutL = outL;

        float outR = inOutR - v.dcPrevInR + v.dcCoeffR * v.dcPrevOutR;
        v.dcPrevInR = inOutR;  v.dcPrevOutR = outR;  inOutR = outR;
    }

    float yL = v.filterL1.process (inOutL, v.filterCoeffs, v.filterType);
    float yR = v.filterR1.process (inOutR, v.filterCoeffs, v.filterType);

    if (v.filterSlope > 0)
    {
        yL = v.filterL2.process (yL, v.filterCoeffs, v.filterType);
        yR = v.filterR2.process (yR, v.filterCoeffs, v.filterType);
    }

    inOutL = yL;
    inOutR = yR;
}
} // namespace VoiceFilter
