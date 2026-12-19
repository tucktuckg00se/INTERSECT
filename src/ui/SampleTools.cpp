#include "SampleTools.h"
#include "GroupUi.h"
#include "../PluginProcessor.h"

namespace
{
// A group's slices and settings belong to its anchor.
int ownerOf (const IntersectProcessor::UiSliceSnapshot& ui, int sampleId)
{
    const auto* group = ui.sampleGroups.groupWith (sampleId);
    return group != nullptr ? group->anchorId() : sampleId;
}
}

void SampleTools::sliceWholeSample (IntersectProcessor& processor, int sampleId)
{
    const auto& ui = processor.getUiSliceSnapshot();
    const auto* sample = GroupUi::findSample (ui, ownerOf (ui, sampleId));
    if (sample == nullptr)
        return;

    const int start = sample->startSample;
    const int end = start + sample->numFrames;
    const auto select = [&processor] (int sliceIdx)
    {
        IntersectProcessor::Command cmd;
        cmd.type = IntersectProcessor::CmdSelectSlice;
        cmd.intParam1 = sliceIdx;
        processor.pushCommand (cmd);
    };

    for (int i = 0; i < ui.numSlices; ++i)
    {
        const auto& s = ui.slices[(size_t) i];
        if (s.sampleId == sample->sampleId && s.startSample == start && s.endSample == end)
            return select (i);
    }

    if (ui.numSlices >= SliceManager::kMaxSlices)
    {
        processor.showTransientStatusMessage ("No room for another slice (the limit is "
                                              + juce::String (SliceManager::kMaxSlices) + ")", true);
        return;
    }

    IntersectProcessor::Command create;
    create.type = IntersectProcessor::CmdCreateSlice;
    create.intParam1 = start;
    create.intParam2 = end;
    processor.pushCommand (create);
    select (ui.numSlices);
}

juce::String SampleTools::kitNote (const IntersectProcessor& processor)
{
    const auto& ui = processor.getUiSliceSnapshot();
    if (ui.sampleMissing)
        return "MISSING SAMPLE, RELINK REQUIRED";
    if (! ui.sampleLoaded)
        return "NO SAMPLE LOADED";
    if (processor.wrapperType == juce::AudioProcessor::wrapperType_Standalone)
        return {};

    const int number = ui.automationNumberOf (ownerOf (ui, ui.selectedSessionSampleId));
    return number > 0 ? "DAW: Sample " + juce::String (number) : juce::String();
}
