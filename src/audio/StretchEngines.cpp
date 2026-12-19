#include "StretchEngines.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace
{
size_t slotFor (int hopAdjust) { return hopAdjust < 0 ? 0 : 1; }

// Pushes the last note out of a Bungee engine, which has no reset of its own: empty grains move its
// four grains and its overlap buffer along until nothing is left of it (one more clears the padding).
void clear (StretchEngines::BungeeStretcher& stretcher)
{
    constexpr int kGrains = 5;
    Bungee::Request empty {};
    empty.position = std::numeric_limits<double>::quiet_NaN();
    empty.speed = 1.0;
    empty.pitch = 1.0;
    empty.reset = true;
    empty.resampleMode = resampleMode_autoOut;

    Bungee::OutputChunk ignored {};
    for (int i = 0; i < kGrains; ++i)
    {
        stretcher.specifyGrain (empty);
        stretcher.analyseGrain (nullptr, 0);
        stretcher.synthesiseGrain (ignored);
    }
}
}

bool StretchEngines::prepare (double sampleRate)
{
    if (signalsmith != nullptr && signalsmithRate == sampleRate)
        return false;

    configureSignalsmith (sampleRate);
    dropBungee();
    return true;
}

void StretchEngines::configureSignalsmith (double sampleRate)
{
    if (signalsmith == nullptr)
        signalsmith = std::make_unique<Signalsmith>();

    const int blockSize = std::max (256, (int) (sampleRate * 0.023));   // ~1024 @ 44.1k (~23ms)
    const int interval  = std::max (64,  (int) (sampleRate * 0.006));   // ~256 @ 44.1k (~6ms)
    signalsmith->configure (2, blockSize, interval, false);
    signalsmithRate = sampleRate;
}

StretchEngines::Signalsmith& StretchEngines::startSignalsmith (double sampleRate)
{
    if (signalsmith == nullptr || signalsmithRate != sampleRate)
        configureSignalsmith (sampleRate);
    signalsmith->reset();
    return *signalsmith;
}

void StretchEngines::makeBungee (double sampleRate, int hopAdjust)
{
    auto& slot = bungee[slotFor (hopAdjust)];
    if (slot.load (std::memory_order_acquire) != nullptr)
        return;

    auto engine = std::make_unique<BungeeEngine> ((int) sampleRate, hopAdjust);
    BungeeEngine* expected = nullptr;
    if (slot.compare_exchange_strong (expected, engine.get(), std::memory_order_acq_rel, std::memory_order_acquire))
        engine.release();
}

StretchEngines::BungeeStretcher& StretchEngines::startBungee (double sampleRate, int hopAdjust)
{
    auto& slot = bungee[slotFor (hopAdjust)];
    auto* engine = slot.load (std::memory_order_acquire);
    if (engine != nullptr && engine->rate == (int) sampleRate)
    {
        clear (engine->stretcher);
        return engine->stretcher;
    }

    engine = new BungeeEngine ((int) sampleRate, hopAdjust);
    delete slot.exchange (engine, std::memory_order_acq_rel);
    return engine->stretcher;
}

void StretchEngines::dropBungee()
{
    for (auto& slot : bungee)
        delete slot.exchange (nullptr, std::memory_order_acq_rel);
}
