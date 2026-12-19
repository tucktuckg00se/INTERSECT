#pragma once

#include "../PluginProcessor.h"

/** What the UI says about, and does to, a whole sample or group. Shared by the sample lane's right-click
    menu, the waveform and the signal chain. A grouped sample acts on its group. Message thread. */
namespace SampleTools
{
    /** Adds one slice over the whole sample and selects it, keeping the other slices. Selects the
        existing one when there already is a slice that long; says so when there is no room. */
    void sliceWholeSample (IntersectProcessor& processor, int sampleId);

    /** The note on the SAMPLE tab's bottom row: what's wrong with the kit, or what the DAW calls the
        selected sample in its list of parameters (nothing in the standalone app, which has no DAW). */
    juce::String kitNote (const IntersectProcessor& processor);
}
