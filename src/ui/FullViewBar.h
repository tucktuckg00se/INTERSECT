#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "FlatCell.h"

/**
    The strips shared by the full views (FILES, STEMS, SET): a toolbar along the top and a bar along
    the bottom with the view's own items on the left and CLOSE in the corner. Both hold flat cells
    (FlatCell.h). One definition keeps the three views identical.
*/
namespace FullViewBar
{
constexpr int kHeight = 22;          // the bottom bar, like the action row it covers
constexpr int kToolbarHeight = 21;   // 20 px of cells and the line below them
constexpr int kCloseWidth = 60;

/** Takes a cell off one end of a strip, leaving room for the line next to it. */
inline juce::Rectangle<int> cellFromRight (juce::Rectangle<int>& strip, int width)
{
    const auto cell = strip.removeFromRight (width);
    strip.removeFromRight (FlatCell::kDivider);
    return cell;
}

inline juce::Rectangle<int> cellFromLeft (juce::Rectangle<int>& strip, int width)
{
    const auto cell = strip.removeFromLeft (width);
    strip.removeFromLeft (FlatCell::kDivider);
    return cell;
}

/** The area inside the bottom bar that cells are laid out in. */
inline juce::Rectangle<int> content (juce::Rectangle<int> bar) { return bar.withTrimmedTop (FlatCell::kDivider); }

/** The area inside a toolbar that cells are laid out in. */
inline juce::Rectangle<int> toolbarContent (juce::Rectangle<int> toolbar) { return toolbar.withTrimmedBottom (FlatCell::kDivider); }

inline void paintBar (juce::Graphics& g, juce::Rectangle<int> bar) { FlatCell::paintStrip (g, bar); }

inline void paintToolbar (juce::Graphics& g, juce::Rectangle<int> toolbar)
{
    g.setColour (getTheme().surface2);
    g.fillRect (toolbar);
    g.setColour (getTheme().surface3);
    g.fillRect (toolbar.removeFromBottom (FlatCell::kDivider));
}

/** The line between two columns of a full view. */
inline void paintColumnLine (juce::Graphics& g, int x, int y, int height)
{
    g.setColour (getTheme().surface4.withAlpha (0.85f));
    g.fillRect (x, y, 1, height);
}

/** A list or group heading. */
inline void paintHeading (juce::Graphics& g, const juce::String& text, juce::Rectangle<int> area)
{
    g.setColour (getTheme().text0.withAlpha (0.85f));
    g.setFont (IntersectLookAndFeel::makeFont (8.0f, true));
    g.drawText (text.toUpperCase(), area, juce::Justification::centredLeft, true);
}

/** Colours for a text field that fills a cell of a toolbar: no outline until it has the focus. */
inline void colourField (juce::TextEditor& field)
{
    const auto& theme = getTheme();
    field.setColour (juce::TextEditor::backgroundColourId, theme.surface1.withAlpha (0.92f));
    field.setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
    field.setColour (juce::TextEditor::focusedOutlineColourId, theme.accent.withAlpha (0.85f));
    field.setColour (juce::TextEditor::textColourId, theme.text2);
    field.setColour (juce::TextEditor::highlightColourId, theme.accent.withAlpha (0.35f));
}
} // namespace FullViewBar
