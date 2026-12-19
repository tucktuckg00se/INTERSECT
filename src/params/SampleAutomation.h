#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>

#include "SampleParamTable.h"

/** DAW automation for each sample's settings: the parameters "Sample 1" to "Sample 16", 34 each.

    A parameter belongs to an automation number (SampleParamTable::Entry::automationNumber), never to
    "the selected sample". The engine's SampleParamTable stays the one true copy of every setting; the
    parameters mirror it:
      - the DAW moves a parameter: flagged here, applied at the start of the next audio block;
      - you turn a knob: the DAW hears it at once, as a gesture, so it can record it;
      - anything else changes a setting (undo, a load, SET BPM): the 20 Hz timer tells the DAW.

    The parameters aren't in the APVTS, so saved projects don't grow. Their ids, order and ranges are
    part of every project that automates them: never change them, only append.
*/
class SampleAutomation
{
public:
    static constexpr int kNumNumbers = SampleParamTable::kMaxAutomationNumber;
    static constexpr int kNumFields = SampleParams::kNumFields - 1;   // all but OUT, which is routing

    /** Adds the parameters to the processor, after the ones it already has. */
    explicit SampleAutomation (juce::AudioProcessor& processor);

    // ── Audio thread ──
    /** Moves what the DAW changed into the table. Returns true when a setting changed. */
    bool applyHostChanges (SampleParamTable& table) noexcept;

    /** Notes the settings that something other than the DAW changed, for tick() to report. */
    void noteEngineChanges (const SampleParamTable& table) noexcept;

    /** After an undo step replaced the table: settings the DAW moved last keep the DAW's value. */
    void keepHostValues (const SampleParamTable& before, SampleParamTable& restored) const noexcept;

    // ── Message thread ──
    /** The user set a value (in SAMPLE-tab units): tells the DAW, and opens a gesture if needed. */
    void userEdited (int number, int field, float value);

    /** Reports the engine's changes, and ends a gesture once the user is done: the mouse button is up
        and nothing has moved for a moment. Returns true when a gesture ended. */
    bool tick (juce::uint32 nowMs, bool mouseDown);

    /** Puts the DAW's not yet applied changes into a copy being saved. */
    void applyPendingTo (SampleParamTable& copy) const noexcept;

    /** Processing is suspended: the parameters take every value from a freshly restored table. */
    void adopt (const SampleParamTable& table);

    /** For tests: the parameter for a number (1 to 16) and field, or null. */
    juce::RangedAudioParameter* getParameter (int number, int field) const;

private:
    class Parameter;
    using Bits = std::array<std::atomic<uint64_t>, (size_t) kNumNumbers>;   // one bit per field

    void hostMoved (int numberIndex, int fieldIndex) noexcept;
    void endGesture();

    std::array<std::array<Parameter*, (size_t) kNumFields>, (size_t) kNumNumbers> parameters {};   // the processor owns them

    Bits fromHost {};                           // moved by the DAW, not applied yet
    std::atomic<bool> anyFromHost { false };
    Bits toHost {};                             // changed in the engine, not reported yet
    std::atomic<bool> anyToHost { false };
    std::array<std::array<std::atomic<float>, (size_t) kNumFields>, (size_t) kNumNumbers> engineValues {};   // SAMPLE-tab units, for toHost
    Bits editing {};                            // the user is on it: the DAW's values wait

    std::array<uint64_t, (size_t) kNumNumbers> hostOwned {};   // audio thread: last moved by the DAW

    // Message thread: the open gesture
    std::atomic<Parameter*> gesture { nullptr };   // atomic: a DAW may restore a project on another thread
    juce::uint32 lastEditMs = 0;
};
