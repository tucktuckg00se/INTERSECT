#include "KitExport.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <algorithm>

namespace KitExport
{
namespace
{
const SampleData::SessionSample* findSession (const std::vector<SampleData::SessionSample>& sessionSamples, int id)
{
    const auto it = std::find_if (sessionSamples.begin(), sessionSamples.end(),
                                  [id] (const SampleData::SessionSample& s) { return s.sampleId == id; });
    return it != sessionSamples.end() ? &*it : nullptr;
}
} // namespace

juce::String legalBaseName (const juce::String& fileName)
{
    const auto name = juce::File::createLegalFileName (
        juce::File::createFileWithoutCheckingPath (fileName).getFileNameWithoutExtension()).trim();
    return name.isEmpty() ? juce::String ("INTERSECT") : name;
}

juce::String safeFileName (const juce::String& name)
{
    juce::String safe;
    for (auto c : name)
    {
        const bool keep = juce::CharacterFunctions::isLetterOrDigit (c) || c == '-' || c == '_' || c == '.';
        safe += juce::String::charToString (keep ? c : (juce::juce_wchar) '_');
    }
    safe = safe.trimCharactersAtStart (".");   // never "..", never a hidden file
    return safe.isEmpty() ? juce::String ("INTERSECT") : safe;
}

std::vector<int> groupMembersToExport (const SampleGroup& group,
                                       const std::vector<SampleData::SessionSample>& sessionSamples)
{
    std::vector<int> ids;
    const uint32_t played = group.unmutedMask();
    for (int m = 0; m < group.numMembers; ++m)
    {
        if ((played & (1u << m)) == 0)
            continue;
        const int id = group.memberIds[(size_t) m];
        const auto* sample = findSession (sessionSamples, id);
        if (sample != nullptr && ! sample->isPlaceholder())
            ids.push_back (id);
    }
    return ids;
}

std::vector<SliceSpan> slicesOf (const Slice* slices, int numSlices, int sampleId)
{
    std::vector<SliceSpan> out;
    for (int i = 0; i < numSlices; ++i)
    {
        const auto& slice = slices[i];
        if (! slice.active || slice.parked || slice.sampleId != sampleId || slice.endSample <= slice.startSample)
            continue;
        out.push_back ({ i + 1, sampleId, slice.startSample, slice.endSample,
                         (slice.lockMask & kLockMembers) != 0, slice.memberMask });
    }
    return out;
}

juce::String sliceFileName (const juce::String& baseName, int number, int highestNumber)
{
    const int digits = juce::jmax (2, juce::String (juce::jmax (1, highestNumber)).length());
    return baseName + "_" + juce::String (number).paddedLeft ('0', digits) + ".wav";
}

std::vector<SliceFile> sliceFiles (const std::vector<SliceSpan>& spans, int highestNumber,
                                   const SampleGroupTable& groups,
                                   const std::vector<SampleData::SessionSample>& sessionSamples,
                                   bool safeNames)
{
    const auto nameOf = [safeNames] (const SampleData::SessionSample& sample)
    {
        const auto name = legalBaseName (sample.fileName);
        return safeNames ? safeFileName (name) : name;
    };

    // The samples that own the spans, in order of first appearance (slicesOf gives one).
    std::vector<int> owners;
    for (const auto& span : spans)
        if (std::find (owners.begin(), owners.end(), span.sampleId) == owners.end())
            owners.push_back (span.sampleId);

    std::vector<SliceFile> out;
    for (const int ownerId : owners)
    {
        const auto* owner = findSession (sessionSamples, ownerId);
        if (owner == nullptr)
            continue;

        const auto* group = groups.groupAnchoredBy (ownerId);
        if (group == nullptr)
        {
            if (owner->isPlaceholder())
                continue;   // silence; its slices are parked anyway
            const auto base = nameOf (*owner);
            const int first = owner->startFrame, last = owner->startFrame + owner->numFrames;
            for (const auto& span : spans)
            {
                const int start = juce::jlimit (first, last, span.start);
                const int end = juce::jlimit (start, last, span.end);
                if (span.sampleId == ownerId && end > start)
                    out.push_back ({ span.number, ownerId, start, end, sliceFileName (base, span.number, highestNumber) });
            }
            continue;
        }

        // A group: each member it plays, from that member's own frames. Names are given to every
        // present member, played or not, so one slice and all slices name a member the same way.
        juce::StringArray usedNames;
        for (int m = 0; m < group->numMembers; ++m)
        {
            const auto* member = findSession (sessionSamples, group->memberIds[(size_t) m]);
            if (member == nullptr || member->isPlaceholder())
                continue;

            const auto base = nameOf (*member);
            auto name = base;
            for (int n = 2; usedNames.contains (name, true); ++n)
                name = base + "_" + juce::String (n);
            usedNames.add (name);

            for (const auto& span : spans)
            {
                if (span.sampleId != ownerId
                    || (SampleGroups::membersPlayed (*group, span.ownMembers, span.memberMask) & (1u << m)) == 0)
                    continue;
                const int from = juce::jmax (0, span.start - owner->startFrame);   // offsets into the group's length
                const int to = juce::jmin (member->numFrames, span.end - owner->startFrame);
                if (to > from)
                    out.push_back ({ span.number, member->sampleId, member->startFrame + from, member->startFrame + to,
                                     sliceFileName (name, span.number, highestNumber) });
            }
        }
    }
    return out;
}

bool writeWav (const juce::File& file, const juce::AudioBuffer<float>& buffer, int start, int numFrames,
               double sampleRate)
{
    if (numFrames <= 0 || start < 0 || start + numFrames > buffer.getNumSamples() || sampleRate <= 0.0)
        return false;

    file.deleteFile();   // a FileOutputStream appends to what is there
    auto fileStream = std::make_unique<juce::FileOutputStream> (file);
    if (! fileStream->openedOk())
        return false;

    std::unique_ptr<juce::OutputStream> output = std::move (fileStream);   // the writer takes it on success
    const auto options = juce::AudioFormatWriterOptions{}.withSampleRate (sampleRate)
                                                         .withNumChannels (buffer.getNumChannels())
                                                         .withBitsPerSample (24);
    auto writer = juce::WavAudioFormat().createWriterFor (output, options);
    const bool written = writer != nullptr && writer->writeFromAudioSampleBuffer (buffer, start, numFrames);
    writer.reset();   // finishes the file
    if (! written)
        file.deleteFile();
    return written;
}

juce::Array<juce::File> writeSliceFiles (const juce::File& folder, const std::vector<SliceFile>& files,
                                         const SampleData::DecodedSample& kit)
{
    juce::Array<juce::File> written;
    for (const auto& slice : files)
    {
        const auto file = folder.getChildFile (slice.fileName);
        if (! writeWav (file, kit.buffer, slice.start, slice.end - slice.start, kit.decodedSampleRate))
        {
            for (const auto& done : written)
                done.deleteFile();
            return {};
        }
        written.add (file);
    }
    return written;
}
} // namespace KitExport
