// C++ port of Basic Pitch's note_creation.py (output_to_notes_polyphonic and helpers).
#include "Transcriber.h"
#include <algorithm>
#include <cmath>

namespace flip
{
    double frameToSeconds (int frame) noexcept
    {
        // librosa frames_to_time minus the per-window alignment correction (model_frames_to_time)
        const double t = frame * (double) kHop / kModelRate;
        const double windowOffset = (kHop / kModelRate) * (kFramesPerWin - (double) kWindow / kHop) + 0.0018;
        return t - windowOffset * std::floor ((double) frame / kFramesPerWin);
    }

    std::vector<float> resampleTo22k (const juce::AudioBuffer<float>& a, double rate)
    {
        const int n = a.getNumSamples(), ch = std::max (1, a.getNumChannels());
        std::vector<float> mono ((size_t) n);
        for (int i = 0; i < n; ++i)
        {
            float s = 0;
            for (int c = 0; c < a.getNumChannels(); ++c) s += a.getSample (c, i);
            mono[(size_t) i] = s / (float) ch;
        }
        if (std::abs (rate - kModelRate) < 0.5) return mono;
        // low-pass before decimating (Basic Pitch resamples with librosa's band-limited resampler)
        if (rate > kModelRate)
        {
            juce::IIRFilter lp1, lp2;
            const auto c = juce::IIRCoefficients::makeLowPass (rate, kModelRate * 0.45, 0.707);
            lp1.setCoefficients (c); lp2.setCoefficients (c);
            lp1.processSamples (mono.data(), n); lp2.processSamples (mono.data(), n);
        }
        const double ratio = rate / kModelRate;
        std::vector<float> out ((size_t) std::floor (n / ratio));
        juce::LagrangeInterpolator li;
        li.process (ratio, mono.data(), out.data(), (int) out.size());
        return out;
    }

    static int hzToIdx (float hz) { return (int) std::lround (12.0 * std::log2 (hz / 440.0) + 69.0 - kMidiOffset); }

    std::vector<NoteEvent> toNotes (const Posteriors& p, const NoteSettings& s)
    {
        const int T = p.frames, K = kKeys;
        std::vector<NoteEvent> notes;
        if (T < 3) return notes;
        std::vector<float> frames = p.note, onsets = p.onset;
        auto at = [K] (std::vector<float>& m, int t, int k) -> float& { return m[(size_t) t * K + (size_t) k]; };

        // constrain_frequency
        const int lo = s.minHz > 0 ? std::clamp (hzToIdx (s.minHz), 0, K) : 0;
        const int hi = s.maxHz > 0 ? std::clamp (hzToIdx (s.maxHz), 0, K) : K;
        for (int t = 0; t < T; ++t)
            for (int k = 0; k < K; ++k)
                if (k < lo || k >= hi) { at (frames, t, k) = 0; at (onsets, t, k) = 0; }

        // get_infered_onsets (n_diff = 2)
        if (s.inferOnsets)
        {
            std::vector<float> diff ((size_t) T * K, 0.0f);
            float maxDiff = 0, maxOn = 0;
            for (int t = 0; t < T; ++t)
                for (int k = 0; k < K; ++k)
                {
                    maxOn = std::max (maxOn, at (onsets, t, k));
                    if (t < 2) continue;
                    const float f = at (frames, t, k);
                    const float d = std::max (0.0f, std::min (f - at (frames, t - 1, k), f - at (frames, t - 2, k)));
                    diff[(size_t) t * K + k] = d;
                    maxDiff = std::max (maxDiff, d);
                }
            if (maxDiff > 0)
                for (size_t i = 0; i < diff.size(); ++i) onsets[i] = std::max (onsets[i], maxOn * diff[i] / maxDiff);
        }

        // onset peaks over time (argrelmax, axis 0) above the onset threshold, walked backwards in time
        struct Peak { int t, k; };
        std::vector<Peak> peaks;
        for (int t = 1; t < T - 1; ++t)
            for (int k = 0; k < K; ++k)
            {
                const float v = at (onsets, t, k);
                if (v >= s.onsetThreshold && v > at (onsets, t - 1, k) && v > at (onsets, t + 1, k)) peaks.push_back ({ t, k });
            }
        std::sort (peaks.begin(), peaks.end(), [] (const Peak& a, const Peak& b) { return a.t != b.t ? a.t > b.t : a.k > b.k; });

        const int minLen = (int) std::lround (s.minNoteMs / 1000.0 * (kModelRate / kHop));
        std::vector<float> energy = frames;
        auto clearAround = [&] (int t0, int t1, int k)
        {
            for (int t = t0; t < t1; ++t)
            {
                at (energy, t, k) = 0;
                if (k < K - 1) at (energy, t, k + 1) = 0;
                if (k > 0)     at (energy, t, k - 1) = 0;
            }
        };
        auto meanAmp = [&] (int t0, int t1, int k)
        {
            double sum = 0; for (int t = t0; t < t1; ++t) sum += p.note[(size_t) t * K + k];
            return (float) (sum / std::max (1, t1 - t0));
        };

        for (const auto& pk : peaks)
        {
            if (pk.t >= T - 1) continue;
            int i = pk.t + 1, kk = 0;
            while (i < T - 1 && kk < s.energyTol) { kk = at (energy, i, pk.k) < s.frameThreshold ? kk + 1 : 0; ++i; }
            i -= kk;
            if (i - pk.t <= minLen) continue;
            clearAround (pk.t, i, pk.k);
            notes.push_back ({ frameToSeconds (pk.t), frameToSeconds (i), pk.k + kMidiOffset, meanAmp (pk.t, i, pk.k) });
        }

        if (s.melodiaTrick)
        {
            for (int guard = 0; guard < 100000; ++guard)
            {
                // global max of the remaining energy
                size_t best = 0; float bv = 0;
                for (size_t q = 0; q < energy.size(); ++q) if (energy[q] > bv) { bv = energy[q]; best = q; }
                if (bv <= s.frameThreshold) break;
                const int mid = (int) (best / K), k = (int) (best % K);
                energy[best] = 0;
                int i = mid + 1, kk = 0;
                while (i < T - 1 && kk < s.energyTol)
                {
                    kk = at (energy, i, k) < s.frameThreshold ? kk + 1 : 0;
                    at (energy, i, k) = 0; if (k < K - 1) at (energy, i, k + 1) = 0; if (k > 0) at (energy, i, k - 1) = 0;
                    ++i;
                }
                const int iEnd = i - 1 - kk;
                i = mid - 1; kk = 0;
                while (i > 0 && kk < s.energyTol)
                {
                    kk = at (energy, i, k) < s.frameThreshold ? kk + 1 : 0;
                    at (energy, i, k) = 0; if (k < K - 1) at (energy, i, k + 1) = 0; if (k > 0) at (energy, i, k - 1) = 0;
                    --i;
                }
                const int iStart = i + 1 + kk;
                if (iEnd - iStart <= minLen) continue;
                notes.push_back ({ frameToSeconds (iStart), frameToSeconds (iEnd), k + kMidiOffset, meanAmp (iStart, iEnd, k) });
            }
        }
        std::sort (notes.begin(), notes.end(), [] (const NoteEvent& a, const NoteEvent& b) { return a.start != b.start ? a.start < b.start : a.pitch < b.pitch; });
        return notes;
    }
}
