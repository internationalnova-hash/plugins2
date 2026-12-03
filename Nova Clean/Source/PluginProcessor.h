#pragma once

#include <array>
#include "NovaHostBypass.h"
#include <atomic>
#include <deque>
#include <vector>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "NovaLicenseGate.h"

class NovaCleanV2AudioProcessor : public juce::AudioProcessor
{
public:
    // Nova license: one-time key for this plugin, or Nova All Access
    NovaLicenseGate licenseGate { *this, "nova-clean", "Nova Clean" };

    NovaCleanV2AudioProcessor();
    ~NovaCleanV2AudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

   #ifndef JucePlugin_PreferredChannelConfigurations
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
   #endif

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    // Host bypass (DAW bypass button): play the input delayed by our latency, so the track stays in time.
    void processBlockBypassed (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override { hostBypass.process (b, getLatencySamples()); }
    NovaHostBypass hostBypass;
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

    float getInputMeterL() const noexcept { return inputMeterL.load(); }
    float getInputMeterR() const noexcept { return inputMeterR.load(); }
    float getOutputMeterL() const noexcept { return outputMeterL.load(); }
    float getOutputMeterR() const noexcept { return outputMeterR.load(); }
    float getRemovedAmountNorm() const noexcept { return removedAmountNorm.load(); }
    int getClicksRemovedCount() const noexcept { return clicksRemovedCount.load(); }

private:
    enum Mode : int { Vocal = 0, Digital, Crackle };
    enum ClickSize : int { Micro = 0, Short, Medium };
    enum FrequencyFocus : int { High = 0, Mid, Full };
    enum InterpolationMode : int { Basic = 0, Smart };

    juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    struct ChannelState
    {
        // Sidechain HPF (8 kHz) state for click detection.
        float hpPrevX = 0.0f;
        float hpPrevY = 0.0f;
        float hpAbsEnv = 0.0f;
        float slewEnv = 0.0f;

        // Lookahead queues (raw + filtered) used to detect before playback.
        std::deque<float> rawLookAhead;
        std::deque<float> hpLookAhead;
        std::deque<float> rawHistory;

        // Previous delayed raw samples for boundary-safe spline anchors.
        float prevRaw1 = 0.0f;
        float prevRaw2 = 0.0f;

        // Previous delayed HP sidechain samples for discontinuity metrics.
        float prevHp1 = 0.0f;
        float prevHp2 = 0.0f;

        // Active repair segment state.
        bool  repairActive = false;
        int   repairTotal = 0;
        int   repairIndex = 0;
        float repairP0 = 0.0f;
        float repairP1 = 0.0f;
        float repairP2 = 0.0f;
        float repairP3 = 0.0f;
    };

    std::array<ChannelState, 2> channelStates;
    juce::AudioBuffer<float> dryBuffer;
    juce::AudioBuffer<float> removedBuffer;
    int lookAheadSamples { 0 };
    // Latency bookkeeping: NR overlap-add (nrFftSize) + de-click lookahead (fixed per sample rate).
    int declickDelay { 0 };
    bool lowLatencyActive { false };
    int currentLatency() const noexcept { return (lowLatencyActive ? 0 : nrFftSize) + declickDelay; }
    // Delay lines: the dry path (Mix / Bypass) matched to the wet path; and the NR stage when Clean is ~0.
    static constexpr int kDelayRing = 8192;
    std::array<std::vector<float>, 2> dryDelay, nrSkipDelay;
    int dryDelayPos { 0 }, nrSkipPos { 0 };
    float detectHpAlpha { 0.0f };

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> mixSmoothed;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> outputGainSmoothed;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> bypassSmoothed;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> listenRemovedSmoothed;

    std::atomic<float> inputMeterL { 0.0f };
    std::atomic<float> inputMeterR { 0.0f };
    std::atomic<float> outputMeterL { 0.0f };
    std::atomic<float> outputMeterR { 0.0f };
    std::atomic<float> removedAmountNorm { 0.0f };
    std::atomic<int> clicksRemovedCount { 0 };

    double currentSampleRate = 44100.0;

    // STFT noise reduction state
    static constexpr int nrFftOrder = 11;   // 2048
    static constexpr int nrFftSize  = 1 << nrFftOrder;
    static constexpr int nrHopSize  = 512;
    static constexpr int nrBins     = nrFftSize / 2 + 1;
    static constexpr int noiseMinFrames = 30;  // frames for min-stats window

    struct NRChannel
    {
        std::vector<float> inputBuf;   // ring buffer
        int inputWritePos { 0 };
        std::vector<float> outputBuf;  // overlap-add buffer
        int outputWritePos { 0 };
        int outputReadPos  { 0 };
        int samplesSinceHop { 0 };
        std::vector<float> analysisPhase;
        // Noise floor tracker: circular buffer of magnitude spectra
        std::vector<std::vector<float>> magHistory;  // [noiseMinFrames][nrBins]
        int magHistoryIdx { 0 };
        std::vector<float> noiseFloor;   // smoothed noise estimate per bin
        bool noiseFloorInitialized { false };
        std::vector<float> smoothedMag;  // time-smoothed signal magnitude per bin
        bool smoothedMagInitialized { false };

        void reset (int fftSize, int bins, int histFrames)
        {
            inputBuf.assign (fftSize * 4, 0.0f);
            outputBuf.assign (fftSize * 4, 0.0f);
            analysisPhase.assign (bins, 0.0f);
            noiseFloor.assign (bins, 0.0f);
            magHistory.assign (histFrames, std::vector<float> (bins, 0.0f));
            magHistoryIdx = 0;
            noiseFloorInitialized = false;
            smoothedMag.assign (bins, 0.0f);
            smoothedMagInitialized = false;
            inputWritePos = 0;
            outputWritePos = fftSize / 4;   // one hop ahead of the read point: every frame lands in the future
            outputReadPos = 0;
            samplesSinceHop = 0;
        }
    };

    std::unique_ptr<juce::dsp::FFT> nrFft;
    std::vector<float> nrHannWindow;
    NRChannel nrL, nrR;

    void processNRChannel (NRChannel& ch, const float* in, float* out, int numSamples, float cleanNorm, float preserveNorm);
    void runNRFrame (NRChannel& ch, float cleanNorm, float preserveNorm);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NovaCleanV2AudioProcessor)
};
