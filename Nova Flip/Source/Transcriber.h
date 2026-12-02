#pragma once
// Nova Flip transcription engine: Spotify's Basic Pitch model (Apache 2.0, see
// Resources/ThirdParty/basic-pitch-LICENSE.txt) run through Core ML on macOS, plus a C++ port
// of Basic Pitch's note building (note_creation.py: output_to_notes_polyphonic).
//
// Audio in (any rate, mono) -> 22.05 kHz -> 2 s windows (43844 samples, 30 frames overlap)
// -> per-frame note / onset activations (88 keys, A0..C8, 86.13 frames/s) -> note events.

#include <juce_core/juce_core.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include <vector>
#include <memory>

namespace flip
{
    constexpr double kModelRate   = 22050.0;
    constexpr int    kHop         = 256;                          // FFT hop
    constexpr int    kWindow      = 43844;                        // 2 s - 256
    constexpr int    kFramesPerWin= 172;
    constexpr int    kOverlapFr   = 30;
    constexpr int    kOverlapLen  = kOverlapFr * kHop;            // 7680
    constexpr int    kWinHop      = kWindow - kOverlapLen;        // 36164
    constexpr int    kKeys        = 88;
    constexpr int    kMidiOffset  = 21;

    struct Posteriors
    {
        int frames = 0;
        std::vector<float> note, onset;        // frames x 88
    };

    struct NoteEvent { double start = 0, end = 0; int pitch = 60; float amplitude = 0; };

    struct NoteSettings
    {
        float onsetThreshold = 0.5f;           // Basic Pitch defaults
        float frameThreshold = 0.3f;
        float minNoteMs      = 127.7f;
        float minHz = 0, maxHz = 0;            // 0 = no limit
        bool  inferOnsets  = true;
        bool  melodiaTrick = true;
        int   energyTol    = 11;
    };

    // Runs the model. Thread-safe to call from one background thread at a time.
    class Model
    {
    public:
        Model();
        ~Model();
        bool load (const juce::File& compiledModelDir, juce::String& error);   // the .mlmodelc folder
        bool isLoaded() const noexcept;
        // mono audio already at 22.05 kHz
        bool run (const float* mono22k, int numSamples, Posteriors& out, juce::String& error,
                  std::function<bool (float)> progress = {}) const;
    private:
        struct Impl;
        std::unique_ptr<Impl> impl;
    };

    std::vector<float> resampleTo22k (const juce::AudioBuffer<float>& audio, double sourceRate);   // mixes to mono
    std::vector<NoteEvent> toNotes (const Posteriors& p, const NoteSettings& s);
    double frameToSeconds (int frame) noexcept;
}
