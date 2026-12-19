// What the audio thread leaves to the message thread (G2 in CLAUDE.md): freeing objects, starting
// loads and making stretch engines, from the processor's 20 Hz timer.

#include "PluginProcessor.h"

void IntersectProcessor::timerCallback()
{
    retiredObjects.clear();
    startRequestedLoads();
    makeStretchEngines();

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
                setPendingStateFile (juce::File (request.paths[0]));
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
            files.emplace_back (request.paths[(size_t) i]);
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
