#include "HeaderBar.h"
#include "FlatCell.h"
#include "IntersectLookAndFeel.h"
#include "../PluginProcessor.h"
#include <cmath>

namespace
{
constexpr float kButtonFontHeight = 8.5f;   // quieter than the action row: these are used less
constexpr float kLogoHeight = 13.0f;

juce::String firstMissingSampleName (const IntersectProcessor::UiSliceSnapshot& ui)
{
    for (int i = 0; i < ui.numSessionSamples; ++i)
        if (ui.sessionSamples[(size_t) i].isPlaceholder())
            return ui.sessionSamples[(size_t) i].fileName.toString();
    return {};
}

float measureTextWidth (const juce::Font& font, const juce::String& text)
{
    juce::GlyphArrangement glyphs;
    glyphs.addLineOfText (font, text, 0.0f, 0.0f);
    return glyphs.getBoundingBox (0, -1, true).getWidth();
}

/** The Intersect symbol in the middle of `area`. It has the colour of the waveform. */
void paintLogo (juce::Graphics& g, juce::Rectangle<int> area)
{
    // From the brand's intersect-b-symbol.svg.
    static const auto symbol = juce::Drawable::parseSVGPath (
        "M16 216.446V121.27A81.717 81.717 0 0 1 179.433 121.27V216.446H131.365V121.27A33.648 33.648 0 0 0 64.069 121.27V216.446Z"
        "M191.931 216.446V121.27A94.215 94.215 0 0 0 146.152 40.459A81.717 81.717 0 0 1 240 121.27V216.446Z");
    constexpr float gapLeft = 179.433f, bottom = 216.446f, middle = 128.0f, height = 176.9f;
    // The gap and the feet sit on whole pixels, so they stay sharp.
    constexpr float scale = kLogoHeight / height;
    const float gapX = std::round (area.toFloat().getCentreX() + (gapLeft - middle) * scale);
    const float bottomY = std::round (area.toFloat().getCentreY() + height * 0.5f * scale);
    g.setColour (getTheme().waveform);
    g.fillPath (symbol, juce::AffineTransform::translation (-gapLeft, -bottom).scaled (scale).translated (gapX, bottomY));
}
}

HeaderBar::HeaderBar (IntersectProcessor& p) : processor (p)
{
    for (auto* btn : { &browserBtn, &saveBtn, &undoBtn, &redoBtn, &panicBtn, &settingsBtn })
    {
        addAndMakeVisible (*btn);
        btn->setAlwaysOnTop (true);
        FlatCell::style (*btn, FlatCell::Tone::normal, FlatCell::Frame::none, kButtonFontHeight);
    }

    panicBtn.setTooltip ("Panic: kill all sound");
    panicBtn.onClick = [this]
    {
        IntersectProcessor::Command cmd;
        cmd.type = IntersectProcessor::CmdPanic;
        processor.pushCommand (cmd);
    };

    undoBtn.setTooltip ("Undo (Ctrl+Z)");
    redoBtn.setTooltip ("Redo (Ctrl+Shift+Z)");
    browserBtn.setTooltip ("Open the file browser");
    settingsBtn.setTooltip ("Settings");

    browserBtn.onClick = [this]
    {
        if (onBrowserToggle != nullptr)
            onBrowserToggle();
    };

    saveBtn.setTooltip ("Save the kit to your preset library");
    saveBtn.onClick = [this]
    {
        if (onSaveRequested != nullptr)
            onSaveRequested();
    };

    undoBtn.onClick = [this]
    {
        IntersectProcessor::Command cmd;
        cmd.type = IntersectProcessor::CmdUndo;
        processor.pushCommand (cmd);
    };

    redoBtn.onClick = [this]
    {
        IntersectProcessor::Command cmd;
        cmd.type = IntersectProcessor::CmdRedo;
        processor.pushCommand (cmd);
    };

    settingsBtn.onClick = [this]
    {
        if (onSettingsToggle != nullptr)
            onSettingsToggle();
    };
}

juce::String HeaderBar::getTooltip()
{
    if (! sampleInfoBounds.contains (getMouseXYRelative()))
        return {};

    const auto& ui = processor.getUiSliceSnapshot();
    if (ui.hasStatusMessage && ui.statusIsWarning)
        return "Copy message";
    if (ui.numMissingSessionSamples > 0)
        return "Relink missing sample";

    return {};
}

void HeaderBar::resized()
{
    const auto font = IntersectLookAndFeel::makeFont (kButtonFontHeight);
    const auto widthFor = [&font] (const juce::TextButton& button)
    {
        return juce::jmax (38, juce::roundToInt (measureTextWidth (font, button.getButtonText())) + 18);
    };

    auto area = getLocalBounds().withTrimmedBottom (FlatCell::kDivider);   // the line along the bottom
    for (auto* btn : { &browserBtn, &saveBtn })
    {
        btn->setBounds (area.removeFromLeft (widthFor (*btn)));
        area.removeFromLeft (FlatCell::kDivider);
    }
    for (auto* btn : { &settingsBtn, &panicBtn, &redoBtn, &undoBtn })
    {
        btn->setBounds (area.removeFromRight (widthFor (*btn)));
        area.removeFromRight (FlatCell::kDivider);
    }
    sampleInfoBounds = area.reduced (8, 0);
}

void HeaderBar::paint (juce::Graphics& g)
{
    g.fillAll (getTheme().surface2);
    for (auto* btn : { &browserBtn, &saveBtn })
        FlatCell::paintDivider (g, btn->getRight(), 0, getHeight());
    for (auto* btn : { &undoBtn, &redoBtn, &panicBtn, &settingsBtn })
        FlatCell::paintDivider (g, btn->getX() - FlatCell::kDivider, 0, getHeight());
    g.setColour (getTheme().surface3);
    g.fillRect (getLocalBounds().withTop (getHeight() - FlatCell::kDivider));

    const auto& ui = processor.getUiSliceSnapshot();

    juce::String fileText;
    if (ui.hasStatusMessage)
    {
        fileText = ui.statusMessage.toString();
        g.setColour (ui.statusIsWarning ? getTheme().color5.brighter (0.1f)
                                        : getTheme().text1);
    }
    else if (ui.numMissingSessionSamples > 0)
    {
        fileText = ui.numMissingSessionSamples > 1
            ? juce::String (ui.numMissingSessionSamples) + " SAMPLES MISSING - CLICK TO RELINK"
            : "MISSING: " + firstMissingSampleName (ui) + " - CLICK TO RELINK";
        g.setColour (getTheme().color5.brighter (0.1f));
    }
    else
    {
        paintLogo (g, getLocalBounds().withTrimmedBottom (FlatCell::kDivider));
        return;
    }

    // Centred on the window; a long message moves aside just enough to use all the room between the buttons.
    const auto font = IntersectLookAndFeel::fitFontToWidth (fileText, 11.0f, 9.0f, sampleInfoBounds.getWidth(), false);
    const int textWidth = juce::jmin (sampleInfoBounds.getWidth(), (int) std::ceil (measureTextWidth (font, fileText)) + 2);
    g.setFont (font);
    g.drawText (fileText, sampleInfoBounds.withWidth (textWidth)
                                          .withCentre ({ getWidth() / 2, sampleInfoBounds.getCentreY() })
                                          .constrainedWithin (sampleInfoBounds),
                juce::Justification::centred);
}

void HeaderBar::mouseDown (const juce::MouseEvent& e)
{
    if (sampleInfoBounds.contains (e.getPosition()))
    {
        const auto& ui = processor.getUiSliceSnapshot();
        if (ui.hasStatusMessage && ui.statusIsWarning)
        {
            // A failed stem job adds versions, GPU and model details, so one paste says what ran where.
            auto text = ui.statusMessage.toString();
            if (const auto diagnostics = processor.getStemFailureDiagnostics (text); diagnostics.isNotEmpty())
                text << "\n\n" << diagnostics;
            juce::SystemClipboard::copyTextToClipboard (text);
        }
        else if (onRelinkRequested != nullptr)
        {
            for (int i = 0; i < ui.numSessionSamples; ++i)
            {
                if (ui.sessionSamples[(size_t) i].isPlaceholder())
                {
                    onRelinkRequested (ui.sessionSamples[(size_t) i].sampleId);
                    break;
                }
            }
        }
    }
}

void HeaderBar::setBrowserActive (bool isActive)
{
    browserBtn.setToggleState (isActive, juce::dontSendNotification);
    browserBtn.setTooltip (isActive ? "Close the file browser (Esc)" : "Open the file browser");
    repaint();
}

void HeaderBar::setSettingsActive (bool isActive)
{
    settingsBtn.setToggleState (isActive, juce::dontSendNotification);
    settingsBtn.setTooltip (isActive ? "Close settings (Esc)" : "Settings");
    repaint();
}
