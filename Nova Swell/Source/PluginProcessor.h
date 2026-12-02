#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "SwellEngine.h"
#include "NovaLicenseGate.h"
#include <atomic>
#include <memory>

class NovaSwellAudioProcessor : public juce::AudioProcessor,
                                private juce::AudioProcessorValueTreeState::Listener
{
public:
    NovaSwellAudioProcessor();
    ~NovaSwellAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Nova Swell"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentProgram.load(); }
    void setCurrentProgram (int) override;
    const juce::String getProgramName (int) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    juce::AudioProcessorValueTreeState apvts;
    NovaLicenseGate licenseGate { *this, "nova-swell", "Nova Swell" };

    // ── Capture ──
    enum CaptureState { idle = 0, armed = 1, recording = 2 };
    std::atomic<int> captureState { idle };
    void toggleCapture();
    bool loadFile (const juce::File&);          // use a file instead of playing it in

    // Message-thread view of the capture (copied when a capture finishes).
    juce::AudioBuffer<float> capture;
    double captureRate = 48000.0;
    std::atomic<int> hitSample { 0 };
    void setHitNormalised (double);

    // ── Rendered result (shared with the audio thread for preview) ──
    std::shared_ptr<const swell::Rendered> getRendered() const;
    std::atomic<int> renderVersion { 0 };
    std::atomic<int> captureVersion { 0 };
    void requestRender();
    void handleFinishedCapture() { if (captureFinished.exchange (false)) finishCapture(); }   // message thread
    juce::CriticalSection captureLock;     // guards `capture` against the render worker

    // ── Playback inside the plugin ──
    std::atomic<bool> previewOn { false }, captureOn { false };
    std::atomic<float> playPos { 0.0f };       // 0..1 of whatever is playing
    std::atomic<double> hostBpm { 120.0 };
    std::atomic<bool> hostPlaying { false };
    std::atomic<float> inLevel { 0.0f }, outL { 0.0f }, outR { 0.0f };
    static float take (std::atomic<float>& a) { return a.exchange (0.0f); }

    std::atomic<int> currentProgram { 0 };
    swell::Settings currentSettings() const;
    juce::String lastError;

private:
    void parameterChanged (const juce::String&, float) override;
    void finishCapture();                      // message thread: copy, find the hit, render

    // Audio-thread capture buffers
    juce::AudioBuffer<float> recBuf, preRoll;
    int recPos = 0, recLimit = 0, preRollPos = 0;
    std::atomic<bool> captureFinished { false };
    double sr = 48000.0;

    // Render worker
    struct Worker;
    std::unique_ptr<Worker> worker;
    mutable juce::SpinLock renderLock;
    std::shared_ptr<const swell::Rendered> rendered;
    std::shared_ptr<const juce::AudioBuffer<float>> captureForAudio;   // for "Play capture"
    int playIndex = 0;

    struct Poller;
    std::unique_ptr<Poller> poller;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NovaSwellAudioProcessor)
};
