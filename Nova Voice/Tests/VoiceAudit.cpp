/*
  Nova Voice — audit harness
  Runs a real vocal through the compiled NovaVoiceAudioProcessor with every
  control and every Voice Mode, and prints what each setting actually does:
  level, change from the dry signal, brightness, safety (NaN / DC / silence
  in -> silence out), whether the modes differ from each other, block-size
  independence and CPU cost.

  Usage: NovaVoiceAudit <vocal.wav> [render-dir]
  With a render dir, every setting is also written as a WAV for listening.
*/

#include <JuceHeader.h>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <map>
#include <vector>

#include "PluginProcessor.h"

namespace
{
    struct Setting
    {
        juce::String name;
        float pitch = 0.0f, morph = 5.0f, texture = 4.0f, form = 5.5f, air = 5.0f, blend = 55.0f;
        int mode = 2;
    };

    void apply (NovaVoiceAudioProcessor& p, const Setting& s)
    {
        auto set = [&p] (const char* id, float value)
        {
            auto* param = p.apvts.getParameter (id);
            param->setValueNotifyingHost (param->convertTo0to1 (value));
        };
        set ("pitch", s.pitch);
        set ("morph", s.morph);
        set ("texture", s.texture);
        set ("form", s.form);
        set ("air", s.air);
        set ("blend", s.blend);
        set ("voice_mode", static_cast<float> (s.mode));
    }

    struct Render
    {
        juce::AudioBuffer<float> out;
        juce::AudioBuffer<float> silenceTail;
        double cpuMsPerSec = 0.0;
    };

    Render render (const juce::AudioBuffer<float>& in, double sr, const Setting& s, int blockSize)
    {
        NovaVoiceAudioProcessor p;
        p.setPlayConfigDetails (2, 2, sr, blockSize);
        apply (p, s);
        p.prepareToPlay (sr, blockSize);

        Render r;
        r.out.makeCopyOf (in);
        juce::MidiBuffer midi;

        const auto t0 = std::chrono::steady_clock::now();
        for (int pos = 0; pos < in.getNumSamples(); pos += blockSize)
        {
            const int n = juce::jmin (blockSize, in.getNumSamples() - pos);
            juce::AudioBuffer<float> block (r.out.getArrayOfWritePointers(), 2, pos, n);
            p.processBlock (block, midi);
        }
        const auto t1 = std::chrono::steady_clock::now();
        const double secs = in.getNumSamples() / sr;
        r.cpuMsPerSec = std::chrono::duration<double, std::milli> (t1 - t0).count() / secs;

        // 1 s of digital silence after the vocal: output must decay to silence.
        r.silenceTail.setSize (2, static_cast<int> (sr));
        r.silenceTail.clear();
        for (int pos = 0; pos < r.silenceTail.getNumSamples(); pos += blockSize)
        {
            const int n = juce::jmin (blockSize, r.silenceTail.getNumSamples() - pos);
            juce::AudioBuffer<float> block (r.silenceTail.getArrayOfWritePointers(), 2, pos, n);
            p.processBlock (block, midi);
        }
        return r;
    }

    double rms (const juce::AudioBuffer<float>& b, int start = 0, int len = -1)
    {
        if (len < 0) len = b.getNumSamples() - start;
        double sum = 0.0;
        for (int ch = 0; ch < b.getNumChannels(); ++ch)
            for (int i = start; i < start + len; ++i)
                sum += (double) b.getSample (ch, i) * b.getSample (ch, i);
        return std::sqrt (sum / juce::jmax (1, len * b.getNumChannels()));
    }

    double db (double g) { return 20.0 * std::log10 (juce::jmax (1.0e-9, g)); }

    int nonFinite (const juce::AudioBuffer<float>& b)
    {
        int n = 0;
        for (int ch = 0; ch < b.getNumChannels(); ++ch)
            for (int i = 0; i < b.getNumSamples(); ++i)
                if (! std::isfinite (b.getSample (ch, i))) ++n;
        return n;
    }

    double peak (const juce::AudioBuffer<float>& b, int start = 0)
    {
        double pk = 0.0;
        for (int ch = 0; ch < b.getNumChannels(); ++ch)
            for (int i = start; i < b.getNumSamples(); ++i)
                pk = juce::jmax (pk, (double) std::abs (b.getSample (ch, i)));
        return pk;
    }

    double dcMean (const juce::AudioBuffer<float>& b)
    {
        double sum = 0.0;
        for (int ch = 0; ch < b.getNumChannels(); ++ch)
            for (int i = 0; i < b.getNumSamples(); ++i)
                sum += b.getSample (ch, i);
        return sum / (b.getNumSamples() * b.getNumChannels());
    }

    // Spectral centroid of the mid channel (Hz): a simple "brightness" number.
    double centroid (const juce::AudioBuffer<float>& b, double sr)
    {
        constexpr int order = 12, size = 1 << order;
        juce::dsp::FFT fft (order);
        juce::dsp::WindowingFunction<float> win (size, juce::dsp::WindowingFunction<float>::hann);
        std::vector<double> mag (size / 2, 0.0);
        std::vector<float> data (size * 2);
        for (int pos = 0; pos + size <= b.getNumSamples(); pos += size / 2)
        {
            std::fill (data.begin(), data.end(), 0.0f);
            for (int i = 0; i < size; ++i)
                data[(size_t) i] = 0.5f * (b.getSample (0, pos + i) + b.getSample (1, pos + i));
            win.multiplyWithWindowingTable (data.data(), size);
            fft.performFrequencyOnlyForwardTransform (data.data());
            for (int k = 0; k < size / 2; ++k) mag[(size_t) k] += data[(size_t) k];
        }
        double num = 0.0, den = 0.0;
        for (int k = 1; k < size / 2; ++k)
        {
            const double f = k * sr / size;
            num += f * mag[(size_t) k];
            den += mag[(size_t) k];
        }
        return den > 0.0 ? num / den : 0.0;
    }

    // Difference between two renders relative to the first one's level (dB).
    // -inf..-60 means identical; around 0 dB means completely different.
    double diffDb (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
    {
        juce::AudioBuffer<float> d;
        d.makeCopyOf (a);
        for (int ch = 0; ch < 2; ++ch)
            d.addFrom (ch, 0, b, ch, 0, a.getNumSamples(), -1.0f);
        return db (rms (d)) - db (rms (a));
    }

    void writeWav (const juce::File& f, const juce::AudioBuffer<float>& b, double sr)
    {
        f.deleteFile();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> os (f.createOutputStream().release());
        if (os == nullptr) return;
        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), sr, 2, 24, {}, 0));
        if (w == nullptr) return;
        os.release();
        w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juce;

    if (argc < 2)
    {
        std::printf ("usage: NovaVoiceAudit <vocal.wav> [render-dir]\n");
        return 2;
    }

    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (juce::File (juce::String (argv[1]))));
    if (reader == nullptr)
    {
        std::printf ("could not read %s\n", argv[1]);
        return 2;
    }
    const double sr = reader->sampleRate;
    juce::AudioBuffer<float> dry (2, (int) reader->lengthInSamples);
    reader->read (&dry, 0, dry.getNumSamples(), 0, true, true);

    const juce::File renderDir = argc > 2 ? juce::File (juce::String (argv[2])) : juce::File();
    if (renderDir != juce::File()) renderDir.createDirectory();

    const char* modeNames[] = { "Clean", "Digital", "Hybrid", "Extreme", "Robot" };

    std::vector<Setting> settings;
    settings.push_back ({ "Default (neutral knobs)" });
    for (float v : { -12.0f, -5.0f, 5.0f, 12.0f })   { Setting s; s.name = "Pitch " + juce::String (v, 0); s.pitch = v; s.blend = 100; settings.push_back (s); }
    for (float v : { 0.0f, 2.5f, 7.5f, 10.0f })      { Setting s; s.name = "Morph " + juce::String (v, 1); s.morph = v; s.blend = 100; settings.push_back (s); }
    for (float v : { 0.0f, 2.0f, 7.0f, 10.0f })      { Setting s; s.name = "Texture " + juce::String (v, 1); s.texture = v; s.blend = 100; settings.push_back (s); }
    for (float v : { 0.0f, 3.0f, 8.0f, 10.0f })      { Setting s; s.name = "Form " + juce::String (v, 1); s.form = v; s.blend = 100; settings.push_back (s); }
    for (float v : { 0.0f, 3.0f, 7.5f, 10.0f })      { Setting s; s.name = "Air " + juce::String (v, 1); s.air = v; s.blend = 100; settings.push_back (s); }
    for (float v : { 0.0f, 50.0f, 100.0f })          { Setting s; s.name = "Blend " + juce::String (v, 0) + " (morph 8)"; s.morph = 8; s.blend = v; settings.push_back (s); }
    for (int m = 0; m < 5; ++m)                      { Setting s; s.name = juce::String ("Mode ") + modeNames[m] + " @ neutral"; s.mode = m; s.blend = 100; settings.push_back (s); }
    for (int m = 0; m < 5; ++m)                      { Setting s; s.name = juce::String ("Mode ") + modeNames[m] + " @ 7/6/7/7"; s.mode = m; s.morph = 7; s.texture = 6; s.form = 7; s.air = 7; s.blend = 100; settings.push_back (s); }
    settings.push_back ({ "Preset Velvet Tone", 0.0f, 3.5f, 2.0f, 4.5f, 4.0f, 45.0f, 2 });
    settings.push_back ({ "Preset Future Pop", 0.0f, 5.5f, 4.0f, 5.5f, 6.5f, 55.0f, 1 });
    settings.push_back ({ "Preset Hyper Voice", 0.0f, 9.0f, 6.5f, 8.0f, 8.5f, 80.0f, 3 });
    settings.push_back ({ "Preset Robot Commander", -4.0f, 9.6f, 8.8f, 7.6f, 3.0f, 92.0f, 4 });
    settings.push_back ({ "Preset International Nova", 3.5f, 6.8f, 3.6f, 6.4f, 8.6f, 62.0f, 1 });
    settings.push_back ({ "Everything max", 12.0f, 10.0f, 10.0f, 10.0f, 10.0f, 100.0f, 3 });

    const double dryRms = db (rms (dry));
    const double dryCentroid = centroid (dry, sr);
    std::printf ("Dry: %.1f dBFS RMS, peak %.1f dBFS, centroid %.0f Hz, %.2f s at %.0f Hz\n\n",
                 dryRms, db (peak (dry)), dryCentroid, dry.getNumSamples() / sr, sr);
    std::printf ("%-34s %7s %7s %8s %8s %6s %9s %8s %7s %8s\n",
                 "Setting", "RMS", "Peak", "vsDry", "Centroid", "NaN", "DC", "TailPk", "Blk64", "ms/s");

    std::map<juce::String, juce::AudioBuffer<float>> outs;
    int problems = 0;

    for (const auto& s : settings)
    {
        const auto r = render (dry, sr, s, 512);
        const auto r64 = render (dry, sr, s, 64);
        outs[s.name] = r.out;

        const int bad = nonFinite (r.out) + nonFinite (r.silenceTail);
        const double tailPk = db (peak (r.silenceTail, (int) (0.5 * sr)));   // last half second
        const double blk = diffDb (r.out, r64.out);
        const double dc = dcMean (r.out);

        std::printf ("%-34s %7.1f %7.1f %8.1f %8.0f %6d %9.5f %8.1f %7.1f %8.2f\n",
                     s.name.toRawUTF8(), db (rms (r.out)), db (peak (r.out)), diffDb (dry, r.out),
                     centroid (r.out, sr), bad, dc, tailPk, blk, r.cpuMsPerSec);

        if (bad > 0 || tailPk > -90.0 || std::abs (dc) > 1.0e-3 || peak (r.out) > 1.0) ++problems;

        if (renderDir != juce::File())
            writeWav (renderDir.getChildFile (s.name.replaceCharacters ("/@", "-_") + ".wav"), r.out, sr);
    }

    std::printf ("\nMode vs mode difference at the same knobs (dB, near 0 = very different, below -40 = same sound):\n");
    for (const char* knobs : { " @ neutral", " @ 7/6/7/7" })
    {
        std::printf ("  %s\n", knobs);
        for (int a = 0; a < 5; ++a)
            for (int b = a + 1; b < 5; ++b)
            {
                const auto& A = outs[juce::String ("Mode ") + modeNames[a] + knobs];
                const auto& B = outs[juce::String ("Mode ") + modeNames[b] + knobs];
                std::printf ("    %-8s vs %-8s %7.1f\n", modeNames[a], modeNames[b], diffDb (A, B));
            }
    }

    std::printf ("\nSafety problems (NaN, DC, tail not silent, over 0 dBFS): %d\n", problems);
    return 0;
}
