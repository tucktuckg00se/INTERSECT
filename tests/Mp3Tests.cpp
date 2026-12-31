// How MP3s are read: every pulse in tests/fixtures/audio has to come out at the same place on every system.
// On Windows and macOS the older* rows also check the system's own reader, on the others what stands in for it.
#include "audio/SampleData.h"
#include "audio/AudioFileReader.h"
#include "audio/SampleGroups.h"

#include <cmath>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string>

namespace
{
void require (bool condition, const std::string& message)
{
    if (! condition)
        throw std::runtime_error (message);
}

juce::File fixture (const juce::String& name)
{
    return juce::File (INTERSECT_TEST_FIXTURES_DIR).getChildFile ("audio").getChildFile (name + ".mp3");
}

const char* nameOf (Mp3Reading reading)
{
    static constexpr const char* names[] = { "exact", "older Linux", "older Windows", "older Mac" };
    return names[(int) reading];
}

std::unique_ptr<SampleData::DecodedSample> load (const juce::File& file, Mp3Reading reading, double rate)
{
    auto decoded = SampleData::decode ({ { file, 1, false, reading } }, rate);
    require (decoded != nullptr && ! decoded->sessionSamples[0].isPlaceholder(), file.getFileName().toStdString() + " loads");
    require (decoded->sessionSamples[0].mp3Reading == reading, "the sample keeps how it was read");
    return decoded;
}

// Where the sound is most like the pulse the files were made with, near `expected`.
int findPulse (const juce::AudioBuffer<float>& buffer, int expected, double rate)
{
    const int half = (int) (rate * 0.002), range = (int) (rate * 0.045);
    const auto* data = buffer.getReadPointer (0);
    double best = 0.0;
    int found = -1;
    for (int at = juce::jmax (half, expected - range); at < juce::jmin (buffer.getNumSamples() - half, expected + range); ++at)
    {
        double sum = 0.0;
        for (int i = -half; i <= half; ++i)
            sum += data[at + i] * std::cos (juce::MathConstants<double>::twoPi * 1500.0 * i / rate) * std::exp (-std::pow (i / rate / 0.0008, 2.0));
        if (sum > best)
        {
            best = sum;
            found = at;
        }
    }
    return found;
}

// Half a second each, with a pulse at 0.15 s and 0.35 s, encoded by LAME (which adds 576 samples of silence).
void pulsesAreInPlace()
{
    struct Expected { const char* name; int rate, exact, linux_, windows, mac, length, windowsLength; };
    constexpr Expected files[] {
        //                                exact  Linux Windows  Mac  length  on Windows
        { "pulse-44khz",         44100,       0,  1105,  1729,    0, 22050, 25344 },
        { "pulse-44khz-vbr",     44100,       0,  1105,  1729,    0, 22050, 24192 },
        { "pulse-big-tag",       44100,       0,  1105,  1729,    0, 22050, 25344 },
        { "pulse-two-tags",      44100,       0,  2257,  1729,    0, 22050, 0 },   // JUCE 8 missed the second one, Windows guesses the length
        { "pulse-24khz",         24000,       0,  1105,  1153,    0, 12000, 13824 },
        { "pulse-itunes",        44100,       0,  1105,   577,    0, 22050, 24192 },
        { "pulse-44khz-no-info", 44100,     576,  1105,   577,  576, 24192, 24192 },   // doesn't tell what the encoder added
        { "pulse-vbri",          44100,     576,  2257,  1729,  576, 24192, 25344 },
    };
    for (const auto& file : files)
    {
        const std::pair<Mp3Reading, int> readings[] { { Mp3Reading::exact, file.exact }, { Mp3Reading::olderLinux, file.linux_ },
                                                      { Mp3Reading::olderWindows, file.windows }, { Mp3Reading::olderMac, file.mac } };
        for (const auto& [reading, later] : readings)
        {
            const auto what = std::string (file.name) + " (" + nameOf (reading) + "): ";
            const auto decoded = load (fixture (file.name), reading, file.rate);
            for (const double seconds : { 0.15, 0.35 })
            {
                const int expected = (int) (seconds * file.rate) + later, found = findPulse (decoded->buffer, expected, file.rate);
                require (std::abs (found - expected) <= 1, what + "a pulse is at " + std::to_string (found) + ", expected at " + std::to_string (expected));
            }
            if (reading == Mp3Reading::exact)
                require (decoded->buffer.getNumSamples() == file.length, what + std::to_string (decoded->buffer.getNumSamples())
                                                                             + " samples long, expected " + std::to_string (file.length));
            // Close enough that stems cut from it on Windows can still join its group on another system
            if (reading == Mp3Reading::olderWindows && file.windowsLength > 0)
                require (SampleGroups::lengthsMatch (file.windowsLength, decoded->buffer.getNumSamples(), file.rate),
                         what + std::to_string (decoded->buffer.getNumSamples()) + " samples long, expected about " + std::to_string (file.windowsLength));
        }
    }
}

// Only MP3s ever went to the system's reader. The same half second in the other formats needs no correction.
void otherFormatsAreInPlace()
{
    for (const auto* extension : { "wav", "aiff", "flac", "ogg" })
    {
        const auto decoded = load (fixture ("pulse").withFileExtension (extension), Mp3Reading::exact, 44100);
        require (decoded->buffer.getNumSamples() == 22050, std::string (extension) + ": " + std::to_string (decoded->buffer.getNumSamples()) + " samples long");
        for (const int expected : { 6615, 15435 })
        {
            const int found = findPulse (decoded->buffer, expected, 44100);
            require (found == expected, std::string (extension) + ": a pulse is at " + std::to_string (found) + ", expected at " + std::to_string (expected));
        }
    }
}

// Next to these MP3s is what mpg123 makes of them. Without cmake/FixJuceMp3Reader.cmake, JUCE's reader is
// off by more than a quarter of full level at some of the hits.
void soundsLikeAnotherDecoder()
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    for (const auto* name : { "drum-hits", "intensity-stereo", "intensity-stereo-24khz" })
    {
        const auto mp3 = AudioFileReader::create (formats, fixture (name));
        const auto wav = AudioFileReader::create (formats, fixture (name).withFileExtension ("wav"));
        require (mp3 != nullptr && wav != nullptr, std::string (name) + " opens");
        const int length = (int) wav->lengthInSamples;
        require (mp3->lengthInSamples == length && mp3->numChannels == wav->numChannels, std::string (name) + " has the same length");

        juce::AudioBuffer<float> sound ((int) wav->numChannels, length), expected ((int) wav->numChannels, length);
        mp3->read (&sound, 0, length, 0, true, true);
        wav->read (&expected, 0, length, 0, true, true);
        for (int channel = 0; channel < sound.getNumChannels(); ++channel)
            for (int i = 0; i < length; ++i)
                require (std::abs (sound.getSample (channel, i) - expected.getSample (channel, i)) < 0.0001f,
                         std::string (name) + " differs at sample " + std::to_string (i));
    }
}

// Reading in pieces, as a preview does, gives the same as reading at once.
void piecesMatchTheWhole()
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    for (const auto* name : { "pulse-44khz", "pulse-24khz", "pulse-44khz-no-info" })
        for (const auto reading : { Mp3Reading::exact, Mp3Reading::olderLinux })
        {
            const auto whole = AudioFileReader::create (formats, fixture (name), reading);
            const auto pieces = AudioFileReader::create (formats, fixture (name), reading);
            require (whole != nullptr && pieces != nullptr, "the file opens");
            const int length = (int) whole->lengthInSamples;
            juce::AudioBuffer<float> a (1, length), b (1, length);
            whole->read (&a, 0, length, 0, true, true);
            for (int at = 0; at < length; at += 700)
                pieces->read (&b, at, juce::jmin (700, length - at), at, true, true);
            for (int i = 0; i < length; ++i)
                require (std::abs (a.getSample (0, i) - b.getSample (0, i)) < 1.0e-6f, std::string (name) + ": the pieces differ at " + std::to_string (i));
        }
}

// The header still describes the MP3 that a cut or joined one was made from.
void cutAndJoinedFilesHaveTheirRealLength()
{
    const auto cut = load (fixture ("pulse-cut"), Mp3Reading::exact, 44100)->buffer.getNumSamples();
    require (cut > 15000 && cut < 19000, "the cut file is " + std::to_string (cut) + " samples long");
    const auto joined = load (fixture ("pulse-joined"), Mp3Reading::exact, 44100)->buffer.getNumSamples();
    require (joined > 44100 && joined < 48000, "the joined file is " + std::to_string (joined) + " samples long");
}

// Half a second each. JUCE's MP3 reader gives those below 32 kHz twice their length, and guesses it for the
// ones with a variable bitrate and no Info header: they start with a loud, large frame, so it guesses too low.
void lengthsAreReal()
{
    for (const auto* name : { "mp3-24khz", "mp3-24khz-no-info", "mp3-44khz", "mp3-24khz-vbr-no-info", "mp3-44khz-vbr-no-info" })
        for (const auto reading : { Mp3Reading::exact, Mp3Reading::olderLinux })
        {
            const auto decoded = load (fixture (name), reading, 44100);
            const int length = decoded->buffer.getNumSamples();
            require (length > 0.49 * 44100 && length < 0.65 * 44100, std::string (name) + " lasts " + std::to_string (length / 44100.0) + " s");
            require (decoded->buffer.getMagnitude (0, length * 3 / 4, length / 8) > 0.05f, std::string (name) + ": sound right up to the end");
        }
}

void damagedFilesDoNoHarm()
{
    const juce::TemporaryFile damaged (".mp3");
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();

    // Cut off in the first frames
    for (const auto* name : { "pulse-44khz", "pulse-24khz" })
        for (size_t size = 1; size < 700; ++size)
        {
            juce::MemoryBlock data;
            fixture (name).loadFileAsData (data);
            damaged.getFile().replaceWithData (data.getData(), size);
            if (const auto reader = AudioFileReader::create (formats, damaged.getFile()))
                require (reader->numChannels > 0, "an MP3 without a whole frame doesn't open");
        }

    // A header that tells of millions of frames
    juce::MemoryBlock data;
    fixture ("pulse-44khz").loadFileAsData (data);
    int info = 0;
    while (info + 4 < (int) data.getSize() && std::memcmp (data.begin() + info, "Info", 4) != 0)
        ++info;
    data[info + 9] = 0x7f;
    damaged.getFile().replaceWithData (data.getData(), data.getSize());
    const auto length = AudioFileReader::create (formats, damaged.getFile())->lengthInSamples;
    require (length > 22050 && length < 26000, "its frames are counted: " + std::to_string (length) + " samples");
}

void otherFilesWithAnMp3sName()
{
    const juce::TemporaryFile wav (".mp3"), text (".mp3");
    {
        std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (wav.getFile());
        auto writer = juce::WavAudioFormat().createWriterFor (stream, juce::AudioFormatWriterOptions{}.withSampleRate (44100).withNumChannels (1).withBitsPerSample (16));
        require (writer != nullptr, "could not write the test file");
        juce::AudioBuffer<float> sound (1, 30000);
        for (int i = 0; i < sound.getNumSamples(); ++i)
            sound.setSample (0, i, 0.5f * (float) std::sin (i * 0.05));
        writer->writeFromAudioSampleBuffer (sound, 0, sound.getNumSamples());
    }
    const auto decoded = load (wav.getFile(), Mp3Reading::exact, 44100);
    require (decoded->buffer.getNumSamples() == 30000, "a WAV with an MP3's name keeps its length");
    require (std::abs (decoded->buffer.getSample (0, 1000) - 0.5f * (float) std::sin (50.0)) < 0.001f, "and its sound");

    text.getFile().replaceWithText (juce::String::repeatedString ("This is not an MP3. ", 500));
    require (SampleData::decode ({ { text.getFile(), 1 } }, 44100)->sessionSamples[0].isPlaceholder(), "a text file isn't played as noise");
}

void olderProjectsKeepTheirReader()
{
    using R = Mp3Reading;
    const auto check = [] (const char* path, R onLinux, R onMac)
    {
        require (Mp3::readingOfOlderProject (path, R::olderLinux) == onLinux && Mp3::readingOfOlderProject (path, R::olderWindows) == onLinux
                     && Mp3::readingOfOlderProject (path, R::olderMac) == onMac,
                 std::string ("the older reader of ") + path);
    };
    check ("C:\\Users\\ana\\kick.mp3", R::olderWindows, R::olderWindows);
    check ("d:/loops/kick.MP3", R::olderWindows, R::olderWindows);
    check ("\\\\nas\\loops\\kick.mp3", R::olderWindows, R::olderWindows);
    check ("/Users/ana/kick.mp3", R::olderMac, R::olderMac);
    check ("/Volumes/Samples/kick.mp3", R::olderMac, R::olderMac);
    check ("/home/ana/kick.mp3", R::olderLinux, R::olderLinux);
    check ("/mnt/samples/kick.mp3", R::olderLinux, R::olderLinux);
    check ("/opt/kick.mp3", R::olderLinux, R::olderMac);
    check ("C:\\Users\\ana\\kick.wav", R::exact, R::exact);
}
} // namespace

int runMp3Tests (int& passed, int& failed)
{
    const auto run = [&] (const char* name, void (*test)())
    {
        try
        {
            test();
            ++passed;
            std::cout << "PASS MP3: " << name << '\n';
        }
        catch (const std::exception& error)
        {
            ++failed;
            std::cerr << "FAIL MP3: " << name << ": " << error.what() << '\n';
        }
    };
    run ("pulses are in place", pulsesAreInPlace);
    run ("other formats are in place", otherFormatsAreInPlace);
    run ("sounds like another decoder", soundsLikeAnotherDecoder);
    run ("pieces match the whole", piecesMatchTheWhole);
    run ("cut and joined files have their real length", cutAndJoinedFilesHaveTheirRealLength);
    run ("lengths are real", lengthsAreReal);
    run ("damaged files do no harm", damagedFilesDoNoHarm);
    run ("other files with an MP3's name", otherFilesWithAnMp3sName);
    run ("older projects keep their reader", olderProjectsKeepTheirReader);
    return failed;
}
