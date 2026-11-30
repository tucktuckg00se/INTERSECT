#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <memory>

class IntersectProcessor;
class SampleLane;
class SliceLane;

/** The sample lane's export chips (owned by the editor, which wires the lane to it):
    - AUDIO: a sample's own file (an .rx2 as a WAV of what INTERSECT plays); on a group, each
      unmuted member's own file.
    - SLICES: one WAV per slice, the slice's raw audio (#65); on a group, one per member each slice
      plays. Dragging a block out of the slice lane gives that one slice's files.
    - MIDI: a clip of the slices.
    A drag gets real files, written up front if needed; a click opens a Save dialog (one file) or
    a folder chooser (several files, saved into a new folder named after the block). Problems go
    to the status line. Message thread. */
class ExportActions
{
public:
    /** `lastFolder` is the editor's last export folder, shared with its other Save dialogs. */
    ExportActions (IntersectProcessor& p, juce::File& lastFolder) : processor (p), lastExportFolder (lastFolder) {}

    /** Wires the sample lane's AUDIO, SLICES and MIDI callbacks to these actions. */
    void attach (SampleLane& lane);
    /** Wires the slice lane's drag-out of a single slice. */
    void attach (SliceLane& lane);

    juce::Array<juce::File> audioFilesForDrag (int sampleId);
    juce::Array<juce::File> sliceFilesForDrag (int sampleId);
    /** One slice (index into the slice table): the files SLICES writes for it. */
    juce::Array<juce::File> oneSliceFilesForDrag (int sliceIdx);
    juce::File midiFileForDrag (int sampleId);

    void saveAudio (int sampleId);
    void saveSlices (int sampleId);
    void saveMidi (int sampleId);

private:
    IntersectProcessor& processor;
    juce::File& lastExportFolder;
    std::unique_ptr<juce::FileChooser> chooser;   // closing the editor closes an open dialog

    /** The block's name for files: a sample's file name, a stems group's source, another group's
        first member; without the extension, safe for a file name. */
    juce::String baseName (int sampleId) const;
    /** baseName with only letters, digits, '-', '_' and '.', for temp files every drop target can
        parse. */
    juce::String safeBaseName (int sampleId) const;
    /** <temp>/INTERSECT/<sub>, created if needed; {} if it can't be. */
    static juce::File tempFolder (const juce::String& sub = {});
    juce::File startFolder() const;

    /** One sample's audio as a file: its own file, or a WAV of an .rx2's decoded audio. */
    juce::File sampleAudioFile (int sampleId);
    bool writeMidi (const juce::File& dest, int sampleId);
    bool hasSlices (int sampleId) const;
    /** Writes the slices of `sampleId` (just `onlySliceIdx` when >= 0) into `folder` as
        KitExport::sliceFiles names them; problems go to the status line. */
    juce::Array<juce::File> writeSlices (const juce::File& folder, int sampleId, int onlySliceIdx, bool safeNames);

    /** Asks for a folder, then calls `save` with a new folder `<base> <suffix>` made inside it
        (" (2)" and so on when the name is taken). */
    void chooseNewFolder (const juce::String& title, const juce::String& folderName,
                          std::function<void (const juce::File& folder)> save);
};
