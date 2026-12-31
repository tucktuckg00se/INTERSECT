// What the audio thread and the message thread hand each other (G2 in CLAUDE.md). The processor's
// 20 Hz timer frees objects, starts loads, makes stretch engines and tells the DAW about changed
// settings; the audio thread takes in the DAW's automation at the start of each block.

#include "PluginProcessor.h"
#include "ProcessorInternal.h"

using ProcessorInternal::keptFile;

void IntersectProcessor::timerCallback()
{
    retiredObjects.clear();
    startRequestedLoads();
    makeStretchEngines();
    if (hostStateChanged.exchange (false, std::memory_order_acq_rel))
        updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
    if (sampleAutomation.tick (juce::Time::getMillisecondCounter(),
                               juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown()))
        uiSnapshotDirty.store (true, std::memory_order_release);   // compares once more after a knob move

    // Noticing a finished stem separation here (not in processBlock) keeps the audio thread from
    // posting a message for it, and handles it even when no audio is running.
    const auto stemState = stemJob.getState();
    if ((stemState == StemJobState::completed
         || stemState == StemJobState::failed
         || stemState == StemJobState::cancelled)
        && ! stemCompletionQueued.exchange (true, std::memory_order_acq_rel))
        handleStemJobCompletionOnMessageThread();
}

void IntersectProcessor::retire (RetiredObjects&& objects) noexcept
{
    if (objects.sample == nullptr && objects.load == nullptr && objects.failure == nullptr
        && objects.stemImport == nullptr)
        return;

    // The queue only fills up if the message thread stalls for seconds; the objects are then
    // freed here after all, when the caller's temporary goes away.
    retiredObjects.push (std::move (objects));
}

void IntersectProcessor::startRequestedLoads()
{
    LoadRequest request;
    while (loadRequests.pop (request))
    {
        if (request.updatesPendingStateFile)
        {
            if (request.numSamples > 0)
                setPendingStateFile (keptFile (request.paths[0]));
            else
                clearPendingStateFile();
        }

        // Nothing to load, or a newer load has started since the audio thread asked.
        if (request.numSamples == 0 || request.token != latestLoadToken.load (std::memory_order_acquire))
            continue;

        std::vector<juce::File> files;
        std::vector<int> sampleIds;
        std::vector<int> importIds;
        for (int i = 0; i < request.numSamples; ++i)
        {
            files.push_back (keptFile (request.paths[(size_t) i]));
            sampleIds.push_back (request.sampleIds[(size_t) i]);
        }
        for (int i = 0; i < request.numImportIds; ++i)
            importIds.push_back (request.importIds[(size_t) i]);

        startSampleLoad (request.token, request.kind, files, &sampleIds, &importIds);
    }
}

// Bungee's engines are big, so they're only made once a sample or slice uses it.
void IntersectProcessor::makeStretchEngines()
{
    constexpr int kBungee = 2;
    const auto& ui = getUiSliceSnapshot();
    const int numVoices = (int) maxVoicesParam->load();
    const auto makeFor = [this, numVoices] (int algorithm, int grainMode)
    {
        if (algorithm == kBungee)
            voicePool.makeBungeeEngines (currentSampleRate, grainMode, numVoices);
    };

    for (int i = 0; i < ui.numSessionSamples; ++i)
    {
        const auto& params = ui.sessionSamples[(size_t) i].params;
        makeFor (params.algorithm, params.grainMode);
    }
    for (int i = 0; i < ui.numSlices; ++i)
    {
        const auto& slice = ui.slices[(size_t) i];
        const auto& params = ui.sampleParamsFor (slice.sampleId);
        makeFor ((slice.lockMask & kLockAlgorithm) != 0 ? slice.algorithm : params.algorithm,
                 (slice.lockMask & kLockGrainMode) != 0 ? slice.grainMode : params.grainMode);
    }
}

void IntersectProcessor::assignAutomationNumbers()
{
    sampleParams.assignAutomationNumbers ([this] (int sampleId)
    {
        const auto* group = sampleGroups.groupWith (sampleId);
        return group != nullptr && group->anchorId() != sampleId;
    });
}

void IntersectProcessor::takeHostAutomation (int blockSamples)
{
    if (uiSnapshotDirty.load (std::memory_order_acquire))   // the kit may have changed
        assignAutomationNumbers();
    if (sampleAutomation.applyHostChanges (sampleParams))
        automationToShow = true;
    voicePool.followSampleParams (sampleParams, blockSamples);
}

void IntersectProcessor::publishUiIfNeeded (int blockSamples)
{
    // Automation can move something every block; the editor repaints 30 times a second.
    samplesSinceAutomationShown = juce::jmin (samplesSinceAutomationShown + blockSamples, (int) currentSampleRate);
    const bool showAutomation = automationToShow && samplesSinceAutomationShown * 30 >= (int) currentSampleRate;
    if (! uiSnapshotDirty.exchange (false, std::memory_order_acq_rel) && ! showAutomation)
        return;

    assignAutomationNumbers();   // commands and loads in this block may have changed the kit
    sampleAutomation.noteEngineChanges (sampleParams);
    publishUiSliceSnapshot();
    automationToShow = false;
    samplesSinceAutomationShown = 0;
}
