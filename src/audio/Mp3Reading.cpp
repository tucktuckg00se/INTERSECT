#include "Mp3Reading.h"
#include <algorithm>
#include <cstring>

namespace
{
/** The header of a Layer III frame. */
struct Frame
{
    int version = 0;      // the header's own bits: 0 = MPEG-2.5, 2 = MPEG-2, 3 = MPEG-1
    int sampleRate = 0, numBytes = 0, numSamples = 0;
    int infoOffset = 0;   // where an Info or Xing header would be

    bool belongsWith (const Frame& other) const { return version == other.version && sampleRate == other.sampleRate; }

    static std::optional<Frame> parse (const juce::uint8* h)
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

        Frame f;
        f.version = version;
        f.sampleRate = rates[version][rate];
        f.numSamples = mpeg1 ? 1152 : 576;
        f.numBytes = f.numSamples / 8 * bitrate / f.sampleRate + ((h[2] >> 1) & 1);
        f.infoOffset = 4 + (mpeg1 ? (mono ? 17 : 32) : (mono ? 9 : 17));
        return f;
    }
};

bool isLayer1Or2 (const juce::uint8* h)
{
    return h[0] == 0xff && (h[1] & 0xe0) == 0xe0 && ((h[1] >> 1) & 3) >= 2;
}

/** The header an encoder can put into the first frame, which then has no sound. */
struct InfoHeader
{
    juce::int64 numFrames = 0, numBytes = 0;   // 0 = not told
    int encoderDelay = 0, encoderPadding = 0;
    bool isVariableBitrate = false;

    static std::optional<InfoHeader> parse (const juce::uint8* data)   // maxSize bytes, zeros after the frame's end
    {
        if (std::memcmp (data, "Info", 4) != 0 && std::memcmp (data, "Xing", 4) != 0)
            return {};

        const auto flags = data[7];
        const auto* p = data + 8;
        const auto nextInt = [&p] { p += 4; return (juce::int64) juce::ByteOrder::bigEndianInt (p - 4); };

        InfoHeader info;
        info.isVariableBitrate = data[0] == 'X';
        if ((flags & 1) != 0)  info.numFrames = nextInt();
        if ((flags & 2) != 0)  info.numBytes = nextInt();
        if ((flags & 4) != 0)  p += 100;
        if ((flags & 8) != 0)  p += 4;
        if (info.numBytes > 0 && info.numFrames > info.numBytes / 24)
            info.numFrames = 0;   // damaged: no frame is that small
        if (info.numFrames > 0)
        {
            p += 21;   // the encoder's name and settings
            info.encoderDelay = p[0] << 4 | p[1] >> 4;
            info.encoderPadding = (p[1] & 15) << 8 | p[2];
        }
        return info;
    }

    static constexpr int maxSize = 8 + 4 + 4 + 100 + 4 + 24;
};

/** iTunes writes the silence its encoder added into a comment: " 00000000 delay padding ...", in hex. */
void readITunesComment (const juce::MemoryBlock& tag, Mp3::Layout& layout)
{
    static constexpr char name[] = "iTunSMPB";
    constexpr int nameSize = (int) sizeof (name), textSize = 27;
    const auto* end = tag.begin() + tag.getSize();
    const auto* found = std::search (tag.begin(), end, name, name + nameSize);
    if (end - found < nameSize + textSize)
        return;

    const auto values = juce::StringArray::fromTokens (juce::String (juce::CharPointer_ASCII (found + nameSize), textSize).trim(), false);
    if (values.size() == 3 && values[0] == "00000000")
    {
        layout.encoderDelay = juce::jlimit (0, 100000, values[1].getHexValue32());
        layout.encoderPadding = juce::jlimit (0, 100000, values[2].getHexValue32());
    }
}

bool startsWithAny (const juce::String& path, std::initializer_list<const char*> folders)
{
    return std::any_of (folders.begin(), folders.end(), [&path] (const char* folder) { return path.startsWith (folder); });
}
} // namespace

Mp3Reading Mp3::readingOfOlderProject (const juce::String& savedPath, Mp3Reading here)
{
    if (! isMp3 (savedPath))
        return Mp3Reading::exact;

    if (savedPath.startsWith ("\\\\") || (savedPath.length() > 1 && savedPath[1] == ':'))
        return Mp3Reading::olderWindows;
    if (startsWithAny (savedPath, { "/Users/", "/Volumes/" }))
        return Mp3Reading::olderMac;
    if (startsWithAny (savedPath, { "/home/", "/mnt/", "/media/", "/run/" }))
        return Mp3Reading::olderLinux;

    return here == Mp3Reading::olderMac ? Mp3Reading::olderMac : Mp3Reading::olderLinux;
}

std::optional<Mp3::Layout> Mp3::readLayout (juce::InputStream& file)
{
    juce::BufferedInputStream in (file, 65536);
    const auto total = in.getTotalLength();
    const auto readAt = [&in] (juce::int64 position, juce::uint8* dest, int size)
    {
        return in.setPosition (position) && in.read (dest, size) == size;
    };
    const auto frameAt = [&readAt] (juce::int64 position)
    {
        juce::uint8 h[4];
        return readAt (position, h, 4) ? Frame::parse (h) : std::nullopt;
    };

    Layout layout;
    juce::int64 position = 0;
    juce::MemoryBlock tagStart;
    if (juce::uint8 tag[10]; readAt (0, tag, 10) && std::memcmp (tag, "ID3", 3) == 0)
    {
        position = 10 + ((tag[6] & 0x7f) << 21 | (tag[7] & 0x7f) << 14 | (tag[8] & 0x7f) << 7 | (tag[9] & 0x7f));
        in.readIntoMemoryBlock (tagStart, (int) juce::jmin (position, (juce::int64) 65536));
    }

    const auto start = position;
    std::optional<Frame> first;
    for (bool inSync = false; position + 4 <= total;)
    {
        const auto frame = frameAt (position);
        bool valid = frame && position + frame->numBytes <= total && (! first || frame->belongsWith (*first));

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
            layout.samplesPerFrame = frame->numSamples;
            layout.startsLate = position > start;

            juce::uint8 header[InfoHeader::maxSize] {}, vbri[4];
            if (readAt (position + 36, vbri, 4) && std::memcmp (vbri, "VBRI", 4) == 0)
                layout.encoderDelay = frame->numSamples;   // another kind of header, which the built-in reader plays as silence

            readAt (position + frame->infoOffset, header, juce::jmin (InfoHeader::maxSize, frame->numBytes - frame->infoOffset));
            if (const auto info = InfoHeader::parse (header))
            {
                layout.hasInfoFrame = true;
                layout.isVariableBitrate = info->isVariableBitrate;
                layout.numSamplesInHeader = info->numFrames * frame->numSamples;
                layout.encoderDelay = info->encoderDelay;
                layout.encoderPadding = info->encoderPadding;

                // A cut or joined MP3 still has the header of the one it was made from: count its frames.
                // Slightly more data than told is fine, that's tags at the end.
                const auto extraBytes = total - position - info->numBytes;
                if (info->numFrames > 0 && extraBytes >= 0 && extraBytes < 1500)
                {
                    layout.numSamples = layout.numSamplesInHeader;
                    break;
                }

                position += frame->numBytes;
                continue;
            }
        }

        layout.numSamples += frame->numSamples;
        position += frame->numBytes;
    }

    if (first)
    {
        readITunesComment (tagStart, layout);
        return layout;
    }

    // MPEG Layer I and II, which the built-in reader can also read: its own length has to do
    layout.decoderDelay = 241;
    juce::uint8 h[4];
    return readAt (start, h, 4) && isLayer1Or2 (h) ? std::make_optional (layout) : std::nullopt;
}

Mp3::Range Mp3::rangeFor (Mp3Reading reading, const Layout& layout)
{
    // The built-in reader returns every frame but the one with the Info header, decoder delay included
    const auto headerLength = layout.numSamplesInHeader > 0 ? layout.numSamplesInHeader : layout.numSamples;
    const auto withoutSilence = [&layout] (juce::int64 length) -> Range
    {
        const auto sound = length - layout.encoderDelay - layout.encoderPadding;
        return { layout.encoderDelay + layout.decoderDelay, juce::jmax ((juce::int64) 0, sound) };
    };

    switch (reading)
    {
        case Mp3Reading::olderLinux:
        {
            // JUCE 8 only knew the Info header right at the start, and played it as silence elsewhere
            const int later = layout.hasInfoFrame && layout.startsLate ? layout.samplesPerFrame : 0;
            return { -later, headerLength > 0 ? headerLength + later : 0 };
        }
        case Mp3Reading::olderWindows:
        {
            // Plays the Info header's frame as silence, and leaves the decoder delay out at the start.
            // With a variable bitrate the length is the header's, which doesn't count that frame.
            const int infoFrame = layout.hasInfoFrame ? layout.samplesPerFrame : 0;
            const bool lengthFromHeader = layout.isVariableBitrate && layout.numSamplesInHeader > 0;
            const auto length = lengthFromHeader ? layout.numSamplesInHeader : layout.numSamples > 0 ? layout.numSamples + infoFrame : 0;
            return { 528 - infoFrame, length };
        }
        case Mp3Reading::olderMac:
            return withoutSilence (headerLength);
        case Mp3Reading::exact:
            break;
    }
    return withoutSilence (layout.numSamples);
}
