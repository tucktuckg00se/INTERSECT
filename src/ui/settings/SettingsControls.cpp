#include "SettingsControls.h"
#include "../FlatCell.h"
#include "../IntersectLookAndFeel.h"
#include <cmath>

namespace
{
constexpr float kButtonFontHeight = 8.8f;   // also on the taller cells of a list of items
constexpr int kActionW = 90;   // the buttons of a list of items line up

juce::Font cellFont()   { return IntersectLookAndFeel::makeFont (8.5f, true); }
}

namespace SettingsUi
{
float measureTextWidth (const juce::Font& font, const juce::String& text)
{
    juce::GlyphArrangement glyphs;
    glyphs.addLineOfText (font, text, 0.0f, 0.0f);
    return glyphs.getBoundingBox (0, -1, true).getWidth();
}

void paintTexts (juce::Graphics& g, const std::vector<PaintedText>& texts)
{
    for (const auto& t : texts)
    {
        switch (t.style)
        {
            case TextStyle::section:
                g.setColour (getTheme().text0.withAlpha (0.85f));
                g.setFont (IntersectLookAndFeel::makeFont (8.0f, true));
                break;
            case TextStyle::label:
                g.setColour (getTheme().text2.withAlpha (0.72f));
                g.setFont (IntersectLookAndFeel::makeFont (8.5f, true));
                break;
            case TextStyle::hint:
                g.setColour (getTheme().text0);
                g.setFont (IntersectLookAndFeel::makeFont (8.5f));
                break;
            case TextStyle::warning:
                g.setColour (getTheme().color5.brighter (0.1f));
                g.setFont (IntersectLookAndFeel::makeFont (8.5f));
                break;
            case TextStyle::value:
                g.setColour (getTheme().text1.brighter (0.3f));
                g.setFont (IntersectLookAndFeel::makeFont (9.5f));
                break;
            case TextStyle::title:
                g.setColour (getTheme().text2);
                g.setFont (IntersectLookAndFeel::makeFont (14.0f, true));
                break;
            case TextStyle::accent:
                g.setColour (getTheme().accent);
                g.setFont (IntersectLookAndFeel::makeFont (9.5f, true));
                break;
        }
        g.drawText (t.text, t.bounds, juce::Justification::centredLeft, true);
    }
}

void styleButton (juce::TextButton& button, bool accent)
{
    button.setWantsKeyboardFocus (false);
    FlatCell::style (button, accent ? FlatCell::Tone::primary : FlatCell::Tone::normal, FlatCell::Frame::box, kButtonFontHeight);
}

int buttonWidthFor (const juce::String& text, int minWidth)
{
    return juce::jmax (minWidth, juce::roundToInt (measureTextWidth (IntersectLookAndFeel::makeFont (kButtonFontHeight), text)) + 22);
}

juce::Rectangle<int> placeButtonsRight (juce::Rectangle<int> area, std::initializer_list<juce::TextButton*> buttons)
{
    // The list reads left to right, like the buttons on screen.
    std::vector<juce::TextButton*> ordered (buttons);
    for (auto it = ordered.rbegin(); it != ordered.rend(); ++it)
    {
        auto* button = *it;
        if (! button->isVisible())
            continue;
        button->setBounds (area.removeFromRight (buttonWidthFor (button->getButtonText())));
        area.setRight (area.getRight() + FlatCell::kDivider);   // the next one shares its line
    }
    return area;
}

RowLayout::RowLayout (juce::Rectangle<int> areaIn, std::vector<PaintedText>& textsIn)
    : area (areaIn), texts (textsIn), y (areaIn.getY())
{
    texts.clear();
}

void RowLayout::section (const juce::String& title)
{
    if (y > area.getY())
        y += 6;   // a little extra air above every heading but the first
    texts.push_back ({ title.toUpperCase(), { area.getX(), y, area.getWidth(), kSectionH }, TextStyle::section });
    y += kSectionH + 6;
}

juce::Rectangle<int> RowLayout::row (const juce::String& label, int height)
{
    texts.push_back ({ label.toUpperCase(), { area.getX(), y, kLabelW - 8, kRowH }, TextStyle::label });
    lastControl = { area.getX() + kLabelW, y, getControlWidth(), height };
    y += height + kRowGap;
    return lastControl;
}

juce::Rectangle<int> RowLayout::fullRow (int height)
{
    lastControl = { area.getX(), y, area.getWidth(), height };
    y += height + kRowGap;
    return lastControl;
}

void RowLayout::hint (const juce::String& text, bool warning)
{
    if (text.isEmpty())
        return;

    y += 3 - kRowGap;   // tuck under the control it explains
    texts.push_back ({ text, { lastControl.getX(), y, lastControl.getWidth(), kHintH },
                       warning ? TextStyle::warning : TextStyle::hint });
    y += kHintH + kRowGap;
}
} // namespace SettingsUi

//==============================================================================

void SegmentedControl::setOptions (const juce::StringArray& labels)
{
    if (labels == options)
        return;
    options = labels;
    if (selected >= options.size())
        selected = -1;
    hovered = -1;
    repaint();
}

void SegmentedControl::setSelectedIndex (int index)
{
    index = juce::isPositiveAndBelow (index, options.size()) ? index : -1;
    if (index != selected)
    {
        selected = index;
        repaint();
    }
}

juce::Rectangle<int> SegmentedControl::cellBounds (int index) const
{
    // Neighbours overlap by the line they share.
    const int span = getWidth() - FlatCell::kDivider;
    const int left = span * index / options.size();
    const int right = span * (index + 1) / options.size();
    return { left, 0, right - left + FlatCell::kDivider, getHeight() };
}

int SegmentedControl::cellAt (juce::Point<int> position) const
{
    for (int i = 0; i < options.size(); ++i)
        if (cellBounds (i).contains (position))
            return i;
    return -1;
}

void SegmentedControl::paint (juce::Graphics& g)
{
    g.setFont (cellFont());
    for (int i = 0; i < options.size(); ++i)
    {
        const FlatCell::State state { i == selected, i == hovered && i != selected, FlatCell::Tone::normal, isEnabled() };
        const auto cell = cellBounds (i);
        FlatCell::paintBox (g, cell);
        FlatCell::paintBackground (g, cell.reduced (FlatCell::kDivider), state);
        g.setColour (FlatCell::textColour (state));
        g.drawText (options[i], cell.reduced (4, 0), juce::Justification::centred, true);
    }
}

void SegmentedControl::mouseDown (const juce::MouseEvent& e)
{
    const int index = cellAt (e.getPosition());
    if (index < 0 || index == selected)
        return;

    selected = index;
    repaint();
    if (onChange != nullptr)
        onChange (index);
}

void SegmentedControl::mouseMove (const juce::MouseEvent& e)
{
    const int index = cellAt (e.getPosition());
    if (index != hovered)
    {
        hovered = index;
        repaint();
    }
}

void SegmentedControl::mouseExit (const juce::MouseEvent&)
{
    if (hovered >= 0)
    {
        hovered = -1;
        repaint();
    }
}

//==============================================================================

void DropdownField::setOptions (const juce::StringArray& labels)
{
    if (labels == options)
        return;
    options = labels;
    if (selected >= options.size())
        selected = -1;
    repaint();
}

void DropdownField::setSelectedIndex (int index)
{
    index = juce::isPositiveAndBelow (index, options.size()) ? index : -1;
    if (index != selected)
    {
        selected = index;
        repaint();
    }
}

void DropdownField::paint (juce::Graphics& g)
{
    const bool hovered = isMouseOver() && isEnabled();
    FlatCell::paintBox (g, getLocalBounds());
    FlatCell::paintBackground (g, getLocalBounds().reduced (FlatCell::kDivider), { false, hovered });

    auto area = getLocalBounds().reduced (8, 0);
    const auto chevronArea = area.removeFromRight (10).toFloat().withSizeKeepingCentre (8.0f, 4.0f);
    juce::Path chevron;
    chevron.startNewSubPath (chevronArea.getTopLeft());
    chevron.lineTo (chevronArea.getCentreX(), chevronArea.getBottom());
    chevron.lineTo (chevronArea.getTopRight());
    g.setColour (hovered ? FlatCell::hoverTextColour (getTheme().text1) : getTheme().text1);
    g.strokePath (chevron, juce::PathStrokeType (1.3f));

    area.removeFromRight (6);
    const bool hasValue = juce::isPositiveAndBelow (selected, options.size());
    const auto colour = hasValue ? getTheme().text2 : getTheme().text0;
    g.setColour (hovered ? FlatCell::hoverTextColour (colour) : colour);
    g.setFont (IntersectLookAndFeel::makeFont (9.5f));
    g.drawText (hasValue ? options[selected] : placeholder, area, juce::Justification::centredLeft, true);
}

void DropdownField::mouseDown (const juce::MouseEvent&)
{
    if (options.isEmpty())
        return;

    juce::PopupMenu menu;
    menu.setLookAndFeel (&getLookAndFeel());
    for (int i = 0; i < options.size(); ++i)
        menu.addItem (i + 1, options[i], true, i == selected);

    menu.showMenuAsync (IntersectLookAndFeel::makeEditorMenuOptions (*this, getWidth(), 22).withTargetComponent (this),
        [safe = juce::Component::SafePointer<DropdownField> (this)] (int result)
        {
            if (safe == nullptr || result <= 0 || result - 1 == safe->selected)
                return;

            safe->selected = result - 1;
            safe->repaint();
            if (safe->onChange != nullptr)
                safe->onChange (safe->selected);
        });
}

//==============================================================================

SettingsToggle::SettingsToggle()
{
    cells.setOptions ({ "OFF", "ON" });
    cells.setSelectedIndex (0);
    cells.onChange = [this] (int index)
    {
        if (onChange != nullptr)
            onChange (index == 1);
    };
    addAndMakeVisible (cells);
}

//==============================================================================

Stepper::Stepper()
{
    downButton.setButtonText (juce::String::charToString (0x2212));   // minus sign
    for (auto* button : { &downButton, &upButton })
    {
        SettingsUi::styleButton (*button);
        addAndMakeVisible (*button);
    }

    downButton.onClick = [this] { if (onStep != nullptr) onStep (-1); };
    upButton.onClick = [this] { if (onStep != nullptr) onStep (1); };
}

void Stepper::setValueText (const juce::String& text)
{
    if (text != valueText)
    {
        valueText = text;
        repaint();
    }
}

void Stepper::setCanStep (bool canGoDown, bool canGoUp)
{
    downButton.setEnabled (canGoDown);
    upButton.setEnabled (canGoUp);
}

void Stepper::paint (juce::Graphics& g)
{
    FlatCell::paintBox (g, getLocalBounds());
    g.setColour (getTheme().text2);
    g.setFont (IntersectLookAndFeel::makeFont (9.5f));
    g.drawText (valueText, getLocalBounds().reduced (downButton.getWidth(), 0), juce::Justification::centred, true);
}

void Stepper::resized()
{
    auto area = getLocalBounds();
    downButton.setBounds (area.removeFromLeft (24));
    upButton.setBounds (area.removeFromRight (24));
}

//==============================================================================

void PathField::setPath (const juce::File& folderIn, const juce::String& placeholderIn, bool markMissing)
{
    const bool nowMissing = markMissing && folderIn != juce::File() && ! folderIn.isDirectory();
    if (folderIn == folder && placeholderIn == placeholder && nowMissing == missing)
        return;

    folder = folderIn;
    placeholder = placeholderIn;
    missing = nowMissing;
    setTooltip (folder != juce::File() ? folder.getFullPathName() : juce::String());
    repaint();
}

void PathField::paint (juce::Graphics& g)
{
    g.setColour (getTheme().surface1.withAlpha (0.92f));
    g.fillRect (getLocalBounds());
    g.setColour (getTheme().surface4);
    g.drawRect (getLocalBounds(), 1);

    const auto textArea = getLocalBounds().reduced (7, 0);
    const auto font = IntersectLookAndFeel::makeFont (9.0f);
    g.setFont (font);

    if (folder == juce::File())
    {
        g.setColour (getTheme().text0);
        g.drawText (placeholder, textArea, juce::Justification::centredLeft, true);
        return;
    }

    // Drop leading characters until it fits, so the end of the path (the folder name) stays visible.
    auto text = folder.getFullPathName();
    if (SettingsUi::measureTextWidth (font, text) > (float) textArea.getWidth())
    {
        const juce::String ellipsis ("...");
        while (text.length() > 1 && SettingsUi::measureTextWidth (font, ellipsis + text) > (float) textArea.getWidth())
            text = text.substring (1);
        text = ellipsis + text;
    }

    g.setColour (missing ? getTheme().color5.brighter (0.1f) : getTheme().text2.withAlpha (0.88f));
    g.drawText (text, textArea, juce::Justification::centredLeft, false);
}

//==============================================================================

ItemRow::ItemRow()
{
    SettingsUi::styleButton (actionButton);
    addChildComponent (actionButton);
    actionButton.onClick = [this] { if (onAction != nullptr) onAction(); };
}

void ItemRow::setContent (const juce::String& newTitle, const juce::String& newStatus, bool highlightStatus)
{
    if (newTitle == title && newStatus == status && highlightStatus == highlight)
        return;

    title = newTitle;
    status = newStatus;
    highlight = highlightStatus;
    repaint();
}

void ItemRow::setAction (const juce::String& buttonText, bool enabled, bool accent)
{
    const bool visible = buttonText.isNotEmpty();
    const bool layoutChanged = visible != actionButton.isVisible() || buttonText != actionButton.getButtonText();

    actionButton.setButtonText (buttonText);
    actionButton.setVisible (visible);
    actionButton.setEnabled (enabled);
    SettingsUi::styleButton (actionButton, accent);

    if (layoutChanged)
        resized();
}

void ItemRow::setProgress (float newProgress)
{
    if (std::abs (newProgress - progress) > 0.001f)
    {
        progress = newProgress;
        repaint();
    }
}

void ItemRow::paint (juce::Graphics& g)
{
    FlatCell::paintBox (g, getLocalBounds());

    auto content = getLocalBounds().reduced (10, 4);
    if (actionButton.isVisible())
        content.setRight (actionButton.getX() - 10);

    g.setColour (getTheme().text2.withAlpha (0.9f));
    g.setFont (IntersectLookAndFeel::makeFont (9.5f));
    g.drawText (title, content.removeFromTop (13), juce::Justification::centredLeft, true);

    auto statusLine = content;
    if (progress >= 0.0f)
    {
        // Status on the left, a thin bar filling the rest of the line.
        const auto bar = statusLine.removeFromRight (juce::jmin (160, statusLine.getWidth() / 2))
                             .withSizeKeepingCentre (juce::jmin (160, statusLine.getWidth() / 2), 4);
        g.setColour (getTheme().surface4);
        g.fillRect (bar);
        g.setColour (getTheme().accent.withAlpha (0.8f));
        g.fillRect (bar.withWidth (juce::roundToInt ((float) bar.getWidth() * juce::jlimit (0.0f, 1.0f, progress))));
        statusLine.removeFromRight (8);
    }

    g.setColour (highlight ? getTheme().accent : getTheme().text0);
    g.setFont (IntersectLookAndFeel::makeFont (8.0f));
    g.drawText (status, statusLine, juce::Justification::centredLeft, true);
}

void ItemRow::resized()
{
    if (actionButton.isVisible())
    {
        actionButton.setBounds (getLocalBounds().removeFromRight (juce::jmax (kActionW, SettingsUi::buttonWidthFor (actionButton.getButtonText()))));
    }
    repaint();
}
