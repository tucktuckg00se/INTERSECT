#pragma once
#include <juce_core/juce_core.h>
#include <optional>

/**
    How an MP3 is read. Slices are positions in what a reader returned, and every reader starts the sound at a
    different point, so each sample keeps the way of reading it was made with.

    Up to v0.21.1, MP3s were read by the system's own reader on Windows and macOS and by the built-in one
    (JUCE's) on Linux. Since then new samples use the built-in one everywhere, starting right on the sound.
*/
enum class Mp3Reading
{
    // Saved in projects: only ever append
    exact = 0,        // without the silence that making and playing MP3s adds: a loop has its real length
    olderLinux = 1,
    olderWindows = 2,
    olderMac = 3
};

namespace Mp3
{
/** How older versions read MP3s on this system. */
constexpr Mp3Reading olderVersionsHere()
{
   #if JUCE_WINDOWS
    return Mp3Reading::olderWindows;
   #elif JUCE_MAC
    return Mp3Reading::olderMac;
   #else
    return Mp3Reading::olderLinux;
   #endif
}

inline bool isMp3 (const juce::String& path) { return path.endsWithIgnoreCase (".mp3"); }

/** How a sample saved by an older version was read, going by the system its path is from (other files: exact). */
Mp3Reading readingOfOlderProject (const juce::String& savedPath, Mp3Reading here = olderVersionsHere());

/** What an MP3's frames and tags say about it. */
struct Layout
{
    juce::int64 numSamples = 0;       // in all frames with sound; 0 = unknown
    juce::int64 numSamplesInHeader = 0;   // the same as told by an Info or Xing header, wrong once a file is cut or joined
    int samplesPerFrame = 1152;
    bool hasInfoFrame = false;        // starts with such a header, which is a frame of its own
    bool isVariableBitrate = false;   // going by that header ("Xing", not "Info")
    bool startsLate = false;          // something other than one ID3 tag comes before the first frame
    int decoderDelay = 529;           // silence at the start that comes from decoding
    int encoderDelay = 0;             // silence the encoder added before and after the sound
    int encoderPadding = 0;
};

/** Reads the frame headers; nothing when this isn't MPEG audio. */
std::optional<Layout> readLayout (juce::InputStream& file);

/** The part of the built-in reader's sound to use, so that it matches `reading`. */
struct Range
{
    juce::int64 start = 0;    // negative: silence first
    juce::int64 length = 0;   // 0 = unknown
};
Range rangeFor (Mp3Reading reading, const Layout& layout);
}
