#pragma once

#include <array>
#include <atomic>
#include <cstring>   // signalsmith-linear uses std::memcpy without including it
#include <memory>

#include "signalsmith-stretch.h"
#include "bungee/Bungee.h"

/** One voice's Signalsmith and Bungee engines.

    Both blend overlapping pieces of the audio and need working memory for that, so the engines are
    made before notes need them, and a note only clears the one it uses:
      - Signalsmith's in prepare(), with audio stopped;
      - Bungee's, which are bigger, by makeBungee() on the message thread once a kit uses Bungee.
    If a note comes before its engine is there, startBungee() makes it on the spot.
*/
class StretchEngines
{
public:
    using Signalsmith = signalsmith::stretch::SignalsmithStretch<float, void>;
    using BungeeStretcher = Bungee::Stretcher<Bungee::Basic>;

    StretchEngines() = default;
    ~StretchEngines() { dropBungee(); }

    /** With audio stopped. A new sample rate drops the Bungee engines, so pointers to them end here;
        returns whether it did. */
    bool prepare (double sampleRate);

    /** Message thread, also while notes play. hopAdjust: -1 for GRAIN Fast, else 0. */
    void makeBungee (double sampleRate, int hopAdjust);

    /** Audio thread: the engine, as good as new. Valid until the next prepare() or startBungee(). */
    Signalsmith& startSignalsmith (double sampleRate);
    BungeeStretcher& startBungee (double sampleRate, int hopAdjust);

private:
    struct BungeeEngine
    {
        BungeeEngine (int sampleRate, int hopAdjust)
            : rate (sampleRate), stretcher ({ sampleRate, sampleRate }, 2, hopAdjust) {}

        const int rate;
        BungeeStretcher stretcher;
    };

    void configureSignalsmith (double sampleRate);
    void dropBungee();

    std::unique_ptr<Signalsmith> signalsmith;
    double signalsmithRate = 0.0;

    // One per hopAdjust (-1, 0). The message thread only ever fills an empty slot, so the audio
    // thread can use and replace what it finds.
    std::array<std::atomic<BungeeEngine*>, 2> bungee {};

    StretchEngines (const StretchEngines&) = delete;
    StretchEngines& operator= (const StretchEngines&) = delete;
};
