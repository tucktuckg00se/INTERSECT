#include "ActionPanel.h"
#include "AutoChopPanel.h"
#include "FlatCell.h"
#include "IntersectLookAndFeel.h"
#include "WaveformView.h"
#include "../PluginProcessor.h"

ActionPanel::ActionPanel (IntersectProcessor& p, WaveformView& wv)
    : processor (p), waveformView (wv)
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

ActionPanel::~ActionPanel() = default;

juce::String ActionPanel::getTooltip()
{
    const int idx = hitTestItem (getMouseXYRelative());
    if (idx < 0)
        return {};

    return getTooltipForItemId (items[(size_t) idx].id);
}

juce::String ActionPanel::getTooltipForItemId (int itemId) const
{
    switch (itemId)
    {
        case 0:
            return waveformView.isSliceDrawModeActive()
                ? "Add slice: On (Shift+A)"
                : "Add slice (Shift+A)";
        case 1:
            return processor.lazyChop.isActive()
                ? "Stop lazy chop (Shift+Z)"
                : "Start lazy chop (Shift+Z)";
        case 2:
            if (isAutoChopOpen())
                return "Close auto chop";
            return "Auto chop (Shift+C)";
        case 3:
            return "Duplicate slice (Shift+D)";
        case 4:
            return "Delete slice (Delete)";
        case 5:
            return processor.snapToZeroCrossing.load()
                ? "Snap to zero crossing: On (Shift+X)"
                : "Snap to zero crossing (Shift+X)";
        case 6:
            return processor.midiSelectsSlice.load()
                ? "Follow MIDI: On (Shift+F)"
                : "Follow MIDI (Shift+F)";
        case 7:
            if (reseqPanel != nullptr)
                return "Close resequence (Shift+R)";
            return "Resequence MIDI (Shift+R)";
        default:
            break;
    }

    return {};
}

void ActionPanel::triggerAddSliceMode()
{
    const bool nextState = ! waveformView.isSliceDrawModeActive();
    waveformView.setSliceDrawMode (nextState);
    if (nextState)
        waveformView.showOverlayHint ("ADD mode: drag on the waveform to create a slice, or double-click for the whole sample.", 0, true);
    else
        waveformView.clearOverlayHint();
    repaint();
}

void ActionPanel::triggerLazyChop()
{
    IntersectProcessor::Command cmd;
    if (processor.lazyChop.isActive())
        cmd.type = IntersectProcessor::CmdLazyChopStop;
    else
        cmd.type = IntersectProcessor::CmdLazyChopStart;
    processor.pushCommand (cmd);
    repaint();
}

void ActionPanel::triggerDuplicateSlice()
{
    IntersectProcessor::Command cmd;
    cmd.type = IntersectProcessor::CmdDuplicateSlice;
    cmd.intParam1 = -1;
    cmd.sliceIdx = processor.sliceManager.selectedSlice.load();
    processor.pushCommand (cmd);
    repaint();
}

void ActionPanel::triggerAutoChop()
{
    if (isAutoChopOpen())
    {
        toggleAutoChop();
        return;
    }

    const auto& ui = processor.getUiSliceSnapshot();
    const int sel = ui.selectedSlice;
    if (sel < 0 || sel >= ui.numSlices)
    {
        waveformView.showOverlayHint ("Select a slice first, then press AUTO.", 2200);
        return;
    }

    toggleAutoChop();
}

void ActionPanel::triggerDeleteSelectedSlice()
{
    if (onDeleteRequested != nullptr)
    {
        onDeleteRequested();
        return;
    }

    deleteSelectedSliceDirect();
}

void ActionPanel::deleteSelectedSliceDirect()
{

    const auto& ui = processor.getUiSliceSnapshot();
    const int sel = ui.selectedSlice;
    if (sel < 0)
        return;

    IntersectProcessor::Command cmd;
    cmd.type = IntersectProcessor::CmdDeleteSlice;
    cmd.intParam1 = sel;
    processor.pushCommand (cmd);
}

void ActionPanel::toggleSnapToZeroCrossing()
{
    const bool newState = ! processor.snapToZeroCrossing.load();
    processor.snapToZeroCrossing.store (newState);
    repaint();
}

void ActionPanel::toggleFollowMidiSelection()
{
    const bool newState = ! processor.midiSelectsSlice.load();
    processor.midiSelectsSlice.store (newState);
    repaint();
}

void ActionPanel::triggerReseqMidi()
{
    if (reseqPanel != nullptr && getOpenStrip() == reseqPanel.get())
    {
        dismissReseqPanel();
        return;
    }

    if (processor.sliceManager.getNumSlices() < 2)
    {
        waveformView.showOverlayHint ("Need at least 2 slices to resequence.", 2200);
        return;
    }

    if (isAutoChopOpen())
        toggleAutoChop();
    showReseqPanel();
}

void ActionPanel::dismissReseqPanel()
{
    if (reseqPanel == nullptr)
        return;
    if (auto* parent = reseqPanel->getParentComponent())
        parent->removeChildComponent (reseqPanel.get());
    stripChanged();
}

juce::Component* ActionPanel::getOpenStrip() const
{
    for (auto* strip : std::initializer_list<juce::Component*> { autoChopPanel.get(), reseqPanel.get() })
        if (strip != nullptr && strip->getParentComponent() != nullptr)
            return strip;
    return nullptr;
}

bool ActionPanel::isAutoChopOpen() const
{
    return autoChopPanel != nullptr && autoChopPanel->getParentComponent() != nullptr;
}

void ActionPanel::openStrip (juce::Component& strip)
{
    if (auto* editor = waveformView.getParentComponent())
        editor->addAndMakeVisible (strip);
    stripChanged();
}

void ActionPanel::stripChanged()
{
    if (onStripChanged != nullptr)
        onStripChanged();
    repaint();
}

void ActionPanel::showReseqPanel()
{
    class ReseqPanel : public juce::Component
    {
    public:
        juce::Label label;
        juce::TextButton byPosBtn { "BY POSITION" };
        juce::TextButton byOrderBtn { "AS CREATED" };
        juce::TextButton cancelBtn { "CANCEL" };

        ReseqPanel()
        {
            addAndMakeVisible (label);
            label.setFont (IntersectLookAndFeel::makeFont (11.0f));
            label.setColour (juce::Label::textColourId, getTheme().text1);
            label.setJustificationType (juce::Justification::centredLeft);
            label.setText ("Resequence MIDI notes from root note:", juce::dontSendNotification);

            for (auto* btn : { &byPosBtn, &byOrderBtn, &cancelBtn })
            {
                FlatCell::style (*btn);
                addAndMakeVisible (btn);
            }

            byPosBtn.setTooltip ("Assign MIDI notes by slice position");
            byOrderBtn.setTooltip ("Assign MIDI notes by creation order");
            cancelBtn.setTooltip ("Close resequence");
        }

        void paint (juce::Graphics& g) override
        {
            FlatCell::paintStrip (g, getLocalBounds());
            for (const int x : { byPosBtn.getX() - 1, byPosBtn.getRight(), byOrderBtn.getRight(), cancelBtn.getX() - 1 })
                FlatCell::paintDivider (g, x, 0, getHeight());
        }

        void resized() override
        {
            auto area = getLocalBounds().withTrimmedTop (FlatCell::kDivider);
            cancelBtn.setBounds (area.removeFromRight (80));
            area.removeFromLeft (8);
            label.setBounds (area.removeFromLeft (232));
            for (auto* btn : { &byPosBtn, &byOrderBtn })
            {
                area.removeFromLeft (FlatCell::kDivider);
                btn->setBounds (area.removeFromLeft (124));
            }
        }
    };

    auto reseq = std::make_unique<ReseqPanel>();

    reseq->byPosBtn.onClick = [this] {
        IntersectProcessor::Command cmd;
        cmd.type = IntersectProcessor::CmdRepackMidi;
        cmd.intParam1 = 1;
        processor.pushCommand (cmd);
        dismissReseqPanel();
        waveformView.showOverlayHint ("MIDI notes resequenced by position.", 2200);
    };

    reseq->byOrderBtn.onClick = [this] {
        IntersectProcessor::Command cmd;
        cmd.type = IntersectProcessor::CmdRepackMidi;
        cmd.intParam1 = 0;
        processor.pushCommand (cmd);
        dismissReseqPanel();
        waveformView.showOverlayHint ("MIDI notes resequenced as created.", 2200);
    };

    reseq->cancelBtn.onClick = [this] { dismissReseqPanel(); };

    reseqPanel = std::move (reseq);
    openStrip (*reseqPanel);
}

void ActionPanel::toggleAutoChop()
{
    if (isAutoChopOpen())
    {
        autoChopPanel->getParentComponent()->removeChildComponent (autoChopPanel.get());
        autoChopPanel.reset();
        stripChanged();
        return;
    }

    dismissReseqPanel();
    autoChopPanel = std::make_unique<AutoChopPanel> (processor, waveformView);
    autoChopPanel->onClosed = [this] { stripChanged(); };
    openStrip (*autoChopPanel);
}

void ActionPanel::resized()
{
    items.clear();

    constexpr float kNarrowWidth = 42.0f;

    auto bounds = getLocalBounds();

    juce::FlexBox row;
    row.flexDirection = juce::FlexBox::Direction::row;
    row.flexWrap = juce::FlexBox::Wrap::noWrap;
    row.alignItems = juce::FlexBox::AlignItems::stretch;

    // ADD(0), LAZY(1), AUTO(2), COPY(3), DEL(4) get flex:1; ZX(5), FM(6), RESEQ(7) get fixed width
    row.items.add (juce::FlexItem().withFlex (1.0f));  // ADD
    row.items.add (juce::FlexItem().withFlex (1.0f));  // LAZY
    row.items.add (juce::FlexItem().withFlex (1.0f));  // AUTO
    row.items.add (juce::FlexItem().withFlex (1.0f));  // COPY
    row.items.add (juce::FlexItem().withFlex (1.0f));  // DEL
    row.items.add (juce::FlexItem().withWidth (kNarrowWidth));  // ZX
    row.items.add (juce::FlexItem().withWidth (kNarrowWidth));  // FM
    row.items.add (juce::FlexItem().withWidth (52.0f));         // RESEQ

    row.performLayout (bounds.toFloat());

    struct ItemDef { juce::String text; int id = 0; bool narrow = false; };
    const ItemDef defs[] = {
        { "ADD",   0, false },
        { "LAZY",  1, false },
        { "AUTO",  2, false },
        { "COPY",  3, false },
        { "DEL",   4, false },
        { "ZX",    5, true  },
        { "FM",    6, true  },
        { "RESEQ", 7, true  },
    };

    for (int i = 0; i < 8; ++i)
    {
        ActionItem item;
        item.text = defs[i].text;
        item.bounds = row.items[i].currentBounds.getSmallestIntegerContainer();
        item.id = defs[i].id;
        item.isNarrow = defs[i].narrow;
        items.push_back (item);
    }
}

void ActionPanel::paint (juce::Graphics& g)
{
    const auto& theme = getTheme();
    g.fillAll (theme.surface2);

    const bool lazyActive = processor.lazyChop.isActive();
    const bool addActive = waveformView.isSliceDrawModeActive();

    // Panels remove themselves from parent on cancel/apply;
    // detect orphaned panels and clean up the unique_ptrs.
    if (autoChopPanel != nullptr && autoChopPanel->getParentComponent() == nullptr)
        autoChopPanel.reset();
    if (reseqPanel != nullptr && reseqPanel->getParentComponent() == nullptr)
        reseqPanel.reset();

    const bool autoActive = autoChopPanel != nullptr;
    const bool reseqActive = reseqPanel != nullptr;
    const bool snapActive = processor.snapToZeroCrossing.load();
    const bool fmActive = processor.midiSelectsSlice.load();

    auto font = IntersectLookAndFeel::makeFont (11.0f);
    g.setFont (font);

    for (int i = 0; i < (int) items.size(); ++i)
    {
        const auto& item = items[(size_t) i];

        bool isActive = false;
        juce::String displayText = item.text;

        switch (item.id)
        {
            case 0: isActive = addActive; break;
            case 1:
                isActive = lazyActive;
                if (lazyActive) displayText = "STOP";
                break;
            case 2: isActive = autoActive; break;
            case 5: isActive = snapActive; break;
            case 6: isActive = fmActive; break;
            case 7: isActive = reseqActive; break;
            default: break;
        }

        const FlatCell::State state { isActive, i == hoveredIndex };
        FlatCell::paintBackground (g, item.bounds, state);
        g.setColour (FlatCell::textColour (state));
        g.drawFittedText (displayText, item.bounds, juce::Justification::centred, 1);
    }

    // Pass 2: Draw borders on top so backgrounds never overwrite them
    g.setColour (theme.surface3);
    g.drawHorizontalLine (0, 0.0f, (float) getWidth());
    g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());
    for (int i = 0; i < (int) items.size() - 1; ++i)
    {
        const auto& item = items[(size_t) i];
        FlatCell::paintDivider (g, item.bounds.getRight() - 1, item.bounds.getY(), item.bounds.getHeight());
    }
}

int ActionPanel::hitTestItem (juce::Point<int> pos) const
{
    for (int i = 0; i < (int) items.size(); ++i)
    {
        if (items[(size_t) i].bounds.contains (pos))
            return i;
    }
    return -1;
}

void ActionPanel::mouseDown (const juce::MouseEvent& e)
{
    int idx = hitTestItem (e.getPosition());
    if (idx < 0)
        return;

    switch (items[(size_t) idx].id)
    {
        case 0: triggerAddSliceMode(); break;
        case 1: triggerLazyChop(); break;
        case 2: triggerAutoChop(); break;
        case 3: triggerDuplicateSlice(); break;
        case 4: triggerDeleteSelectedSlice(); break;
        case 5: toggleSnapToZeroCrossing(); break;
        case 6: toggleFollowMidiSelection(); break;
        case 7: triggerReseqMidi(); break;
        default: break;
    }
}

void ActionPanel::mouseMove (const juce::MouseEvent& e)
{
    int idx = hitTestItem (e.getPosition());
    if (idx != hoveredIndex)
    {
        hoveredIndex = idx;
        repaint();
    }
}

void ActionPanel::mouseExit (const juce::MouseEvent&)
{
    if (hoveredIndex != -1)
    {
        hoveredIndex = -1;
        repaint();
    }
}
