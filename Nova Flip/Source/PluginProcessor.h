#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "FlipCore.h"
#include "MelodySynth.h"
#include "NovaLicenseGate.h"
#include <atomic>
#include <array>

class NovaFlipProcessor : public juce::AudioProcessor, private juce::AsyncUpdater
{
public:
    NovaFlipProcessor();
    ~NovaFlipProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Nova Flip"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    juce::AudioProcessorValueTreeState apvts;
    NovaLicenseGate licenseGate { *this, "nova-flip", "Nova Flip" };

    static constexpr int kVars = 4;
    static constexpr double kMaxSeconds = 60.0;

    // ── message-thread actions ──
    void loadFile (const juce::File&);
    void loadBytes (const juce::String& name, const juce::MemoryBlock& data);
    void erase();
    void reanalyse();                        // a "Read / Clean up" setting moved (fast: no model run)
    void writeParts();                       // fresh variations for every part that's switched on
    void redoRest();                         // new variations, keeping the notes you clicked to keep
    void selectVariation (int part, int v);
    void toggleLock (int part, int noteIndex);
    void setTab (int t) { tab = juce::jlimit (0, 1, t); publish(); bump(); }
    void setPreview (bool on) { if (! on) cutNow.store (true); preview.store (on); bump(); }
    bool isPreviewing() const noexcept { return preview.load(); }
    bool isPartOn (int kind) const;

    // ── MIDI for dragging ──
    juce::MemoryBlock midiFor (int what) const;     // -1 = the sample's notes, 0..5 = a part, 99 = everything
    juce::String midiName (int what) const;
    int notesIn (int what) const;
    bool hasSample() const noexcept { return sample22k.getNumSamples() > 0; }
    bool partsWritten() const noexcept { return written; }

    juce::String getStateJson() const;
    juce::String getFrameJson() const;
    int getStateVersion() const noexcept { return version.load(); }
    void bump() { ++version; }

private:
    void handleAsyncUpdate() override;
    void startAnalysis();
    void publish();
    flip::CleanParams cleanParams() const;
    flip::PartParams partParams (int kind, juce::uint32 seed) const;
    float p (const char* id) const { return apvts.getRawParameterValue (id)->load(); }
    bool ensureModel (juce::String& err);
    void rebuildPlaySample();

    // sample (mono, 22.05 kHz: what the model reads and what the project saves)
    juce::AudioBuffer<float> sample22k;
    juce::String fileName;
    double seconds = 0;

    flip::Model model;
    flip::Posteriors post;
    bool havePost = false, keepPartsOnNextAnalysis = false;
    flip::Analysis analysis;
    std::atomic<bool> analysing { false };
    juce::String status;
    std::atomic<bool> jobRunning { false };
    flip::Posteriors jobPost;
    juce::String jobError;
    bool jobOk = false;

    struct PartState { std::array<std::vector<flip::MNote>, kVars> vars; int sel = 0; };
    std::array<PartState, flip::kNumPartKinds> parts;
    bool written = false;
    int tab = 0;
    juce::uint32 seedBase = 1;
    std::atomic<int> version { 1 };

    // ── playback ──
    struct Voice { std::vector<flip::MNote> notes; };
    struct PlayList
    {
        std::shared_ptr<const juce::AudioBuffer<float>> sample;   // at the host rate, stereo-duplicated mono
        double bpm = 120, length = 16;
        std::array<std::vector<flip::MNote>, 3> lanes;           // 0 melodic, 1 sub bass, 2 808
    };
    juce::SpinLock playLock;
    std::shared_ptr<const PlayList> playList;
    std::shared_ptr<const juce::AudioBuffer<float>> playSample;
    std::atomic<bool> preview { false };
    std::atomic<bool> cutNow { false };      // stop / erase: silence the built-in sounds at once
    std::atomic<double> playBeat { -1.0 };
    std::atomic<bool> hostPlayingFlag { false };
    double sr = 44100, previewBeat = 0, lastHostBeat = -1;
    bool wasPlaying = false;
    std::array<NovaMelody::MelodySynth, 3> synths;
    std::vector<std::pair<int, double>> active[3];
    juce::AudioBuffer<float> synthBuf;

    JUCE_DECLARE_WEAK_REFERENCEABLE (NovaFlipProcessor)
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NovaFlipProcessor)
};
