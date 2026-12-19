#pragma once

#include <array>
#include "SampleParams.h"
#include "../audio/SampleData.h"

/** Sample-level parameters for every session sample, keyed by sampleId.

    Fixed size and allocation-free so the audio thread can own it and undo snapshots can copy
    it. Look-ups for unknown ids fall back to factory defaults.
*/
struct SampleParamTable
{
    static constexpr int kMaxAutomationNumber = 16;

    struct Entry
    {
        int sampleId = -1;
        SampleParams params;
        int automationNumber = 0;   // 1 to 16: "Sample 3" in the DAW (SampleAutomation); 0: none
    };

    std::array<Entry, SampleData::kMaxSessionSamples> entries {};
    int count = 0;

    const SampleParams* find (int sampleId) const
    {
        for (int i = 0; i < count; ++i)
            if (entries[(size_t) i].sampleId == sampleId)
                return &entries[(size_t) i].params;
        return nullptr;
    }

    SampleParams* find (int sampleId)
    {
        return const_cast<SampleParams*> (static_cast<const SampleParamTable&> (*this).find (sampleId));
    }

    /** The sample's parameters, or factory defaults when it has no entry. */
    const SampleParams& get (int sampleId) const
    {
        static const SampleParams defaults = SampleParams::factoryDefaults();
        const auto* params = find (sampleId);
        return params != nullptr ? *params : defaults;
    }

    /** Sets (or adds) the sample's parameters. Returns false when the table is full. */
    bool set (int sampleId, const SampleParams& params)
    {
        if (auto* existing = find (sampleId))
        {
            *existing = params;
            return true;
        }
        if (count >= (int) entries.size())
            return false;
        entries[(size_t) count++] = { sampleId, params };
        return true;
    }

    /** Takes a sample's parameters and automation number from another table. */
    void copyFrom (const SampleParamTable& other, int sampleId)
    {
        if (set (sampleId, other.get (sampleId)))
            setAutomationNumber (sampleId, other.automationNumberOf (sampleId));
    }

    /** One sample hands its parameters and automation number to another (a group's new anchor). */
    void handOver (int fromId, int toId)
    {
        if (! set (toId, get (fromId)))
            return;
        setAutomationNumber (toId, automationNumberOf (fromId));
        setAutomationNumber (fromId, 0);
    }

    /** Keeps only the given session samples; ids without an entry get factory defaults. */
    template <typename SessionSamples>
    void syncToSession (const SessionSamples& sessionSamples)
    {
        SampleParamTable synced;
        for (const auto& sample : sessionSamples)
            synced.copyFrom (*this, sample.sampleId);
        *this = synced;
    }

    int automationNumberOf (int sampleId) const
    {
        for (int i = 0; i < count; ++i)
            if (entries[(size_t) i].sampleId == sampleId)
                return entries[(size_t) i].automationNumber;
        return 0;
    }

    void setAutomationNumber (int sampleId, int number)
    {
        for (int i = 0; i < count; ++i)
            if (entries[(size_t) i].sampleId == sampleId)
                entries[(size_t) i].automationNumber = number;
    }

    const Entry* findNumber (int number) const
    {
        for (int i = 0; number > 0 && i < count; ++i)
            if (entries[(size_t) i].automationNumber == number)
                return &entries[(size_t) i];
        return nullptr;
    }

    Entry* findNumber (int number)
    {
        return const_cast<Entry*> (static_cast<const SampleParamTable&> (*this).findNumber (number));
    }

    /** Samples keep their automation number; one without takes the lowest free number, as long as
        there is one. A group uses its anchor's number, so `followsAnAnchor (sampleId)` ones have none. */
    template <typename FollowsAnAnchor>
    void assignAutomationNumbers (FollowsAnAnchor&& followsAnAnchor)
    {
        std::array<bool, kMaxAutomationNumber + 1> taken {};
        for (int i = 0; i < count; ++i)
        {
            auto& entry = entries[(size_t) i];
            const bool valid = entry.automationNumber >= 1 && entry.automationNumber <= kMaxAutomationNumber
                               && ! taken[(size_t) entry.automationNumber] && ! followsAnAnchor (entry.sampleId);
            if (! valid)
                entry.automationNumber = 0;
            taken[(size_t) entry.automationNumber] = true;
        }

        int next = 1;
        for (int i = 0; i < count; ++i)
        {
            auto& entry = entries[(size_t) i];
            if (entry.automationNumber != 0 || followsAnAnchor (entry.sampleId))
                continue;
            while (next <= kMaxAutomationNumber && taken[(size_t) next])
                ++next;
            if (next > kMaxAutomationNumber)
                return;
            entry.automationNumber = next++;
        }
    }

    void clear() { count = 0; }
};
