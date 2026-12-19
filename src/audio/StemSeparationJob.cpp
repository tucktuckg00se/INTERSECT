#include "StemSeparationJob.h"
#include "StemCoreML.h"
#include "StemGpuInfo.h"
#include "StemModelRunner.h"
#include "StemSpectral.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <mutex>
#include <optional>
#include <stdexcept>

#if INTERSECT_HAS_ONNX_RUNTIME
 #if JUCE_WINDOWS
  #include <windows.h>
 #else
  #include <dlfcn.h>
 #endif
 #if JUCE_MAC
  #include <IOKit/pwr_mgt/IOPMLib.h>
 #endif
 #define ORT_API_MANUAL_INIT
  #include <onnxruntime_cxx_api.h>
 #undef ORT_API_MANUAL_INIT
 #include <unordered_map>
#endif

namespace
{

juce::AudioBuffer<float> resampleStereoBuffer (const juce::AudioBuffer<float>& source,
                                               double sourceSampleRate,
                                               double targetSampleRate)
{
    if (sourceSampleRate <= 0.0 || targetSampleRate <= 0.0
        || std::abs (sourceSampleRate - targetSampleRate) <= 0.01)
    {
        juce::AudioBuffer<float> copy;
        copy.makeCopyOf (source);
        return copy;
    }

    const double ratio = sourceSampleRate / targetSampleRate;
    const int sourceFrames = source.getNumSamples();
    const int targetFrames = juce::jmax (1, (int) std::ceil ((double) sourceFrames / ratio));
    juce::AudioBuffer<float> resampled (source.getNumChannels(), targetFrames);

    for (int ch = 0; ch < source.getNumChannels(); ++ch)
    {
        juce::LagrangeInterpolator interpolator;
        interpolator.process (ratio,
                              source.getReadPointer (ch),
                              resampled.getWritePointer (ch),
                              targetFrames);
    }

    return resampled;
}

bool writeWaveFile (const juce::File& file,
                    const juce::AudioBuffer<float>& audio,
                    double sampleRate,
                    juce::String& errorMessage)
{
    if (! file.getParentDirectory().createDirectory())
    {
        errorMessage = "Failed to create stem output folder";
        return false;
    }

    auto output = file.createOutputStream();
    if (output == nullptr)
    {
        errorMessage = "Failed to open stem output file";
        return false;
    }

    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> writer (
        wav.createWriterFor (output.release(),
                             sampleRate,
                             (unsigned int) audio.getNumChannels(),
                             24,
                             {},
                             0));
    if (writer == nullptr)
    {
        errorMessage = "Failed to create WAV writer";
        return false;
    }

    if (! writer->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples()))
    {
        errorMessage = "Failed to write stem audio";
        return false;
    }

    return true;
}

juce::String sanitisePathComponent (juce::String text)
{
    text = text.trim();
    if (text.isEmpty())
        return "stem";

    text = text.retainCharacters ("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_");
    return text.isEmpty() ? "stem" : text;
}

#if INTERSECT_HAS_ONNX_RUNTIME

// ── Stem separation log ──────────────────────────────────────────────────
// <user data>/INTERSECT/logs/stem-separation.log: ONNX Runtime warnings and errors, plus each job's
// GPU, model and per-segment times. About 2 MB at most; the previous log is kept as *.old.log.
juce::File getStemLogFile()
{
    return getDefaultStemModelFolder().getParentDirectory().getChildFile ("logs").getChildFile ("stem-separation.log");
}

void stemLog (const juce::String& line)
{
    static std::mutex mutex;
    const std::lock_guard<std::mutex> guard (mutex);
    const auto file = getStemLogFile();
    if (! file.getParentDirectory().createDirectory())
        return;
    if (file.getSize() > 2 * 1024 * 1024)
        (void) file.moveFileTo (file.getSiblingFile ("stem-separation.old.log"));
    juce::FileOutputStream out (file);   // appends
    if (out.openedOk())
        out << juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H:%M:%S  ") << line << "\n";
}

juce::String& ortVersionString()
{
    static juce::String version;
    return version;
}

struct OrtLoadState
{
    bool loaded = false;
    juce::String errorMessage;
};

bool loadOrtSharedLibrary (const juce::File& libraryFile, juce::String& errorMessage)
{
    if (libraryFile == juce::File() || ! libraryFile.existsAsFile())
    {
        errorMessage = "No ONNX Runtime bundle installed. "
                       "Download one in SET → Stems → ONNX Runtime.";
        return false;
    }

    using OrtGetApiBaseFn = const OrtApiBase* (ORT_API_CALL*)();
    OrtGetApiBaseFn getApiBase = nullptr;

   #if JUCE_WINDOWS
    const std::wstring path = libraryFile.getFullPathName().toWideCharPointer();
    HMODULE module = ::LoadLibraryExW (path.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (module == nullptr)
    {
        errorMessage = "Failed to load ONNX Runtime library: " + libraryFile.getFullPathName();
        return false;
    }
    getApiBase = reinterpret_cast<OrtGetApiBaseFn> (::GetProcAddress (module, "OrtGetApiBase"));
   #else
    // RTLD_GLOBAL so that lazily-loaded provider .so/.dylib files can resolve
    // their symbols back into the core runtime library.
    const auto path = libraryFile.getFullPathName().toStdString();
    void* handle = ::dlopen (path.c_str(), RTLD_NOW | RTLD_GLOBAL);
    if (handle == nullptr)
    {
        const char* err = ::dlerror();
        errorMessage = juce::String ("dlopen failed: ") + (err != nullptr ? err : "unknown error");
        return false;
    }
    getApiBase = reinterpret_cast<OrtGetApiBaseFn> (::dlsym (handle, "OrtGetApiBase"));
   #endif

    if (getApiBase == nullptr)
    {
        errorMessage = "OrtGetApiBase missing from " + libraryFile.getFileName();
        return false;
    }

    const OrtApiBase* apiBase = getApiBase();
    if (apiBase == nullptr)
    {
        errorMessage = "OrtGetApiBase returned null";
        return false;
    }

    const OrtApi* api = apiBase->GetApi (ORT_API_VERSION);
    if (api == nullptr)
    {
        errorMessage = "ONNX Runtime at " + libraryFile.getFullPathName()
                     + " is not compatible with the version this build of INTERSECT was compiled against";
        return false;
    }

    Ort::InitApi (api);
    if (const char* version = apiBase->GetVersionString(); version != nullptr)
        ortVersionString() = version;
    return true;
}

bool ensureOrtApiInitialized (juce::String& errorMessage)
{
    static OrtLoadState state;
    static std::once_flag onceFlag;

    std::call_once (onceFlag, []
    {
        const auto root = getDefaultOrtRootFolder();
        const auto libFile = resolveActiveOrtLibraryFile (root);
        juce::String message;
        state.loaded = loadOrtSharedLibrary (libFile, message);
        state.errorMessage = message;
    });

    if (! state.loaded)
        errorMessage = state.errorMessage;

    return state.loaded;
}

void ORT_API_CALL ortLogToStemLog (void*, OrtLoggingLevel severity, const char*, const char*,
                                   const char*, const char* message)
{
    static constexpr const char* levels[] = { "verbose", "info", "warning", "error", "fatal" };
    stemLog (juce::String ("ORT ") + levels[juce::jlimit (0, 4, (int) severity)] + ": "
             + juce::String::fromUTF8 (message != nullptr ? message : ""));
}

Ort::Env& getOrtEnv()
{
    juce::String unused;
    (void) ensureOrtApiInitialized (unused);
    static Ort::Env env (ORT_LOGGING_LEVEL_WARNING, "INTERSECT", ortLogToStemLog, nullptr);
    return env;
}

juce::String describeGpuUnavailable (const juce::String& details)
{
    return "GPU unavailable: INTERSECT couldn't start the GPU runtime. Switch DEVICE to CPU to separate on the CPU. Details: "
         + details;
}

// Status-bar message for a GPU provider that failed to load or run a model.
juce::String describeGpuFailure (const juce::String& modelName, const juce::String& details)
{
    return describeStemGpuFailure (modelName, details);
}

// AMD's libraries can crash on exit when ONNX Runtime unloads them first (issue #67), so once loaded they
// stay until the program closes. The AMD runtime only exists on Linux.
void keepAmdRuntimeLoaded()
{
   #if JUCE_LINUX
    const auto provider = resolveActiveOrtLibraryFile (getDefaultOrtRootFolder())
                              .getSiblingFile ("libonnxruntime_providers_migraphx.so");
    if (::dlopen (provider.getFullPathName().toRawUTF8(), RTLD_NOW | RTLD_NOLOAD | RTLD_NODELETE) == nullptr)
        stemLog ("couldn't keep the AMD runtime loaded: " + provider.getFullPathName());
   #endif
}

// The AMD provider takes nothing at all when a model has more than 10 steps it doesn't support, and ONNX
// Runtime then runs the whole model on the CPU without an error. Stop instead: never a silent CPU run.
void requireModelOnAmdGpu (const Ort::Session& session)
{
    if (getAvailableGpuProviderName() != "MIGraphX")
        return;

    size_t gpuSteps = 0, cpuSteps = 0;
    for (const auto& part : session.GetEpGraphAssignmentInfo())
        (part.GetEpName() == "CPUExecutionProvider" ? cpuSteps : gpuSteps) += part.GetNodes().size();

    stemLog ("AMD runtime took " + juce::String (gpuSteps) + " of " + juce::String (gpuSteps + cpuSteps) + " steps");
    if (gpuSteps == 0)
        throw std::runtime_error ("the AMD runtime doesn't support this model file (0 of "
                                  + std::to_string (cpuSteps) + " steps)");
}

bool configureExecutionProvider (Ort::SessionOptions& options, StemComputeDevice requestedDevice, juce::String& errorMessage)
{
    if (requestedDevice == StemComputeDevice::cpu)
        return true;

    const auto providerName = getAvailableGpuProviderName();
    if (providerName.isEmpty())
    {
        errorMessage = "Installed ONNX Runtime bundle is CPU-only — no GPU provider is available";
        return false;
    }

    (void) getOrtEnv();   // providers log while they start, which needs the environment to exist
    try
    {
        // ORT's generic string-name AppendExecutionProvider only accepts some
        // providers (DML, MIGraphX, QNN, XNNPACK, CoreML, ...). CUDA is NOT one
        // of them: it must go through its typed API.
        if (providerName == "CUDA")
        {
            OrtCUDAProviderOptions cudaOptions;
            cudaOptions.device_id = 0;
            options.AppendExecutionProvider_CUDA (cudaOptions);
        }
        else if (providerName == "MIGraphX")
        {
            // By name, not through OrtMIGraphXProviderOptions: ONNX Runtime 1.24.2 turns that struct's
            // missing cache folder into the text "" (with the quotes), then fails to save each model it
            // prepares there, so no model would start (issue #67).
            options.AppendExecutionProvider ("MIGraphX", { { "device_id", "0" } });
            // The AMD runtime folds constants itself. ONNX Runtime doing it first would expand Mega 53's
            // weights past its own 2 GB limit for handing a model over, and the AMD runtime then crashes.
            options.AddConfigEntry ("optimization.disable_specified_optimizers", "ConstantFolding");
            options.AddConfigEntry ("session.record_ep_graph_assignment_info", "1");   // for requireModelOnAmdGpu
            keepAmdRuntimeLoaded();
        }
        else if (providerName == "DML")
        {
            // DirectML requires sequential execution and mem-patterns disabled.
            options.DisableMemPattern();
            options.SetExecutionMode (ExecutionMode::ORT_SEQUENTIAL);
            std::unordered_map<std::string, std::string> providerOptions;
            options.AppendExecutionProvider ("DML", providerOptions);
        }
        else
        {
            std::unordered_map<std::string, std::string> providerOptions;
            options.AppendExecutionProvider (providerName.toStdString(), providerOptions);
        }

        return true;
    }
    catch (const std::exception& e)
    {
        errorMessage = providerName + " unavailable: " + e.what();
        return false;
    }
}

// ONNX Runtime behind the StemModelRunner interface.
class OrtStemRunner final : public StemModelRunner
{
public:
    explicit OrtStemRunner (Ort::Session& s)
        : session (s),
          inputName (session.GetInputNameAllocated (0, allocator)),
          outputName (session.GetOutputNameAllocated (0, allocator)),
          memoryInfo (Ort::MemoryInfo::CreateCpu (OrtArenaAllocator, OrtMemTypeDefault))
    {
    }

    void run (const float* input, size_t inputCount, const std::vector<int64_t>& inputShape,
              const float*& output, std::vector<int64_t>& outputShape) override
    {
        auto tensor = Ort::Value::CreateTensor<float> (memoryInfo, const_cast<float*> (input), inputCount,
                                                       inputShape.data(), inputShape.size());
        const char* inputNames[] = { inputName.get() };
        const char* outputNames[] = { outputName.get() };
        outputs = session.Run (Ort::RunOptions { nullptr }, inputNames, &tensor, 1, outputNames, 1);
        if (outputs.empty() || ! outputs.front().IsTensor())
            throw std::runtime_error ("Stem model returned no output tensor");
        outputShape = outputs.front().GetTensorTypeAndShapeInfo().GetShape();
        output = outputs.front().GetTensorData<float>();
    }

private:
    Ort::Session& session;
    Ort::AllocatorWithDefaultOptions allocator;
    Ort::AllocatedStringPtr inputName, outputName;
    Ort::MemoryInfo memoryInfo;
    std::vector<Ort::Value> outputs;
};

// Keeps the computer from going to sleep while a separation runs, which used to lose the whole job.
// The display may still sleep, and closing a MacBook's lid still sleeps it.
class ScopedSleepBlocker
{
public:
    ScopedSleepBlocker()
    {
       #if JUCE_MAC
        if (IOPMAssertionCreateWithName (kIOPMAssertionTypePreventUserIdleSystemSleep, kIOPMAssertionLevelOn,
                                         CFSTR ("INTERSECT is separating stems"), &assertion) != kIOReturnSuccess)
            assertion = kIOPMNullAssertionID;
       #elif JUCE_WINDOWS
        ::SetThreadExecutionState (ES_CONTINUOUS | ES_SYSTEM_REQUIRED);
       #endif
    }

    ~ScopedSleepBlocker()
    {
       #if JUCE_MAC
        if (assertion != kIOPMNullAssertionID)
            IOPMAssertionRelease (assertion);
       #elif JUCE_WINDOWS
        ::SetThreadExecutionState (ES_CONTINUOUS);
       #endif
    }

    ScopedSleepBlocker (const ScopedSleepBlocker&) = delete;
    ScopedSleepBlocker& operator= (const ScopedSleepBlocker&) = delete;

private:
   #if JUCE_MAC
    IOPMAssertionID assertion = kIOPMNullAssertionID;
   #endif
};

// Times each model run for the log and, on the GPU, catches the silent failure: after a driver
// reset (TDR) DirectML can return all zeros without an error; the error only comes with the next run.
struct StemRunMonitor
{
    bool gpu = false;
    int finishedRuns = 0;
    int totalRuns = 0;
    double lastSeconds = 0.0;
    double slowestSeconds = 0.0;

    void check (const float* output, size_t count, const float* input, size_t inputCount) const
    {
        if (! gpu)
            return;
        float inputPeak = 0.0f;
        for (size_t i = 0; i < inputCount; ++i)
            inputPeak = juce::jmax (inputPeak, std::abs (input[i]));
        if (isSuspectStemModelOutput (output, count, inputPeak))
            throw std::runtime_error ("the GPU returned silence or invalid numbers for audio that isn't silent, "
                                      "so the graphics driver was most likely reset (887A0006)");
    }

    void finished (double seconds)
    {
        ++finishedRuns;
        lastSeconds = seconds;
        slowestSeconds = juce::jmax (slowestSeconds, seconds);
        stemLog ("segment " + juce::String (finishedRuns) + "/" + juce::String (totalRuns) + ": "
                 + juce::String (seconds, 2) + " s");
    }
};

// ── Waveform overlap-add inference ──────────────────────────────────────

std::vector<float> makeHannWindow (int size)
{
    std::vector<float> w ((size_t) size);
    const double twoPi = 2.0 * juce::MathConstants<double>::pi;
    for (int i = 0; i < size; ++i)
        w[(size_t) i] = 0.5f * (1.0f - (float) std::cos (twoPi * (double) i / (double) size));
    return w;
}

bool runWaveformChunked (StemModelRunner& runner,
                         const juce::AudioBuffer<float>& sourceAudio,
                         const StemModelCatalogEntry& catalog,
                         const StemSelection& selection,
                         std::vector<juce::AudioBuffer<float>>& stemBuffers,
                         std::atomic<bool>& shouldCancel,
                         juce::Thread& thread,
                         std::atomic<float>& progress,
                         StemRunMonitor& monitor,
                         juce::String& errorMessage)
{
    const int originalLen = sourceAudio.getNumSamples();
    const int chunkSize = catalog.chunkSize;
    const int hopSize = juce::jmax (1, (int) ((float) chunkSize * (1.0f - catalog.overlapRatio)));
    const auto hannWindow = makeHannWindow (chunkSize);
    const int numModelStems = catalog.getNumOutputs();

    // Pad audio so that every sample is covered by at least one full chunk.
    // Add chunkSize - hopSize padding at both start and end, then round up to hop alignment.
    const int border = chunkSize - hopSize;
    const int paddedLen = originalLen + 2 * border;
    const int totalChunks = juce::jmax (1, (paddedLen - chunkSize) / hopSize + 1);
    const int fullLen = (totalChunks - 1) * hopSize + chunkSize;

    juce::AudioBuffer<float> paddedAudio (2, fullLen);
    paddedAudio.clear();
    for (int ch = 0; ch < 2; ++ch)
    {
        const int srcCh = juce::jmin (ch, sourceAudio.getNumChannels() - 1);
        paddedAudio.copyFrom (ch, border, sourceAudio, srcCh, 0, originalLen);
    }

    // Preallocate input buffer for the model: [1, 2, chunkSize]
    std::vector<float> inputBuffer ((size_t) (2 * chunkSize));
    const std::vector<int64_t> inputShape = { 1, 2, (int64_t) chunkSize };

    // Only selected stems are accumulated: a 53-stem model would otherwise need several GB
    // for a song-length sample.
    std::vector<juce::AudioBuffer<float>> accumBuffers;
    accumBuffers.reserve (selection.size());
    for (size_t s = 0; s < selection.size(); ++s)
    {
        accumBuffers.emplace_back (2, fullLen);
        accumBuffers.back().clear();
    }
    std::vector<float> weightAccum ((size_t) fullLen, 0.0f);
    monitor.totalRuns = totalChunks;

    for (int chunkIdx = 0; chunkIdx < totalChunks; ++chunkIdx)
    {
        if (thread.threadShouldExit() || shouldCancel.load (std::memory_order_acquire))
            return false;

        const int chunkStart = chunkIdx * hopSize;

        // Fill input tensor: [1, 2, chunkSize] — channel-first layout
        for (int ch = 0; ch < 2; ++ch)
        {
            const float* src = paddedAudio.getReadPointer (ch, chunkStart);
            float* dst = inputBuffer.data() + (size_t) (ch * chunkSize);
            std::copy (src, src + chunkSize, dst);
        }

        const double runStart = juce::Time::getMillisecondCounterHiRes();
        const float* outputData = nullptr;
        std::vector<int64_t> shape;
        runner.run (inputBuffer.data(), inputBuffer.size(), inputShape, outputData, shape);

        // Expected output shape: [1, numStems, 2, chunkSize]
        if (shape.size() != 4 || shape[0] != 1 || shape[2] != 2 || shape[3] != (int64_t) chunkSize)
        {
            errorMessage = "Unexpected model output shape (expected [1, stems, 2, " + juce::String (chunkSize) + "])";
            return false;
        }

        if (shape[1] != (int64_t) numModelStems)
        {
            errorMessage = "Stem model output count did not match catalog";
            return false;
        }

        const size_t stemStride = (size_t) (2 * chunkSize);
        monitor.check (outputData, (size_t) numModelStems * stemStride, inputBuffer.data(), inputBuffer.size());
        monitor.finished ((juce::Time::getMillisecondCounterHiRes() - runStart) / 1000.0);

        // Apply Hann window and accumulate
        // Output layout: [stem, channel, sample]
        for (size_t s = 0; s < selection.size(); ++s)
        {
            for (int ch = 0; ch < 2; ++ch)
            {
                const float* src = outputData + (size_t) selection[s] * stemStride + (size_t) (ch * chunkSize);
                float* dst = accumBuffers[s].getWritePointer (ch, chunkStart);
                for (int i = 0; i < chunkSize; ++i)
                    dst[i] += src[i] * hannWindow[(size_t) i];
            }
        }

        // Accumulate window weights
        for (int i = 0; i < chunkSize; ++i)
            weightAccum[(size_t) (chunkStart + i)] += hannWindow[(size_t) i];

        progress.store (0.15f + 0.55f * ((float) (chunkIdx + 1) / (float) totalChunks),
                        std::memory_order_release);
    }

    // Normalize by accumulated window weight
    for (auto& accum : accumBuffers)
    {
        for (int ch = 0; ch < 2; ++ch)
        {
            float* dst = accum.getWritePointer (ch);
            for (int i = 0; i < fullLen; ++i)
            {
                const float w = weightAccum[(size_t) i];
                if (w > 1.0e-8f)
                    dst[i] /= w;
            }
        }
    }

    // Trim padding to recover original length
    stemBuffers.clear();
    stemBuffers.reserve (accumBuffers.size());
    for (const auto& accum : accumBuffers)
    {
        juce::AudioBuffer<float> stem (2, originalLen);
        for (int ch = 0; ch < 2; ++ch)
            stem.copyFrom (ch, 0, accum, ch, border, originalLen);
        stemBuffers.push_back (std::move (stem));
    }

    progress.store (0.7f, std::memory_order_release);
    return true;
}

// Spectral models: the host does the STFT. Mirrors the reference pipelines these models were
// verified against: optionally the mix normalized by its (mono) mean and deviation, demix()-style
// segments, outputs scaled back by the deviation.
//   spectral:     [1, 4, bins, frames] planes (L re, L im, R re, R im) in,
//                 [1, stems * 4, bins, frames] stem spectra out (same planes per stem)
//   spectralMask: [1, frames, bins * 4] (per frame and bin: L re, L im, R re, R im) in,
//                 [1, stems, frames, maskBins, 2 channels, 2 (re, im)] masks out, multiplied onto a
//                 maskNFft STFT of the mix
bool runSpectralSegmented (StemModelRunner& runner,
                           const juce::AudioBuffer<float>& sourceAudio,
                           const StemModelCatalogEntry& catalog,
                           const StemSelection& selection,
                           std::vector<juce::AudioBuffer<float>>& stemBuffers,
                           std::atomic<bool>& shouldCancel,
                           juce::Thread& thread,
                           std::atomic<float>& progress,
                           StemRunMonitor& monitor,
                           juce::String& errorMessage)
{
    const auto& params = catalog.spectral;
    const bool masked = catalog.runtimeKind == StemRuntimeKind::spectralMask;
    const int segmentSamples = params.segmentSamples;
    const int signalSamples = getStemSpectralSignalSamples (params);
    const int numStems = catalog.getNumOutputs();

    StemStft stft (params.nFft, params.hopSize, params.hannWindow, params.normalized, signalSamples);
    std::unique_ptr<StemStft> maskStft;
    if (masked)
        maskStft = std::make_unique<StemStft> (params.maskNFft, params.hopSize, params.hannWindow,
                                               params.normalized, signalSamples);

    const int bins = stft.getNumBins();
    const int frames = stft.getNumFrames();
    const size_t plane = stft.getPlaneSize();

    // Mean and sample deviation of the mono mix, in double.
    const int numSamples = sourceAudio.getNumSamples();
    double mean = 0.0, deviation = 1.0;
    if (params.normalizeInput)
    {
        double sum = 0.0, sumSq = 0.0;
        for (int i = 0; i < numSamples; ++i)
        {
            const double mono = 0.5 * ((double) sourceAudio.getSample (0, i) + (double) sourceAudio.getSample (1, i));
            sum += mono;
            sumSq += mono * mono;
        }
        mean = sum / juce::jmax (1, numSamples);
        const double variance = numSamples > 1 ? (sumSq - (double) numSamples * mean * mean) / (double) (numSamples - 1) : 0.0;
        deviation = std::sqrt (juce::jmax (0.0, variance)) + 1.0e-8;
    }

    juce::AudioBuffer<float> normalised (2, numSamples);
    for (int ch = 0; ch < 2; ++ch)
    {
        const float* src = sourceAudio.getReadPointer (ch);
        float* dst = normalised.getWritePointer (ch);
        for (int i = 0; i < numSamples; ++i)
            dst[i] = (float) (((double) src[i] - mean) / deviation);
    }

    // Planar STFT of both channels: L re, L im, R re, R im.
    std::vector<float> spectrum (4 * plane);
    std::vector<float> inputBuffer (4 * plane);
    const std::vector<int64_t> inputShape = masked ? std::vector<int64_t> { 1, (int64_t) frames, (int64_t) bins * 4 }
                                                   : std::vector<int64_t> { 1, 4, (int64_t) bins, (int64_t) frames };

    const int maskBins = masked ? maskStft->getNumBins() : 0;
    const size_t maskPlane = masked ? maskStft->getPlaneSize() : 0;
    std::vector<float> mixMaskSpectrum (4 * maskPlane);
    std::vector<float> stemRe (masked ? maskPlane : 0), stemIm (masked ? maskPlane : 0);

    auto processSegment = [&] (const juce::AudioBuffer<float>& segment,
                               std::vector<juce::AudioBuffer<float>>& outputs,
                               int segmentIndex, int numSegments) -> bool
    {
        if (thread.threadShouldExit() || shouldCancel.load (std::memory_order_acquire))
            return false;

        for (int ch = 0; ch < 2; ++ch)
            stft.forward (segment.getReadPointer (ch), segmentSamples,
                          spectrum.data() + (size_t) (2 * ch) * plane,
                          spectrum.data() + (size_t) (2 * ch + 1) * plane);

        if (masked)
        {
            // [frame][bin][L re, L im, R re, R im]
            for (int t = 0; t < frames; ++t)
                for (int k = 0; k < bins; ++k)
                    for (int c = 0; c < 4; ++c)
                        inputBuffer[((size_t) t * (size_t) bins + (size_t) k) * 4 + (size_t) c]
                            = spectrum[(size_t) c * plane + (size_t) k * (size_t) frames + (size_t) t];
        }
        else
        {
            std::copy (spectrum.begin(), spectrum.end(), inputBuffer.begin());
        }

        monitor.totalRuns = numSegments;
        const double runStart = juce::Time::getMillisecondCounterHiRes();
        const float* outputData = nullptr;
        std::vector<int64_t> shape;
        runner.run (inputBuffer.data(), inputBuffer.size(), inputShape, outputData, shape);

        size_t outputCount = 1;
        for (const auto d : shape)
            outputCount *= (size_t) juce::jmax<int64_t> (0, d);
        monitor.check (outputData, outputCount, inputBuffer.data(), inputBuffer.size());
        monitor.finished ((juce::Time::getMillisecondCounterHiRes() - runStart) / 1000.0);

        if (! masked)
        {
            if (shape.size() != 4 || shape[0] != 1 || shape[1] != (int64_t) (numStems * 4)
                || shape[2] != (int64_t) bins || shape[3] != (int64_t) frames)
            {
                errorMessage = "Unexpected model output shape (expected [1, " + juce::String (numStems * 4) + ", "
                             + juce::String (bins) + ", " + juce::String (frames) + "])";
                return false;
            }

            for (size_t s = 0; s < selection.size(); ++s)
            {
                const float* stem = outputData + (size_t) selection[s] * 4 * plane;
                for (int ch = 0; ch < 2; ++ch)
                    stft.inverse (stem + (size_t) (2 * ch) * plane, stem + (size_t) (2 * ch + 1) * plane,
                                  outputs[s].getWritePointer (ch), segmentSamples);
            }
        }
        else
        {
            // [1, stems, frames, maskBins, 2, 2], possibly with the last three axes flattened.
            int64_t perFrame = 1;
            for (size_t d = 3; d < shape.size(); ++d)
                perFrame *= shape[d];
            if (shape.size() < 4 || shape[0] != 1 || shape[1] != (int64_t) numStems || shape[2] != (int64_t) frames
                || perFrame != (int64_t) maskBins * 4)
            {
                errorMessage = "Unexpected model output shape (expected [1, " + juce::String (numStems) + ", "
                             + juce::String (frames) + ", " + juce::String (maskBins) + ", 2, 2])";
                return false;
            }

            for (int ch = 0; ch < 2; ++ch)
                maskStft->forward (segment.getReadPointer (ch), segmentSamples,
                                   mixMaskSpectrum.data() + (size_t) (2 * ch) * maskPlane,
                                   mixMaskSpectrum.data() + (size_t) (2 * ch + 1) * maskPlane);

            for (size_t s = 0; s < selection.size(); ++s)
            {
                const float* mask = outputData + (size_t) selection[s] * (size_t) frames * (size_t) maskBins * 4;
                for (int ch = 0; ch < 2; ++ch)
                {
                    const float* mixRe = mixMaskSpectrum.data() + (size_t) (2 * ch) * maskPlane;
                    const float* mixIm = mixMaskSpectrum.data() + (size_t) (2 * ch + 1) * maskPlane;
                    for (int t = 0; t < frames; ++t)
                        for (int k = 0; k < maskBins; ++k)
                        {
                            const size_t m = (((size_t) t * (size_t) maskBins + (size_t) k) * 2 + (size_t) ch) * 2;
                            const size_t p = (size_t) k * (size_t) frames + (size_t) t;
                            const float mr = mask[m], mi = mask[m + 1];
                            stemRe[p] = mixRe[p] * mr - mixIm[p] * mi;
                            stemIm[p] = mixRe[p] * mi + mixIm[p] * mr;
                        }
                    maskStft->inverse (stemRe.data(), stemIm.data(), outputs[s].getWritePointer (ch), segmentSamples);
                }
            }
        }

        progress.store (0.15f + 0.55f * ((float) (segmentIndex + 1) / (float) numSegments),
                        std::memory_order_release);
        return true;
    };

    if (! runStemSegments (normalised, segmentSamples, params.strideSamples,
                           (int) selection.size(), processSegment, stemBuffers))
        return false;

    if (params.normalizeInput)
        for (auto& stem : stemBuffers)
            stem.applyGain ((float) deviation);

    progress.store (0.7f, std::memory_order_release);
    return true;
}

// Runs the model and returns one buffer per selected output, in selection order.
bool runStemInference (StemModelRunner& runner,
                       const juce::AudioBuffer<float>& sourceAudio,
                       const StemModelCatalogEntry& catalog,
                       const StemSelection& selection,
                       std::vector<juce::AudioBuffer<float>>& stemBuffers,
                       std::atomic<bool>& shouldCancel,
                       juce::Thread& thread,
                       std::atomic<float>& progress,
                       StemRunMonitor& monitor,
                       juce::String& errorMessage)
{
    switch (catalog.runtimeKind)
    {
        case StemRuntimeKind::waveform:
            return runWaveformChunked (runner, sourceAudio, catalog, selection, stemBuffers,
                                       shouldCancel, thread, progress, monitor, errorMessage);
        case StemRuntimeKind::spectral:
        case StemRuntimeKind::spectralMask:
            return runSpectralSegmented (runner, sourceAudio, catalog, selection, stemBuffers,
                                         shouldCancel, thread, progress, monitor, errorMessage);
    }

    errorMessage = "This stem model needs a newer version of INTERSECT";
    return false;
}

#endif // INTERSECT_HAS_ONNX_RUNTIME

juce::String buildCombinedStemName (const StemModelCatalogEntry& catalog, const StemSelection& selection)
{
    juce::StringArray parts;
    for (int index : selection)
        parts.add (sanitisePathComponent (catalog.outputs[(size_t) index].name));

    if (parts.isEmpty())
        return "stem";

    // Long combinations would make unwieldy file names.
    if (parts.size() > 4)
        return "mix-" + juce::String (parts.size()) + "-stems";

    return parts.joinIntoString ("+");
}

} // namespace

juce::String getStemGpuAvailabilityError()
{
    const auto providerName = getAvailableGpuProviderName();
    const auto providerLabel = providerName.isNotEmpty() ? providerName : juce::String ("GPU");

#if ! INTERSECT_HAS_ONNX_RUNTIME
    return providerLabel + " export unavailable. ONNX Runtime is not supported on this platform.";
#else
    try
    {
        juce::String initError;
        if (! ensureOrtApiInitialized (initError))
            return initError;

        (void) getOrtEnv();

        Ort::SessionOptions sessionOptions;
        sessionOptions.SetIntraOpNumThreads (1);
        sessionOptions.SetGraphOptimizationLevel (GraphOptimizationLevel::ORT_ENABLE_ALL);

        juce::String errorMessage;
        if (configureExecutionProvider (sessionOptions, StemComputeDevice::gpu, errorMessage))
            return {};

        if (errorMessage.isEmpty())
            errorMessage = providerLabel + " is not available in the installed runtime bundle.";

        return providerLabel + " export unavailable. INTERSECT could not start the "
             + providerLabel + " runtime on this system. Switch DEVICE to CPU or install the required "
             + providerLabel + " runtime. Details: " + errorMessage;
    }
    catch (const std::exception& e)
    {
        return providerLabel + " export unavailable: " + e.what();
    }
#endif
}

StemSeparationJob::StemSeparationJob()
    : juce::Thread ("StemSeparation")
{
}

StemSeparationJob::~StemSeparationJob()
{
    shouldCancel.store (true, std::memory_order_release);
    stopThread (10000);
}

bool StemSeparationJob::start (const juce::AudioBuffer<float>& sourceAudio,
                               double sampleRate,
                               int sampleId,
                               const juce::String& sourceName,
                               const StemModelCatalogEntry& catalogEntry,
                               const StemSelection& stemSelection,
                               StemExportMode exportMode,
                               StemComputeDevice computeDevice,
                               const juce::File& modelPath,
                               const juce::File& outputDir)
{
    if (isThreadRunning())
        return false;

    audioBuffer.makeCopyOf (sourceAudio);
    jobSampleRate = sampleRate;
    sourceSampleId.store (sampleId, std::memory_order_release);
    jobSourceName = sourceName;
    jobCatalogEntry = catalogEntry;
    jobStemSelection = normaliseStemSelection (stemSelection, catalogEntry.getNumOutputs());
    jobExportMode = exportMode;
    jobComputeDevice = computeDevice;
    jobModelPath = modelPath;
    jobOutputDir = outputDir;

    shouldCancel.store (false, std::memory_order_release);
    progress.store (0.0f, std::memory_order_release);

    {
        const juce::ScopedLock sl (resultLock);
        result = {};
    }

    state.store (StemJobState::preparing, std::memory_order_release);
   #if JUCE_MAC
    // Background QoS keeps a thread on the efficiency cores of Apple silicon, and ONNX Runtime's worker
    // threads inherit it from the thread that creates the session: separations ran many times slower
    // than they should. Utility is Apple's class for long work with a progress bar and can use the
    // performance cores; the audio thread (real-time) and the UI (user-interactive) still come first.
    startThread (juce::Thread::Priority::low);
   #else
    startThread (juce::Thread::Priority::background);
   #endif
    return true;
}

StemJobResult StemSeparationJob::consumeResult()
{
    const juce::ScopedLock sl (resultLock);
    StemJobResult r = std::move (result);
    result = {};
    state.store (StemJobState::idle, std::memory_order_release);
    progress.store (0.0f, std::memory_order_release);
    sourceSampleId.store (-1, std::memory_order_release);
    return r;
}

void StemSeparationJob::cancel()
{
    shouldCancel.store (true, std::memory_order_release);
    signalThreadShouldExit();
}

void StemSeparationJob::run()
{
    StemJobResult localResult;

    if (threadShouldExit() || shouldCancel.load (std::memory_order_acquire))
    {
        state.store (StemJobState::cancelled, std::memory_order_release);
        return;
    }

    if (! jobModelPath.existsAsFile())
    {
        localResult.errorMessage = "Selected stem model is not installed";
        const juce::ScopedLock sl (resultLock);
        result = std::move (localResult);
        state.store (StemJobState::failed, std::memory_order_release);
        return;
    }

#if ! INTERSECT_HAS_ONNX_RUNTIME
    localResult.errorMessage = "ONNX Runtime is not supported on this platform";
    {
        const juce::ScopedLock sl (resultLock);
        result = std::move (localResult);
    }
    state.store (StemJobState::failed, std::memory_order_release);
    return;
#else
    StemJobState finalState = StemJobState::failed;

    StemRunMonitor monitor;
    monitor.gpu = jobComputeDevice == StemComputeDevice::gpu;
    const auto providerName = monitor.gpu ? getAvailableGpuProviderName() : juce::String ("CPU");
    const auto gpuInfo = monitor.gpu ? queryStemGpuInfo() : StemGpuInfo {};

    // On a Mac, GPU runs a model's native Core ML version when it's installed: ONNX Runtime's CoreML provider
    // splits these models into hundreds of small pieces.
    const auto coreMlPackage = monitor.gpu && usesNativeCoreMl()
                                   ? findInstalledCoreMlPackage (jobCatalogEntry, jobModelPath.getParentDirectory())
                                   : juce::File();
    const bool nativeCoreMl = coreMlPackage != juce::File();
    const juce::String deviceLabel = ! monitor.gpu ? juce::String ("CPU")
                                   : nativeCoreMl  ? "GPU (Core ML, " + coreMlPackage.getFileName() + ")"
                                                   : "GPU (" + providerName + ")";

    // Short block appended to the copied error text, so one paste tells us what ran where.
    const auto describeJob = [&]
    {
        juce::StringArray lines;
        lines.add ("INTERSECT " + juce::String (JucePlugin_VersionString) + " on " + juce::SystemStats::getOperatingSystemName()
                   + ", ONNX Runtime " + ortVersionString() + ", device " + deviceLabel);
        if (gpuInfo.valid)
            lines.add (gpuInfo.describe());
        lines.add ("Model: " + jobCatalogEntry.menuLabel + " (" + jobModelPath.getFileName() + ")");
        if (monitor.totalRuns > 0)
            lines.add ("Stopped at segment " + juce::String (monitor.finishedRuns + 1) + " of " + juce::String (monitor.totalRuns)
                       + (monitor.finishedRuns > 0 ? "; slowest finished segment " + juce::String (monitor.slowestSeconds, 2) + " s"
                                                   : juce::String()));
        lines.add ("Log: " + getStemLogFile().getFullPathName());
        return lines.joinIntoString ("\n");
    };

    if (! jobCatalogEntry.isValid() || jobStemSelection.empty())
    {
        localResult.errorMessage = jobCatalogEntry.isValid() ? "Select at least one stem" : "Unknown stem model";
        const juce::ScopedLock sl (resultLock);
        result = std::move (localResult);
        state.store (StemJobState::failed, std::memory_order_release);
        return;
    }

    try
    {
        const ScopedSleepBlocker keepAwake;

        juce::String initError;
        if (! nativeCoreMl && ! ensureOrtApiInitialized (initError))
            throw std::runtime_error (initError.toStdString());

        const double modelRate = jobCatalogEntry.sampleRate;
        juce::AudioBuffer<float> inferenceAudio = resampleStereoBuffer (audioBuffer, jobSampleRate, modelRate);
        if (inferenceAudio.getNumChannels() < 2)
        {
            juce::AudioBuffer<float> stereo (2, inferenceAudio.getNumSamples());
            stereo.copyFrom (0, 0, inferenceAudio, 0, 0, inferenceAudio.getNumSamples());
            stereo.copyFrom (1, 0, inferenceAudio, 0, 0, inferenceAudio.getNumSamples());
            inferenceAudio = std::move (stereo);
        }

        progress.store (0.1f, std::memory_order_release);
        state.store (StemJobState::separating, std::memory_order_release);

        stemLog ("---- " + jobCatalogEntry.menuLabel + " (" + jobModelPath.getFileName() + ") on "
                 + deviceLabel + ", ONNX Runtime "
                 + ortVersionString() + ", INTERSECT " + juce::String (JucePlugin_VersionString) + ", "
                 + juce::SystemStats::getOperatingSystemName() + ", "
                 + juce::String (inferenceAudio.getNumSamples() / juce::jmax (1.0, modelRate), 1) + " s of audio");
        if (gpuInfo.valid)
            stemLog (gpuInfo.describe());

        const auto makeSessionOptions = []
        {
            Ort::SessionOptions options;
           #if JUCE_WINDOWS
            options.SetIntraOpNumThreads (juce::jlimit (1, 4, juce::SystemStats::getNumCpus()));
            options.SetExecutionMode (ExecutionMode::ORT_SEQUENTIAL);
            options.DisableMemPattern();
            options.DisableCpuMemArena();
            options.SetGraphOptimizationLevel (GraphOptimizationLevel::ORT_ENABLE_BASIC);
           #else
            options.SetIntraOpNumThreads (juce::jmax (1, juce::SystemStats::getNumCpus() - 1));
            options.SetGraphOptimizationLevel (GraphOptimizationLevel::ORT_ENABLE_ALL);
           #endif
            return options;
        };

       #if JUCE_WINDOWS
        const std::wstring modelPathStr = jobModelPath.getFullPathName().toWideCharPointer();
       #else
        const std::string modelPathStr = jobModelPath.getFullPathName().toStdString();
       #endif

        std::vector<juce::AudioBuffer<float>> stemBuffers;
        juce::String inferenceError;

        // Opens a session with the given options and runs the model. Returns false with
        // inferenceError set on a model-level failure; ORT failures (load or run) throw.
        const auto openAndRun = [&] (Ort::SessionOptions& options)
        {
            stemBuffers.clear();
            inferenceError.clear();
            const double loadStart = juce::Time::getMillisecondCounterHiRes();
            Ort::Session session (getOrtEnv(), modelPathStr.c_str(), options);
            stemLog ("model ready in " + juce::String ((juce::Time::getMillisecondCounterHiRes() - loadStart) / 1000.0, 1) + " s");
            if (jobComputeDevice == StemComputeDevice::gpu)
                requireModelOnAmdGpu (session);
            OrtStemRunner runner (session);
            return runStemInference (runner, inferenceAudio, jobCatalogEntry, jobStemSelection, stemBuffers,
                                     shouldCancel, *this, progress, monitor, inferenceError);
        };

        // Compiles the Core ML package on first use (cached), then runs it. Failures throw.
        const auto runCoreMl = [&]
        {
            stemBuffers.clear();
            inferenceError.clear();
            const double loadStart = juce::Time::getMillisecondCounterHiRes();
            juce::String coreMlError;
            auto runner = createCoreMlStemRunner (coreMlPackage, getCoreMlCacheRoot(), coreMlError);
            if (runner == nullptr)
                throw std::runtime_error (coreMlError.toStdString());
            stemLog ("Core ML model ready in " + juce::String ((juce::Time::getMillisecondCounterHiRes() - loadStart) / 1000.0, 1) + " s");
            return runStemInference (*runner, inferenceAudio, jobCatalogEntry, jobStemSelection, stemBuffers,
                                     shouldCancel, *this, progress, monitor, inferenceError);
        };

        const auto isCancelled = [this]
        {
            return threadShouldExit() || shouldCancel.load (std::memory_order_acquire);
        };

        // Only the ONNX Runtime path touches its API (the Core ML path never loads it).
        std::optional<Ort::SessionOptions> sessionOptions;
        if (! nativeCoreMl)
        {
            sessionOptions.emplace (makeSessionOptions());
            juce::String providerError;
            if (! configureExecutionProvider (*sessionOptions, jobComputeDevice, providerError))
                throw std::runtime_error (describeGpuUnavailable (providerError).toStdString());
        }

        bool inferenceOk = false;
        if (jobComputeDevice == StemComputeDevice::gpu)
        {
            // A GPU provider can refuse a model or run out of GPU memory. Never switch to the CPU on
            // the user's behalf (a CPU run can starve the DAW's audio thread): stop and say why.
            try
            {
                inferenceOk = nativeCoreMl ? runCoreMl() : openAndRun (*sessionOptions);
            }
            catch (const std::exception& e)
            {
                if (isCancelled())
                {
                    state.store (StemJobState::cancelled, std::memory_order_release);
                    return;
                }

                throw std::runtime_error (describeGpuFailure (jobCatalogEntry.menuLabel, e.what()).toStdString());
            }
        }
        else
        {
            inferenceOk = openAndRun (*sessionOptions);
        }

        if (! inferenceOk)
        {
            if (isCancelled())
            {
                state.store (StemJobState::cancelled, std::memory_order_release);
                return;
            }

            throw std::runtime_error (inferenceError.toStdString());
        }

        if (stemBuffers.size() != jobStemSelection.size())
            throw std::runtime_error ("Stem model output count did not match selection");

        state.store (StemJobState::writing, std::memory_order_release);

        juce::String writeError;
        if (jobExportMode != StemExportMode::combine)   // Separate and Group: one file per stem
        {
            for (size_t i = 0; i < stemBuffers.size(); ++i)
            {
                if (threadShouldExit() || shouldCancel.load (std::memory_order_acquire))
                {
                    state.store (StemJobState::cancelled, std::memory_order_release);
                    return;
                }

                const auto& output = jobCatalogEntry.outputs[(size_t) jobStemSelection[i]];
                auto resampledStem = resampleStereoBuffer (stemBuffers[i], modelRate, jobSampleRate);
                auto stemFile = jobOutputDir.getChildFile (jobSourceName + "_" + sanitisePathComponent (output.name) + ".wav");

                if (! writeWaveFile (stemFile, resampledStem, jobSampleRate, writeError))
                    throw std::runtime_error (writeError.toStdString());

                localResult.stemFiles.push_back (stemFile);
                localResult.stemNames.push_back (output.name);
                progress.store (0.7f + (0.3f * (float) (i + 1) / (float) stemBuffers.size()),
                                std::memory_order_release);
            }
        }
        else
        {
            juce::AudioBuffer<float> combinedStem (2, inferenceAudio.getNumSamples());
            combinedStem.clear();

            for (size_t i = 0; i < stemBuffers.size(); ++i)
            {
                if (threadShouldExit() || shouldCancel.load (std::memory_order_acquire))
                {
                    state.store (StemJobState::cancelled, std::memory_order_release);
                    return;
                }

                for (int ch = 0; ch < 2; ++ch)
                    combinedStem.addFrom (ch, 0, stemBuffers[i], ch, 0, combinedStem.getNumSamples());

                progress.store (0.7f + (0.15f * (float) (i + 1) / (float) stemBuffers.size()),
                                std::memory_order_release);
            }

            auto resampledCombinedStem = resampleStereoBuffer (combinedStem, modelRate, jobSampleRate);
            const auto stemName = buildCombinedStemName (jobCatalogEntry, jobStemSelection);
            auto stemFile = jobOutputDir.getChildFile (jobSourceName + "_" + stemName + ".wav");

            if (! writeWaveFile (stemFile, resampledCombinedStem, jobSampleRate, writeError))
                throw std::runtime_error (writeError.toStdString());

            localResult.stemFiles.push_back (stemFile);
            // A single selected output keeps its name; a real mix has no single instrument.
            localResult.stemNames.push_back (jobStemSelection.size() == 1
                                                 ? jobCatalogEntry.outputs[(size_t) jobStemSelection.front()].name
                                                 : stemName);
            progress.store (1.0f, std::memory_order_release);
        }

        finalState = StemJobState::completed;
        stemLog ("done: " + juce::String (monitor.finishedRuns) + " segments, slowest "
                 + juce::String (monitor.slowestSeconds, 2) + " s");
    }
    catch (const std::exception& e)
    {
        localResult.errorMessage = juce::String (e.what());
        localResult.diagnostics = describeJob();
        finalState = StemJobState::failed;
        stemLog ("FAILED: " + localResult.errorMessage);
    }
    catch (...)
    {
        localResult.errorMessage = "Stem separation failed unexpectedly";
        localResult.diagnostics = describeJob();
        finalState = StemJobState::failed;
        stemLog ("FAILED: unexpected exception");
    }

    {
        const juce::ScopedLock sl (resultLock);
        result = std::move (localResult);
    }
    state.store (finalState, std::memory_order_release);
#endif
}
