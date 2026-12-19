#include "SampleAutomation.h"

namespace
{
using F = ParamFieldIds;

// What the DAW lists for each sample, in this order. Append only: ids, order and ranges are saved in
// DAW projects.
struct FieldInfo
{
    int field;
    const char* id;
    const char* name;
    const char* unit;
    float centre;          // the value at half travel; 0 = even spacing
    const char* choices;   // names separated by '|'; null for a number
};

constexpr std::array<FieldInfo, (size_t) SampleAutomation::kNumFields> kFields {{
    // TIME/PITCH
    { F::FieldBpm,              "bpm",           "BPM",             "BPM", 0.0f,    nullptr },
    { F::FieldPitch,            "pitch",         "Pitch",           "st",  0.0f,    nullptr },
    { F::FieldCentsDetune,      "tune",          "Tune",            "ct",  0.0f,    nullptr },
    { F::FieldStretchEnabled,   "stretch",       "Stretch",         "",    0.0f,    "Off|On" },
    { F::FieldAlgorithm,        "algorithm",     "Algorithm",       "",    0.0f,    "Repitch|Signalsmith|Bungee" },
    { F::FieldRepitchMode,      "repitchMode",   "Repitch Mode",    "",    0.0f,    "Linear|Cubic|Sinc" },
    { F::FieldTonality,         "tonality",      "Tonality",        "Hz",  0.0f,    nullptr },
    { F::FieldFormant,          "formant",       "Formant",         "st",  0.0f,    nullptr },
    { F::FieldFormantComp,      "formantComp",   "Formant Comp",    "",    0.0f,    "Off|On" },
    { F::FieldGrainMode,        "grain",         "Grain",           "",    0.0f,    "Fast|Normal|Smooth" },
    // FILTER
    { F::FieldFilterEnabled,    "filter",        "Filter",          "",    0.0f,    "Off|On" },
    { F::FieldFilterType,       "filterType",    "Filter Type",     "",    0.0f,    "LP|HP|BP|NT" },
    { F::FieldFilterSlope,      "filterSlope",   "Filter Slope",    "",    0.0f,    "12 dB|24 dB" },
    { F::FieldFilterCutoff,     "filterCutoff",  "Filter Cutoff",   "Hz",  1000.0f, nullptr },
    { F::FieldFilterReso,       "filterReso",    "Filter Reso",     "%",   0.0f,    nullptr },
    { F::FieldFilterDrive,      "filterDrive",   "Filter Drive",    "%",   0.0f,    nullptr },
    { F::FieldFilterAsym,       "filterAsym",    "Filter Asym",     "%",   0.0f,    nullptr },
    { F::FieldFilterKeyTrack,   "filterKey",     "Filter Key",      "%",   0.0f,    nullptr },
    { F::FieldFilterEnvAmount,  "filterAmount",  "Filter Amount",   "st",  0.0f,    nullptr },
    { F::FieldFilterEnvAttack,  "filterAttack",  "Filter Attack",   "ms",  1000.0f, nullptr },
    { F::FieldFilterEnvDecay,   "filterDecay",   "Filter Decay",    "ms",  1000.0f, nullptr },
    { F::FieldFilterEnvSustain, "filterSustain", "Filter Sustain",  "%",   0.0f,    nullptr },
    { F::FieldFilterEnvRelease, "filterRelease", "Filter Release",  "ms",  1000.0f, nullptr },
    // AMP
    { F::FieldAttack,           "attack",        "Attack",          "ms",  100.0f,  nullptr },
    { F::FieldDecay,            "decay",         "Decay",           "ms",  500.0f,  nullptr },
    { F::FieldSustain,          "sustain",       "Sustain",         "%",   0.0f,    nullptr },
    { F::FieldRelease,          "release",       "Release",         "ms",  500.0f,  nullptr },
    { F::FieldReleaseTail,      "tail",          "Tail",            "",    0.0f,    "Off|On|End" },
    { F::FieldVolume,           "gain",          "Gain",            "dB",  -12.0f,  nullptr },
    // PLAYBACK
    { F::FieldReverse,          "reverse",       "Reverse",         "",    0.0f,    "Off|On" },
    { F::FieldLoop,             "loop",          "Loop",            "",    0.0f,    "Off|Loop|Ping-Pong" },
    { F::FieldOneShot,          "oneShot",       "One Shot",        "",    0.0f,    "Off|On" },
    { F::FieldCrossfade,        "fade",          "Fade",            "%",   0.0f,    nullptr },
    { F::FieldMuteGroup,        "muteGroup",     "Mute Group",      "",    0.0f,    nullptr },
}};

constexpr float kSameValue = 1.0e-5f;             // of the parameter's travel: rounding, not a change
constexpr juce::uint32 kGestureIdleMs = 150;      // long enough for the DAW's own echo of the last value

int indexOfField (int field) noexcept
{
    for (size_t i = 0; i < kFields.size(); ++i)
        if (kFields[i].field == field)
            return (int) i;
    return -1;
}

constexpr uint64_t bitOf (int fieldIndex) noexcept { return 1ull << fieldIndex; }
static_assert (SampleAutomation::kNumFields <= 64);
} // namespace

class SampleAutomation::Parameter final : public juce::RangedAudioParameter
{
public:
    Parameter (SampleAutomation& ownerToUse, int numberIndexToUse, int fieldIndexToUse)
        // Version hint 2: Logic keeps the order of the parameters older versions had.
        : juce::RangedAudioParameter (juce::ParameterID { "sample" + juce::String (numberIndexToUse + 1) + "_" + kFields[(size_t) fieldIndexToUse].id, 2 },
                                      "Sample " + juce::String (numberIndexToUse + 1) + " " + kFields[(size_t) fieldIndexToUse].name,
                                      juce::AudioProcessorParameterWithIDAttributes().withLabel (kFields[(size_t) fieldIndexToUse].unit)),
          numberIndex (numberIndexToUse), fieldIndex (fieldIndexToUse), owner (ownerToUse)
    {
        const auto& info = kFields[(size_t) fieldIndex];
        const auto limits = SampleParams::fieldRange (info.field);
        choices = juce::StringArray::fromTokens (juce::String (info.choices), "|", {});
        stepped = choices.size() > 0 || info.field == F::FieldMuteGroup;
        range = { limits.getStart(), limits.getEnd(), stepped ? 1.0f : 0.0f };
        if (! juce::exactlyEqual (info.centre, 0.0f))
            range.setSkewForCentre (info.centre);
        defaultPosition = positionOf (SampleParams::factoryDefaults().getField (info.field));
        position.store (defaultPosition, std::memory_order_relaxed);
    }

    const juce::NormalisableRange<float>& getNormalisableRange() const override { return range; }
    float getValue() const override { return position.load (std::memory_order_relaxed); }
    float getDefaultValue() const override { return defaultPosition; }
    bool isDiscrete() const override { return stepped; }
    bool isBoolean() const override { return choices.size() == 2 && choices[0] == "Off"; }
    juce::StringArray getAllValueStrings() const override { return choices; }

    juce::String getText (float pos, int maximumLength) const override
    {
        const float value = valueAt (pos);
        auto text = choices.size() > 0 ? choices[juce::roundToInt (value)]
                  : stepped            ? juce::String (juce::roundToInt (value))
                                       : juce::String (value, 2);
        return maximumLength > 0 ? text.substring (0, maximumLength) : text;
    }

    float getValueForText (const juce::String& text) const override
    {
        const int choice = choices.indexOf (text.trim(), true);
        return positionOf (choice >= 0 ? (float) choice : text.getFloatValue());
    }

    // The DAW (or a generic editor), on any thread.
    void setValue (float newPosition) override
    {
        setPosition (newPosition);
        owner.hostMoved (numberIndex, fieldIndex);
    }

    /** Takes a value from the plugin itself, and tells the DAW if it's new. Message thread. */
    void setFromPlugin (float value)
    {
        const float newPosition = positionOf (value);
        if (juce::exactlyEqual (position.exchange (newPosition, std::memory_order_relaxed), newPosition))
            return;
        sendValueChangedMessageToListeners (newPosition);
    }

    void setPosition (float newPosition) noexcept
    {
        position.store (juce::jlimit (0.0f, 1.0f, newPosition), std::memory_order_relaxed);
    }

    int getField() const noexcept { return kFields[(size_t) fieldIndex].field; }
    float positionOf (float value) const noexcept { return range.convertTo0to1 (juce::jlimit (range.start, range.end, value)); }

    float valueAt (float pos) const noexcept
    {
        const float value = range.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, pos));
        return stepped ? (float) juce::roundToInt (value) : value;
    }

    /** True when the parameter already stands for this setting, give or take rounding. */
    bool holds (float value) const noexcept
    {
        const float pos = getValue();
        return stepped ? juce::roundToInt (valueAt (pos)) == juce::roundToInt (value)
                       : std::abs (positionOf (value) - pos) <= kSameValue;
    }

    const int numberIndex;
    const int fieldIndex;

private:
    SampleAutomation& owner;
    juce::NormalisableRange<float> range;
    juce::StringArray choices;
    bool stepped = false;
    float defaultPosition = 0.0f;
    std::atomic<float> position { 0.0f };
};

SampleAutomation::SampleAutomation (juce::AudioProcessor& processor)
{
    for (int n = 0; n < kNumNumbers; ++n)
    {
        const auto name = "Sample " + juce::String (n + 1);
        auto group = std::make_unique<juce::AudioProcessorParameterGroup> ("sample" + juce::String (n + 1), name, " | ");
        for (int f = 0; f < kNumFields; ++f)
        {
            auto parameter = std::make_unique<Parameter> (*this, n, f);
            parameters[(size_t) n][(size_t) f] = parameter.get();
            group->addChild (std::move (parameter));
        }
        processor.addParameterGroup (std::move (group));
    }
}

juce::RangedAudioParameter* SampleAutomation::getParameter (int number, int field) const
{
    const int f = indexOfField (field);
    return f >= 0 && juce::isPositiveAndBelow (number - 1, kNumNumbers) ? parameters[(size_t) (number - 1)][(size_t) f] : nullptr;
}

void SampleAutomation::hostMoved (int numberIndex, int fieldIndex) noexcept
{
    fromHost[(size_t) numberIndex].fetch_or (bitOf (fieldIndex), std::memory_order_release);
    anyFromHost.store (true, std::memory_order_release);
}

bool SampleAutomation::applyHostChanges (SampleParamTable& table) noexcept
{
    if (! anyFromHost.exchange (false, std::memory_order_acquire))
        return false;

    bool changed = false;
    for (size_t n = 0; n < (size_t) kNumNumbers; ++n)
    {
        // While the user is on a setting, what the DAW sends for it is its own echo or a lane that
        // the user is overriding: either way the user wins.
        const uint64_t moved = fromHost[n].exchange (0, std::memory_order_acquire) & ~editing[n].load (std::memory_order_acquire);
        auto* entry = moved != 0 ? table.findNumber ((int) n + 1) : nullptr;
        if (entry == nullptr)
            continue;

        for (int f = 0; f < kNumFields; ++f)
        {
            const auto& parameter = *parameters[n][(size_t) f];
            if ((moved & bitOf (f)) == 0 || parameter.holds (entry->params.getField (parameter.getField())))
                continue;
            entry->params.setField (parameter.getField(), parameter.valueAt (parameter.getValue()));
            hostOwned[n] |= bitOf (f);
            toHost[n].fetch_and (~bitOf (f), std::memory_order_acq_rel);
            changed = true;
        }
    }
    return changed;
}

void SampleAutomation::noteEngineChanges (const SampleParamTable& table) noexcept
{
    for (int i = 0; i < table.count; ++i)
    {
        const auto& entry = table.entries[(size_t) i];
        if (entry.automationNumber <= 0)
            continue;

        const auto n = (size_t) (entry.automationNumber - 1);
        const uint64_t users = editing[n].load (std::memory_order_acquire);
        const uint64_t skip = users | fromHost[n].load (std::memory_order_acquire);
        uint64_t changed = 0;
        for (int f = 0; f < kNumFields; ++f)
        {
            const auto& parameter = *parameters[n][(size_t) f];
            const float value = entry.params.getField (parameter.getField());
            if ((skip & bitOf (f)) != 0 || parameter.holds (value))
                continue;
            engineValues[n][(size_t) f].store (value, std::memory_order_relaxed);
            changed |= bitOf (f);
        }

        hostOwned[n] &= ~(changed | users);
        if (changed != 0)
        {
            toHost[n].fetch_or (changed, std::memory_order_release);
            anyToHost.store (true, std::memory_order_release);
        }
    }
}

void SampleAutomation::keepHostValues (const SampleParamTable& before, SampleParamTable& restored) const noexcept
{
    for (int i = 0; i < before.count; ++i)
    {
        const auto& old = before.entries[(size_t) i];
        const uint64_t owned = old.automationNumber > 0 ? hostOwned[(size_t) (old.automationNumber - 1)] : 0;
        auto* entry = owned != 0 ? restored.findNumber (old.automationNumber) : nullptr;
        if (entry == nullptr || entry->sampleId != old.sampleId)
            continue;
        for (int f = 0; f < kNumFields; ++f)
            if ((owned & bitOf (f)) != 0)
                entry->params.setField (kFields[(size_t) f].field, old.params.getField (kFields[(size_t) f].field));
    }
}

void SampleAutomation::applyPendingTo (SampleParamTable& copy) const noexcept
{
    for (size_t n = 0; n < (size_t) kNumNumbers; ++n)
    {
        const uint64_t moved = fromHost[n].load (std::memory_order_acquire) & ~editing[n].load (std::memory_order_acquire);
        auto* entry = moved != 0 ? copy.findNumber ((int) n + 1) : nullptr;
        if (entry == nullptr)
            continue;
        for (int f = 0; f < kNumFields; ++f)
        {
            const auto& parameter = *parameters[n][(size_t) f];
            if ((moved & bitOf (f)) != 0 && ! parameter.holds (entry->params.getField (parameter.getField())))
                entry->params.setField (parameter.getField(), parameter.valueAt (parameter.getValue()));
        }
    }
}

void SampleAutomation::userEdited (int number, int field, float value)
{
    const int f = indexOfField (field);
    if (f < 0 || ! juce::isPositiveAndBelow (number - 1, kNumNumbers) || ! std::isfinite (value))
        return;

    auto* parameter = parameters[(size_t) (number - 1)][(size_t) f];
    if (gesture.load (std::memory_order_acquire) != parameter)
    {
        endGesture();
        editing[(size_t) parameter->numberIndex].fetch_or (bitOf (f), std::memory_order_release);
        parameter->beginChangeGesture();
        gesture.store (parameter, std::memory_order_release);
    }
    parameter->setFromPlugin (value);
    lastEditMs = juce::Time::getMillisecondCounter();
}

void SampleAutomation::endGesture()
{
    if (auto* parameter = gesture.exchange (nullptr, std::memory_order_acq_rel))
    {
        parameter->endChangeGesture();
        editing[(size_t) parameter->numberIndex].fetch_and (~bitOf (parameter->fieldIndex), std::memory_order_release);
    }
}

bool SampleAutomation::tick (juce::uint32 nowMs, bool mouseDown)
{
    if (anyToHost.exchange (false, std::memory_order_acquire))
    {
        for (size_t n = 0; n < (size_t) kNumNumbers; ++n)
        {
            const uint64_t changed = toHost[n].exchange (0, std::memory_order_acquire)
                                     & ~(editing[n].load (std::memory_order_acquire) | fromHost[n].load (std::memory_order_acquire));
            for (int f = 0; changed != 0 && f < kNumFields; ++f)
                if ((changed & bitOf (f)) != 0)
                    parameters[n][(size_t) f]->setFromPlugin (engineValues[n][(size_t) f].load (std::memory_order_relaxed));
        }
    }

    if (gesture.load (std::memory_order_acquire) == nullptr || mouseDown || nowMs - lastEditMs < kGestureIdleMs)
        return false;
    endGesture();
    return true;
}

void SampleAutomation::adopt (const SampleParamTable& table)
{
    endGesture();
    for (auto& bits : fromHost)
        bits.store (0, std::memory_order_relaxed);
    for (auto& bits : toHost)
        bits.store (0, std::memory_order_relaxed);
    hostOwned.fill (0);

    for (int n = 0; n < kNumNumbers; ++n)
    {
        const auto* entry = table.findNumber (n + 1);
        const auto params = entry != nullptr ? entry->params : SampleParams::factoryDefaults();
        for (auto* parameter : parameters[(size_t) n])
            parameter->setFromPlugin (params.getField (parameter->getField()));
    }
}
