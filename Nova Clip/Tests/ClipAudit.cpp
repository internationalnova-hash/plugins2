/*
  Nova Clip — audit harness
  1) Sine 1 kHz at several levels: output level and distortion (THD+N %).
     A clipper should be clean well below its ceiling and only shave peaks.
  2) A real vocal: level change, peak, and how far the output is from the
     input (after aligning for latency).

  Usage: NovaClipAudit <vocal.wav> [render-dir]
*/

#include <JuceHeader.h>
#include <cmath>
#include <cstdio>

#include "PluginProcessor.h"

namespace
{
    struct Setting { const char* name; float drive, shape, tone, punch, ceiling, mix; int mode; bool safe; int os; };

    void apply (NovaClipAudioProcessor& p, const Setting& s)
    {
        auto set = [&p] (const char* id, float v) { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); };
        set ("drive", s.drive); set ("clip_shape", s.shape); set ("tone", s.tone); set ("punch", s.punch);
        set ("ceiling", s.ceiling); set ("mix", s.mix); set ("mode", (float) s.mode);
        set ("safe_mode", s.safe ? 1.0f : 0.0f); set ("oversampling", (float) s.os);
    }

    juce::AudioBuffer<float> run (const juce::AudioBuffer<float>& in, double sr, const Setting& s)
    {
        NovaClipAudioProcessor p;
        const int bs = 512;
        p.setPlayConfigDetails (2, 2, sr, bs);
        apply (p, s);
        p.prepareToPlay (sr, bs);
        juce::AudioBuffer<float> out;
        out.makeCopyOf (in);
        juce::MidiBuffer m;
        for (int pos = 0; pos < out.getNumSamples(); pos += bs)
        {
            const int n = juce::jmin (bs, out.getNumSamples() - pos);
            juce::AudioBuffer<float> blk (out.getArrayOfWritePointers(), 2, pos, n);
            p.processBlock (blk, m);
        }
        return out;
    }

    double db (double g) { return 20.0 * std::log10 (juce::jmax (1.0e-9, g)); }

    double rms (const float* d, int n) { double s = 0; for (int i = 0; i < n; ++i) s += (double) d[i] * d[i]; return std::sqrt (s / juce::jmax (1, n)); }

    double peak (const juce::AudioBuffer<float>& b)
    {
        return juce::jmax (b.getMagnitude (0, 0, b.getNumSamples()), b.getMagnitude (1, 0, b.getNumSamples()));
    }

    // THD+N of a 1 kHz sine: fit the fundamental (plus DC), report residual / total.
    double thd (const float* d, int n, double sr, double& levelDb)
    {
        double ss = 0, sc = 0, cc = 0, ys = 0, yc = 0, mean = 0;
        for (int i = 0; i < n; ++i) mean += d[i];
        mean /= n;
        for (int i = 0; i < n; ++i)
        {
            const double w = 2.0 * juce::MathConstants<double>::pi * 1000.0 * i / sr;
            const double s = std::sin (w), c = std::cos (w), y = d[i] - mean;
            ss += s * s; sc += s * c; cc += c * c; ys += y * s; yc += y * c;
        }
        const double det = ss * cc - sc * sc;
        const double a = (ys * cc - yc * sc) / det, b = (yc * ss - ys * sc) / det;
        double res = 0, tot = 0;
        for (int i = 0; i < n; ++i)
        {
            const double w = 2.0 * juce::MathConstants<double>::pi * 1000.0 * i / sr;
            const double y = d[i];
            const double fit = mean + a * std::sin (w) + b * std::cos (w);
            res += (y - fit) * (y - fit); tot += y * y;
        }
        levelDb = db (std::sqrt (tot / n) * std::sqrt (2.0));
        return 100.0 * std::sqrt (res / juce::jmax (1.0e-20, tot));
    }

    // Difference from the dry signal after finding the best alignment (0..400 samples).
    double diffFromDry (const juce::AudioBuffer<float>& dry, const juce::AudioBuffer<float>& wet, int& lagOut)
    {
        const int n = dry.getNumSamples() - 512;
        const float* x = dry.getReadPointer (0);
        const float* y = wet.getReadPointer (0);
        double best = -1; int lag = 0;
        for (int L = 0; L < 400; ++L)
        {
            double c = 0;
            for (int i = 0; i < n; i += 4) c += (double) x[i] * y[i + L];
            if (c > best) { best = c; lag = L; }
        }
        double num = 0, den = 0;
        for (int i = 0; i < n; ++i) { const double e = y[i + lag] - x[i]; num += e * e; den += (double) x[i] * x[i]; }
        lagOut = lag;
        return db (std::sqrt (num / den));
    }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juce;
    if (argc < 2) { std::printf ("usage: NovaClipAudit <vocal.wav> [render-dir]\n"); return 2; }

    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (juce::File (juce::String (argv[1]))));
    if (reader == nullptr) return 2;
    const double sr = reader->sampleRate;
    juce::AudioBuffer<float> vocal (2, (int) reader->lengthInSamples);
    reader->read (&vocal, 0, vocal.getNumSamples(), 0, true, true);

    const juce::File renderDir = argc > 2 ? juce::File (juce::String (argv[2])) : juce::File();
    if (renderDir != juce::File()) renderDir.createDirectory();

    const Setting settings[] = {
        { "Default (Smooth, drive 6)", 6, 52, 50, 65, -0.3f, 100, 0, true, 2 },
        { "Drive 0",                   0, 52, 50, 65, -0.3f, 100, 0, true, 2 },
        { "Drive 12",                 12, 52, 50, 65, -0.3f, 100, 0, true, 2 },
        { "Drive 24",                 24, 52, 50, 65, -0.3f, 100, 0, true, 2 },
        { "Mode Punch",                6, 52, 50, 65, -0.3f, 100, 1, true, 2 },
        { "Mode Loud",                 6, 52, 50, 65, -0.3f, 100, 2, true, 2 },
        { "Mode Hard",                 6, 52, 50, 65, -0.3f, 100, 3, true, 2 },
        { "Shape 0 (soft)",            6,  0, 50, 65, -0.3f, 100, 0, true, 2 },
        { "Shape 100 (hard)",          6,100, 50, 65, -0.3f, 100, 0, true, 2 },
        { "Safe off",                  6, 52, 50, 65, -0.3f, 100, 0, false, 2 },
        { "Mix 50",                    6, 52, 50, 65, -0.3f,  50, 0, true, 2 },
    };

    // Sine test
    std::printf ("Sine 1 kHz: output level (dBFS peak-equiv) / THD+N %% for each input level\n");
    std::printf ("%-28s", "Setting");
    const float levels[] = { -30, -18, -12, -6, 0 };
    for (float l : levels) std::printf ("   in %4.0f dB     ", l);
    std::printf ("\n");
    for (const auto& s : settings)
    {
        std::printf ("%-28s", s.name);
        for (float l : levels)
        {
            const int n = (int) sr;
            juce::AudioBuffer<float> sine (2, n);
            const float a = juce::Decibels::decibelsToGain (l);
            for (int i = 0; i < n; ++i)
            {
                const float v = a * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 1000.0 * i / sr);
                sine.setSample (0, i, v); sine.setSample (1, i, v);
            }
            auto out = run (sine, sr, s);
            double lvl = 0;
            const double t = thd (out.getReadPointer (0) + n / 2, n / 2 - 64, sr, lvl);
            std::printf ("  %6.1f / %6.2f%%  ", lvl, t);
        }
        std::printf ("\n");
    }

    // Vocal test
    const double dryRms = db (rms (vocal.getReadPointer (0), vocal.getNumSamples()));
    std::printf ("\nVocal: dry %.1f dBFS RMS, peak %.1f dBFS\n", dryRms, db (peak (vocal)));
    std::printf ("%-28s %8s %8s %10s %6s\n", "Setting", "RMS", "Peak", "vsDry dB", "lag");
    for (const auto& s : settings)
    {
        auto out = run (vocal, sr, s);
        int lag = 0;
        const double d = diffFromDry (vocal, out, lag);
        std::printf ("%-28s %8.1f %8.1f %10.1f %6d\n", s.name, db (rms (out.getReadPointer (0), out.getNumSamples())), db (peak (out)), d, lag);
        if (renderDir != juce::File())
        {
            auto f = renderDir.getChildFile (juce::String (s.name).replaceCharacters (" (),", "____") + ".wav");
            f.deleteFile();
            juce::WavAudioFormat wav;
            if (auto os = f.createOutputStream())
                if (auto* w = wav.createWriterFor (os.get(), sr, 2, 24, {}, 0))
                { os.release(); std::unique_ptr<juce::AudioFormatWriter> wr (w); wr->writeFromAudioSampleBuffer (out, 0, out.getNumSamples()); }
        }
    }
    return 0;
}
