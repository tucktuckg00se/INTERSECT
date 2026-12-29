#include "Callout.h"
#include "FlatCell.h"
#include "IntersectLookAndFeel.h"
#include <juce_audio_processors/juce_audio_processors.h>

namespace Callout
{
namespace
{
constexpr int kGap = 4;   // between the anchor and the popover
}

void paintBox (juce::Graphics& g, juce::Rectangle<int> bounds)
{
    const auto box = bounds.toFloat().withTrimmedBottom ((float) kShadow);
    g.setColour (juce::Colours::black.withAlpha (0.24f));
    g.fillRect (box.translated (0.0f, (float) kShadow));
    g.setColour (getTheme().surface2);
    g.fillRect (box);
    g.setColour (getTheme().surface4);
    g.drawRect (box, 1.0f);
}

void layoutFooter (juce::Rectangle<int> bounds, const std::vector<juce::TextButton*>& buttons)
{
    std::vector<juce::TextButton*> shown;
    for (auto* button : buttons)
        if (button->isVisible())
            shown.push_back (button);

    auto row = bounds.withTrimmedBottom (kShadow).reduced (1).removeFromBottom (kFooterH - 2);
    for (size_t i = 0; i < shown.size(); ++i)
    {
        const int left = (int) (shown.size() - i);
        shown[i]->setBounds (row.removeFromLeft ((row.getWidth() - (left - 1) * FlatCell::kDivider) / left));
        row.removeFromLeft (FlatCell::kDivider);
    }
}

void paintFooter (juce::Graphics& g, juce::Rectangle<int> bounds, const std::vector<juce::TextButton*>& buttons)
{
    const auto row = bounds.withTrimmedBottom (kShadow).reduced (1).removeFromBottom (kFooterH - 2);
    g.setColour (getTheme().surface4);
    g.fillRect (row.getX(), row.getY() - 1, row.getWidth(), 1);
    for (const auto* button : buttons)
        if (button->isVisible() && button->getRight() < row.getRight())
            g.fillRect (button->getRight(), row.getY(), FlatCell::kDivider, row.getHeight());
}

juce::Rectangle<int> contentArea (juce::Rectangle<int> bounds, bool hasFooter)
{
    return bounds.withTrimmedBottom (kShadow + (hasFooter ? kFooterH : 0)).reduced (kPadding);
}

void paintHeading (juce::Graphics& g, const juce::String& text, juce::Rectangle<int> area, juce::Colour colour)
{
    g.setColour (colour);
    g.setFont (IntersectLookAndFeel::makeFont (8.5f, true));
    g.drawText (text, area, juce::Justification::centredLeft, true);
}

//==============================================================================

Popover::Popover()
{
    setWantsKeyboardFocus (true);
}

void Popover::show (juce::Component& anchor, juce::Rectangle<int> anchorArea)
{
    // Inside the editor, like the menus: it inherits the UI scale and stays in the plugin window.
    juce::Component* parent = anchor.findParentComponentOfClass<juce::AudioProcessorEditor>();
    if (parent == nullptr)
        parent = anchor.getTopLevelComponent();
    if (parent == nullptr)
    {
        delete this;
        return;
    }

    previousFocus = juce::Component::getCurrentlyFocusedComponent();

    const auto area = parent->getLocalArea (&anchor, anchorArea);
    auto bounds = getBounds().withPosition (area.getRight() - getWidth(), area.getBottom() + kGap);
    if (bounds.getBottom() > parent->getHeight() - kGap)
        bounds.setY (area.getY() - kGap - getHeight());
    setBounds (bounds.constrainedWithin (parent->getLocalBounds().reduced (kGap)));

    parent->addAndMakeVisible (this);
    toFront (true);
    shown = true;
    enterModalState (true, nullptr, true);   // deleteWhenDismissed: the modal manager owns us now
}

void Popover::paint (juce::Graphics& g)
{
    paintBox (g, getLocalBounds());
    if (! footer.empty())
        paintFooter (g, getLocalBounds(), footer);
}

void Popover::resized()
{
    layoutFooter (getLocalBounds(), footer);
}

void Popover::setFooter (std::vector<juce::TextButton*> buttons)
{
    footer = std::move (buttons);
    for (auto* button : footer)
    {
        button->setWantsKeyboardFocus (false);
        addAndMakeVisible (*button);
    }
}

bool Popover::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::returnKey)
    {
        returnKeyPressed();
        return true;
    }
    if (key == juce::KeyPress::escapeKey)
    {
        dismiss();
        return true;
    }
    return false;
}

void Popover::inputAttemptWhenModal()
{
    dismiss();   // a click anywhere else cancels
}

void Popover::parentHierarchyChanged()
{
    if (shown && getParentComponent() == nullptr)
        dismiss();   // the editor went away (window closed) while asking
}

void Popover::dismiss()
{
    if (! isCurrentlyModal())
        return;

    auto focus = previousFocus;
    exitModalState (0);
    if (focus != nullptr && focus->isShowing())
        focus->grabKeyboardFocus();
}

void Popover::dismissAndRun (std::function<void()> action)
{
    dismiss();
    if (action != nullptr)
        action();
}

juce::Rectangle<int> Popover::getContentArea() const
{
    return contentArea (getLocalBounds(), ! footer.empty());
}
} // namespace Callout

//==============================================================================

namespace
{
constexpr int kConfirmWidth = 248;
constexpr int kMessageH = 26;   // two lines
constexpr int kConfirmHeight = 2 * Callout::kPadding + kMessageH + Callout::kFooterH + Callout::kShadow;

class ConfirmPopover final : public Callout::Popover
{
public:
    ConfirmPopover (const juce::String& messageIn, const juce::String& confirmText, std::function<void()> onConfirmIn)
        : message (messageIn), onConfirm (std::move (onConfirmIn))
    {
        confirmButton.setButtonText (confirmText);
        FlatCell::style (cancelButton);
        FlatCell::style (confirmButton, FlatCell::Tone::destructive);
        setFooter ({ &cancelButton, &confirmButton });
        confirmButton.setTooltip ("Return");
        cancelButton.setTooltip ("Esc");

        cancelButton.onClick = [this] { dismiss(); };
        confirmButton.onClick = [this] { returnKeyPressed(); };

        setSize (kConfirmWidth, kConfirmHeight);
    }

    void paint (juce::Graphics& g) override
    {
        Popover::paint (g);
        g.setColour (getTheme().text2);
        g.setFont (IntersectLookAndFeel::makeFont (9.5f));
        g.drawFittedText (message, messageArea, juce::Justification::topLeft, 2, 1.0f);
    }

    void resized() override
    {
        Popover::resized();
        messageArea = getContentArea();
    }

private:
    void returnKeyPressed() override
    {
        dismissAndRun (onConfirm);
    }

    juce::String message;
    std::function<void()> onConfirm;
    juce::TextButton cancelButton { "CANCEL" };
    juce::TextButton confirmButton;
    juce::Rectangle<int> messageArea;
};
} // namespace

void showConfirmCallout (juce::Component& anchor, juce::Rectangle<int> anchorArea,
                         const juce::String& message, const juce::String& confirmText,
                         std::function<void()> onConfirm)
{
    auto* popover = new ConfirmPopover (message, confirmText, std::move (onConfirm));
    popover->show (anchor, anchorArea);
}
