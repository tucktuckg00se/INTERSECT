// A stretch engine is kept for its voice's next note (StretchEngines), which must sound as it does
// on a voice that never played.

#include "audio/StretchEngines.h"
#include "audio/VoicePool.h"
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{
constexpr double kRate = 44100.0;
constexpr int kSampleLength = 32768;
constexpr int kNoteLength = 12000;
constexpr int kAlgorithmSignalsmith = 1, kAlgorithmBungee = 2;

void require (bool condition, const std::string& message)
{
    if (! condition)
        throw std::runtime_error (message);
}

// A buzz with a changing level, so pitch, formant and timing differences all show.
void fillSample (SampleData& sample)
{
    auto decoded = std::make_unique<SampleData::DecodedSample>();
    decoded->buffer.setSize (2, kSampleLength);
    decoded->decodedSampleRate = kRate;
    for (int i = 0; i < kSampleLength; ++i)
    {
        const auto phase = std::fmod (i / 200.0, 1.0);
        const auto level = 0.3 + 0.2 * std::sin (i / 900.0);
        decoded->buffer.setSample (0, i, (float) (level * (2.0 * phase - 1.0)));
        decoded->buffer.setSample (1, i, (float) (level * std::sin (i / 20.0)));
    }
    (void) sample.applyDecodedSample (std::move (decoded));
}

struct Player
{
    const SampleData& sample;
    VoicePool voices;

    explicit Player (const SampleData& s) : sample (s) { voices.prepareToPlay (kRate, 512); }

    std::vector<float> play (const PreviewStretchParams& params, int from, int frames)
    {
        voices.getVoice (VoicePool::kPreviewVoiceIndex).active = false;   // cuts off whatever plays
        voices.startShiftPreview (from, kSampleLength, params);
        std::vector<float> out;
        for (int i = 0; i < frames; ++i)
        {
            float left = 0.0f, right = 0.0f;
            voices.processSample (sample, kRate, left, right);
            out.push_back (left);
            out.push_back (right);
        }
        return out;
    }
};

PreviewStretchParams note (const SampleData& sample, int algorithm)
{
    PreviewStretchParams p;
    p.stretchEnabled = true;
    p.algorithm = algorithm;
    p.bpm = 120.0f;
    p.dawBpm = 100.0f;
    p.pitch = 3.0f;
    p.grainMode = 1;
    p.sampleRate = kRate;
    p.sample = &sample;
    return p;
}

void sameAsANewVoice (const SampleData& sample, const PreviewStretchParams& before, const PreviewStretchParams& after, int cutAt)
{
    const auto expected = Player (sample).play (after, 2000, kNoteLength);

    Player used (sample);
    used.play (before, 15000, cutAt);
    const auto actual = used.play (after, 2000, kNoteLength);

    float loudest = 0.0f, difference = 0.0f;
    for (size_t i = 0; i < expected.size(); ++i)
    {
        loudest = std::max (loudest, std::abs (expected[i]));
        difference = std::max (difference, std::abs (expected[i] - actual[i]));
    }
    require (loudest > 0.1f, "the note must be heard");
    require (difference < 1.0e-5f, "after a note cut at " + std::to_string (cutAt) + " the next one is off by " + std::to_string (difference));
}

void nextNoteSoundsNew (int algorithm)
{
    SampleData sample;
    fillSample (sample);
    auto before = note (sample, algorithm);
    before.pitch = -7.0f;
    before.dawBpm = 180.0f;
    before.tonality = 4000.0f;
    for (int cutAt : { 1, 100, 1500, 9000 })
        sameAsANewVoice (sample, before, note (sample, algorithm), cutAt);
}

void fastGrainHasItsOwnEngine (int algorithm)
{
    SampleData sample;
    fillSample (sample);
    auto fast = note (sample, algorithm);
    fast.grainMode = 0;
    sameAsANewVoice (sample, fast, note (sample, algorithm), 3000);
    sameAsANewVoice (sample, note (sample, algorithm), fast, 3000);
}

void formantDoesNotLeak (int algorithm)
{
    SampleData sample;
    fillSample (sample);
    auto before = note (sample, algorithm);
    before.formant = 12.0f;
    before.formantComp = true;
    sameAsANewVoice (sample, before, note (sample, algorithm), 4000);
}

void enginesAreReused()
{
    StretchEngines engines;
    require (engines.prepare (kRate) && ! engines.prepare (kRate), "only a new rate needs new engines");
    const auto* signalsmith = &engines.startSignalsmith (kRate);
    require (signalsmith == &engines.startSignalsmith (kRate), "one Signalsmith engine per voice");

    engines.makeBungee (kRate, 0);
    auto* normal = &engines.startBungee (kRate, 0);
    auto* fast = &engines.startBungee (kRate, -1);   // not made ahead: made for the note
    engines.makeBungee (kRate, -1);
    require (normal != fast && normal == &engines.startBungee (kRate, 0) && fast == &engines.startBungee (kRate, -1),
             "one Bungee engine per voice and grain setting");
    require (normal->isFlushed(), "a started engine holds nothing from its last note");

    const int framesBefore = normal->maxInputFrameCount();
    require (engines.prepare (2.0 * kRate), "a new rate");
    require (engines.startBungee (2.0 * kRate, 0).maxInputFrameCount() > framesBefore, "Bungee follows the new rate");
}
} // namespace

void runStretchEngineTests (int& passed, int& failed)
{
    const auto run = [&] (const std::string& name, auto test)
    {
        try
        {
            test();
            ++passed;
            std::cout << "PASS " << name << '\n';
        }
        catch (const std::exception& error)
        {
            ++failed;
            std::cerr << "FAIL " << name << ": " << error.what() << '\n';
        }
    };
    run ("stretch engines are reused", enginesAreReused);
    run ("Signalsmith: the next note sounds new", [] { nextNoteSoundsNew (kAlgorithmSignalsmith); });
    run ("Bungee: the next note sounds new", [] { nextNoteSoundsNew (kAlgorithmBungee); });
    run ("Bungee: GRAIN Fast and Normal in turn", [] { fastGrainHasItsOwnEngine (kAlgorithmBungee); });
    run ("Signalsmith: FORMANT stays with its note", [] { formantDoesNotLeak (kAlgorithmSignalsmith); });
}
