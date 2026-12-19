#pragma once

class IntersectProcessor;

/** Actions on a whole sample or group, shared by the sample lane's right-click menu and the
    waveform. A grouped sample acts on its group. Message thread. */
namespace SampleTools
{
    /** Adds one slice over the whole sample and selects it, keeping the other slices. Selects the
        existing one when there already is a slice that long; says so when there is no room. */
    void sliceWholeSample (IntersectProcessor& processor, int sampleId);
}
