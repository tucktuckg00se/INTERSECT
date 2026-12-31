#pragma once
#include "TimelineMap.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <vector>

/** The playheads on the waveform, and while LAZY plays the shading from the last chop to its playhead. They only
    move with update(), so what is on screen is always known and redrawing the strips around them is enough. */
class Playheads
{
public:
    explicit Playheads (const IntersectProcessor& p) : processor (&p) {}

    /** Whether anything is playing right now. */
    bool arePlaying() const;

    /** Reads where they are now. False when nothing moved. */
    bool update();

    /** Adds what to redraw to get from `previous` to these. False when that's the whole waveform. */
    bool addChangesSince (const Playheads& previous, const TimelineMap&, const TimelineMap::View&, int height,
                          std::vector<juce::Rectangle<int>>& parts) const;

    void paint (juce::Graphics&, const TimelineMap&, const TimelineMap::View&, int height) const;
    void paintLazyChop (juce::Graphics&, const TimelineMap&, const TimelineMap::View&, int height) const;

private:
    struct Playhead
    {
        float frame = 0.0f;      // in the kit
        juce::Colour colour;
        bool operator== (const Playhead&) const = default;
    };
    struct Shown
    {
        std::array<Playhead, (size_t) VoicePool::kMaxVoices * 2> playheads;   // the rest stays default
        int count = 0;
        int chopStart = -1;      // LAZY's last chop, or -1
        float chopHead = 0.0f;
        bool operator== (const Shown&) const = default;
        void add (float frame, juce::Colour colour) { playheads[(size_t) count++] = { frame, colour }; }
    };

    const IntersectProcessor* processor;
    Shown shown;
};
