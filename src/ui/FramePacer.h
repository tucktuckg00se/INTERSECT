#pragma once
#include <juce_core/juce_core.h>
#include <array>
#include <cmath>

/** SET > General > Refresh rate: how often the waveform is redrawn while something on it moves. */
namespace RefreshRate
{
constexpr int kStandard = 0;    // 30 a second, 60 while playing or dragging
constexpr int kScreen   = -1;   // every time the screen refreshes
constexpr std::array<int, 6> kChoices { kStandard, 60, 90, 120, 144, kScreen };

/** The value in settings.yaml. */
inline juce::String toSetting (int rate)
{
    return rate == kStandard ? "standard" : rate == kScreen ? "screen" : juce::String (rate);
}

/** Anything unknown is the standard rate. */
inline int fromSetting (const juce::String& text)
{
    for (const int rate : kChoices)
        if (text.trim().equalsIgnoreCase (toSetting (rate)))
            return rate;
    return kStandard;
}
}

/** Picks the screen refreshes on which to draw. No JUCE component, no clock: times come in as seconds. */
class FramePacer
{
public:
    /** Refreshes per frame. Only a whole number of refreshes moves evenly, so this takes the one closest to the
        wanted rate; too slow counts twice as much as too fast. */
    static int refreshesPerFrame (double screenHz, int wantedHz)
    {
        if (wantedHz <= 0 || screenHz <= 0.0)
            return 1;

        int best = 1;
        double bestError = 1.0e9;
        for (int refreshes = 1; screenHz / refreshes > wantedHz * 0.4; ++refreshes)
        {
            const double off = screenHz / refreshes - wantedHz;
            const double error = off < 0.0 ? off * -2.0 : off;
            if (error < bestError)
            {
                bestError = error;
                best = refreshes;
            }
        }
        return best;
    }

    /** Whether to draw on the refresh at `now`. `screenHz` is 0 when the system doesn't say. */
    bool isDue (double now, double screenHz, int wantedHz) const
    {
        const double sinceLast = now - lastFrame;
        if (sinceLast < 0.0)
            return true;   // the clock was set back

        // Drawing gets at most two thirds of the time: the message thread also belongs to the DAW's own window.
        if (sinceLast < drawSeconds * 1.5)
            return false;
        if (wantedHz <= 0)
            return true;
        return sinceLast >= (screenHz > 0.0 ? (refreshesPerFrame (screenHz, wantedHz) - 0.5) / screenHz
                                            : 0.8 / wantedHz);
    }

    void frameDrawn (double now)           { lastFrame = now; }
    /** Capped, so one hold-up (the computer went to sleep, say) can't stop the next frames. */
    void drawingTook (double seconds)      { drawSeconds = juce::jlimit (0.0, 0.1, seconds); }

private:
    double lastFrame = -1.0;
    double drawSeconds = 0.0;
};
