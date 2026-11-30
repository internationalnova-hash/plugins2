/*
  Nova Delay — echo-tail check
  Plays a short burst of a real vocal into the compiled processor, then silence,
  and prints the echo level every 250 ms plus how much of the tail is high-
  frequency whine. A healthy delay decays steadily; a feedback problem shows up
  as a tail that stops decaying, grows, or turns into a tone.

  Usage: NovaDelayCheck <vocal.wav> [render-dir]
*/

#include <JuceHeader.h>
#include <cmath>
#include <cstdio>

#include "PluginProcessor.h"
#include "ParameterIDs.hpp"

namespace
{
    void set (NovaDelayAudioProcessor& p, const char* id, float value)
    {
        auto* param = p.apvts.getParameter (id);
        param->setValueNotifyingHost (param->convertTo0to1 (value));
    }

    double db (double g) { return 20.0 * std::log10 (juce::jmax (1.0e-9, g)); }

    double rms (const juce::AudioBuffer<float>& b, int start, int len)
    {
        double s = 0.0;
        for (int ch = 0; ch < 2; ++ch)
            for (int i = start; i < start + len; ++i)
                s += (double) b.getSample (ch, i) * b.getSample (ch, i);
        return std::sqrt (s / (2.0 * len));
    }

    // Fraction of energy above 6 kHz in a window (0..1).
    double highShare (const juce::AudioBuffer<float>& b, int start, double sr)
    {
        constexpr int order = 12, size = 1 << order;
        if (start + size > b.getNumSamples()) return 0.0;
        juce::dsp::FFT fft (order);
        juce::dsp::WindowingFunction<float> win (size, juce::dsp::WindowingFunction<float>::hann);
        std::vector<float> d (size * 2, 0.0f);
        for (int i = 0; i < size; ++i) d[(size_t) i] = 0.5f * (b.getSample (0, start + i) + b.getSample (1, start + i));
        win.multiplyWithWindowingTable (d.data(), size);
        fft.performFrequencyOnlyForwardTransform (d.data());
        double hi = 0.0, all = 0.0;
        for (int k = 1; k < size / 2; ++k)
        {
            const double e = (double) d[(size_t) k] * d[(size_t) k];
            all += e;
            if (k * sr / size > 6000.0) hi += e;
        }
        return all > 0.0 ? hi / all : 0.0;
    }

    struct Case { const char* name; float feedback; int mode; bool lofi; float wow; };
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juce;
    if (argc < 2) { std::printf ("usage: NovaDelayCheck <vocal.wav> [render-dir]\n"); return 2; }

    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (juce::File (juce::String (argv[1]))));
    if (reader == nullptr) { std::printf ("cannot read input\n"); return 2; }
    const double sr = reader->sampleRate;
    const int burst = (int) (0.8 * sr);
    const int total = (int) (8.0 * sr);
    juce::AudioBuffer<float> src (2, burst);
    reader->read (&src, 0, burst, (juce::int64) (0.5 * sr), true, true);

    const juce::File renderDir = argc > 2 ? juce::File (juce::String (argv[2])) : juce::File();
    if (renderDir != juce::File()) renderDir.createDirectory();

    const Case cases[] = {
        { "Tape fb35 lofi OFF", 35, 1, false, 25 },
        { "Tape fb35 lofi ON",  35, 1, true,  25 },
        { "Tape fb70 lofi OFF", 70, 1, false, 25 },
        { "Tape fb70 lofi ON",  70, 1, true,  25 },
        { "BBD  fb70 lofi ON",  70, 2, true,  25 },
        { "Tape fb70 lofi ON wow0",   70, 1, true, 0 },
        { "Tape fb70 lofi ON wow100", 70, 1, true, 100 },
        { "Tape fb90 lofi ON",  90, 1, true,  25 },
        { "BBD Lo-Fi preset",   48, 2, true,  52 },
    };

    std::printf ("Echo level (dBFS RMS) every 0.5 s after the vocal stops, and high-frequency share of the tail\n");
    std::printf ("%-26s", "Case");
    for (double t = 1.0; t <= 7.5; t += 0.5) std::printf (" %5.1fs", t);
    std::printf ("   hi%%@2s hi%%@5s\n");

    for (const auto& c : cases)
    {
        NovaDelayAudioProcessor p;
        const int bs = 512;
        p.setPlayConfigDetails (2, 2, sr, bs);
        set (p, ParameterIDs::syncEnabled, 0.0f);
        set (p, ParameterIDs::delayTimeFreeMs, 350.0f);
        set (p, ParameterIDs::feedback, c.feedback);
        set (p, ParameterIDs::mix, 100.0f);
        set (p, ParameterIDs::mode, (float) c.mode);
        set (p, ParameterIDs::lofi, c.lofi ? 1.0f : 0.0f);
        set (p, ParameterIDs::wowFlutter, c.wow);
        if (c.wow == 52) { set (p, ParameterIDs::saturation, 44); set (p, ParameterIDs::tone, 40);
                           set (p, ParameterIDs::hpFilterHz, 220); set (p, ParameterIDs::lpFilterHz, 4200); }
        p.prepareToPlay (sr, bs);

        juce::AudioBuffer<float> out (2, total);
        out.clear();
        for (int ch = 0; ch < 2; ++ch) out.copyFrom (ch, 0, src, ch, 0, burst);
        juce::MidiBuffer midi;
        for (int pos = 0; pos < total; pos += bs)
        {
            const int n = juce::jmin (bs, total - pos);
            juce::AudioBuffer<float> blk (out.getArrayOfWritePointers(), 2, pos, n);
            p.processBlock (blk, midi);
        }

        std::printf ("%-26s", c.name);
        for (double t = 1.0; t <= 7.5; t += 0.5)
            std::printf (" %6.1f", db (rms (out, (int) (t * sr), (int) (0.25 * sr))));
        std::printf ("   %5.1f  %5.1f\n", 100.0 * highShare (out, (int) (2.0 * sr), sr), 100.0 * highShare (out, (int) (5.0 * sr), sr));

        if (renderDir != juce::File())
        {
            auto f = renderDir.getChildFile (juce::String (c.name).replaceCharacters (" ", "_") + ".wav");
            f.deleteFile();
            juce::WavAudioFormat wav;
            if (auto os = f.createOutputStream())
                if (auto* w = wav.createWriterFor (os.get(), sr, 2, 24, {}, 0))
                {
                    os.release();
                    std::unique_ptr<juce::AudioFormatWriter> writer (w);
                    writer->writeFromAudioSampleBuffer (out, 0, total);
                }
        }
    }
    return 0;
}
