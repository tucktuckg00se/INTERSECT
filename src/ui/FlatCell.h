#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "IntersectLookAndFeel.h"
#include <cmath>

/**
    The editor's button: a square cell split from its neighbours by a 1 px line, whose background
    changes under the mouse or while it's on. Every button in the plugin is drawn through here, so
    they can't drift apart. Colours come from the theme at paint time.

    IntersectLookAndFeel draws every juce::TextButton this way; style() picks its tone and frame.
    Two ways to place cells:
    - in a strip (the action row, the top and bottom bars, a toolbar): on paintStrip(), with a
      kDivider gap between two cells and a line painted there;
    - on a page (settings): framed, each drawing its own box. Neighbours overlap by kDivider, so
      they share a line.
*/
namespace FlatCell
{
constexpr int kDivider = 1;

enum class Tone
{
    normal,
    primary,       // the main action: accent text
    destructive,   // warning text
    mute,          // an M: lit in the accent colour while on
};

enum class Frame { none, box };

struct State
{
    bool on = false;
    bool hovered = false;
    Tone tone = Tone::normal;
    bool enabled = true;
};

/** Behind a lit M. */
inline juce::Colour muteBackground()
{
    return getTheme().surface0.interpolatedWith (getTheme().accent, 0.42f);
}

inline juce::Colour backgroundColour (const State& state)
{
    if (state.on)
        return state.tone == Tone::mute ? muteBackground() : getTheme().surface4;
    return state.hovered ? getTheme().surface5 : juce::Colours::transparentBlack;
}

inline void paintBackground (juce::Graphics& g, juce::Rectangle<int> bounds, const State& state)
{
    g.setColour (backgroundColour (state));
    g.fillRect (bounds);
}

/** WCAG contrast ratio: 1 (the same) to 21 (black on white). */
inline float contrast (juce::Colour a, juce::Colour b)
{
    const auto luminance = [] (juce::Colour c)
    {
        const auto linear = [] (float v) { return v <= 0.03928f ? v / 12.92f : std::pow ((v + 0.055f) / 1.055f, 2.4f); };
        return 0.2126f * linear (c.getFloatRed()) + 0.7152f * linear (c.getFloatGreen()) + 0.0722f * linear (c.getFloatBlue());
    };
    const float la = luminance (a), lb = luminance (b);
    return (juce::jmax (la, lb) + 0.05f) / (juce::jmin (la, lb) + 0.05f);
}

/** The wanted text colour if it can be read on a background, else the theme's most readable one. */
inline juce::Colour readableOn (juce::Colour background, juce::Colour wanted)
{
    const auto& theme = getTheme();
    if (contrast (wanted, background) >= 3.0f)
        return wanted;
    return contrast (theme.text2, background) >= contrast (theme.surface0, background) ? theme.text2 : theme.surface0;
}

/** The accent for a small mark on a block or tint: lighter or darker, whichever stands out. */
inline juce::Colour accentMarkOn (juce::Colour background)
{
    const auto lighter = getTheme().accent.brighter (0.8f), darker = getTheme().accent.darker (0.4f);
    return readableOn (background, contrast (lighter, background) >= contrast (darker, background) ? lighter : darker);
}

/** Text on a hovered cell. Themes differ a lot in how far surface5 is from their text and accent colours. */
inline juce::Colour hoverTextColour (juce::Colour wanted)
{
    return readableOn (getTheme().surface5, wanted);
}

/** The warning colour as text, on the side of it that stands out from the background. */
inline juce::Colour destructiveColour()
{
    const auto& theme = getTheme();
    const auto lighter = theme.color5.brighter (0.25f);
    return contrast (lighter, theme.surface2) >= contrast (theme.color5, theme.surface2) ? lighter : theme.color5;
}

inline juce::Colour textColour (const State& state)
{
    const auto& theme = getTheme();
    if (! state.enabled)
        return theme.text0.withMultipliedAlpha (0.45f);
    if (state.on)
        return state.tone == Tone::mute ? accentMarkOn (muteBackground()) : theme.accent;
    const auto colour = state.tone == Tone::primary       ? theme.accent
                        : state.tone == Tone::destructive ? destructiveColour()
                        : state.hovered                   ? theme.text2
                        : state.tone == Tone::mute        ? theme.text1
                                                          : theme.text0;
    return state.hovered ? hoverTextColour (colour) : colour;
}

/** The line between two cells, in the kDivider gap left at x. */
inline void paintDivider (juce::Graphics& g, int x, int y, int height)
{
    g.setColour (getTheme().surface3);
    g.fillRect (x, y, kDivider, height);
}

/** The lines on both sides of a cell in a strip. A line past the strip's end isn't seen. */
inline void paintDividersAround (juce::Graphics& g, juce::Rectangle<int> cell)
{
    paintDivider (g, cell.getX() - kDivider, cell.getY(), cell.getHeight());
    paintDivider (g, cell.getRight(), cell.getY(), cell.getHeight());
}

/** The body of a strip of cells, with a line along its top; what's below draws its own. */
inline void paintStrip (juce::Graphics& g, juce::Rectangle<int> bounds)
{
    g.setColour (getTheme().surface2);
    g.fillRect (bounds);
    g.setColour (getTheme().surface3);
    g.fillRect (bounds.withHeight (kDivider));
}

/** A cell's box on a page: the strip colour in a frame that shows on every theme's surface0. */
inline void paintBox (juce::Graphics& g, juce::Rectangle<int> bounds)
{
    g.setColour (getTheme().surface2);
    g.fillRect (bounds);
    g.setColour (getTheme().surface4);
    g.drawRect (bounds, kDivider);
}

/** The bar behind a selected or hovered row of a list that lies on surface0. Tinted with the accent
    and the text colour, as the other surfaces barely show on some themes' surface0. */
inline void paintRow (juce::Graphics& g, juce::Rectangle<int> row, bool selected, bool hovered)
{
    if (! selected && ! hovered)
        return;
    g.setColour (selected ? getTheme().surface3.interpolatedWith (getTheme().accent, 0.14f)
                          : getTheme().text2.withAlpha (0.1f));
    g.fillRect (row);
}

/** Draws text in the current font with its actual shape in the middle of area. Fonts centre a whole
    line instead, which leaves a lone M, x or digit slightly off. */
inline void drawCentredShape (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> area)
{
    juce::GlyphArrangement glyphs;
    glyphs.addLineOfText (g.getCurrentFont(), text, 0.0f, 0.0f);
    juce::Path shape;
    glyphs.createPath (shape);
    const auto bounds = shape.getBounds();
    g.fillPath (shape, juce::AffineTransform::translation (area.getCentreX() - bounds.getCentreX(),
                                                           area.getCentreY() - bounds.getCentreY()));
}

/** A tick box, filled with the accent while ticked. */
inline void paintTickBox (juce::Graphics& g, juce::Rectangle<int> bounds, bool ticked, bool hovered, float alpha = 1.0f)
{
    const auto& theme = getTheme();
    const auto box = bounds.toFloat();
    g.setColour ((ticked ? theme.accent : theme.surface3).withMultipliedAlpha (alpha));
    g.fillRect (box);
    g.setColour ((ticked ? theme.accent : hovered ? theme.text2 : theme.text0).withMultipliedAlpha (alpha));
    g.drawRect (box, 1.0f);
    if (! ticked)
        return;
    juce::Path tick;
    tick.startNewSubPath (box.getX() + 2.5f, box.getCentreY());
    tick.lineTo (box.getX() + 4.6f, box.getBottom() - 2.8f);
    tick.lineTo (box.getRight() - 2.3f, box.getY() + 2.6f);
    g.setColour (theme.surface0);
    g.strokePath (tick, juce::PathStrokeType (1.6f));
}

/** The M that mutes a group member: no box until it's hovered or on. */
inline void paintMute (juce::Graphics& g, juce::Rectangle<int> area, bool muted, bool hovered, float alpha = 1.0f)
{
    const State state { muted, hovered, Tone::mute };
    g.setColour (backgroundColour (state).withMultipliedAlpha (alpha));
    g.fillRect (area);
    g.setColour (textColour (state).withMultipliedAlpha (alpha));
    g.setFont (IntersectLookAndFeel::makeFont (7.2f, true));
    drawCentredShape (g, "M", area.toFloat());
}

inline const juce::Identifier& toneProperty()
{
    static const juce::Identifier id ("intersectFlatCellTone");
    return id;
}

inline const juce::Identifier& frameProperty()
{
    static const juce::Identifier id ("intersectFlatCellFrame");
    return id;
}

inline const juce::Identifier& fontHeightProperty()
{
    static const juce::Identifier id ("intersectFlatCellFontHeight");
    return id;
}

/** Sets how a TextButton is drawn. The text's size follows the button's height unless given. */
inline void style (juce::Button& button, Tone tone = Tone::normal, Frame frame = Frame::none, float fontHeight = 0.0f)
{
    button.getProperties().set (toneProperty(), (int) tone);
    button.getProperties().set (frameProperty(), (int) frame);
    if (fontHeight > 0.0f)
        button.getProperties().set (fontHeightProperty(), fontHeight);
    button.repaint();
}

inline State stateOf (const juce::Button& button, bool hovered)
{
    return { button.getToggleState(), hovered, (Tone) (int) button.getProperties()[toneProperty()], button.isEnabled() };
}

/** The whole background of a button: its box, if it has one, and its state. */
inline void paintButton (juce::Graphics& g, const juce::Button& button, bool hovered)
{
    auto cell = button.getLocalBounds();
    if ((Frame) (int) button.getProperties()[frameProperty()] == Frame::box)
    {
        paintBox (g, cell);
        cell = cell.reduced (kDivider);
    }
    paintBackground (g, cell, stateOf (button, hovered));
}
} // namespace FlatCell
