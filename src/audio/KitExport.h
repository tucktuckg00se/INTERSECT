#pragma once

#include "SampleData.h"
#include "SampleGroups.h"
#include "Slice.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <vector>

/** What the AUDIO and SLICES exports hand over, worked out without any UI: a group's member
    files, and each slice as WAV files (a group slice as one file per member it plays).
    Message thread or a worker. */
namespace KitExport
{
    /** "song.wav" -> "song", legal as a file name; "INTERSECT" when nothing is left. */
    juce::String legalBaseName (const juce::String& fileName);

    /** Only letters, digits, '-', '_' and '.' (others become '_'), never starting with '.', for temp
        files every drop target can parse; "INTERSECT" when nothing is left. */
    juce::String safeFileName (const juce::String& name);

    /** AUDIO on a group: the members to hand over, in member order. A muted member or one whose
        file is missing is left out. */
    std::vector<int> groupMembersToExport (const SampleGroup& group,
                                           const std::vector<SampleData::SessionSample>& sessionSamples);

    /** One slice for SLICES: where it is and which members it plays. */
    struct SliceSpan
    {
        int number = 0;              // the number the slice lane shows (slice index + 1)
        int sampleId = -1;           // the sample (or group anchor) that owns it
        int start = 0;               // kit frames [start, end)
        int end = 0;
        bool ownMembers = false;     // a group slice with its own members (kLockMembers)
        uint32_t memberMask = 0;
    };

    /** The active slices `sampleId` owns, in slice-lane order. Parked slices (missing file) and
        empty ones are left out. */
    std::vector<SliceSpan> slicesOf (const Slice* slices, int numSlices, int sampleId);

    /** "<base>_07.wav": the number padded to as many digits as `highestNumber` has (at least 2), so
        the files sort in slice order. */
    juce::String sliceFileName (const juce::String& baseName, int number, int highestNumber);

    /** One file SLICES writes: kit frames [start, end) of one sample, as they are (no pitch,
        stretch, envelope, filter or group levels). */
    struct SliceFile
    {
        int number = 0;              // the slice's number
        int sampleId = -1;           // the sample whose audio it holds (a member, for a group slice)
        int start = 0;
        int end = 0;
        juce::String fileName;       // "break_03.wav", "song_Drums_03.wav"
    };

    /** The files `spans` export, named sliceFileName (<the sample's own file name>, number,
        highestNumber); `safeNames` uses safeFileName for temp files.
        - A plain sample's slice: one file of its frames.
        - A group slice: one file per member it plays (SampleGroups::membersPlayed) whose file isn't
          missing, holding that member's frames. A second member with the same file name gets "_2"
          after the name ("kick_2_03.wav").
        Files come member by member (each member's slices together, members in lane order). */
    std::vector<SliceFile> sliceFiles (const std::vector<SliceSpan>& spans, int highestNumber,
                                       const SampleGroupTable& groups,
                                       const std::vector<SampleData::SessionSample>& sessionSamples,
                                       bool safeNames);

    /** Writes frames [start, start + numFrames) of `buffer` as a 24-bit WAV, replacing `file`. */
    bool writeWav (const juce::File& file, const juce::AudioBuffer<float>& buffer, int start, int numFrames,
                   double sampleRate);

    /** Writes each file into `folder` straight from the kit's buffer, at the kit's rate. Returns
        them in order, or none (removing any it wrote) if one couldn't be written. */
    juce::Array<juce::File> writeSliceFiles (const juce::File& folder, const std::vector<SliceFile>& files,
                                             const SampleData::DecodedSample& kit);
}
