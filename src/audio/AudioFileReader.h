#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include <cstring>
#include <memory>
#include <optional>

/**
    Opens an audio file for reading: every place that loads, auditions or lists one goes through here, so
    they all agree on its length.

    JUCE's MP3 reader (used on Linux) gets the length of some files wrong, so it is worked out here:
    - It counts 1152 samples for every frame, but MP3s below 32 kHz have 576: twice their real length,
      with silence in the second half.
    - Without an Info or Xing header it guesses from the size of the first frame. With a variable bitrate
      that can cut off most of the file, so the frames are counted instead.
*/
namespace AudioFileReader
{
namespace detail
{
/** The header of a Layer III frame. */
struct Mp3Frame
{
    int version = 0;      // the header's own bits: 0 = MPEG-2.5, 2 = MPEG-2, 3 = MPEG-1
    int sampleRate = 0, numBytes = 0, numSamples = 0;
    int infoOffset = 0;   // where an Info or Xing header would be

    bool belongsWith (const Mp3Frame& other) const { return version == other.version && sampleRate == other.sampleRate; }

    static std::optional<Mp3Frame> parse (const juce::uint8* h)
    {
        static constexpr int rates[4][3] { { 11025, 12000, 8000 }, {}, { 22050, 24000, 16000 }, { 44100, 48000, 32000 } };
        static constexpr int kbps[2][16] { { 0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160, 0 },
                                           { 0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0 } };

        const int version = (h[1] >> 3) & 3, layer = (h[1] >> 1) & 3, rate = (h[2] >> 2) & 3;
        if (h[0] != 0xff || (h[1] & 0xe0) != 0xe0 || version == 1 || layer != 1 || rate == 3)
            return {};

        const bool mpeg1 = version == 3, mono = (h[3] >> 6) == 3;
        const int bitrate = kbps[mpeg1 ? 1 : 0][h[2] >> 4] * 1000;
        if (bitrate == 0)
            return {};

        Mp3Frame f;
        f.version = version;
        f.sampleRate = rates[version][rate];
        f.numSamples = mpeg1 ? 1152 : 576;
        f.numBytes = f.numSamples / 8 * bitrate / f.sampleRate + ((h[2] >> 1) & 1);
        f.infoOffset = 4 + (mpeg1 ? (mono ? 17 : 32) : (mono ? 9 : 17));
        return f;
    }
};

/** The length of an MP3 that JUCE's reader opened, or what the reader says if this isn't plain Layer III. */
inline juce::int64 mp3Length (const juce::File& file, const juce::AudioFormatReader& reader)
{
    juce::FileInputStream fileStream (file);
    if (! fileStream.openedOk())
        return reader.lengthInSamples;

    juce::BufferedInputStream in (fileStream, 65536);
    const auto total = in.getTotalLength();
    const auto readAt = [&in] (juce::int64 position, juce::uint8* dest, int size)
    {
        return in.setPosition (position) && in.read (dest, size) == size;
    };
    const auto frameAt = [&readAt] (juce::int64 position)
    {
        juce::uint8 h[4];
        return readAt (position, h, 4) ? Mp3Frame::parse (h) : std::nullopt;
    };

    juce::int64 position = 0;
    if (juce::uint8 tag[10]; readAt (0, tag, 10) && tag[0] == 'I' && tag[1] == 'D' && tag[2] == '3')
        position = 10 + ((tag[6] & 0x7f) << 21 | (tag[7] & 0x7f) << 14 | (tag[8] & 0x7f) << 7 | (tag[9] & 0x7f));

    std::optional<Mp3Frame> first;
    juce::int64 numFrames = 0;
    for (bool inSync = false; position + 4 <= total;)
    {
        const auto frame = frameAt (position);
        bool valid = frame && position + frame->numBytes <= total
                     && (first ? frame->belongsWith (*first) : frame->sampleRate == juce::roundToInt (reader.sampleRate));

        // Tags and damaged parts can look like a frame by chance: another one has to follow
        if (valid && ! inSync && position + frame->numBytes + 4 <= total)
        {
            const auto next = frameAt (position + frame->numBytes);
            valid = next && next->belongsWith (*frame);
        }

        inSync = valid;
        if (! valid)
        {
            ++position;
            continue;
        }

        if (! first)
        {
            first = frame;
            juce::uint8 info[12];
            if (readAt (position + frame->infoOffset, info, 12)
                && (std::memcmp (info, "Info", 4) == 0 || std::memcmp (info, "Xing", 4) == 0))
            {
                if (const auto count = juce::ByteOrder::bigEndianInt (info + 8); (info[7] & 1) != 0 && count > 0)
                    return (juce::int64) count * frame->numSamples;

                position += frame->numBytes;   // holds no sound, and the reader skips it
                continue;
            }
        }

        ++numFrames;
        position += frame->numBytes;
    }

    return first ? numFrames * first->numSamples : reader.lengthInSamples;
}
} // namespace detail

inline std::unique_ptr<juce::AudioFormatReader> create (juce::AudioFormatManager& formats, const juce::File& file)
{
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));

   #if JUCE_USE_MP3AUDIOFORMAT
    if (reader != nullptr && file.hasFileExtension (".mp3"))
        reader->lengthInSamples = detail::mp3Length (file, *reader);
   #endif

    return reader;
}
} // namespace AudioFileReader
