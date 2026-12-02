#include "StutterEngine.h"
#include <juce_dsp/juce_dsp.h>
#include <cmath>
#include <algorithm>

namespace stutter
{
    namespace
    {
        float rmsAt (const juce::AudioBuffer<float>& b, int start, int len)
        {
            double s = 0.0; int n = 0;
            for (int ch = 0; ch < b.getNumChannels(); ++ch)
            {
                const float* d = b.getReadPointer (ch);
                for (int i = start; i < std::min (start + len, b.getNumSamples()); ++i) { s += (double) d[i] * d[i]; ++n; }
            }
            return n ? (float) std::sqrt (s / n) : 0.0f;
        }

        float sampleAt (const juce::AudioBuffer<float>& b, int ch, double pos)
        {
            const int i = (int) pos;
            if (i < 0 || i + 1 >= b.getNumSamples()) return 0.0f;
            const float f = (float) (pos - i);
            const float* d = b.getReadPointer (std::min (ch, b.getNumChannels() - 1));
            return d[i] + f * (d[i + 1] - d[i]);
        }

        // One slice of the word: resampled for pitch, short fades, gain and pan, optional rising lowpass.
        void writeSlice (juce::AudioBuffer<float>& dst, int at, int len, const juce::AudioBuffer<float>& src, double srcStart, double srcEnd,
                         double ratio, double ratioEnd, float gain, float pan, float lpHz, double sr)
        {
            const int fade = std::max (1, (int) (sr * 0.003));
            const float gl = gain * std::sqrt (0.5f * (1.0f - pan)) * 1.4142f, gr = gain * std::sqrt (0.5f * (1.0f + pan)) * 1.4142f;
            const float a = lpHz > 0.0f ? (float) std::exp (-2.0 * juce::MathConstants<double>::pi * std::min ((double) lpHz, sr * 0.45) / sr) : 0.0f;
            float zl = 0.0f, zr = 0.0f;
            double pos = srcStart;
            int written = 0;
            for (int j = 0; j < len && at + j < dst.getNumSamples(); ++j)
            {
                if (pos >= srcEnd) break;
                const double r = ratio + (ratioEnd - ratio) * ((double) j / std::max (1, len));
                float l = sampleAt (src, 0, pos), rr = sampleAt (src, 1, pos);
                pos += r;
                if (a > 0.0f) { zl = (1.0f - a) * l + a * zl; zr = (1.0f - a) * rr + a * zr; l = zl; rr = zr; }
                float env = 1.0f;
                if (j < fade) env = (float) j / (float) fade;
                written = j + 1;
                dst.addSample (0, at + j, l * gl * env);
                dst.addSample (1, at + j, rr * gr * env);
            }
            // fade out the tail of what was written
            for (int j = std::max (0, written - fade); j < written && at + j < dst.getNumSamples(); ++j)
            {
                const float env = (float) (written - j) / (float) fade;
                dst.setSample (0, at + j, dst.getSample (0, at + j) * env);
                dst.setSample (1, at + j, dst.getSample (1, at + j) * env);
            }
        }

        int nextPow2 (int n) { int p = 1; while (p < n) p <<= 1; return p; }
        std::vector<float> convolve (const float* x, int nx, const float* h, int nh)
        {
            const int outLen = nx + nh - 1, size = nextPow2 (outLen);
            juce::dsp::FFT fft ((int) std::round (std::log2 ((double) size)));
            std::vector<float> a ((size_t) size * 2, 0.0f), b ((size_t) size * 2, 0.0f);
            std::copy (x, x + nx, a.begin()); std::copy (h, h + nh, b.begin());
            fft.performRealOnlyForwardTransform (a.data()); fft.performRealOnlyForwardTransform (b.data());
            for (int k = 0; k <= size / 2; ++k)
            {
                const float ar = a[(size_t) (2 * k)], ai = a[(size_t) (2 * k + 1)], br = b[(size_t) (2 * k)], bi = b[(size_t) (2 * k + 1)];
                a[(size_t) (2 * k)] = ar * br - ai * bi; a[(size_t) (2 * k + 1)] = ar * bi + ai * br;
            }
            fft.performRealOnlyInverseTransform (a.data());
            a.resize ((size_t) outLen);
            return a;
        }
    }

    std::vector<float> peaks (const juce::AudioBuffer<float>& b, int start, int end, int points)
    {
        std::vector<float> out ((size_t) std::max (0, points), 0.0f);
        start = juce::jlimit (0, b.getNumSamples(), start); end = juce::jlimit (start, b.getNumSamples(), end);
        if (points <= 0 || end <= start) return out;
        const double per = (double) (end - start) / points;
        float mx = 1.0e-9f;
        for (int p = 0; p < points; ++p)
        {
            const int a = start + (int) (p * per), z = std::max (a + 1, start + (int) ((p + 1) * per));
            float m = 0.0f;
            for (int ch = 0; ch < b.getNumChannels(); ++ch) { const float* d = b.getReadPointer (ch); for (int i = a; i < std::min (z, end); ++i) m = std::max (m, std::abs (d[i])); }
            out[(size_t) p] = m; mx = std::max (mx, m);
        }
        for (auto& v : out) v = std::sqrt (v / mx);
        return out;
    }

    std::vector<Word> findWords (const juce::AudioBuffer<float>& cap, double sr)
    {
        std::vector<Word> words;
        const int n = cap.getNumSamples();
        const int frame = std::max (64, (int) (sr * 0.01));
        if (n < frame) return words;
        std::vector<float> env;
        for (int i = 0; i + frame <= n; i += frame) env.push_back (rmsAt (cap, i, frame));
        const float peak = *std::max_element (env.begin(), env.end());
        if (peak < 1.0e-5f) return words;
        const float thr = std::max (peak * 0.08f, 0.003f);
        const int minGap = 6, minLen = 7;            // frames: 60 ms gap, 70 ms word
        int i = 0;
        while (i < (int) env.size())
        {
            while (i < (int) env.size() && env[(size_t) i] < thr) ++i;
            if (i >= (int) env.size()) break;
            int s = i, quiet = 0, e = i;
            while (i < (int) env.size())
            {
                if (env[(size_t) i] < thr) { if (++quiet >= minGap) break; }
                else { quiet = 0; e = i; }
                ++i;
            }
            if (e - s + 1 >= minLen)
                words.push_back ({ std::max (0, s * frame - frame), std::min (n, (e + 1) * frame + 3 * frame) });
        }
        // snap starts to a zero crossing so the first repeat doesn't click
        for (auto& w : words)
        {
            const float* d = cap.getReadPointer (0);
            for (int k = w.start; k < std::min (w.start + frame, n - 1); ++k)
                if ((d[k] <= 0.0f && d[k + 1] > 0.0f) || (d[k] >= 0.0f && d[k + 1] < 0.0f)) { w.start = k; break; }
        }
        if (words.size() > 16) words.resize (16);
        return words;
    }

    Rendered render (const juce::AudioBuffer<float>& cap, Word word, double sr, double bpm, const Settings& s)
    {
        Rendered r;
        r.sampleRate = sr;
        r.bpm = bpm = juce::jlimit (40.0, 240.0, bpm > 0.0 ? bpm : 120.0);
        const int n = cap.getNumSamples();
        word.start = juce::jlimit (0, std::max (0, n - 2), word.start);
        word.end = juce::jlimit (word.start + 1, n, word.end);
        if (n < 2 || sr <= 0.0) return r;
        const double wl = (word.end - word.start) / sr;
        const double beat = 60.0 / bpm;

        // 1. The steps on the grid.
        const int reps = juce::jlimit (2, 32, s.repeats);
        const double base = rateBeats (s.rate) * beat;
        const float accel = s.mode == Mode::roll ? std::max (s.accel, 0.6f) : s.accel;
        double t = 0.0;
        for (int k = 0; k < reps; ++k)
        {
            const float frac = reps > 1 ? (float) k / (float) (reps - 1) : 0.0f;
            Step st;
            st.start = t;
            st.length = base * std::pow (0.5, (double) accel * frac);
            st.gain = 1.0f - s.fadeIn * (1.0f - frac);
            if (s.mode == Mode::roll) st.gain *= 0.55f + 0.45f * frac;
            st.pitch = s.pitch * frac;
            st.pan = (k % 2 == 0 ? -1.0f : 1.0f) * s.pan;
            r.steps.push_back (st);
            t += st.length;
        }
        // keep the full word on a 16th-note line
        const double sixteenth = 0.25 * beat;
        const double repEnd = std::ceil (t / sixteenth - 1.0e-6) * sixteenth;
        const bool landWord = s.mode != Mode::gate;
        const double tail = std::min (0.35, (n - word.end) / sr);
        r.wordAt = repEnd;
        r.wordLength = landWord ? wl + tail : 0.0;
        r.total = repEnd + r.wordLength;

        // 2. Swell in: one beat of reverse reverb before the downbeat.
        r.leadIn = s.swellIn ? (int) std::round (beat * sr) : 0;
        r.audio.setSize (2, r.leadIn + (int) std::ceil (r.total * sr) + 8);
        r.audio.clear();
        const int zero = r.leadIn;

        // 3. Repeats
        for (int k = 0; k < reps; ++k)
        {
            const auto& st = r.steps[(size_t) k];
            const float frac = reps > 1 ? (float) k / (float) (reps - 1) : 0.0f;
            const int at = zero + (int) std::round (st.start * sr);
            const int len = std::max (1, (int) std::round (st.length * s.gate * sr));
            double ratio = std::pow (2.0, st.pitch / 12.0), ratioEnd = ratio;
            if (s.tapeStop && k == reps - 1) ratioEnd = ratio * 0.2;
            const float lp = s.filterRise ? 500.0f * std::pow (36.0f, frac) : 0.0f;
            double srcStart = word.start, srcEnd = word.end;
            if (s.mode == Mode::gate) { srcStart = word.start + st.start * sr * ratio; srcEnd = n; }   // play on through the phrase
            writeSlice (r.audio, at, len, cap, srcStart, srcEnd, ratio, ratioEnd, st.gain, st.pan, lp, sr);
        }
        const int repEndSample = zero + (int) std::round (repEnd * sr);

        // 4. Colour the repeats (not the word that lands)
        if (s.phone)
        {
            const float aH = (float) std::exp (-2.0 * juce::MathConstants<double>::pi * 450.0 / sr), aL = (float) std::exp (-2.0 * juce::MathConstants<double>::pi * 3200.0 / sr);
            for (int ch = 0; ch < 2; ++ch)
            {
                float* d = r.audio.getWritePointer (ch);
                float lp = 0.0f, hp = 0.0f, prev = 0.0f;
                for (int i = zero; i < repEndSample; ++i)
                {
                    lp = (1.0f - aL) * d[i] + aL * lp;
                    const float y = aH * (hp + lp - prev); hp = y; prev = lp;
                    d[i] = std::tanh (2.5f * y) * 0.6f;
                }
            }
        }
        if (s.chorus)
        {
            const int region = repEndSample - zero;
            juce::AudioBuffer<float> dry (2, std::max (1, region));
            for (int ch = 0; ch < 2; ++ch) dry.copyFrom (ch, 0, r.audio, ch, zero, region);
            for (int ch = 0; ch < 2; ++ch)
            {
                float* d = r.audio.getWritePointer (ch);
                const float* x = dry.getReadPointer (ch);
                const double rate = ch == 0 ? 0.8 : 1.1, base0 = sr * (ch == 0 ? 0.012 : 0.017), depth = sr * 0.003;
                for (int i = 0; i < region; ++i)
                {
                    const double dly = base0 + depth * std::sin (2.0 * juce::MathConstants<double>::pi * rate * i / sr);
                    const double p = i - dly;
                    float v = 0.0f;
                    if (p >= 0.0) { const int ip = (int) p; const float f = (float) (p - ip); v = x[ip] + f * (x[std::min (ip + 1, region - 1)] - x[ip]); }
                    d[zero + i] = 0.75f * x[i] + 0.55f * v;
                }
            }
        }

        // 5. The full word lands after the repeats
        if (landWord)
            writeSlice (r.audio, repEndSample, (int) std::round ((wl + tail) * sr), cap, word.start, std::min ((double) n, word.end + tail * sr), 1.0, 1.0, 1.0f, 0.0f, 0.0f, sr);

        // 6. Swell in: reverse reverb of the first slice, rising into the downbeat
        if (s.swellIn && r.leadIn > 0)
        {
            const int sl = std::min (word.end - word.start, (int) (sr * 0.5));
            juce::Random rnd (0x5717);
            const int irLen = (int) (sr * 1.6);
            std::vector<float> ir ((size_t) irLen);
            for (int i = 0; i < irLen; ++i) ir[(size_t) i] = (rnd.nextFloat() * 2.0f - 1.0f) * (float) std::exp (-4.3 * i / (double) irLen) * std::min (1.0f, i / (float) (sr * 0.01));
            for (int ch = 0; ch < 2; ++ch)
            {
                auto wet = convolve (cap.getReadPointer (std::min (ch, cap.getNumChannels() - 1)) + word.start, sl, ir.data(), irLen);
                float pk = 1.0e-6f; for (float v : wet) pk = std::max (pk, std::abs (v));
                float* d = r.audio.getWritePointer (ch);
                for (int i = 0; i < r.leadIn; ++i)
                {
                    const int fromEnd = r.leadIn - 1 - i;
                    const float x = (float) (i + 1) / (float) r.leadIn;
                    d[i] = fromEnd < (int) wet.size() ? wet[(size_t) fromEnd] / pk * 0.7f * x * x : 0.0f;
                }
            }
        }

        // 7. Level: peak at -1 dBFS, then Output, never NaN
        const float mag = r.audio.getMagnitude (0, r.audio.getNumSamples());
        if (mag > 1.0e-6f) r.audio.applyGain (juce::Decibels::decibelsToGain (-1.0f) / mag);
        r.audio.applyGain (juce::Decibels::decibelsToGain (s.outputDb));
        const float ceil = juce::Decibels::decibelsToGain (-0.3f), m2 = r.audio.getMagnitude (0, r.audio.getNumSamples());
        if (m2 > ceil) r.audio.applyGain (ceil / m2);
        for (int ch = 0; ch < 2; ++ch) { float* d = r.audio.getWritePointer (ch); for (int i = 0; i < r.audio.getNumSamples(); ++i) if (! std::isfinite (d[i])) d[i] = 0.0f; }
        return r;
    }
}
