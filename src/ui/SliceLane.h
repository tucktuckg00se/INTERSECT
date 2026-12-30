#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <vector>

class IntersectProcessor;
class WaveformView;

/** Slice region bars (zoom-synced). Click a block to select its slice (again to cycle through
    overlapping ones) and drag it to move the slice. Shift + drag takes out that slice's WAV
    (a group slice: one per member). */
class SliceLane : public juce::Component,
                  public juce::TooltipClient
{
public:
    explicit SliceLane (IntersectProcessor& p);
    std::function<void()> onInteraction;
    /** The files a drag of slice `sliceIdx` hands over (a group slice: one per member). */
    std::function<juce::Array<juce::File> (int sliceIdx)> getSliceFilesForDrag;
    void setWaveformView (WaveformView* view) { waveformView = view; }
    void paint (juce::Graphics& g) override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseUp (const juce::MouseEvent& e) override;
    juce::String getTooltip() override;

private:
    IntersectProcessor& processor;
    WaveformView* waveformView = nullptr;
    int pressedSlice = -1;      // the slice the current press is on
    bool cycleOnRelease = false; // it was already selected: a plain click goes on to the next one under it
    bool dragStarted = false;
    bool movingSlice = false;

    void selectSlice (int sliceIdx);
    void dragOutFiles();
    int toWaveformX (int x) const;

    /** The drawn slices under x, in slice-table order. */
    std::vector<int> slicesAt (int x) const;
};
