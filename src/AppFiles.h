#pragma once
#include <juce_core/juce_core.h>

// File-type rules and on-disk locations shared by the processor, the editor and the browser.
namespace AppFiles
{
constexpr const char* kPresetExtension = ".intersectpreset";

inline bool isSupportedAudioExtension (const juce::String& extension)
{
    const auto ext = extension.toLowerCase();
    return ext == ".wav" || ext == ".ogg" || ext == ".aiff"
        || ext == ".aif" || ext == ".flac" || ext == ".mp3" || ext == ".rx2";
}

inline bool isSupportedAudioFile (const juce::File& file)
{
    return isSupportedAudioExtension (file.getFileExtension());
}

/** REX2 loop files are decoded with VelociLoops, not the JUCE audio format readers. */
inline bool isRex2File (const juce::File& file)
{
    return file.getFileExtension().toLowerCase() == ".rx2";
}

inline bool isPresetFile (const juce::File& file)
{
    return file.hasFileExtension (kPresetExtension);
}

/** The file named by a path from a project, preset or the settings, or File() when it isn't a path on
    this system. "/Users/ana/song.wav" on Windows comes from a Mac or Linux: juce::File would turn it
    into C:\Users\ana\song.wav, and the next save would lose the original. */
inline juce::File fileFromSavedPath (const juce::String& path)
{
   #if JUCE_WINDOWS
    if (path.startsWithChar ('/'))
        return {};
   #endif
    return juce::File::isAbsolutePath (path) ? juce::File (path) : juce::File();
}

/** The file's name in a saved path, whichever system that is from (juce::File knows only this one's). */
inline juce::String nameFromSavedPath (const juce::String& path)
{
    return path.startsWithChar ('/') ? path.fromLastOccurrenceOf ("/", false, false)
                                     : path.substring (path.lastIndexOfAnyOf ("/\\") + 1);
}

/** Per-user INTERSECT folder: settings.yaml, themes/, presets/, downloaded runtimes and models. */
inline juce::File getSettingsDir()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
               .getChildFile ("INTERSECT");
}

/** Per-user folder for downloaded tools: ~/.local/share/INTERSECT on Linux (like the ONNX Runtime
    bundles), the settings folder elsewhere. */
inline juce::File getDataDir()
{
   #if JUCE_LINUX
    return juce::File::getSpecialLocation (juce::File::userHomeDirectory)
               .getChildFile (".local").getChildFile ("share").getChildFile ("INTERSECT");
   #else
    return getSettingsDir();
   #endif
}

inline juce::File getPresetsDir()
{
    return getSettingsDir().getChildFile ("presets");
}

/** Where audio embedded in presets is unpacked on load, one content-hash folder per file. */
inline juce::File getPresetSampleCacheDir()
{
    return getSettingsDir().getChildFile ("preset-samples");
}
}
