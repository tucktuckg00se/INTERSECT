#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "BrowserIcons.h"
#include "../FlatCell.h"

/** A flat cell (FlatCell.h) with a BrowserIcons icon, next to the text buttons of a toolbar. */
class IconButton : public juce::Button
{
public:
    IconButton (const juce::String& name, BrowserIcons::Icon iconIn)
        : juce::Button (name), icon (iconIn)
    {
    }

    void paintButton (juce::Graphics& g, bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override
    {
        const bool hovered = shouldDrawButtonAsHighlighted || shouldDrawButtonAsDown;
        FlatCell::paintButton (g, *this, hovered);
        const float inset = (float) juce::jmin (getWidth(), getHeight()) * 0.22f;
        BrowserIcons::draw (g, icon, getLocalBounds().toFloat().reduced (inset),
                            FlatCell::textColour (FlatCell::stateOf (*this, hovered)));
    }

private:
    BrowserIcons::Icon icon;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (IconButton)
};
