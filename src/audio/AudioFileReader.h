#pragma once
#include "Mp3Reading.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <memory>

/** Opens an audio file for reading. Every place that loads, auditions or lists one goes through here, so they
    agree on its start and length. `reading` only matters for MP3s. */
namespace AudioFileReader
{
std::unique_ptr<juce::AudioFormatReader> create (juce::AudioFormatManager& formats, const juce::File& file,
                                                 Mp3Reading reading = Mp3Reading::exact);
}
