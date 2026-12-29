#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <vector>

class IntersectProcessor;
class WaveformView;
class AutoChopPanel;

class ActionPanel : public juce::Component,
                    public juce::TooltipClient
{
public:
    ActionPanel (IntersectProcessor& p, WaveformView& wv);
    ~ActionPanel() override;
    std::function<void()> onDeleteRequested;
    /** The strip AUTO or RESEQ has open, else nullptr. Only one is open at a time; the editor lays it
        out between the time ruler and this row, and onStripChanged says when to do so again. */
    juce::Component* getOpenStrip() const;
    std::function<void()> onStripChanged;
    juce::String getTooltip() override;
    void resized() override;
    void paint (juce::Graphics& g) override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseMove (const juce::MouseEvent& e) override;
    void mouseExit (const juce::MouseEvent& e) override;
    void triggerAddSliceMode();
    void triggerLazyChop();
    void triggerDuplicateSlice();
    void triggerAutoChop();
    void triggerDeleteSelectedSlice();
    void deleteSelectedSliceDirect();
    void toggleSnapToZeroCrossing();
    void toggleFollowMidiSelection();
    void toggleAutoChop();
    void triggerReseqMidi();
    bool isAutoChopOpen() const;

private:
    IntersectProcessor& processor;
    WaveformView& waveformView;

    struct ActionItem
    {
        juce::String text;
        juce::Rectangle<int> bounds;
        int id = 0;
        bool isNarrow = false;
    };

    std::vector<ActionItem> items;
    int hoveredIndex = -1;

    int hitTestItem (juce::Point<int> pos) const;
    juce::String getTooltipForItemId (int itemId) const;

    // A closed strip only leaves the editor: its own button may still be on the call stack, so
    // paint() deletes it later.
    std::unique_ptr<AutoChopPanel> autoChopPanel;
    std::unique_ptr<juce::Component> reseqPanel;

    void openStrip (juce::Component& strip);
    void stripChanged();
    void dismissReseqPanel();
    void showReseqPanel();
};
