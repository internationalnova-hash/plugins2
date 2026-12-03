#include "Host.h"
#include <cmath>
#include <iostream>

namespace claims
{
    static int frames (double s, double sr = kSR) { return (int) std::lround (s * sr); }

    // ── signals ─────────────────────────────────────────────────────────────
    Buffer sine (double hz, double seconds, float amp, double sr)
    {
        Buffer b (2, frames (seconds, sr));
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const float v = amp * (float) std::sin (2 * juce::MathConstants<double>::pi * hz * i / sr);
            b.setSample (0, i, v); b.setSample (1, i, v);
        }
        return b;
    }
    Buffer noise (double seconds, float amp, juce::uint32 seed)
    {
        Buffer b (2, frames (seconds)); juce::Random r ((juce::int64) seed);
        for (int i = 0; i < b.getNumSamples(); ++i) { const float v = amp * (r.nextFloat() * 2 - 1) * 1.7f; b.setSample (0, i, v); b.setSample (1, i, v); }
        return b;
    }
    Buffer monoNoise (double s, float amp) { return noise (s, amp); }
    Buffer stereoDecor (double seconds, float amp)
    {
        Buffer b (2, frames (seconds)); juce::Random r (7);
        for (int i = 0; i < b.getNumSamples(); ++i) { b.setSample (0, i, amp * (r.nextFloat() * 2 - 1) * 1.7f); b.setSample (1, i, amp * (r.nextFloat() * 2 - 1) * 1.7f); }
        return b;
    }
    Buffer pink (double seconds, float amp, juce::uint32 seed)
    {
        Buffer b (2, frames (seconds)); juce::Random r ((juce::int64) seed);
        double b0 = 0, b1 = 0, b2 = 0, b3 = 0, b4 = 0, b5 = 0, b6 = 0;
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const double w = r.nextFloat() * 2 - 1;
            b0 = 0.99886 * b0 + w * 0.0555179; b1 = 0.99332 * b1 + w * 0.0750759; b2 = 0.96900 * b2 + w * 0.1538520;
            b3 = 0.86650 * b3 + w * 0.3104856; b4 = 0.55000 * b4 + w * 0.5329522; b5 = -0.7616 * b5 - w * 0.0168980;
            const double p = b0 + b1 + b2 + b3 + b4 + b5 + b6 + w * 0.5362; b6 = w * 0.115926;
            const float v = (float) (amp * p * 0.25); b.setSample (0, i, v); b.setSample (1, i, v);
        }
        return b;
    }
    Buffer impulse (double seconds, int at) { Buffer b (2, frames (seconds)); b.clear(); b.setSample (0, at, 0.5f); b.setSample (1, at, 0.5f); return b; }
    Buffer silence (double seconds) { Buffer b (2, frames (seconds)); b.clear(); return b; }
    Buffer drumLoop (double seconds, double bpm)
    {
        Buffer b (2, frames (seconds)); b.clear(); juce::Random r (3);
        const double beat = 60.0 / bpm;
        for (double t = 0; t < seconds; t += beat / 2)
        {
            const int step = (int) std::lround (t / (beat / 2));
            const int at = frames (t);
            for (int i = 0; i < frames (0.25) && at + i < b.getNumSamples(); ++i)
            {
                const double s = i / kSR;
                float v = 0;
                if (step % 4 == 0) v += 0.8f * (float) (std::sin (2 * juce::MathConstants<double>::pi * (50 + 120 * std::exp (-s * 40)) * s) * std::exp (-s * 9));   // kick
                if (step % 4 == 2) v += 0.5f * (float) ((r.nextFloat() * 2 - 1) * std::exp (-s * 22) + 0.4 * std::sin (2 * juce::MathConstants<double>::pi * 190 * s) * std::exp (-s * 18)); // snare
                v += 0.12f * (float) ((r.nextFloat() * 2 - 1) * std::exp (-s * 120));                                                                               // hat
                b.addSample (0, at + i, v); b.addSample (1, at + i, v);
            }
        }
        return b;
    }
    Buffer burst (double hz, double onSec, double offSec, int reps, float loud, float quiet)
    {
        const int on = frames (onSec), off = frames (offSec);
        Buffer b (2, (on + off) * reps);
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const bool isLoud = (i % (on + off)) < on;
            const float v = (isLoud ? loud : quiet) * (float) std::sin (2 * juce::MathConstants<double>::pi * hz * i / kSR);
            b.setSample (0, i, v); b.setSample (1, i, v);
        }
        return b;
    }
    Buffer chord (std::vector<int> midi, double seconds, float amp)
    {
        Buffer b (2, frames (seconds)); b.clear();
        for (int p : midi)
        {
            const double f = 440.0 * std::pow (2.0, (p - 69) / 12.0);
            for (int i = 0; i < b.getNumSamples(); ++i)
            {
                double s = 0; for (int h = 1; h <= 6; ++h) s += std::pow (0.55, h - 1) * std::sin (2 * juce::MathConstants<double>::pi * f * h * i / kSR);
                const float v = (float) (amp * s); b.addSample (0, i, v); b.addSample (1, i, v);
            }
        }
        return b;
    }
    Buffer voiceLike (double seconds, double hz, float amp)
    {
        // glottal pulse train through three vowel formants ("ah"), slight vibrato
        Buffer b (2, frames (seconds)); b.clear();
        double ph = 0;
        juce::dsp::IIR::Filter<float> f1, f2, f3;
        f1.coefficients = juce::dsp::IIR::Coefficients<float>::makeBandPass (kSR, 730, 6);
        f2.coefficients = juce::dsp::IIR::Coefficients<float>::makeBandPass (kSR, 1090, 8);
        f3.coefficients = juce::dsp::IIR::Coefficients<float>::makeBandPass (kSR, 2440, 10);
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const double f = hz * (1 + 0.006 * std::sin (2 * juce::MathConstants<double>::pi * 5.5 * i / kSR));
            ph += f / kSR; float src = 0;
            if (ph >= 1) { ph -= 1; src = 1; }
            const float v = amp * (3 * f1.processSample (src) + 2 * f2.processSample (src) + 1 * f3.processSample (src));
            b.setSample (0, i, v); b.setSample (1, i, v);
        }
        b.applyGain (amp / std::max (1e-6f, b.getRMSLevel (0, 0, b.getNumSamples())) * 0.5f);
        return b;
    }
    Buffer loadWav (const juce::File& f, double seconds)
    {
        juce::AudioFormatManager fm; fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (f));
        if (rd == nullptr) return silence (1);
        const int n = seconds > 0 ? std::min ((int) rd->lengthInSamples, frames (seconds, rd->sampleRate)) : (int) rd->lengthInSamples;
        Buffer raw ((int) rd->numChannels, n); rd->read (&raw, 0, n, 0, true, true);
        Buffer out (2, (int) (n * kSR / rd->sampleRate));
        for (int c = 0; c < 2; ++c)
        {
            juce::LagrangeInterpolator li;
            li.process (rd->sampleRate / kSR, raw.getReadPointer (std::min (c, raw.getNumChannels() - 1)), out.getWritePointer (c), out.getNumSamples());
        }
        return out;
    }

    static juce::File audioDir() { return juce::File (__FILE__).getParentDirectory().getParentDirectory().getChildFile ("audio"); }
    static Buffer slice (const Buffer& b, double seconds, double startSec)
    {
        const int from = juce::jlimit (0, b.getNumSamples(), frames (startSec)), n = juce::jlimit (0, b.getNumSamples() - from, frames (seconds));
        Buffer o (2, n); for (int c = 0; c < 2; ++c) o.copyFrom (c, 0, b, c, from, n); return o;
    }
    static Buffer cached (const char* name) { static std::map<juce::String, Buffer> m; auto& b = m[name]; if (b.getNumSamples() == 0) b = loadWav (audioDir().getChildFile (name)); return b; }
    Buffer realVocal (double s, double at) { return slice (cached ("vocal.wav"), s, at); }
    Buffer realDrums (double s, double at) { return slice (cached ("drums.wav"), s, at); }
    Buffer realMix   (double s, double at) { return slice (cached ("mix.wav"), s, at); }
    void saveWav (const Buffer& b, const juce::String& name)
    {
        auto f = audioDir().getSiblingFile ("listen").getChildFile (name + ".wav");
        f.getParentDirectory().createDirectory(); f.deleteFile();
        juce::WavAudioFormat wav;
        if (auto os = std::unique_ptr<juce::OutputStream> (f.createOutputStream()))
            if (auto w = std::unique_ptr<juce::AudioFormatWriter> (wav.createWriterFor (os.get(), kSR, 2, 24, {}, 0))) { os.release(); w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples()); }
    }
    std::vector<int>& clickPositions() { static std::vector<int> v; return v; }
    Buffer withClicks (const Buffer& in, int count, float size, juce::uint32 seed)
    {
        Buffer b (in); juce::Random r ((juce::int64) seed); clickPositions().clear();
        for (int k = 0; k < count; ++k)
        {
            const int at = (int) ((k + 0.5 + 0.3 * (r.nextFloat() - 0.5)) * b.getNumSamples() / count);
            clickPositions().push_back (at);
            for (int i = 0; i < 6 && at + i < b.getNumSamples(); ++i)      // a 6-sample spike, like a mouth click / digital tick
            { const float v = size * (i % 2 ? -0.7f : 1.f) * (1.f - i / 6.f); b.addSample (0, at + i, v); b.addSample (1, at + i, v); }
        }
        return b;
    }

    // ── measurements ───────────────────────────────────────────────────────
    static void range (const Buffer& b, int& from, int& to) { if (to < 0 || to > b.getNumSamples()) to = b.getNumSamples(); from = juce::jlimit (0, to, from); }
    static double dB (double v) { return 20 * std::log10 (std::max (v, 1e-12)); }

    double rmsDb (const Buffer& b, int from, int to)
    {
        range (b, from, to); double s = 0; int n = 0;
        for (int c = 0; c < b.getNumChannels(); ++c) for (int i = from; i < to; ++i) { s += (double) b.getSample (c, i) * b.getSample (c, i); ++n; }
        return dB (std::sqrt (s / std::max (1, n)));
    }
    double peakDb (const Buffer& b, int from, int to)
    {
        range (b, from, to); float m = 0;
        for (int c = 0; c < b.getNumChannels(); ++c) m = std::max (m, b.getMagnitude (c, from, to - from));
        return dB (m);
    }
    double toneDb (const Buffer& b, double hz, int from, int to)
    {
        range (b, from, to);
        const int n = to - from; if (n <= 0) return -240;
        double total = 0;
        for (int c = 0; c < b.getNumChannels(); ++c)
        {
            // Goertzel with a Hann window -> amplitude of that frequency
            const double w = 2 * juce::MathConstants<double>::pi * hz / kSR, coeff = 2 * std::cos (w);
            double s1 = 0, s2 = 0, wsum = 0;
            for (int i = 0; i < n; ++i)
            {
                const double win = 0.5 - 0.5 * std::cos (2 * juce::MathConstants<double>::pi * i / (n - 1));
                wsum += win;
                const double s0 = b.getSample (c, from + i) * win + coeff * s1 - s2; s2 = s1; s1 = s0;
            }
            const double re = s1 - s2 * std::cos (w), im = s2 * std::sin (w);
            total += 2 * std::sqrt (re * re + im * im) / wsum;
        }
        return dB (total / b.getNumChannels());
    }
    double bandDb (const Buffer& b, double lo, double hi, int from, int to)
    {
        range (b, from, to);
        const int order = 14, N = 1 << order;
        juce::dsp::FFT fft (order);
        std::vector<float> buf ((size_t) N * 2);
        double e = 0; int frames_ = 0;
        for (int start = from; start + N <= to; start += N / 2)
        {
            for (int c = 0; c < b.getNumChannels(); ++c)
            {
                std::fill (buf.begin(), buf.end(), 0.f);
                for (int i = 0; i < N; ++i) buf[(size_t) i] = b.getSample (c, start + i) * (float) (0.5 - 0.5 * std::cos (2 * juce::MathConstants<double>::pi * i / (N - 1)));
                fft.performFrequencyOnlyForwardTransform (buf.data());
                for (int k = 1; k < N / 2; ++k) { const double f = k * kSR / N; if (f >= lo && f < hi) e += (double) buf[(size_t) k] * buf[(size_t) k]; }
            }
            ++frames_;
        }
        return 10 * std::log10 (std::max (e / std::max (1, frames_), 1e-24));
    }
    double thdDb (const Buffer& b, double f0, int from, int to)
    {
        const double fund = std::pow (10.0, toneDb (b, f0, from, to) / 20);
        double h = 0; for (int k = 2; k <= 8; ++k) if (f0 * k < kSR / 2) { const double a = std::pow (10.0, toneDb (b, f0 * k, from, to) / 20); h += a * a; }
        return dB (std::sqrt (h) / std::max (fund, 1e-12));
    }
    double evenOddDb (const Buffer& b, double f0, int from, int to)
    {
        auto a = [&] (int k) { return std::pow (10.0, toneDb (b, f0 * k, from, to) / 20); };
        return dB ((a (2) + a (4)) / std::max (1e-12, a (3) + a (5)));
    }
    double correlation (const Buffer& b, int from, int to)
    {
        range (b, from, to); double lr = 0, ll = 0, rr = 0;
        for (int i = from; i < to; ++i) { const double l = b.getSample (0, i), r = b.getSample (1, i); lr += l * r; ll += l * l; rr += r * r; }
        return lr / std::sqrt (std::max (ll * rr, 1e-24));
    }
    double sideToMidDb (const Buffer& b, int from, int to)
    {
        range (b, from, to); double m = 0, s = 0;
        for (int i = from; i < to; ++i) { const double l = b.getSample (0, i), r = b.getSample (1, i); m += (l + r) * (l + r); s += (l - r) * (l - r); }
        return 10 * std::log10 (std::max (s, 1e-24) / std::max (m, 1e-24));
    }
    int latencySamples (const Buffer& in, const Buffer& out)
    {
        const int n = std::min (in.getNumSamples(), out.getNumSamples()), maxLag = std::min (n / 2, 20000);
        int best = 0; double bv = -1;
        for (int lag = 0; lag < maxLag; ++lag)
        {
            double s = 0; for (int i = 0; i + lag < n; i += 4) s += (double) in.getSample (0, i) * out.getSample (0, i + lag);
            if (s > bv) { bv = s; best = lag; }
        }
        return best;
    }
    double decaySeconds (const Buffer& b, double dropDb, int from)
    {
        // RMS in 10 ms windows from `from`; time until it falls dropDb below the first window's level
        const int w = (int) (0.01 * kSR);
        const double start = rmsDb (b, from, from + w);
        for (int i = from + w; i + w <= b.getNumSamples(); i += w)
            if (rmsDb (b, i, i + w) < start - dropDb) return (i - from) / kSR;
        return (b.getNumSamples() - from) / kSR;
    }
    std::vector<int> echoTimes (const Buffer& b, double minGapMs, double thresholdDb)
    {
        std::vector<int> out; const int w = 64, gap = (int) (minGapMs * kSR / 1000);
        const double peak = peakDb (b);
        int last = -gap;
        for (int i = 0; i + w < b.getNumSamples(); i += w)
            if (peakDb (b, i, i + w) > peak + thresholdDb && i - last >= gap) { out.push_back (i); last = i; }
        return out;
    }
    double pitchHz (const Buffer& b, int from, int to, double lo, double hi)
    {
        range (b, from, to);
        const int n = std::min (to - from, (int) (0.2 * kSR));
        const int minLag = (int) (kSR / hi), maxLag = (int) (kSR / lo);
        double best = 0; int bl = 0;
        for (int lag = minLag; lag <= maxLag; ++lag)
        {
            double s = 0, e = 0;
            for (int i = 0; i + lag < n; ++i) { const double a = b.getSample (0, from + i), c = b.getSample (0, from + i + lag); s += a * c; e += a * a + c * c; }
            const double r = 2 * s / std::max (e, 1e-12);
            if (r > best) { best = r; bl = lag; }
        }
        return bl > 0 && best > 0.5 ? kSR / bl : 0;
    }
    bool finite (const Buffer& b)
    {
        for (int c = 0; c < b.getNumChannels(); ++c) for (int i = 0; i < b.getNumSamples(); ++i) if (! std::isfinite (b.getSample (c, i))) return false;
        return true;
    }
    double crestDb (const Buffer& b, int from, int to) { return peakDb (b, from, to) - rmsDb (b, from, to); }
    double lufsI (const Buffer& b)
    {
        // K-weighting (shelf + high-pass), 400 ms blocks, absolute + relative gate
        Buffer k (b);
        for (int c = 0; c < k.getNumChannels(); ++c)
        {
            juce::dsp::IIR::Filter<float> sh, hp;
            sh.coefficients = juce::dsp::IIR::Coefficients<float>::makeHighShelf (kSR, 1500, 0.707f, juce::Decibels::decibelsToGain (4.0f));
            hp.coefficients = juce::dsp::IIR::Coefficients<float>::makeHighPass (kSR, 38, 0.5f);
            for (int i = 0; i < k.getNumSamples(); ++i) k.setSample (c, i, hp.processSample (sh.processSample (k.getSample (c, i))));
        }
        const int blk = (int) (0.4 * kSR), hop = blk / 4;
        std::vector<double> ms;
        for (int i = 0; i + blk <= k.getNumSamples(); i += hop)
        {
            double s = 0; for (int c = 0; c < k.getNumChannels(); ++c) for (int j = i; j < i + blk; ++j) s += (double) k.getSample (c, j) * k.getSample (c, j);
            ms.push_back (s / blk);
        }
        auto loud = [] (double m) { return -0.691 + 10 * std::log10 (std::max (m, 1e-24)); };
        double sum = 0; int n = 0; for (double m : ms) if (loud (m) > -70) { sum += m; ++n; }
        if (n == 0) return -70;
        const double rel = loud (sum / n) - 10;
        sum = 0; n = 0; for (double m : ms) if (loud (m) > rel) { sum += m; ++n; }
        return loud (sum / std::max (1, n));
    }
    double diffDb (const Buffer& a, const Buffer& b)
    {
        Buffer d (a); const int n = std::min (a.getNumSamples(), b.getNumSamples());
        for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) d.setSample (c, i, a.getSample (c, i) - b.getSample (c, i));
        return rmsDb (d, 0, n) - rmsDb (a, 0, n);
    }

    // ── plugin ──────────────────────────────────────────────────────────────
    struct Plugin::PlayHead : juce::AudioPlayHead
    {
        double bpm = 120, ppq = 0; bool playing = true;
        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo p; p.setBpm (bpm); p.setPpqPosition (ppq); p.setIsPlaying (playing);
            p.setTimeInSamples ((juce::int64) (ppq * 60.0 / bpm * kSR)); p.setTimeSignature (juce::AudioPlayHead::TimeSignature { 4, 4 });
            return p;
        }
    };

    Plugin::~Plugin() { if (p) { p->releaseResources(); p.reset(); } }

    std::unique_ptr<Plugin> Plugin::load (const juce::File& vst3, juce::String& error, double sampleRate)
    {
        static juce::AudioPluginFormatManager fm;
        static bool init = false;
        if (! init) { fm.addDefaultFormats(); init = true; }
        juce::OwnedArray<juce::PluginDescription> found;
        for (auto* fmt : fm.getFormats())
            if (fmt->getName() == "VST3") fmt->findAllTypesForFile (found, vst3.getFullPathName());
        if (found.isEmpty()) { error = "no plugin found in " + vst3.getFullPathName(); return nullptr; }
        auto inst = fm.createPluginInstance (*found[0], sampleRate, kBlock, error);
        if (inst == nullptr) return nullptr;
        auto pl = std::unique_ptr<Plugin> (new Plugin());
        pl->sr = sampleRate;
        pl->head = std::make_unique<PlayHead>();
        // stereo in/out where possible (instruments: no input)
        auto layout = inst->getBusesLayout();
        if (layout.inputBuses.size() > 0) layout.inputBuses.getReference (0) = juce::AudioChannelSet::stereo();
        if (layout.outputBuses.size() > 0) layout.outputBuses.getReference (0) = juce::AudioChannelSet::stereo();
        inst->setBusesLayout (layout);
        inst->setPlayHead (pl->head.get());
        inst->prepareToPlay (sampleRate, kBlock);
        pl->p = std::move (inst);
        return pl;
    }

    juce::StringArray Plugin::paramNames() const
    {
        juce::StringArray a; for (auto* q : p->getParameters()) a.add (q->getName (100)); return a;
    }

    juce::AudioProcessorParameter* Plugin::find (const juce::String& name) const
    {
        for (auto* q : p->getParameters()) if (q->getName (100).equalsIgnoreCase (name)) return q;
        for (auto* q : p->getParameters()) if (q->getName (100).containsIgnoreCase (name)) return q;
        return nullptr;
    }

    static float parseNum (const juce::String& t)
    {
        // "-12.0 dB", "1.2k", "350 Hz", "45%": first number, with k = x1000
        auto s = t.trim().toLowerCase();
        const auto num = s.initialSectionContainingOnly ("+-0123456789.");
        double v = num.getDoubleValue();
        if (s.substring (num.length()).trimStart().startsWith ("k")) v *= 1000;
        return (float) v;
    }

    bool Plugin::set (const juce::String& name, float real)
    {
        auto* q = find (name); if (q == nullptr) { std::cout << "      (no control named \"" << name << "\")" << std::endl; return false; }
        // the plugin's value text is monotonic in the normalised value. Find where the text reaches `real`
        // and where it passes it, and aim for the middle: a display that rounds (e.g. "0 st" for -0.49..+0.49)
        // must not leave us at the edge of the rounding range.
        const bool rising = parseNum (q->getText (1.f, 64)) >= parseNum (q->getText (0.f, 64));
        auto edge = [&] (bool strictly)
        {
            float lo = 0, hi = 1;
            for (int i = 0; i < 40; ++i)
            {
                const float mid = 0.5f * (lo + hi);
                const float v = parseNum (q->getText (mid, 64));
                const bool before = rising ? (strictly ? v <= real : v < real) : (strictly ? v >= real : v > real);
                if (before) lo = mid; else hi = mid;
            }
            return 0.5f * (lo + hi);
        };
        const float a = edge (false), b = edge (true);
        q->setValueNotifyingHost (juce::jlimit (0.f, 1.f, 0.5f * (a + b)));
        return true;
    }
    bool Plugin::setText (const juce::String& name, const juce::String& t)
    {
        auto* q = find (name); if (q == nullptr) { std::cout << "      (no control named \"" << name << "\")" << std::endl; return false; }
        const int steps = std::max (2, std::min (q->getNumSteps(), 4096));
        for (int i = 0; i < steps; ++i)
        {
            const float n = (float) i / (float) (steps - 1);
            if (q->getText (n, 64).trim().equalsIgnoreCase (t) || q->getText (n, 64).trim().startsWithIgnoreCase (t)) { q->setValueNotifyingHost (n); return true; }
        }
        std::cout << "      (\"" << name << "\" has no value \"" << t << "\")" << std::endl;
        return false;
    }
    bool Plugin::setNorm (const juce::String& name, float n) { auto* q = find (name); if (! q) return false; q->setValueNotifyingHost (n); return true; }
    juce::String Plugin::text (const juce::String& name) const { auto* q = find (name); return q ? q->getCurrentValueAsText() : juce::String ("?"); }

    void Plugin::reset()
    {
        for (auto* q : p->getParameters()) q->setValueNotifyingHost (q->getDefaultValue());
        p->releaseResources();
        p->prepareToPlay (sr, kBlock);
        p->reset();
        settle();
    }

    Buffer Plugin::run (const Buffer& in, juce::MidiBuffer* midiAll, double bpm, bool playing)
    {
        const int nCh = std::max (2, std::max (p->getTotalNumInputChannels(), p->getTotalNumOutputChannels()));
        Buffer out (2, in.getNumSamples()); out.clear();
        juce::AudioBuffer<float> blk (nCh, kBlock);
        head->bpm = bpm; head->playing = playing; head->ppq = 0;
        midiOut.clear();
        for (int pos = 0; pos < in.getNumSamples(); pos += kBlock)
        {
            const int n = std::min (kBlock, in.getNumSamples() - pos);
            blk.setSize (nCh, n, false, false, true); blk.clear();
            for (int c = 0; c < std::min (2, p->getTotalNumInputChannels()); ++c) blk.copyFrom (c, 0, in, c, pos, n);
            juce::MidiBuffer midi;
            if (midiAll != nullptr) for (const auto m : *midiAll) if (m.samplePosition >= pos && m.samplePosition < pos + n) midi.addEvent (m.getMessage(), m.samplePosition - pos);
            p->processBlock (blk, midi);
            for (const auto m : midi) midiOut.addEvent (m.getMessage(), pos + m.samplePosition);
            for (int c = 0; c < 2; ++c) out.copyFrom (c, pos, blk, std::min (c, nCh - 1), 0, n);
            head->ppq += n / sr * bpm / 60.0;
        }
        return out;
    }

    Buffer Plugin::runMidiNotes (std::vector<std::tuple<double, int, int, double>> notes, double seconds, double bpm)
    {
        juce::MidiBuffer m;
        for (auto& [t, pitch, vel, len] : notes)
        {
            m.addEvent (juce::MidiMessage::noteOn (1, pitch, (juce::uint8) vel), (int) (t * sr));
            m.addEvent (juce::MidiMessage::noteOff (1, pitch), (int) ((t + len) * sr));
        }
        return run (silence (seconds), &m, bpm);
    }

    std::vector<int> Plugin::notesOut (int from, int to) const
    {
        std::vector<int> v;
        for (const auto m : midiOut) if (m.getMessage().isNoteOn() && m.samplePosition >= from && m.samplePosition < to) v.push_back (m.getMessage().getNoteNumber());
        return v;
    }

    juce::MemoryBlock Plugin::state() { juce::MemoryBlock mb; p->getStateInformation (mb); return mb; }
    void Plugin::restore (const juce::MemoryBlock& mb) { p->setStateInformation (mb.getData(), (int) mb.getSize()); settle(); }
    void Plugin::settle()
    {
        // let the plugin's controller/message-thread updates land, then let one block apply them
        juce::MessageManager::getInstance()->runDispatchLoopUntil (150);
        juce::AudioBuffer<float> b (std::max (2, std::max (p->getTotalNumInputChannels(), p->getTotalNumOutputChannels())), kBlock); b.clear();
        juce::MidiBuffer m; p->processBlock (b, m);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
    }

    juce::String Plugin::dumpParams() const
    {
        juce::String s;
        for (auto* q : p->getParameters())
        {
            if (q->getName (100).startsWith ("MIDI CC ")) continue;
            const int steps = q->getNumSteps();
            s << "  " << q->getName (100) << "  [" << q->getText (0.f, 32) << " .. " << q->getText (1.f, 32) << "]  default " << q->getText (q->getDefaultValue(), 32);
            if (steps > 1 && steps <= 12) { s << "  {"; for (int i = 0; i < steps; ++i) s << (i ? ", " : "") << q->getText ((float) i / (steps - 1), 32); s << "}"; }
            s << "\n";
        }
        return s;
    }

    // ── report ──────────────────────────────────────────────────────────────
    bool Report::check (bool ok, const juce::String& claim, const juce::String& detail)
    {
        results.push_back ({ current, claim, ok, detail });
        std::cout << (ok ? "  PASS  " : "  FAIL  ") << claim << (detail.isNotEmpty() ? "  (" + detail + ")" : juce::String()) << std::endl;
        return ok;
    }
    bool Report::near (double got, double want, double tol, const juce::String& claim, const juce::String& unit)
    { return check (std::abs (got - want) <= tol, claim, juce::String (got, 2) + " " + unit + ", want " + juce::String (want, 2) + " +/- " + juce::String (tol, 2)); }
    bool Report::above (double got, double min, const juce::String& claim, const juce::String& unit)
    { return check (got > min, claim, juce::String (got, 2) + " " + unit + " > " + juce::String (min, 2)); }
    bool Report::below (double got, double max, const juce::String& claim, const juce::String& unit)
    { return check (got < max, claim, juce::String (got, 2) + " " + unit + " < " + juce::String (max, 2)); }

    std::map<juce::String, Spec>& specs() { static std::map<juce::String, Spec> m; return m; }
}
