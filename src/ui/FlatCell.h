#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "IntersectLookAndFeel.h"
#include <cmath>

/**
    The editor's flat button: a square cell split from its neighbours by a 1 px line, whose
    background changes under the mouse or while it's on. The action row (ADD, LAZY, ...), the top
    bar, the strips over the waveform and the popovers all draw it through here, so they can't
    drift apart. Colours come from the theme at paint time.

    A juce::TextButton becomes one with style(); IntersectLookAndFeel then draws it with these
    functions. Leave kDivider pixels between two cells and paint a divider there.
*/
namespace FlatCell
{
constexpr int kDivider = 1;

enum class Tone { normal, primary, destructive };

struct State
{
    bool on = false;
    bool hovered = false;
    Tone tone = Tone::normal;
};

inline void paintBackground (juce::Graphics& g, juce::Rectangle<int> bounds, const State& state)
{
    if (! state.on && ! state.hovered)
        return;
    g.setColour (state.on ? getTheme().surface4 : getTheme().surface5);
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

/** Text on a hovered cell: the wanted colour if it can be read there, else the theme's most readable
    one. Themes differ a lot in how far surface5 is from their text and accent colours. */
inline juce::Colour hoverTextColour (juce::Colour wanted)
{
    const auto& theme = getTheme();
    if (contrast (wanted, theme.surface5) >= 3.0f)
        return wanted;
    return contrast (theme.text2, theme.surface5) >= contrast (theme.surface0, theme.surface5) ? theme.text2 : theme.surface0;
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
    if (state.on)
        return theme.accent;
    const auto colour = state.tone == Tone::primary       ? theme.accent
                        : state.tone == Tone::destructive ? destructiveColour()
                        : state.hovered                   ? theme.text2
                                                          : theme.text0;
    return state.hovered ? hoverTextColour (colour) : colour;
}

/** The line between two cells, in the kDivider gap left at x. */
inline void paintDivider (juce::Graphics& g, int x, int y, int height)
{
    g.setColour (getTheme().surface3);
    g.fillRect (x, y, kDivider, height);
}

/** The body of a strip of cells, with a line along its top; what's below draws its own. */
inline void paintStrip (juce::Graphics& g, juce::Rectangle<int> bounds)
{
    g.setColour (getTheme().surface2);
    g.fillRect (bounds);
    g.setColour (getTheme().surface3);
    g.fillRect (bounds.withHeight (kDivider));
}

inline const juce::Identifier& toneProperty()
{
    static const juce::Identifier id ("intersectFlatCellTone");
    return id;
}

inline const juce::Identifier& fontHeightProperty()
{
    static const juce::Identifier id ("intersectFlatCellFontHeight");
    return id;
}

/** Makes a TextButton a flat cell. The text's size follows the button's height unless given. */
inline void style (juce::TextButton& button, Tone tone = Tone::normal, float fontHeight = 0.0f)
{
    button.getProperties().set (toneProperty(), (int) tone);
    if (fontHeight > 0.0f)
        button.getProperties().set (fontHeightProperty(), fontHeight);
    button.repaint();
}

inline bool isFlat (const juce::Button& button)
{
    return button.getProperties().contains (toneProperty());
}

inline const juce::Identifier& squareProperty()
{
    static const juce::Identifier id ("intersectSquare");
    return id;
}

/** Square corners for a text field, filled button or dropdown that sits among flat cells. */
inline void makeSquare (juce::Component& component)
{
    component.getProperties().set (squareProperty(), true);
}

/** The corner radius to draw a component's box with: its usual one, or 0 after makeSquare(). */
inline float cornerRadius (const juce::Component& component, float usual)
{
    return component.getProperties().contains (squareProperty()) ? 0.0f : usual;
}

inline State stateOf (const juce::Button& button, bool hovered)
{
    return { button.getToggleState(), hovered, (Tone) (int) button.getProperties()[toneProperty()] };
}
} // namespace FlatCell
