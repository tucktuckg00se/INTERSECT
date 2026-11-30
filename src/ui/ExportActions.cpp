#include "ExportActions.h"
#include "GroupUi.h"
#include "SampleLane.h"
#include "SliceLane.h"
#include "../AppFiles.h"
#include "../PluginProcessor.h"
#include "../audio/KitExport.h"
#include "../midi/MidiExport.h"
#include <algorithm>

void ExportActions::attach (SampleLane& lane)
{
    lane.getAudioFilesForDrag = [this] (int sampleId) { return audioFilesForDrag (sampleId); };
    lane.onAudioSaveRequested = [this] (int sampleId) { saveAudio (sampleId); };
    lane.getSliceFilesForDrag = [this] (int sampleId) { return sliceFilesForDrag (sampleId); };
    lane.onSlicesSaveRequested = [this] (int sampleId) { saveSlices (sampleId); };
    lane.getMidiFileForDrag = [this] (int sampleId) { return midiFileForDrag (sampleId); };
    lane.onMidiSaveRequested = [this] (int sampleId) { saveMidi (sampleId); };
}

void ExportActions::attach (SliceLane& lane)
{
    lane.getSliceFilesForDrag = [this] (int sliceIdx) { return oneSliceFilesForDrag (sliceIdx); };
}

// --- Names and folders ----------------------------------------------------------------------


juce::String ExportActions::baseName (int sampleId) const
{
    const auto& ui = processor.getUiSliceSnapshot();
    const auto* named = GroupUi::findSample (ui, sampleId);
    if (const auto* group = ui.sampleGroups.groupAnchoredBy (sampleId))
        if (const auto* source = GroupUi::stemSource (ui, *group))
            named = source;   // "song", not the first stem's "song_drums"
    return KitExport::legalBaseName (named != nullptr ? named->fileName.toString() : juce::String());
}

juce::String ExportActions::safeBaseName (int sampleId) const
{
    return KitExport::safeFileName (baseName (sampleId));
}

juce::File ExportActions::tempFolder (const juce::String& sub)
{
    auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("INTERSECT");
    if (sub.isNotEmpty())
        folder = folder.getChildFile (sub);
    return folder.createDirectory().wasOk() ? folder : juce::File();
}

juce::File ExportActions::startFolder() const
{
    return lastExportFolder.isDirectory() ? lastExportFolder
                                          : juce::File::getSpecialLocation (juce::File::userHomeDirectory);
}

void ExportActions::chooseNewFolder (const juce::String& title, const juce::String& folderName,
                                     std::function<void (const juce::File& folder)> save)
{
    chooser = std::make_unique<juce::FileChooser> (title, startFolder());
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
        [this, folderName, save = std::move (save)] (const juce::FileChooser& fc)
        {
            const auto parent = fc.getResult();
            if (parent == juce::File())
                return;

            lastExportFolder = parent;
            const auto folder = parent.getNonexistentChildFile (folderName, {}, true);
            if (! folder.createDirectory().wasOk())
            {
                processor.showTransientStatusMessage ("Couldn't create " + folder.getFullPathName(), true);
                return;
            }
            save (folder);
        });
}

// --- AUDIO ----------------------------------------------------------------------------------

juce::File ExportActions::sampleAudioFile (int sampleId)
{
    const auto sampleSnap = processor.sampleData.getSnapshot();
    const SampleData::SessionSample* sample = nullptr;
    if (sampleSnap != nullptr)
        for (const auto& s : sampleSnap->sessionSamples)
            if (s.sampleId == sampleId)
                sample = &s;

    if (sample == nullptr || sample->isPlaceholder())
    {
        processor.showTransientStatusMessage ("This sample's file is missing - relink it first", true);
        return {};
    }

    const auto source = juce::File::createFileWithoutCheckingPath (sample->filePath);
    if (! source.existsAsFile())
    {
        processor.showTransientStatusMessage ("Couldn't find " + source.getFullPathName(), true);
        return {};
    }
    if (! AppFiles::isRex2File (source))
        return source;   // the original file: the DAW imports or references it itself

    // REX2: hand over what INTERSECT plays (rendered slices with their tails) as a WAV.
    const auto& buffer = sampleSnap->buffer;
    const int start = juce::jlimit (0, buffer.getNumSamples(), sample->startFrame);
    const int numFrames = juce::jlimit (0, buffer.getNumSamples() - start, sample->numFrames);
    const auto folder = tempFolder();
    const auto wavFile = folder.getChildFile (KitExport::safeFileName (KitExport::legalBaseName (sample->fileName)) + ".wav");   // its own name, even in a group
    if (folder == juce::File() || ! KitExport::writeWav (wavFile, buffer, start, numFrames, sampleSnap->decodedSampleRate))
    {
        processor.showTransientStatusMessage ("Couldn't export this sample's audio", true);
        return {};
    }
    return wavFile;
}

juce::Array<juce::File> ExportActions::audioFilesForDrag (int sampleId)
{
    const auto& ui = processor.getUiSliceSnapshot();
    const auto* anchored = ui.sampleGroups.groupAnchoredBy (sampleId);
    if (anchored == nullptr)
    {
        const auto file = sampleAudioFile (sampleId);
        return file.existsAsFile() ? juce::Array<juce::File> { file } : juce::Array<juce::File>();
    }

    // A group: each member's own file. (A copy: the snapshot may be republished meanwhile.)
    const SampleGroup group = *anchored;
    const auto sampleSnap = processor.sampleData.getSnapshot();
    const auto ids = sampleSnap != nullptr ? KitExport::groupMembersToExport (group, sampleSnap->sessionSamples)
                                           : std::vector<int>();
    if (ids.empty())
    {
        processor.showTransientStatusMessage ("Every member of this group is muted or missing", true);
        return {};
    }

    juce::Array<juce::File> files;
    for (const int id : ids)
    {
        const auto file = sampleAudioFile (id);
        if (! file.existsAsFile())
            return {};   // already explained in the status line
        files.addIfNotAlreadyThere (file);   // a sample can be in a group twice
    }
    return files;
}

void ExportActions::saveAudio (int sampleId)
{
    const auto files = audioFilesForDrag (sampleId);
    if (files.isEmpty())
        return;   // already explained in the status line

    const auto& ui = processor.getUiSliceSnapshot();
    if (const auto* group = ui.sampleGroups.groupAnchoredBy (sampleId))
    {
        const bool stems = GroupUi::stemSource (ui, *group) != nullptr;
        chooseNewFolder (stems ? "Choose a Folder for the Stems" : "Choose a Folder for the Group's Samples",
                         baseName (sampleId) + (stems ? " stems" : " group"),
                         [this, files, stems] (const juce::File& folder)
                         {
                             for (const auto& file : files)
                             {
                                 const auto target = folder.getNonexistentChildFile (file.getFileNameWithoutExtension(),
                                                                                     file.getFileExtension(), true);
                                 if (! file.copyFileTo (target))
                                 {
                                     processor.showTransientStatusMessage ("Couldn't write " + target.getFullPathName(), true);
                                     return;
                                 }
                             }
                             const juce::String noun = stems ? "stem" : "file";
                             processor.showTransientStatusMessage ("Saved " + juce::String (files.size()) + " " + noun
                                                                       + (files.size() == 1 ? "" : "s") + " to "
                                                                       + folder.getFullPathName(), false);
                         });
        return;
    }

    const auto source = files.getFirst();
    const auto extension = source.getFileExtension();   // ".wav", ".flac"...
    chooser = std::make_unique<juce::FileChooser> ("Save a Copy of the Audio File",
                                                   startFolder().getChildFile (baseName (sampleId) + extension),
                                                   "*" + extension);
    chooser->launchAsync (juce::FileBrowserComponent::saveMode
                              | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
        [this, source, extension] (const juce::FileChooser& fc)
        {
            auto file = fc.getResult();
            if (file == juce::File())
                return;

            if (file.getFileExtension().isEmpty())
                file = file.withFileExtension (extension);

            lastExportFolder = file.getParentDirectory();
            if (file == source)
            {
                processor.showTransientStatusMessage ("That is the sample's own file - pick another name or folder", true);
                return;
            }
            if (source.copyFileTo (file))
                processor.showTransientStatusMessage ("Audio saved to " + file.getFullPathName(), false);
            else
                processor.showTransientStatusMessage ("Couldn't write " + file.getFullPathName(), true);
        });
}

// --- SLICES ---------------------------------------------------------------------------------

bool ExportActions::hasSlices (int sampleId) const
{
    const auto& ui = processor.getUiSliceSnapshot();
    for (int i = 0; i < ui.numSlices; ++i)
        if (ui.slices[(size_t) i].active && ! ui.slices[(size_t) i].parked && ui.slices[(size_t) i].sampleId == sampleId)
            return true;
    return false;
}

juce::Array<juce::File> ExportActions::writeSlices (const juce::File& folder, int sampleId, int onlySliceIdx,
                                                   bool safeNames)
{
    const auto sampleSnap = processor.sampleData.getSnapshot();
    const auto& ui = processor.getUiSliceSnapshot();
    const auto slices = ui.slices;   // copies: the snapshot may be republished meanwhile
    const int numSlices = ui.numSlices;
    const auto groups = ui.sampleGroups;
    if (sampleSnap == nullptr || sampleSnap->decodedSampleRate <= 0.0)
        return {};

    auto spans = KitExport::slicesOf (slices.data(), numSlices, sampleId);
    if (spans.empty())
    {
        processor.showTransientStatusMessage ("No slices to export", true);
        return {};
    }
    const int highest = spans.back().number;   // all of the sample's slices set the padding
    if (onlySliceIdx >= 0)
        spans.erase (std::remove_if (spans.begin(), spans.end(),
                                     [onlySliceIdx] (const KitExport::SliceSpan& s) { return s.number != onlySliceIdx + 1; }),
                     spans.end());
    if (spans.empty())
        return {};   // that slice is inactive, parked or empty

    const auto files = KitExport::sliceFiles (spans, highest, groups, sampleSnap->sessionSamples, safeNames);
    if (files.empty())
    {
        processor.showTransientStatusMessage ("Nothing to export: the members are muted or missing", true);
        return {};
    }

    auto written = KitExport::writeSliceFiles (folder, files, *sampleSnap);
    if (written.isEmpty())
        processor.showTransientStatusMessage ("Couldn't write the slices to " + folder.getFullPathName(), true);
    return written;
}

juce::Array<juce::File> ExportActions::sliceFilesForDrag (int sampleId)
{
    if (! hasSlices (sampleId))
    {
        processor.showTransientStatusMessage ("No slices to export", true);
        return {};
    }

    // One temp folder per block; files a smaller set no longer needs stay but aren't dragged.
    const auto folder = tempFolder (safeBaseName (sampleId) + "_slices");
    if (folder == juce::File())
        return {};
    return writeSlices (folder, sampleId, -1, true);
}

juce::Array<juce::File> ExportActions::oneSliceFilesForDrag (int sliceIdx)
{
    const auto& ui = processor.getUiSliceSnapshot();
    if (sliceIdx < 0 || sliceIdx >= ui.numSlices)
        return {};

    // The files the SLICES chip writes for this slice, in the same folder.
    const int sampleId = ui.slices[(size_t) sliceIdx].sampleId;
    const auto folder = tempFolder (safeBaseName (sampleId) + "_slices");
    if (folder == juce::File())
        return {};
    return writeSlices (folder, sampleId, sliceIdx, true);
}

void ExportActions::saveSlices (int sampleId)
{
    if (! hasSlices (sampleId))
    {
        processor.showTransientStatusMessage ("No slices to export", true);
        return;
    }

    const bool group = processor.getUiSliceSnapshot().sampleGroups.groupAnchoredBy (sampleId) != nullptr;
    chooseNewFolder ("Choose a Folder for the Slices", baseName (sampleId) + " slices",
                     [this, sampleId, group] (const juce::File& folder)
                     {
                         const auto files = writeSlices (folder, sampleId, -1, false);
                         if (files.isEmpty())
                             return;   // already explained in the status line
                         const juce::String noun = group ? "file" : "slice";   // a group: one per member
                         processor.showTransientStatusMessage ("Saved " + juce::String (files.size()) + " " + noun
                                                                   + (files.size() == 1 ? "" : "s") + " to "
                                                                   + folder.getFullPathName(), false);
                     });
}

// --- MIDI -----------------------------------------------------------------------------------

// One session sample's slices as a .mid file (see intersectMidi::buildKitMidiFile).
bool ExportActions::writeMidi (const juce::File& dest, int sampleId)
{
    const auto sampleSnap = processor.sampleData.getSnapshot();
    const SampleData::SessionSample* sample = nullptr;
    if (sampleSnap != nullptr)
        for (const auto& s : sampleSnap->sessionSamples)
            if (s.sampleId == sampleId)
                sample = &s;

    if (sample == nullptr)
        return false;

    const auto& ui = processor.getUiSliceSnapshot();
    return intersectMidi::writeKitMidiFile (dest, ui, sample, ui.sampleParamsFor (sampleId).bpm);
}

// MIDI dragged out: the OS drag needs a real file, so write it up front.
juce::File ExportActions::midiFileForDrag (int sampleId)
{
    const auto folder = tempFolder();
    if (folder == juce::File())
        return {};

    const auto file = folder.getChildFile (safeBaseName (sampleId) + ".mid");
    if (! writeMidi (file, sampleId))
    {
        processor.showTransientStatusMessage ("No slices to export as MIDI", true);
        return {};
    }
    return file;
}

void ExportActions::saveMidi (int sampleId)
{
    if (! hasSlices (sampleId))
    {
        processor.showTransientStatusMessage ("No slices to export as MIDI", true);
        return;
    }

    chooser = std::make_unique<juce::FileChooser> ("Save Slices as MIDI File",
                                                   startFolder().getChildFile (baseName (sampleId) + ".mid"),
                                                   "*.mid");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode
                              | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
        [this, sampleId] (const juce::FileChooser& fc)
        {
            auto file = fc.getResult();
            if (file == juce::File())
                return;

            if (file.getFileExtension().isEmpty())
                file = file.withFileExtension ("mid");

            lastExportFolder = file.getParentDirectory();
            if (writeMidi (file, sampleId))
                processor.showTransientStatusMessage ("MIDI saved to " + file.getFullPathName(), false);
            else
                processor.showTransientStatusMessage ("Couldn't write " + file.getFullPathName(), true);
        });
}
