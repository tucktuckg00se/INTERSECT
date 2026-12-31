#include "IntersectLookAndFeel.h"
#include "FlatCell.h"
#include "BinaryData.h"
#include <juce_audio_processors/juce_audio_processors.h>

static ThemeData globalTheme = ThemeData::darkTheme();

namespace
{
float measureTextWidth (const juce::Font& font, const juce::String& text)
{
    juce::GlyphArrangement glyphs;
    glyphs.addLineOfText (font, text, 0.0f, 0.0f);
    return glyphs.getBoundingBox (0, -1, true).getWidth();
}
}

ThemeData& getTheme() { return globalTheme; }
void setTheme (const ThemeData& t) { globalTheme = t; }

juce::Typeface::Ptr IntersectLookAndFeel::sRegularTypeface;
juce::Typeface::Ptr IntersectLookAndFeel::sBoldTypeface;

IntersectLookAndFeel::IntersectLookAndFeel()
{
    refreshThemeColours();

    regularTypeface = juce::Typeface::createSystemTypefaceFor (
        BinaryData::Inter_24ptRegular_ttf, BinaryData::Inter_24ptRegular_ttfSize);
    boldTypeface = juce::Typeface::createSystemTypefaceFor (
        BinaryData::Inter_24ptBold_ttf, BinaryData::Inter_24ptBold_ttfSize);

    sRegularTypeface = regularTypeface;
    sBoldTypeface = boldTypeface;
}

void IntersectLookAndFeel::refreshThemeColours()
{
    setColour (juce::ResizableWindow::backgroundColourId, getTheme().surface1);
    setColour (juce::TextEditor::highlightedTextColourId, getTheme().text2);
    setColour (juce::CaretComponent::caretColourId, getTheme().accent);
}

IntersectLookAndFeel::~IntersectLookAndFeel()
{
    if (sRegularTypeface == regularTypeface)
        sRegularTypeface = nullptr;

    if (sBoldTypeface == boldTypeface)
        sBoldTypeface = nullptr;

    regularTypeface = nullptr;
    boldTypeface = nullptr;
}

juce::Font IntersectLookAndFeel::makeFont (float pointSize, bool bold)
{
    auto tf = bold ? sBoldTypeface : sRegularTypeface;
    if (tf != nullptr)
        return juce::Font (juce::FontOptions (tf).withPointHeight (pointSize));
    return juce::Font (juce::FontOptions().withHeight (pointSize));
}

juce::Font IntersectLookAndFeel::fitFontToWidth (const juce::String& text, float maxPointSize,
                                                 float minPointSize, int width, bool bold)
{
    auto font = makeFont (maxPointSize, bold);
    if (width <= 0 || text.isEmpty())
        return font;

    auto size = maxPointSize;
    while (size > minPointSize && measureTextWidth (font, text) > (float) width)
    {
        size -= 0.25f;
        font = makeFont (size, bold);
    }

    return font;
}

juce::Typeface::Ptr IntersectLookAndFeel::getTypefaceForFont (const juce::Font& f)
{
    if (f.isBold())
        return boldTypeface;
    return regularTypeface;
}

void IntersectLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& button,
                                                  const juce::Colour& /*bgColour*/,
                                                  bool isHighlighted, bool isDown)
{
    FlatCell::paintButton (g, button, isHighlighted || isDown);
}

void IntersectLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& button,
                                            bool isHighlighted, bool isDown)
{
    g.setColour (FlatCell::textColour (FlatCell::stateOf (button, isHighlighted || isDown)));
    const float automaticHeight = juce::jlimit (8.5f, 11.0f, button.getHeight() * 0.44f);
    auto font = fitFontToWidth (button.getButtonText(),
                                (float) button.getProperties().getWithDefault (FlatCell::fontHeightProperty(), automaticHeight),
                                7.0f,
                                button.getWidth() - 12,
                                false);
    g.setFont (font);
    const auto text = button.getButtonText();
    if (text.length() == 1 || text == "...")   // an M, a cross, an arrow
        FlatCell::drawCentredShape (g, text, button.getLocalBounds().toFloat());
    else
        g.drawFittedText (text, button.getLocalBounds(), juce::Justification::centred, 1);
}

void IntersectLookAndFeel::drawScrollbar (juce::Graphics& g, juce::ScrollBar& bar, int x, int y, int width, int height,
                                          bool isVertical, int thumbStart, int thumbSize, bool isMouseOver, bool isMouseDown)
{
    const auto thumb = isVertical ? juce::Rectangle<int> (x, thumbStart, width, thumbSize)
                                  : juce::Rectangle<int> (thumbStart, y, thumbSize, height);
    const auto colour = bar.findColour (juce::ScrollBar::thumbColourId);
    g.setColour (isMouseOver || isMouseDown ? colour.brighter (0.25f) : colour);
    g.fillRect (thumb.reduced (1));
}

void IntersectLookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int width, int height)
{
    auto bounds = juce::Rectangle<float> (0.0f, 0.0f, (float) width, (float) height);
    g.setColour (juce::Colours::black.withAlpha (0.24f));
    g.fillRect (bounds.translated (0.0f, 2.0f));

    g.setColour (getTheme().surface2.brighter (0.03f).withAlpha (0.985f));
    g.fillRect (bounds);

    g.setColour (getTheme().surface1.withAlpha (0.35f));
    g.drawRect (bounds.reduced (0.5f), 1.0f);

    g.setColour (getTheme().surface5.withAlpha (0.9f));
    g.drawRect (bounds, 1.0f);
}

void IntersectLookAndFeel::drawPopupMenuItem (juce::Graphics& g, const juce::Rectangle<int>& area,
                                               bool isSeparator, bool isActive, bool isHighlighted,
                                               bool isTicked, bool hasSubMenu,
                                               const juce::String& text, const juce::String& /*shortcutText*/,
                                               const juce::Drawable* /*icon*/, const juce::Colour* /*textColour*/)
{
    if (isSeparator)
    {
        auto line = area.reduced (12, 0);
        line = line.withHeight (1).withY (area.getCentreY());
        g.setColour (getTheme().surface5.withAlpha (0.9f));
        g.fillRect (line);
        return;
    }

    if (isHighlighted && isActive)
        FlatCell::paintBackground (g, area, { false, true });

    auto row = area.reduced (6, 2);
    auto glyphBounds = row.removeFromLeft (18);
    auto arrowBounds = hasSubMenu ? row.removeFromRight (14) : juce::Rectangle<int>();
    auto textBounds = row.reduced (6, 0);

    if (isTicked)
    {
        auto dotBounds = glyphBounds.withSizeKeepingCentre (8, 8);
        g.setColour (getTheme().accent.withAlpha (isActive ? 1.0f : 0.45f));
        g.fillEllipse (dotBounds.toFloat());
    }

    auto textColour = isActive ? getTheme().text2
                               : getTheme().text0.withAlpha (0.62f);
    if (isTicked && isActive)
        textColour = getTheme().accent.brighter (0.1f);
    if (isHighlighted && isActive)
        textColour = FlatCell::textColour ({ false, true });

    if (hasSubMenu && arrowBounds.getWidth() > 0)
    {
        juce::Path arrow;
        const float x = (float) arrowBounds.getX() + 4.0f;
        const float y = (float) arrowBounds.getCentreY();
        const float w = 4.0f;
        const float h = 5.0f;
        arrow.startNewSubPath (x, y - h);
        arrow.lineTo (x + w, y);
        arrow.lineTo (x, y + h);
        g.setColour (textColour.withAlpha (isActive ? 0.9f : 0.5f));
        g.strokePath (arrow, juce::PathStrokeType (1.2f));
    }

    g.setColour (textColour);
    g.setFont (getPopupMenuFont());
    g.drawFittedText (text, textBounds, juce::Justification::centredLeft, 1);
}

void IntersectLookAndFeel::drawPopupMenuSectionHeader (juce::Graphics& g,
                                                        const juce::Rectangle<int>& area,
                                                        const juce::String& sectionName)
{
    auto bounds = area.reduced (12, 0);
    auto labelFont = makeFont (8.75f, true);
    const auto labelText = sectionName.toUpperCase();
    const int labelWidth = juce::roundToInt (measureTextWidth (labelFont, labelText));

    g.setFont (labelFont);
    g.setColour (getTheme().text0.brighter (0.08f).withAlpha (0.92f));
    g.drawText (labelText, bounds.removeFromLeft (labelWidth + 8),
                juce::Justification::bottomLeft, true);

    auto ruleBounds = bounds.withHeight (1).withY (area.getBottom() - 5);
    if (ruleBounds.getWidth() > 0)
    {
        g.setColour (getTheme().surface5.withAlpha (0.8f));
        g.fillRect (ruleBounds);
    }
}

juce::Font IntersectLookAndFeel::getPopupMenuFont()
{
    return makeFont (12.0f);
}

juce::PopupMenu::Options IntersectLookAndFeel::makeEditorMenuOptions (juce::Component& owner,
                                                                      int minimumWidth,
                                                                      int standardItemHeight)
{
    juce::Component* parent = owner.findParentComponentOfClass<juce::AudioProcessorEditor>();
    jassert (parent != nullptr); // all menu-owning components live inside the editor
    if (parent == nullptr)
        parent = owner.getTopLevelComponent();

    auto options = juce::PopupMenu::Options()
                       .withParentComponent (parent)
                       .withDeletionCheck (owner)
                       .withMaximumNumColumns (1);

    if (minimumWidth > 0)
        options = options.withMinimumWidth (minimumWidth);
    if (standardItemHeight > 0)
        options = options.withStandardItemHeight (standardItemHeight);

    return options;
}

void IntersectLookAndFeel::fillTextEditorBackground (juce::Graphics& g, int width, int height, juce::TextEditor& textEditor)
{
    g.setColour (textEditor.findColour (juce::TextEditor::backgroundColourId));
    g.fillRect (0, 0, width, height);
}

void IntersectLookAndFeel::drawTextEditorOutline (juce::Graphics& g, int width, int height, juce::TextEditor& textEditor)
{
    if (! textEditor.isEnabled())
        return;

    const bool focused = textEditor.hasKeyboardFocus (true) && ! textEditor.isReadOnly();
    auto outline = textEditor.findColour (focused ? juce::TextEditor::focusedOutlineColourId
                                                  : juce::TextEditor::outlineColourId);

    if (outline.isTransparent())
        return;

    g.setColour (outline.withAlpha (focused ? 0.92f : 0.72f));
    g.drawRect (0, 0, width, height, 1);
}

void IntersectLookAndFeel::drawTooltip (juce::Graphics& g, const juce::String& text, int width, int height)
{
    g.fillAll (getTheme().surface2.brighter (0.1f));
    g.setColour (getTheme().surface5);
    g.drawRect (0, 0, width, height, 1);
    g.setColour (getTheme().text2);
    g.setFont (makeFont (11.0f));
    g.drawText (text, 4, 0, width - 8, height, juce::Justification::centredLeft);
}

juce::Rectangle<int> IntersectLookAndFeel::getTooltipBounds (const juce::String& text,
                                                              juce::Point<int> screenPos,
                                                              juce::Rectangle<int> parentArea)
{
    juce::GlyphArrangement glyphs;
    glyphs.addLineOfText (makeFont (11.0f), text, 0.0f, 0.0f);
    int w = juce::roundToInt (glyphs.getBoundingBox (0, -1, true).getWidth()) + 14;
    int h = 20;
    int x = screenPos.x;
    int y = screenPos.y + 18;

    if (x + w > parentArea.getRight())
        x = parentArea.getRight() - w;
    if (y + h > parentArea.getBottom())
        y = screenPos.y - h - 4;

    return { x, y, w, h };
}
