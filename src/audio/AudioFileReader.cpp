#include "AudioFileReader.h"

namespace
{
using ReaderPtr = std::unique_ptr<juce::AudioFormatReader>;

/** Part of what another reader returns, with silence where it has nothing. */
class RangeReader final : public juce::AudioFormatReader
{
public:
    RangeReader (ReaderPtr whole, Mp3::Range part)
        : juce::AudioFormatReader (nullptr, whole->getFormatName()), reader (std::move (whole)), start (part.start)
    {
        sampleRate = reader->sampleRate;
        bitsPerSample = reader->bitsPerSample;
        numChannels = reader->numChannels;
        usesFloatingPointData = reader->usesFloatingPointData;
        lengthInSamples = part.length > 0 ? part.length : juce::jmax ((juce::int64) 0, reader->lengthInSamples - start);

        // Getting there by reading, not seeking, always gives the same samples
        if (start > 0)
        {
            juce::AudioBuffer<float> skipped ((int) juce::jmin (numChannels, 2u), (int) start);
            reader->read (&skipped, 0, (int) start, 0, true, true);
        }
    }

    bool readSamples (int* const* dest, int numDestChannels, int destOffset, juce::int64 position, int numSamples) override
    {
        int* channels[2] {};   // all an MP3 can have
        numDestChannels = juce::jmin (numDestChannels, 2);
        for (int i = 0; i < numDestChannels; ++i)
            channels[i] = dest[i] != nullptr ? dest[i] + destOffset : nullptr;
        reader->read (channels, numDestChannels, start + position, numSamples, false);
        return true;
    }

private:
    ReaderPtr reader;
    juce::int64 start = 0;
};

ReaderPtr open (juce::AudioFormat& format, const juce::File& file)
{
    auto stream = file.createInputStream();
    return ReaderPtr (stream != nullptr ? format.createReaderFor (stream.release(), true) : nullptr);
}

/** The reader older versions used here, unchanged: their slices are positions in what it returns. */
ReaderPtr openWithSystemReader ([[maybe_unused]] const juce::File& file)
{
   #if JUCE_WINDOWS
    juce::WindowsMediaAudioFormat format;
    return open (format, file);
   #elif JUCE_MAC
    juce::CoreAudioFormat format;
    return open (format, file);
   #else
    return {};
   #endif
}

ReaderPtr openWithBuiltInReader (const juce::File& file, Mp3Reading reading)
{
    juce::FileInputStream stream (file);
    const auto layout = stream.openedOk() ? Mp3::readLayout (stream) : std::nullopt;
    if (! layout)
        return {};   // not an MP3, which JUCE's reader would play as noise

    juce::MP3AudioFormat format;
    auto reader = open (format, file);
    if (reader == nullptr || reader->numChannels == 0)   // 0 when no frame could be decoded
        return {};

    // JUCE counts 1152 samples for every frame, but MP3s below 32 kHz have 576, and it guesses the length
    // of those without an Info header from the size of the first frame.
    if (layout->numSamples > 0)
        reader->lengthInSamples = layout->numSamples;
    return std::make_unique<RangeReader> (std::move (reader), Mp3::rangeFor (reading, *layout));
}
} // namespace

std::unique_ptr<juce::AudioFormatReader> AudioFileReader::create (juce::AudioFormatManager& formats, const juce::File& file,
                                                                  Mp3Reading reading)
{
    if (! file.hasFileExtension (".mp3"))
        return ReaderPtr (formats.createReaderFor (file));

    if (reading == Mp3::olderVersionsHere())
        if (auto reader = openWithSystemReader (file))
            return reader;

    if (auto reader = openWithBuiltInReader (file, reading))
        return reader;

    // Another kind of file with an MP3's name, or a damaged one that the system's own reader can still open
    for (int i = 0; i < formats.getNumKnownFormats(); ++i)
        if (auto* format = formats.getKnownFormat (i); dynamic_cast<juce::MP3AudioFormat*> (format) == nullptr)
            if (auto reader = open (*format, file))
                return reader;
    return {};
}
