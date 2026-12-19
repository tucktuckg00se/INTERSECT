#include "ProcessorBench.h"
#include "ProcessorTestHost.h"
#include "params/ParamIds.h"

#if __has_include("params/SampleAutomation.h")
 #include "params/SampleAutomation.h"
 #define BENCH_AUTOMATION 1
#endif

#include <algorithm>
#include <chrono>
#include <cstdio>

using namespace ProcessorTest;
using P = IntersectProcessor;

namespace
{
constexpr int kSamples = 16, kNotes = 31, kRounds = 24, kBlocksPerRound = 25;

void move ([[maybe_unused]] Host& host, [[maybe_unused]] int block, [[maybe_unused]] bool everything)
{
   #if BENCH_AUTOMATION
    // Every lane moves a little on every block, like a drawn curve.
    const float position = 0.45f + 0.1f * (float) std::abs ((block % 40) - 20) / 20.0f;
    for (int number = 1; number <= kSamples; ++number)
        for (int field : SampleParams::fieldIds())
        {
            const bool followed = field == P::FieldVolume || field == P::FieldPitch || field == P::FieldCentsDetune
                               || field == P::FieldFilterCutoff || field == P::FieldFilterReso || field == P::FieldFilterDrive
                               || field == P::FieldFilterAsym || field == P::FieldFilterEnvAmount;
            if (followed || everything)
                if (auto* parameter = host.processor.sampleAutomation.getParameter (number, field))
                    parameter->setValueNotifyingHost (position);
        }
   #endif
}
}

void ProcessorBench::run()
{
    TempDir temp;
    std::vector<juce::File> files;
    for (int i = 0; i < kSamples; ++i)
        files.push_back (writeTone (temp.dir.getChildFile ("tone" + juce::String (i) + ".wav"), (int) kRate, 60.0 + 7.0 * i, 0.05f));

    const char* names[] = { "Repitch", "Signalsmith", "Bungee" };
    for (int algorithm = 0; algorithm < 3; ++algorithm)
    {
        Host host;
        const auto ids = loadSamples (host, files);
        host.processor.apvts.getParameter (ParamIds::maxVoices)->setValueNotifyingHost (1.0f);
        for (int i = 0; i < kSamples; ++i)
        {
            const auto& sample = host.ui().sessionSamples[(size_t) i];
            for (int half = 0; half < 2; ++half)
                host.push (P::CmdCreateSlice, sample.startSample + sample.numFrames * half / 2, sample.startSample + sample.numFrames * (half + 1) / 2);
            for (const auto& [field, value] : { std::pair { P::FieldAlgorithm, (float) algorithm }, { P::FieldLoop, 1.0f },
                                                { P::FieldFilterEnabled, 1.0f }, { P::FieldFilterSlope, 1.0f }, { P::FieldFilterDrive, 20.0f } })
                host.push (P::CmdSetSampleParam, ids[(size_t) i], field, value);
            host.renderBlock();
        }
        int settle = 0;
        host.runUntil ([&] { return ++settle > 300; }, "the kit");
        for (int note = 0; note < kNotes; ++note)
            host.midi.addEvent (juce::MidiMessage::noteOn (1, 36 + note, 0.8f), 0);
        for (int b = 0; b < 200; ++b)
            host.renderBlock();
        int sounding = 0;
        for (const auto& position : host.processor.voicePool.voicePositions)
            sounding += position.load() > 0.0f ? 1 : 0;

        std::vector<double> micros[4];
        const auto time = [&] (std::vector<double>& into)
        {
            const auto start = std::chrono::steady_clock::now();
            host.processor.processBlock (host.buffer, host.midi);
            into.push_back (std::chrono::duration<double, std::micro> (std::chrono::steady_clock::now() - start).count());
        };

        // Compare this one between builds: nothing has moved yet, so every setting is the same.
        for (int b = 0; b < kRounds * kBlocksPerRound; ++b)
            time (micros[3]);

        // Compare these with each other. They take turns, so a busy moment on the machine hits all of
        // them, and "still" has the settings the moves ended on (a shifted pitch alone costs more).
        int block = 0;
        for (int round = 0; round < kRounds; ++round)
            for (int what = 0; what < 3; ++what)
            {
                for (int b = 0; b < 8; ++b)   // the last case's ramps end
                    host.renderBlock();
                for (int b = 0; b < kBlocksPerRound; ++b)
                {
                    if (what > 0)
                        move (host, block++, what == 2);
                    time (micros[what]);
                }
            }

        std::printf ("%-12s %d notes, latency %d:", names[algorithm], sounding, host.processor.getLatencySamples());
        for (int what : { 3, 0, 1, 2 })
        {
            std::sort (micros[what].begin(), micros[what].end());
            std::printf ("  %s %.0f us (slowest 1%% from %.0f)", what == 3 ? "untouched" : what == 0 ? "| still" : what == 1 ? "16x8 moving" : "16x34 moving",
                         micros[what][micros[what].size() / 2], micros[what][micros[what].size() * 99 / 100]);
        }
        std::printf ("  of %.0f\n", 1.0e6 * kBlock / kRate);
        std::fflush (stdout);
    }
}
