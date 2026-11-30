#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <vector>

class IntersectProcessor;
class WaveformView;

/** Slice region bars (zoom-synced). Click a block to select its slice (again to cycle through
    overlapping ones); drag a block out for that slice's WAV (a group slice: one per member). */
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
    int pressedSlice = -1;      // the slice the current press selected
    bool dragStarted = false;

    /** The drawn slices under x, in slice-table order. */
    std::vector<int> slicesAt (int x) const;
};
