#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "StutterEngine.h"
#include "NovaLicenseGate.h"
#include <atomic>
#include <memory>

class NovaStutterAudioProcessor : public juce::AudioProcessor,
                                  private juce::AudioProcessorValueTreeState::Listener
{
public:
    NovaStutterAudioProcessor();
    ~NovaStutterAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Nova Stutter"; }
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
    NovaLicenseGate licenseGate { *this, "nova-stutter", "Nova Stutter" };

    // ── Capture and words (message thread; `captureLock` guards them from the worker) ──
    enum CaptureState { idle = 0, armed = 1, recording = 2 };
    std::atomic<int> captureState { idle };
    void toggleCapture();
    bool loadFile (const juce::File&);
    juce::CriticalSection captureLock;
    juce::AudioBuffer<float> capture;
    double captureRate = 48000.0;
    std::vector<stutter::Word> words;
    int selectedWord = 0;
    stutter::Word selection;               // the slice (the word, possibly trimmed by the user)
    void selectWord (int index);
    void setSelection (double startNorm, double endNorm);
    void handleFinishedCapture() { if (captureFinished.exchange (false)) finishCapture(); }

    // ── Rendered result ──
    std::shared_ptr<const stutter::Rendered> getRendered() const;
    std::atomic<int> renderVersion { 0 }, captureVersion { 0 };
    void requestRender();

    // ── Playback inside the plugin ──
    std::atomic<bool> previewOn { false }, captureOn { false };
    std::atomic<float> playPos { 0.0f };
    std::atomic<double> hostBpm { 120.0 };
    std::atomic<float> outL { 0.0f }, outR { 0.0f };
    static float take (std::atomic<float>& a) { return a.exchange (0.0f); }
    std::atomic<int> currentProgram { 0 };
    stutter::Settings currentSettings() const;
    juce::String lastError;

private:
    void parameterChanged (const juce::String&, float) override;
    void finishCapture();
    void adoptCapture (juce::AudioBuffer<float>&&, double rate);   // finds the words, picks one, renders

    juce::AudioBuffer<float> recBuf, preRoll;
    int recPos = 0, recLimit = 0, preRollPos = 0;
    std::atomic<bool> captureFinished { false };
    double sr = 48000.0;

    struct Worker;
    std::unique_ptr<Worker> worker;
    mutable juce::SpinLock renderLock;
    std::shared_ptr<const stutter::Rendered> rendered;
    std::shared_ptr<const juce::AudioBuffer<float>> captureForAudio;
    int playIndex = 0;
    double clickPhase = 0.0;

    struct Poller;
    std::unique_ptr<Poller> poller;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NovaStutterAudioProcessor)
};
