#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <initializer_list>
#include <utility>

// The sample lane's icons: one set of solid, square-cornered shapes on an 11 x 11 grid of logical
// pixels, so whole-number positions stay sharp. Message thread.
namespace ChipIcons
{
enum class Icon
{
    audio,    // a waveform
    slices,   // three blocks side by side
    midi,     // three notes
    stems,    // two waveforms stacked
    mix,      // three faders
    remove,   // X
    cancel    // a stop square
};

constexpr int kSize = 11;

namespace detail
{
/** Bars around a middle line, one pixel wide with one pixel between them. */
inline void addWaveform (juce::Path& path, float middle, std::initializer_list<float> heights)
{
    float x = 0.0f;
    for (const float height : heights)
    {
        path.addRectangle (x, middle - height * 0.5f, 1.0f, height);
        x += 2.0f;
    }
}

inline const juce::Path& shapeFor (Icon icon)
{
    static const std::array<juce::Path, 7> shapes = []
    {
        std::array<juce::Path, 7> s;
        const auto shape = [&s] (Icon i) -> juce::Path& { return s[(size_t) i]; };

        addWaveform (shape (Icon::audio), 5.5f, { 3.0f, 7.0f, 11.0f, 5.0f, 9.0f, 3.0f });
        for (const float x : { 0.0f, 4.0f, 8.0f })
            shape (Icon::slices).addRectangle (x, 1.0f, 3.0f, 9.0f);
        shape (Icon::midi).addRectangle (0.0f, 1.0f, 5.0f, 2.0f);
        shape (Icon::midi).addRectangle (3.0f, 4.5f, 8.0f, 2.0f);
        shape (Icon::midi).addRectangle (1.0f, 8.0f, 6.0f, 2.0f);
        addWaveform (shape (Icon::stems), 2.5f, { 3.0f, 5.0f, 3.0f, 5.0f, 5.0f, 3.0f });
        addWaveform (shape (Icon::stems), 8.5f, { 3.0f, 3.0f, 5.0f, 3.0f, 5.0f, 3.0f });
        for (const auto& [x, knobY] : { std::pair { 0.0f, 6.0f }, std::pair { 4.0f, 2.0f }, std::pair { 8.0f, 5.0f } })
        {
            // A fader: its rail above and below the knob, so nothing overlaps.
            shape (Icon::mix).addRectangle (x + 1.0f, 0.0f, 1.0f, knobY);
            shape (Icon::mix).addRectangle (x, knobY, 3.0f, 2.0f);
            shape (Icon::mix).addRectangle (x + 1.0f, knobY + 2.0f, 1.0f, (float) kSize - knobY - 2.0f);
        }
        juce::Path cross;
        cross.addLineSegment ({ 3.0f, 3.0f, 8.0f, 8.0f }, 1.3f);
        cross.addLineSegment ({ 8.0f, 3.0f, 3.0f, 8.0f }, 1.3f);
        shape (Icon::remove) = cross;
        shape (Icon::cancel).addRectangle (3.0f, 3.0f, 5.0f, 5.0f);
        return s;
    }();
    return shapes[(size_t) icon];
}
} // namespace detail

/** Draws `icon` in the middle of `area`. */
inline void draw (juce::Graphics& g, Icon icon, juce::Rectangle<int> area, juce::Colour colour)
{
    const auto box = area.withSizeKeepingCentre (kSize, kSize).toFloat();
    g.setColour (colour);
    g.fillPath (detail::shapeFor (icon), juce::AffineTransform::translation (box.getX(), box.getY()));
}
} // namespace ChipIcons
