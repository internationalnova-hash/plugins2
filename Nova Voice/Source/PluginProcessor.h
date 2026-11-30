#pragma once

#include <array>
#include <atomic>
#include <vector>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "NovaLicenseGate.h"

class NovaVoiceAudioProcessor : public juce::AudioProcessor
{
public:
    // Nova license: one-time key for this plugin, or Nova All Access
    NovaLicenseGate licenseGate { *this, "nova-voice", "Nova Voice" };

    static constexpr int spectrumBins = 96;

    NovaVoiceAudioProcessor();
    ~NovaVoiceAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

   #ifndef JucePlugin_PreferredChannelConfigurations
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
   #endif

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    const juce::String getName() const override;
    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;

    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int index, const juce::String& newName) override;

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;

    std::atomic<float> outputPeakLevel { 0.0f };

    const std::array<std::atomic<float>, spectrumBins>& getInputSpectrum() const noexcept { return inputSpectrum; }
    const std::array<std::atomic<float>, spectrumBins>& getProblemSpectrum() const noexcept { return problemSpectrum; }
    const std::array<std::atomic<float>, spectrumBins>& getReductionSpectrum() const noexcept { return reductionSpectrum; }

private:
    static constexpr int fftOrder = 11;
    static constexpr int fftSize = 1 << fftOrder;

    using IIRFilter = juce::dsp::IIR::Filter<float>;

    juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    void pushNextSampleIntoAnalyzer (float sample) noexcept;
    void refreshAnalyzerData();
    void updateFormantFilters (float formSigned, float formRange);
    void resetVoiceState();

    juce::dsp::FFT fft { fftOrder };
    juce::dsp::WindowingFunction<float> window { fftSize, juce::dsp::WindowingFunction<float>::hann };
    std::array<float, fftSize> analyzerFifo {};
    std::array<float, fftSize * 2> fftData {};
    int analyzerFifoIndex { 0 };
    bool nextFFTBlockReady { false };
    std::atomic<float> displayDepth { 0.0f };   // how hard the voice is being reshaped (for the meter)

    juce::AudioBuffer<float> dryBuffer;
    double currentSampleRate { 44100.0 };

    // Pitch: two-grain delay-line shifter
    int pitchDelaySize { 0 };
    std::vector<float> pitchDelayLeft;
    std::vector<float> pitchDelayRight;
    int pitchWriteIndex { 0 };
    float pitchPhase { 0.0f };

    // Form: three formant peaks, coefficients updated in place (no allocation on the audio thread)
    std::array<IIRFilter, 3> formantFiltersLeft;
    std::array<IIRFilter, 3> formantFiltersRight;
    float lastFormSigned { -100.0f };
    float lastFormRange { -1.0f };

    // Robot: metallic comb resonator
    std::vector<float> combLeft;
    std::vector<float> combRight;
    int combWriteIndex { 0 };
    float robotPhase { 0.0f };

    // Per-channel filter states (each stage owns its own state - nothing feeds back from the output)
    struct ChannelState
    {
        float morphLow = 0.0f, morphSmooth = 0.0f, morphPrevIn = 0.0f;
        float textureLow = 0.0f;
        float airLow = 0.0f, darkLow = 0.0f;
        float dcIn = 0.0f, dcOut = 0.0f;
    };
    std::array<ChannelState, 2> chState {};
    float modulationPhase { 0.0f };

    // Smoothed controls (no zipper noise when knobs move)
    juce::SmoothedValue<float> morphSmoothed, textureSmoothed, airSmoothed, formSmoothed, blendSmoothed, robotSmoothed;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> levelGainSmoothed;
    float levelInPow { 0.0f }, levelWetPow { 0.0f }, inPowAccum { 0.0f }, wetPowAccum { 0.0f };
    int levelCounter { 0 };
    bool levelActive { false };

    std::array<std::atomic<float>, spectrumBins> inputSpectrum {};
    std::array<std::atomic<float>, spectrumBins> problemSpectrum {};
    std::array<std::atomic<float>, spectrumBins> reductionSpectrum {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NovaVoiceAudioProcessor)
};
