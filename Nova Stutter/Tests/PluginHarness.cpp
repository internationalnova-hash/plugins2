// Drives the real Nova Stutter processor like a DAW: capture, word finding, render, preview with click, save/restore.
#include "PluginProcessor.h"
#include <cstdio>

static int failures = 0;
#define CHECK(c, m) do { if (! (c)) { std::printf ("FAIL: %s\n", m); ++failures; } else std::printf ("ok:   %s\n", m); } while (0)

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    auto proc = std::make_unique<NovaStutterAudioProcessor>();
    const double sr = 48000.0; const int bs = 512;
    proc->setRateAndBufferSizeDetails (sr, bs);
    proc->prepareToPlay (sr, bs);
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> buf (2, bs);
    NovaStutterAudioProcessor* cur = proc.get();
    auto pump = [&cur] (int ms) { cur->handleFinishedCapture(); juce::Thread::sleep (ms); };

    proc->toggleCapture();
    int t = 0;
    for (int b = 0; b < 950; ++b)   // ~10 s: 0.3 s silence, then three sung "words"
    {
        for (int i = 0; i < bs; ++i, ++t)
        {
            const double s = t / sr;
            float v = 0.0f;
            for (int w = 0; w < 3; ++w)
            {
                const double a = 0.3 + w * 0.5;
                if (s >= a && s < a + 0.3) v = 0.5f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * (220.0 + 40.0 * w) * s) * (float) std::min (1.0, (s - a) * 80.0) * (float) std::min (1.0, (a + 0.3 - s) * 80.0);
            }
            buf.setSample (0, i, v); buf.setSample (1, i, v);
        }
        proc->processBlock (buf, midi);
    }
    pump (200);
    CHECK (proc->captureState.load() == NovaStutterAudioProcessor::idle, "capture stops by itself after 4 bars");
    CHECK (proc->words.size() == 3, "finds the three words");
    for (int i = 0; i < 40 && proc->renderVersion.load() == 0; ++i) pump (100);
    auto r = proc->getRendered();
    CHECK (r != nullptr && r->audio.getNumSamples() > 0, "renders the stutter in the background");

    proc->selectWord (2);
    const int v0 = proc->renderVersion.load();
    for (int i = 0; i < 40 && proc->renderVersion.load() == v0; ++i) pump (100);
    CHECK (proc->renderVersion.load() > v0, "picking another word re-renders");

    proc->previewOn = true;
    float peak = 0.0f;
    for (int b = 0; b < 300; ++b) { buf.clear(); proc->processBlock (buf, midi); peak = std::max (peak, buf.getMagnitude (0, bs)); }
    CHECK (peak > 0.05f, "preview (with click) is audible");

    juce::MemoryBlock state;
    proc->getStateInformation (state);
    auto proc2 = std::make_unique<NovaStutterAudioProcessor>();
    proc2->setRateAndBufferSizeDetails (sr, bs); proc2->prepareToPlay (sr, bs);
    proc2->setStateInformation (state.getData(), (int) state.getSize());
    cur = proc2.get();
    CHECK (proc2->words.size() == 3 && proc2->selectedWord == 2, "the capture and the chosen word come back with the project");
    std::printf ("state size: %.1f KB\n", state.getSize() / 1024.0);

    proc2.reset(); proc.reset();
    std::printf (failures ? "\n%d check(s) failed\n" : "\nall checks passed\n", failures);
    return failures ? 1 : 0;
}
