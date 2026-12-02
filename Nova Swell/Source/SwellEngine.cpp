#include "SwellEngine.h"
#include <cmath>
#include <algorithm>

namespace swell
{
    namespace
    {
        float rmsAt (const juce::AudioBuffer<float>& b, int start, int len)
        {
            double sum = 0.0; int n = 0;
            for (int ch = 0; ch < b.getNumChannels(); ++ch)
            {
                const float* d = b.getReadPointer (ch);
                for (int i = start; i < std::min (start + len, b.getNumSamples()); ++i) { sum += (double) d[i] * d[i]; ++n; }
            }
            return n > 0 ? (float) std::sqrt (sum / n) : 0.0f;
        }

        int nextPow2 (int n) { int p = 1; while (p < n) p <<= 1; return p; }

        // Offline FFT convolution of one channel (signal * ir), full length output.
        std::vector<float> convolve (const float* x, int nx, const float* h, int nh)
        {
            const int outLen = nx + nh - 1;
            const int size = nextPow2 (outLen);
            const int order = (int) std::round (std::log2 ((double) size));
            juce::dsp::FFT fft (order);
            std::vector<float> a ((size_t) size * 2, 0.0f), b ((size_t) size * 2, 0.0f);
            std::copy (x, x + nx, a.begin());
            std::copy (h, h + nh, b.begin());
            fft.performRealOnlyForwardTransform (a.data());
            fft.performRealOnlyForwardTransform (b.data());
            for (int k = 0; k <= size / 2; ++k)
            {
                const float ar = a[(size_t) (2 * k)], ai = a[(size_t) (2 * k + 1)];
                const float br = b[(size_t) (2 * k)], bi = b[(size_t) (2 * k + 1)];
                a[(size_t) (2 * k)]     = ar * br - ai * bi;
                a[(size_t) (2 * k + 1)] = ar * bi + ai * br;
            }
            fft.performRealOnlyInverseTransform (a.data());
            a.resize ((size_t) outLen);
            return a;
        }

        // A smooth, dense stereo impulse response: decorrelated noise with an exponential decay,
        // a short build-up, and a spectral tilt for Tone. Vocal = bright plate, Instrument = darker hall.
        juce::AudioBuffer<float> makeIr (const Settings& s, double sr)
        {
            const bool vocal = s.mode == Mode::vocal;
            const double t60 = vocal ? juce::jmap ((double) s.size, 0.9, 4.5) : juce::jmap ((double) s.size, 1.4, 7.0);
            const int len = (int) (sr * std::min (t60 * 1.1, 8.0));
            const int pre = (int) (sr * (vocal ? 0.008 : 0.018));
            juce::AudioBuffer<float> ir (2, len);
            juce::Random rnd (vocal ? 0x5EE1 : 0xA11);
            const double k = std::log (1000.0) / (t60 * sr);
            for (int ch = 0; ch < 2; ++ch)
            {
                float* d = ir.getWritePointer (ch);
                for (int i = 0; i < len; ++i)
                {
                    if (i < pre) { d[i] = 0.0f; continue; }
                    const double t = i - pre;
                    const double build = std::min (1.0, t / (sr * (vocal ? 0.012 : 0.035)));   // soft onset, no click
                    d[i] = (float) ((rnd.nextFloat() * 2.0f - 1.0f) * std::exp (-k * t) * build);
                }
            }

            // Tone: one-pole low/high shelving by filtering each channel (dark = more lowpass).
            const double baseCut = vocal ? 9000.0 : 6000.0;
            const double cut = std::clamp (baseCut * std::pow (2.0, (double) s.tone * 1.6), 1200.0, sr * 0.45);
            const double hp = vocal ? 220.0 : 90.0;
            const float aL = (float) std::exp (-2.0 * juce::MathConstants<double>::pi * cut / sr);
            const float aH = (float) std::exp (-2.0 * juce::MathConstants<double>::pi * hp / sr);
            for (int ch = 0; ch < 2; ++ch)
            {
                float* d = ir.getWritePointer (ch);
                float lp = 0.0f, hpState = 0.0f, prev = 0.0f;
                for (int i = 0; i < len; ++i)
                {
                    lp = (1.0f - aL) * d[i] + aL * lp;               // lowpass
                    const float y = aH * (hpState + lp - prev);       // highpass
                    hpState = y; prev = lp;
                    d[i] = y;
                }
            }
            // Normalise energy so Size doesn't change loudness much.
            double e = 0.0;
            for (int ch = 0; ch < 2; ++ch) { const float* d = ir.getReadPointer (ch); for (int i = 0; i < len; ++i) e += (double) d[i] * d[i]; }
            const float g = e > 0.0 ? (float) (1.0 / std::sqrt (e / 2.0)) * 0.5f : 1.0f;
            ir.applyGain (g);
            return ir;
        }

        float curveAt (Curve c, float x)
        {
            x = juce::jlimit (0.0f, 1.0f, x);
            switch (c)
            {
                case Curve::smooth: return std::pow (x, 0.75f);
                case Curve::rise:   return std::pow (x, 1.8f);
                case Curve::slam:   return std::pow (x, 4.0f);
            }
            return x;
        }
    }

    std::vector<float> peaks (const juce::AudioBuffer<float>& b, int start, int end, int points)
    {
        std::vector<float> out ((size_t) std::max (0, points), 0.0f);
        start = juce::jlimit (0, b.getNumSamples(), start);
        end = juce::jlimit (start, b.getNumSamples(), end);
        if (points <= 0 || end <= start) return out;
        const double per = (double) (end - start) / points;
        float maxV = 1.0e-9f;
        for (int p = 0; p < points; ++p)
        {
            const int a = start + (int) (p * per), z = std::max (a + 1, start + (int) ((p + 1) * per));
            float m = 0.0f;
            for (int ch = 0; ch < b.getNumChannels(); ++ch)
            {
                const float* d = b.getReadPointer (ch);
                for (int i = a; i < std::min (z, end); ++i) m = std::max (m, std::abs (d[i]));
            }
            out[(size_t) p] = m; maxV = std::max (maxV, m);
        }
        for (auto& v : out) v = std::sqrt (v / maxV);   // sqrt: easier to read quiet parts
        return out;
    }

    int findHit (const juce::AudioBuffer<float>& capture, double sr)
    {
        const int n = capture.getNumSamples();
        if (n == 0) return 0;
        const int frame = std::max (32, (int) (sr * 0.005));
        float peak = 0.0f;
        for (int i = 0; i + frame <= n; i += frame) peak = std::max (peak, rmsAt (capture, i, frame));
        if (peak <= 1.0e-6f) return 0;
        // First frame that rises above 20% of the loudest frame, then walk back to where it starts.
        const float thr = peak * 0.2f;
        int hit = 0;
        for (int i = 0; i + frame <= n; i += frame)
            if (rmsAt (capture, i, frame) >= thr) { hit = i; break; }
        const float quiet = peak * 0.04f;
        while (hit > frame && rmsAt (capture, hit - frame, frame) > quiet) hit -= frame;
        return std::max (0, hit - frame);
    }

    Rendered render (const juce::AudioBuffer<float>& capture, int hitSample, double sr, double bpm, const Settings& s)
    {
        Rendered r;
        r.sampleRate = sr;
        r.bpm = bpm = juce::jlimit (40.0, 240.0, bpm > 0.0 ? bpm : 120.0);
        const int capLen = capture.getNumSamples();
        if (capLen == 0 || sr <= 0.0) return r;
        hitSample = juce::jlimit (0, capLen - 1, hitSample);

        const double beat = 60.0 / bpm;
        const int total = (int) std::round (lengthBeats (s.length) * beat * sr);        // swell + gap, ends on the hit
        const int gap = std::min (total / 2, (int) (s.gapMs * 0.001 * sr));
        const int swellLen = total - gap;

        // 1. The source: the hit itself (first ~1.2 s of it), mixed to stereo.
        const int srcLen = std::min (capLen - hitSample, (int) (sr * 1.2));
        juce::AudioBuffer<float> src (2, std::max (1, srcLen));
        for (int ch = 0; ch < 2; ++ch)
            src.copyFrom (ch, 0, capture, std::min (ch, capture.getNumChannels() - 1), hitSample, srcLen);
        // short fade-out so the reverb input ends cleanly
        src.applyGainRamp (std::max (0, srcLen - (int) (sr * 0.03)), std::min (srcLen, (int) (sr * 0.03)), 1.0f, 0.0f);

        // 2. Reverb it (wet only).
        const auto ir = makeIr (s, sr);
        std::vector<float> wet[2];
        for (int ch = 0; ch < 2; ++ch)
            wet[ch] = convolve (src.getReadPointer (ch), src.getNumSamples(), ir.getReadPointer (ch), ir.getNumSamples());
        const int wetLen = (int) wet[0].size();

        // 3. Width (mid/side) then reverse: the end of the reversed reverb is the moment the hit begins.
        for (int i = 0; i < wetLen; ++i)
        {
            const float m = 0.5f * (wet[0][(size_t) i] + wet[1][(size_t) i]);
            const float sd = 0.5f * (wet[0][(size_t) i] - wet[1][(size_t) i]) * s.width;
            wet[0][(size_t) i] = m + sd; wet[1][(size_t) i] = m - sd;
        }
        juce::AudioBuffer<float> sw (2, swellLen);
        sw.clear();
        for (int ch = 0; ch < 2; ++ch)
        {
            float* d = sw.getWritePointer (ch);
            for (int i = 0; i < swellLen; ++i)
            {
                const int fromEnd = swellLen - 1 - i;          // 0 at the last sample of the swell
                d[i] = fromEnd < wetLen ? wet[ch][(size_t) fromEnd] : 0.0f;
            }
        }

        // 4. Shape: curve, tremolo locked to the beat grid (the last step ends on the hit), duck.
        const double tremBeats = tremoloBeats (s.tremolo);
        const int step = tremBeats > 0.0 ? std::max (1, (int) std::round (tremBeats * beat * sr)) : 0;
        const int ramp = std::max (1, (int) (sr * 0.004));
        for (int i = 0; i < swellLen; ++i)
        {
            float g = curveAt (s.curve, (float) (i + 1) / (float) swellLen);
            if (step > 0)
            {
                // Steps are laid out back from the hit, so a step always starts exactly on the grid.
                const int pos = ((i - total) % step + step) % step;
                const int on = step / 2;
                float gate = pos < on ? 1.0f : 0.0f;
                if (pos < ramp) gate = (float) pos / (float) ramp;
                else if (pos >= on && pos < on + ramp) gate = 1.0f - (float) (pos - on) / (float) ramp;
                g *= 1.0f - s.depth * (1.0f - gate);
            }
            if (s.duck > 0.0f)
            {
                const float tail = (float) i / (float) swellLen;
                if (tail > 0.85f) g *= 1.0f - s.duck * 0.7f * (tail - 0.85f) / 0.15f;
            }
            sw.setSample (0, i, sw.getSample (0, i) * g);
            sw.setSample (1, i, sw.getSample (1, i) * g);
        }
        // last few ms fade into the gap
        sw.applyGainRamp (std::max (0, swellLen - ramp), std::min (swellLen, ramp), 1.0f, 0.0f);

        // Level: swell peak at about -2 dBFS before Output.
        const float pk = std::max (sw.getMagnitude (0, 0, swellLen), sw.getMagnitude (1, 0, swellLen));
        if (pk > 1.0e-6f) sw.applyGain (juce::Decibels::decibelsToGain (-2.0f) / pk);

        // 5. Assemble: swell, gap, then (optionally) the hit itself.
        const bool withHit = s.hitDb > -59.0f;
        const int hitLen = withHit ? std::min (capLen - hitSample, (int) (sr * 2.5)) : 0;
        r.audio.setSize (2, total + hitLen);
        r.audio.clear();
        for (int ch = 0; ch < 2; ++ch) r.audio.copyFrom (ch, 0, sw, ch, 0, swellLen);
        r.hitSample = total;
        if (withHit && hitLen > 0)
        {
            const float hg = juce::Decibels::decibelsToGain (s.hitDb);
            for (int ch = 0; ch < 2; ++ch)
                r.audio.addFrom (ch, total, capture, std::min (ch, capture.getNumChannels() - 1), hitSample, hitLen, hg);
            r.audio.applyGainRamp (total + hitLen - std::min (hitLen, (int) (sr * 0.05)), std::min (hitLen, (int) (sr * 0.05)), 1.0f, 0.0f);
        }

        // 6. Output gain + safety: never past -0.3 dBFS, never NaN.
        r.audio.applyGain (juce::Decibels::decibelsToGain (s.outputDb));
        const float ceil = juce::Decibels::decibelsToGain (-0.3f);
        const float mag = r.audio.getMagnitude (0, r.audio.getNumSamples());
        if (mag > ceil) r.audio.applyGain (ceil / mag);
        for (int ch = 0; ch < 2; ++ch)
        {
            float* d = r.audio.getWritePointer (ch);
            for (int i = 0; i < r.audio.getNumSamples(); ++i) if (! std::isfinite (d[i])) d[i] = 0.0f;
        }

        r.swellPeaks = peaks (r.audio, 0, total, 160);
        r.hitPeaks = peaks (capture, hitSample, std::min (capLen, hitSample + (int) (sr * 1.5)), 40);
        return r;
    }
}
