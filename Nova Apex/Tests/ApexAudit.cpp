/*
  Nova Apex — limiter audit
  For a real mix and a 1 kHz sine, reports what a mastering limiter must get right:
   - output sample peak and TRUE peak (4x oversampled) against the Ceiling
   - loudness change, distortion (THD+N on a sine pushed 6 dB into the limiter)
   - latency: what the plugin reports vs. the delay actually measured

  Usage: NovaApexAudit <mix.wav> [render-dir]
*/

#include <JuceHeader.h>
#include <cmath>
#include <cstdio>

#include "PluginProcessor.h"

namespace
{
    struct Setting
    {
        const char* name;
        int preset;            // -1 = plugin defaults
        float gain, ceiling, output, transient, lowEnd;
        int style;             // -1 = leave
        bool safe;
    };

    void set (NovaApexAudioProcessor& p, const char* id, float v)
    {
        auto* q = p.apvts.getParameter (id);
        q->setValueNotifyingHost (q->convertTo0to1 (v));
    }

    struct Result { juce::AudioBuffer<float> out; int reportedLatency = 0; };

    Result run (const juce::AudioBuffer<float>& in, double sr, const Setting& s, int bs = 512)
    {
        NovaApexAudioProcessor p;
        p.setPlayConfigDetails (2, 2, sr, bs);
        if (s.preset >= 0) p.setCurrentProgram (s.preset);
        else
        {
            set (p, "gain", s.gain); set (p, "ceiling", s.ceiling); set (p, "outputGain", s.output);
            set (p, "transientPreserve", s.transient); set (p, "lowEndProtect", s.lowEnd);
            if (s.style >= 0) set (p, "style", (float) s.style);
            set (p, "safeMode", s.safe ? 1.0f : 0.0f);
        }
        p.prepareToPlay (sr, bs);
        Result r;
        r.out.makeCopyOf (in);
        juce::MidiBuffer m;
        for (int pos = 0; pos < r.out.getNumSamples(); pos += bs)
        {
            const int n = juce::jmin (bs, r.out.getNumSamples() - pos);
            juce::AudioBuffer<float> blk (r.out.getArrayOfWritePointers(), 2, pos, n);
            p.processBlock (blk, m);
        }
        r.reportedLatency = p.getLatencySamples();
        return r;
    }

    double db (double g) { return 20.0 * std::log10 (juce::jmax (1.0e-9, g)); }

    double samplePeak (const juce::AudioBuffer<float>& b)
    {
        return juce::jmax (b.getMagnitude (0, 0, b.getNumSamples()), b.getMagnitude (1, 0, b.getNumSamples()));
    }

    double truePeak (const juce::AudioBuffer<float>& b)
    {
        juce::dsp::Oversampling<float> os (2, 2, juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true);
        os.initProcessing ((size_t) b.getNumSamples());
        juce::AudioBuffer<float> c; c.makeCopyOf (b);
        juce::dsp::AudioBlock<float> blk (c);
        auto up = os.processSamplesUp (blk);
        double pk = 0;
        for (size_t ch = 0; ch < up.getNumChannels(); ++ch)
            for (size_t i = 0; i < up.getNumSamples(); ++i)
                pk = juce::jmax (pk, (double) std::abs (up.getSample ((int) ch, (int) i)));
        return pk;
    }

    double rms (const juce::AudioBuffer<float>& b)
    {
        double s = 0;
        for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < b.getNumSamples(); ++i) s += (double) b.getSample (ch, i) * b.getSample (ch, i);
        return std::sqrt (s / (2.0 * b.getNumSamples()));
    }

    int measuredLag (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
    {
        const float* x = a.getReadPointer (0); const float* y = b.getReadPointer (0);
        const int n = a.getNumSamples() - 3000;
        double best = -1e30; int lag = 0;
        for (int L = 0; L < 2500; ++L)
        {
            double c = 0;
            for (int i = 0; i < n; i += 3) c += (double) x[i] * y[i + L];
            if (c > best) { best = c; lag = L; }
        }
        return lag;
    }

    double thd (const juce::AudioBuffer<float>& b, double sr)
    {
        const int start = b.getNumSamples() / 2, n = b.getNumSamples() / 2 - 2048;
        const float* d = b.getReadPointer (0) + start;
        double ss = 0, sc = 0, cc = 0, ys = 0, yc = 0;
        for (int i = 0; i < n; ++i)
        {
            const double w = 2.0 * juce::MathConstants<double>::pi * 1000.0 * i / sr;
            ss += std::sin (w) * std::sin (w); sc += std::sin (w) * std::cos (w); cc += std::cos (w) * std::cos (w);
            ys += d[i] * std::sin (w); yc += d[i] * std::cos (w);
        }
        const double det = ss * cc - sc * sc, A = (ys * cc - yc * sc) / det, B = (yc * ss - ys * sc) / det;
        double res = 0, tot = 0;
        for (int i = 0; i < n; ++i)
        {
            const double w = 2.0 * juce::MathConstants<double>::pi * 1000.0 * i / sr;
            const double e = d[i] - (A * std::sin (w) + B * std::cos (w));
            res += e * e; tot += (double) d[i] * d[i];
        }
        return 100.0 * std::sqrt (res / juce::jmax (1e-20, tot));
    }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juce;
    if (argc < 2) { std::printf ("usage: NovaApexAudit <mix.wav> [render-dir]\n"); return 2; }
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (juce::File (juce::String (argv[1]))));
    if (reader == nullptr) return 2;
    const double sr = reader->sampleRate;
    juce::AudioBuffer<float> mix (2, (int) reader->lengthInSamples);
    reader->read (&mix, 0, mix.getNumSamples(), 0, true, true);
    const juce::File renderDir = argc > 2 ? juce::File (juce::String (argv[2])) : juce::File();
    if (renderDir != juce::File()) renderDir.createDirectory();

    // a quiet click near the start for latency measurement is not needed: cross-correlation on the mix
    juce::AudioBuffer<float> sine (2, (int) (2.0 * sr));
    for (int i = 0; i < sine.getNumSamples(); ++i)
    {
        const float v = 0.5f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 1000.0 * i / sr);   // -6 dBFS
        sine.setSample (0, i, v); sine.setSample (1, i, v);
    }

    const Setting settings[] = {
        { "Defaults (Clean)",           -1,  0, -0.1f,  0, 0, 0, -1, false },
        { "Gain +6",                    -1,  6, -0.1f,  0, 0, 0, -1, false },
        { "Gain +12",                   -1, 12, -0.1f,  0, 0, 0, -1, false },
        { "Gain +6 Output +3",          -1,  6, -0.1f,  3, 0, 0, -1, false },
        { "Gain +6 Punch",              -1,  6, -0.1f,  0, 0, 0,  1, false },
        { "Gain +6 Smooth",             -1,  6, -0.1f,  0, 0, 0,  2, false },
        { "Gain +6 Loud",               -1,  6, -0.1f,  0, 0, 0,  3, false },
        { "Gain +6 Analog",             -1,  6, -0.1f,  0, 0, 0,  4, false },
        { "Gain +6 Master",             -1,  6, -0.1f,  0, 0, 0,  5, false },
        { "Gain +6 Transient 0.75",     -1,  6, -0.1f,  0, 0.75f, 0, -1, false },
        { "Gain +6 LowEnd 0.6",         -1,  6, -0.1f,  0, 0, 0.6f, -1, false },
        { "Gain +6 Safe",               -1,  6, -0.1f,  0, 0, 0, -1, true },
        { "P Modern Master",             0 }, { "P Streaming Ready", 1 }, { "P Competitive Loud", 2 },
        { "P Punch Preserve",            3 }, { "P Analog Finish",   4 }, { "P Smooth Vocal",     5 },
        { "P Mix Bus Preview",           6 }, { "P Ultra Safe",      7 },
    };

    std::printf ("Mix: peak %.2f dBFS, true peak %.2f dBTP, RMS %.1f dBFS\n\n",
                 db (samplePeak (mix)), db (truePeak (mix)), db (rms (mix)));
    std::printf ("%-26s %8s %8s %8s %8s %8s %8s %9s\n", "Setting", "Ceiling", "SPeak", "TPeak", "dRMS", "THD%", "LatRep", "LatMeas");

    for (const auto& s : settings)
    {
        const auto r = run (mix, sr, s);
        const auto rs = run (sine, sr, s);
        float ceil = s.ceiling;
        if (s.preset >= 0) { NovaApexAudioProcessor q; q.setCurrentProgram (s.preset); ceil = q.apvts.getRawParameterValue ("ceiling")->load(); }
        std::printf ("%-26s %8.2f %8.2f %8.2f %8.1f %8.2f %8d %9d\n", s.name, ceil,
                     db (samplePeak (r.out)), db (truePeak (r.out)), db (rms (r.out)) - db (rms (mix)),
                     thd (rs.out, sr), r.reportedLatency, measuredLag (mix, r.out));
        if (renderDir != juce::File())
        {
            auto f = renderDir.getChildFile (juce::String (s.name).replaceCharacters (" +.", "__p") + ".wav");
            f.deleteFile();
            juce::WavAudioFormat wav;
            if (auto os = f.createOutputStream())
                if (auto* w = wav.createWriterFor (os.get(), sr, 2, 24, {}, 0))
                { os.release(); std::unique_ptr<juce::AudioFormatWriter> wr (w); wr->writeFromAudioSampleBuffer (r.out, 0, r.out.getNumSamples()); }
        }
    }
    // Bypass: output must be the input, delayed by exactly the reported latency
    {
        NovaApexAudioProcessor p;
        p.setPlayConfigDetails (2, 2, sr, 512);
        set (p, "gain", 12.0f);
        set (p, "bypass", 1.0f);
        p.prepareToPlay (sr, 512);
        juce::AudioBuffer<float> out; out.makeCopyOf (mix);
        juce::MidiBuffer m;
        for (int pos = 0; pos < out.getNumSamples(); pos += 512)
        {
            const int n = juce::jmin (512, out.getNumSamples() - pos);
            juce::AudioBuffer<float> blk (out.getArrayOfWritePointers(), 2, pos, n);
            p.processBlock (blk, m);
        }
        const int L = p.getLatencySamples();
        double err = 0;
        for (int i = L; i < out.getNumSamples(); ++i)
            err = juce::jmax (err, (double) std::abs (out.getSample (0, i) - mix.getSample (0, i - L)));
        std::printf ("\nBypass (Gain +12 set): latency %d, max difference from delayed input %.2e\n", L, err);
    }
    return 0;
}
