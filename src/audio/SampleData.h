#pragma once
#include "Mp3Reading.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "StemSeparation.h"
#include <atomic>
#include <array>
#include <memory>
#include <vector>

#if defined(__cpp_lib_atomic_shared_ptr) && __cpp_lib_atomic_shared_ptr >= 201711L
#define INTERSECT_HAS_STD_ATOMIC_SHARED_PTR 1
#else
#define INTERSECT_HAS_STD_ATOMIC_SHARED_PTR 0
#endif

class SampleData
{
public:
    static constexpr int kMaxSessionSamples = 64;

    struct PeakMipmap
    {
        int samplesPerPeak = 0;
        std::vector<float> maxPeaks;
        std::vector<float> minPeaks;
    };

    static constexpr int kNumMipmapLevels = 3;

    /** A file to load into the kit. */
    struct Source
    {
        juce::File file;
        int sampleId = 0;
        bool importSlices = false;   // REX2: create the slices stored in the file (freshly loaded files only)
        Mp3Reading mp3Reading = Mp3Reading::exact;
    };

    struct SessionSample
    {
        // A session sample whose file couldn't be loaded stays in the kit as a silent
        // placeholder (same id, path, params and slices) until the user relinks it.
        enum class Availability { loaded, missing, unreadable };

        int sampleId = 0;
        juce::String fileName;
        juce::String filePath;
        Availability availability = Availability::loaded;
        int startFrame = 0;
        int numFrames = 0;
        int sourceNumFrames = 0;
        double sourceSampleRate = 0.0;
        StemMetadata stemMeta;

        // REX2 loops only: musical position of each rendered slice, so the original
        // groove survives the transient-stretch tails. Re-derived from the file on
        // every decode, never serialized.
        struct BeatAnchor
        {
            int frame = 0;      // frame offset within this sample
            double beat = 0.0;  // quarter notes from the loop start
        };
        std::vector<BeatAnchor> beatAnchors;
        float anchorTempoBpm = 0.0f;

        Mp3Reading mp3Reading = Mp3Reading::exact;   // saved with MP3s, and kept when the file is relinked

        bool isPlaceholder() const { return availability != Availability::loaded; }

        /** This sample's file for a reload, with its path exactly as saved: a missing sample from another
            system (one below C: on Linux, say) isn't a path here, and juce::File would put it below the
            current folder. Allocates nothing. */
        Source source() const { return { juce::File::createFileWithoutCheckingPath (filePath), sampleId, false, mp3Reading }; }
    };

    struct DecodedSample
    {
        juce::AudioBuffer<float> buffer;  // always stereo
        std::array<PeakMipmap, kNumMipmapLevels> peakMipmaps;
        juce::String fileName;
        juce::String filePath;
        int decodedNumFrames = 0;
        double decodedSampleRate = 0.0;
        int sourceNumFrames = 0;
        double sourceSampleRate = 0.0;
        std::vector<SessionSample> sessionSamples;

        // Populated only for REX2 files loaded with `Source::importSlices` (freshly loaded
        // files): the slice boundaries embedded in the REX2 metadata, as absolute frame
        // offsets into `buffer`. Reloads of existing session samples (append, reorder, undo,
        // state restore) keep their slices and import none.
        struct ImportedSlice
        {
            int sampleId = 0;
            int startSample = 0;
            int endSample   = 0;
        };
        std::vector<ImportedSlice> importedSlices;
        std::vector<Source> loadedFrom;   // what this was decoded from, so a sample-rate retry loads the same

        bool hasPlaceholders() const;
        std::vector<Source> sources() const;   // every session sample's source(), to reload the kit
    };

    using SnapshotPtr = std::shared_ptr<const DecodedSample>;

    SampleData();

    // Files that don't exist or can't be decoded become silent placeholders of equal length
    // (see SessionSample::Availability); returns nullptr only when `sources` is empty.
    static std::unique_ptr<DecodedSample> decode (const std::vector<Source>& sources, double projectSampleRate);
    static std::unique_ptr<DecodedSample> rebuildWithSessionSamples (const DecodedSample& source,
                                                                     const std::vector<SessionSample>& sessionSamples);

    // Audio thread. Makes `sample` the active sample and returns the one it replaces. Nothing is
    // allocated or freed here as long as the caller makes the shared_ptr elsewhere (a decode
    // worker) and hands the returned one to the message thread instead of dropping it.
    [[nodiscard]] SnapshotPtr applyDecodedSample (SnapshotPtr sample);

    // Unloads the sample and returns it, for the caller to free off the audio thread.
    [[nodiscard]] SnapshotPtr clear();

    // Audio thread: the active sample, to check a prepared edit still applies to it.
    const DecodedSample* getActive() const noexcept { return activeDecoded.get(); }

    // Audio thread: a reference to the active sample without the snapshot's lock (a save copy).
    SnapshotPtr getActiveSample() const noexcept { return activeDecoded; }

    // Thread-safe snapshot for UI access.
    SnapshotPtr getSnapshot() const;

    // Audio-thread access — reads from the active decoded sample using linear interpolation.
    float getInterpolatedSample (double pos, int channel) const;
    float getSampleAtFrame (int frame, int channel) const;
    static float interpolateCubic (float y0, float y1, float y2, float y3, float frac);

    int getNumFrames() const { return numFrames.load (std::memory_order_acquire); }
    bool isLoaded() const { return loaded.load (std::memory_order_acquire); }
    double getDecodedSampleRate() const { return decodedSampleRate.load (std::memory_order_acquire); }
    int getSourceNumFrames() const { return sourceNumFrames.load (std::memory_order_acquire); }
    double getSourceSampleRate() const { return sourceSampleRate.load (std::memory_order_acquire); }
    int getNumSessionSamples() const;
    const SessionSample* findSessionSampleById (int sampleId) const;

    // REX2 slices to create for the active sample (empty unless a fresh REX2 load).
    // Audio-thread only, like getSessionSamples().
    const std::vector<DecodedSample::ImportedSlice>& getImportedSlices() const;

    // Audio-thread only — returns the buffer from the active decoded sample.
    const juce::AudioBuffer<float>& getBuffer() const;

    // Audio-thread only — returns mipmaps from the active decoded sample.
    const std::array<PeakMipmap, kNumMipmapLevels>& getMipmaps() const;

    const std::vector<SessionSample>& getSessionSamples() const;

private:
    // Audio-thread-only strong reference to the current sample.
    // Written only on the audio thread (in applyDecodedSample / clear).
    std::shared_ptr<const DecodedSample> activeDecoded;

    // Atomic snapshot for thread-safe UI access (same object as activeDecoded).
#if INTERSECT_HAS_STD_ATOMIC_SHARED_PTR
    std::atomic<std::shared_ptr<const DecodedSample>> snapshot;
#else
    std::shared_ptr<const DecodedSample> snapshot;
#endif

    // Atomic metadata for cross-thread queries.
    std::atomic<int> numFrames { 0 };
    std::atomic<bool> loaded { false };
    std::atomic<double> decodedSampleRate { 0.0 };
    std::atomic<int> sourceNumFrames { 0 };
    std::atomic<double> sourceSampleRate { 0.0 };

};
