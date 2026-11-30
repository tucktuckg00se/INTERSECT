#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <utility>

// The sample lane's chip icons, drawn on a 16 x 16 grid in the chip's text colour. The stroke
// paths are SVG path data, kept as they were approved in the icon preview; dots and bars are
// filled shapes. Message thread.
namespace ChipIcons
{
enum class Icon
{
    audio,    // a waveform
    slices,   // two slice edges joined by a thick bar on top
    midi,     // note bars, unaligned
    stems,    // two waveforms stacked
    mix,      // three faders
    remove,   // X
    cancel    // a stop square
};

namespace detail
{
struct Shape
{
    juce::Path stroke;
    juce::Path fill;
    float strokeWidth = 1.0f;   // in grid units
};

inline Shape makeShape (const char* svgStroke, float strokeWidth)
{
    Shape shape;
    if (svgStroke != nullptr)
        shape.stroke = juce::Drawable::parseSVGPath (svgStroke);
    shape.strokeWidth = strokeWidth;
    return shape;
}

inline const Shape& shapeFor (Icon icon)
{
    static const std::array<Shape, 7> shapes = []
    {
        std::array<Shape, 7> s;
        s[(size_t) Icon::audio] = makeShape ("M1 8H2.6L4 4.5L5.6 12L7.2 2.5L8.8 13.5L10.4 5L12 11L13.4 8H15", 1.6f);
        s[(size_t) Icon::slices] = makeShape ("M3 3V14M13 3V14", 1.5f);
        s[(size_t) Icon::slices].fill.addRectangle (2.25f, 1.5f, 11.5f, 3.0f);
        s[(size_t) Icon::midi] = makeShape ("M2 4H8M6.5 8H14M3.5 12H10", 2.2f);
        s[(size_t) Icon::stems] = makeShape ("M1 4.5H3L4.5 2.5L6 6.5L7.5 2L9 7L10.5 3L12 6L13.5 4.5H15"
                                             "M1 11.5H3L4.5 9.5L6 13.5L7.5 9L9 14L10.5 10L12 13L13.5 11.5H15", 1.4f);
        s[(size_t) Icon::mix] = makeShape ("M3.5 2V14M8 2V14M12.5 2V14", 1.2f);
        for (const auto& [x, y] : { std::pair { 3.5f, 10.5f }, std::pair { 8.0f, 5.0f }, std::pair { 12.5f, 8.5f } })
            s[(size_t) Icon::mix].fill.addEllipse (x - 2.0f, y - 2.0f, 4.0f, 4.0f);
        s[(size_t) Icon::remove] = makeShape ("M4.5 4.5L11.5 11.5M11.5 4.5L4.5 11.5", 1.8f);
        s[(size_t) Icon::cancel] = makeShape (nullptr, 1.0f);
        s[(size_t) Icon::cancel].fill.addRectangle (4.0f, 4.0f, 8.0f, 8.0f);
        return s;
    }();
    return shapes[(size_t) icon];
}
} // namespace detail

/** Draws `icon` centred in `area` (the largest square that fits). */
inline void draw (juce::Graphics& g, Icon icon, juce::Rectangle<float> area, juce::Colour colour)
{
    const float side = juce::jmin (area.getWidth(), area.getHeight());
    if (side <= 0.0f)
        return;

    const auto& shape = detail::shapeFor (icon);
    const float scale = side / 16.0f;
    const auto box = area.withSizeKeepingCentre (side, side);
    const auto toArea = juce::AffineTransform::scale (scale).translated (box.getX(), box.getY());
    g.setColour (colour);

    if (! shape.stroke.isEmpty())
    {
        auto stroke = shape.stroke;
        stroke.applyTransform (toArea);
        // A floor keeps thin strokes (MIX's faders) from fading out at 1x on ordinary screens.
        g.strokePath (stroke, juce::PathStrokeType (juce::jmax (0.85f, shape.strokeWidth * scale),
                                                    juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    if (! shape.fill.isEmpty())
    {
        auto fill = shape.fill;
        fill.applyTransform (toArea);
        g.fillPath (fill);
    }
}
} // namespace ChipIcons
