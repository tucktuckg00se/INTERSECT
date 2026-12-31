#pragma once
#include "../Constants.h"
#include "Slice.h"
#include <array>
#include <atomic>
#include <utility>
#include <juce_core/juce_core.h>

class SliceManager
{
public:
    static constexpr int kMaxSlices = 128;

    SliceManager();

    int  createSlice (int start, int end);
    void deleteSlice (int idx);
    void clearAll();
    void rebuildMidiMap();
    int  midiNoteToSlice (int note) const;
    const std::vector<int>& midiNoteToSlices (int note) const;
    int  nextMidiNote() const;
    int  repackMidiNotes (bool sortByPosition);

    float resolveParam (int sliceIdx, LockBit lockBit, float sliceValue, float globalDefault) const;

    Slice& getSlice (int idx)
    {
        jassert (juce::isPositiveAndBelow (idx, kMaxSlices));
        return slices[(size_t) idx];
    }

    const Slice& getSlice (int idx) const
    {
        jassert (juce::isPositiveAndBelow (idx, kMaxSlices));
        return slices[(size_t) idx];
    }
    int getNumSlices() const { return numSlices; }
    void setNumSlices (int n) { numSlices = juce::jlimit (0, kMaxSlices, n); }

    // Closes the gaps and keeps the selection on its slice; call rebuildMidiMap() afterwards.
    template <typename Predicate>
    void removeSlicesIf (Predicate shouldRemove)
    {
        const int oldSelected = selectedSlice.load (std::memory_order_relaxed);
        int kept = 0;
        int newSelected = -1;
        for (int i = 0; i < numSlices; ++i)
        {
            if (shouldRemove (std::as_const (slices[(size_t) i])))
                continue;
            if (i == oldSelected)
                newSelected = kept;
            if (kept != i)
                slices[(size_t) kept] = slices[(size_t) i];
            ++kept;
        }
        for (int i = kept; i < kMaxSlices; ++i)
            slices[(size_t) i].active = false;
        numSlices = kept;
        selectedSlice.store (newSelected, std::memory_order_relaxed);
    }

    std::atomic<int> selectedSlice { -1 };
    std::atomic<int> rootNote { kDefaultRootNote };

    void setSlicePalette (const juce::Colour* p) { palette.store (p, std::memory_order_relaxed); }

    void recolourFromPalette()
    {
        const auto* p = palette.load (std::memory_order_relaxed);
        if (! p) return;
        for (int i = 0; i < numSlices; ++i)
            slices[(size_t) i].colour = p[(size_t) (i % 16)];
    }

private:
    std::atomic<const juce::Colour*> palette { nullptr };

    std::array<Slice, kMaxSlices> slices;
    int numSlices = 0;
    std::array<int, kMidiNoteCount> midiMap;               // first slice for note (legacy compat)
    std::array<std::vector<int>, kMidiNoteCount> midiMapMulti;  // all slices for note
};
