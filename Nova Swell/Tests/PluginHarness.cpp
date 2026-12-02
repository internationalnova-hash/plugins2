// Drives the real Nova Swell processor like a DAW: capture through the audio thread,
// background render, preview playback, and project save/restore.
#include "PluginProcessor.h"
#include <cstdio>

static int failures = 0;
#define CHECK(c, m) do { if (! (c)) { std::printf ("FAIL: %s\n", m); ++failures; } else std::printf ("ok:   %s\n", m); } while (0)

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    auto proc = std::make_unique<NovaSwellAudioProcessor>();
    const double sr = 48000.0; const int bs = 512;
    proc->setRateAndBufferSizeDetails (sr, bs);
    proc->prepareToPlay (sr, bs);
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> buf (2, bs);

    NovaSwellAudioProcessor* cur = nullptr;
    auto pump = [&cur] (int ms) { if (cur) cur->handleFinishedCapture(); juce::Thread::sleep (ms); };

    cur = proc.get();
    proc->toggleCapture();
    CHECK (proc->captureState.load() == NovaSwellAudioProcessor::armed, "capture arms");
    int t = 0;
    for (int b = 0; b < 600; ++b)   // ~6.4 s: 0.5 s silence, then a decaying tone
    {
        for (int i = 0; i < bs; ++i, ++t)
        {
            const double s = t / sr;
            const float v = s < 0.5 ? 0.0f : 0.6f * (float) std::exp (-2.0 * (s - 0.5)) * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 196.0 * s);
            buf.setSample (0, i, v); buf.setSample (1, i, v);
        }
        proc->processBlock (buf, midi);
    }
    pump (300);
    CHECK (proc->captureState.load() == NovaSwellAudioProcessor::idle, "capture stops by itself");
    CHECK (proc->capture.getNumSamples() > (int) sr, "the capture holds the sound");
    const double hitSec = proc->hitSample.load() / proc->captureRate;
    CHECK (hitSec < 0.15, "the hit is found right after the pre-roll");

    for (int i = 0; i < 40 && proc->renderVersion.load() == 0; ++i) pump (100);
    auto r = proc->getRendered();
    CHECK (r != nullptr && r->audio.getNumSamples() > 0, "renders a swell in the background");

    // Preview plays the render on top of the (silent) input.
    proc->previewOn = true;
    buf.clear(); float peak = 0.0f;
    for (int b = 0; b < 200; ++b) { buf.clear(); proc->processBlock (buf, midi); peak = std::max (peak, buf.getMagnitude (0, bs)); }
    CHECK (peak > 0.05f, "preview is audible");

    // Save and restore: the capture comes back with the project.
    juce::MemoryBlock state;
    proc->getStateInformation (state);
    auto proc2 = std::make_unique<NovaSwellAudioProcessor>();
    proc2->setRateAndBufferSizeDetails (sr, bs);
    proc2->prepareToPlay (sr, bs);
    proc2->setStateInformation (state.getData(), (int) state.getSize());
    cur = proc2.get();
    CHECK (std::abs (proc2->capture.getNumSamples() - proc->capture.getNumSamples()) < 64, "the capture is saved with the project");
    for (int i = 0; i < 40 && proc2->renderVersion.load() == 0; ++i) pump (100);
    CHECK (proc2->getRendered() != nullptr, "a reopened project renders again");
    std::printf ("state size: %.1f KB\n", state.getSize() / 1024.0);

    proc2.reset(); proc.reset();
    std::printf (failures ? "\n%d check(s) failed\n" : "\nall checks passed\n", failures);
    return failures ? 1 : 0;
}
