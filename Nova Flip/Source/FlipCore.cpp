#include "FlipCore.h"
#include <algorithm>
#include <cmath>
#include <numeric>

namespace flip
{
    const char* partLabel (int k) noexcept
    {
        static const char* n[kNumPartKinds] = { "Counter-melody", "Bassline", "808", "Chords under it", "Harmony", "Arp" };
        return n[juce::jlimit (0, kNumPartKinds - 1, k)];
    }

    // ── tempo ───────────────────────────────────────────────────────────────
    static double bpmFromName (const juce::String& name)
    {
        // tokens separated by anything not a letter/digit; "150", "150bpm", "bpm150"
        juce::StringArray toks;
        toks.addTokens (name.upToLastOccurrenceOf (".", false, false).toLowerCase(), " _-.()[]{}#,", "");
        for (auto t : toks)
        {
            const bool tagged = t.contains ("bpm");
            t = t.removeCharacters ("bpm");
            if (t.isEmpty() || ! t.containsOnly ("0123456789.")) continue;
            const double v = t.getDoubleValue();
            if (v >= 60 && v <= 200 && (tagged || t.containsOnly ("0123456789"))) return v;
        }
        return 0;
    }

    static double onsetScore (const std::vector<NoteEvent>& ev, double bpm)
    {
        // how well the note starts line up with a beat grid of this tempo (any phase)
        const double beat = 60.0 / bpm;
        double best = 0;
        for (int ph = 0; ph < 8; ++ph)
        {
            const double off = ph * beat / 8.0;
            double s = 0, tot = 0;
            for (auto& e : ev)
            {
                const double x = (e.start - off) / (beat / 2.0);          // 8th-note grid
                const double d = std::abs (x - std::round (x));
                s += e.amplitude * std::exp (-d * d / 0.02);
                tot += e.amplitude;
            }
            best = std::max (best, tot > 0 ? s / tot : 0.0);
        }
        return best;
    }

    double guessBpm (const std::vector<NoteEvent>& ev, double seconds, const juce::String& fileName, double hostBpm, juce::String& from)
    {
        if (const double b = bpmFromName (fileName); b > 0) { from = "the file name"; return b; }
        // loops are whole bars: tempos that make the sample 1/2/4/8/16 bars long
        double bestBpm = 0, bestScore = -1;
        for (int bars : { 1, 2, 4, 8, 16 })
        {
            double b = bars * 4 * 60.0 / std::max (0.1, seconds);
            while (b < 70) b *= 2;
            while (b > 180) b /= 2;
            const double sc = onsetScore (ev, b) + (b >= 80 && b <= 160 ? 0.02 : 0.0);
            if (sc > bestScore) { bestScore = sc; bestBpm = b; }
        }
        if (bestScore > 0.55 && ev.size() >= 4) { from = "the sample"; return std::round (bestBpm * 10.0) / 10.0; }
        from = "your session";
        return hostBpm > 0 ? hostBpm : 120.0;
    }

    // ── cleanup ─────────────────────────────────────────────────────────────
    static double overlap (const NoteEvent& a, const NoteEvent& b)
    {
        return std::max (0.0, std::min (a.end, b.end) - std::max (a.start, b.start));
    }

    std::vector<NoteEvent> removeGhosts (std::vector<NoteEvent> ev, float sens)
    {
        const float ratio = 0.85f - 0.4f * sens;     // 0.55 -> 0.63: a copy this much quieter is an overtone
        std::vector<bool> drop (ev.size(), false);
        for (size_t i = 0; i < ev.size(); ++i)
            for (size_t j = 0; j < ev.size(); ++j)
            {
                if (i == j) continue;
                const int d = ev[i].pitch - ev[j].pitch;
                if (d != 12 && d != 19 && d != 24) continue;
                const double len = ev[i].end - ev[i].start;
                if (overlap (ev[i], ev[j]) >= 0.6 * len && ev[i].amplitude < ev[j].amplitude * ratio) { drop[i] = true; break; }
            }
        std::vector<NoteEvent> out;
        for (size_t i = 0; i < ev.size(); ++i) if (! drop[i]) out.push_back (ev[i]);
        return out;
    }

    static std::vector<MNote> keepLine (const std::vector<MNote>& in, bool top)
    {
        std::vector<MNote> out;
        for (size_t i = 0; i < in.size(); ++i)
        {
            bool hidden = false;
            for (size_t j = 0; j < in.size() && ! hidden; ++j)
            {
                if (i == j) continue;
                const bool beats = top ? in[j].pitch > in[i].pitch : in[j].pitch < in[i].pitch;
                if (! beats) continue;
                const double ov = std::max (0.0, std::min (in[i].start + in[i].len, in[j].start + in[j].len) - std::max (in[i].start, in[j].start));
                hidden = ov >= 0.5 * in[i].len;
            }
            if (! hidden) out.push_back (in[i]);
        }
        return out;
    }
    std::vector<MNote> topLine (const std::vector<MNote>& n) { return keepLine (n, true); }
    std::vector<MNote> bottomLine (const std::vector<MNote>& n) { return keepLine (n, false); }

    static std::vector<Chord> chordsPerBar (const std::vector<MNote>& notes, double lengthBeats)
    {
        std::vector<Chord> out;
        const int bars = std::max (1, (int) std::ceil (lengthBeats / 4.0 - 1e-6));
        for (int b = 0; b < bars; ++b)
        {
            std::array<double, 12> w {};
            const double s0 = b * 4.0, s1 = s0 + 4.0;
            for (auto& n : notes)
            {
                const double ov = std::max (0.0, std::min (n.start + n.len, s1) - std::max (n.start, s0));
                // low notes say more about the chord
                if (ov > 0) w[(size_t) (n.pitch % 12)] += ov * n.vel / 127.0 * (n.pitch < 55 ? 1.6 : 1.0);
            }
            if (std::accumulate (w.begin(), w.end(), 0.0) <= 0) { if (! out.empty()) { auto c = out.back(); c.start = s0; out.push_back (c); } continue; }
            int bestRoot = 0; bool bestMinor = false; double best = -1e9;
            for (int r = 0; r < 12; ++r)
                for (int m = 0; m < 2; ++m)
                {
                    const int third = m ? 3 : 4;
                    const double sc = w[(size_t) r] * 1.2 + w[(size_t) ((r + third) % 12)] + w[(size_t) ((r + 7) % 12)] * 0.9
                                    - 0.6 * (w[(size_t) ((r + (m ? 4 : 3)) % 12)]) - 0.3 * w[(size_t) ((r + 1) % 12)] - 0.3 * w[(size_t) ((r + 6) % 12)];
                    if (sc > best) { best = sc; bestRoot = r; bestMinor = m == 1; }
                }
            Chord c; c.start = s0; c.len = 4; c.root = bestRoot;
            c.pcs = { bestRoot, (bestRoot + (bestMinor ? 3 : 4)) % 12, (bestRoot + 7) % 12 };
            out.push_back (c);
        }
        return out;
    }

    Analysis analyse (const Posteriors& p, double seconds, const juce::String& fileName, double hostBpm, const CleanParams& c)
    {
        Analysis a;
        a.seconds = seconds;
        NoteSettings ns;
        ns.onsetThreshold = 0.68f - 0.36f * c.sensitivity;
        ns.frameThreshold = 0.42f - 0.24f * c.sensitivity;
        ns.minNoteMs = c.minNoteMs;
        auto ev = removeGhosts (toNotes (p, ns), c.sensitivity);
        if (ev.empty()) { a.message = "No notes found in this sample - try more Sensitivity, or a sample with a clear melody or chords."; return a; }

        a.bpm = guessBpm (ev, seconds, fileName, hostBpm, a.bpmFrom);
        const double bps = a.bpm / 60.0;
        const double rawBeats = seconds * bps;
        const double bars = rawBeats / 4.0;
        a.lengthBeats = std::abs (bars - std::round (bars)) < 0.15 && std::round (bars) >= 1 ? std::round (bars) * 4.0 : std::ceil (rawBeats);

        std::array<float, 12> w {};
        for (auto& e : ev)
        {
            MNote n;
            n.pitch = e.pitch;
            n.start = e.start * bps;
            n.len = std::max (0.0625, (e.end - e.start) * bps);
            n.vel = juce::jlimit (30, 127, (int) std::lround (40 + e.amplitude * 87));
            w[(size_t) (n.pitch % 12)] += (float) (n.len * e.amplitude);
            a.all.push_back (n);
        }
        a.key = NovaMelody::detectKey (w, &a.keyConfidence);

        for (auto& n : a.all)
        {
            if (c.quantize > 0)
            {
                const double g = 0.25;
                const double s = n.start + c.quantize * (std::round (n.start / g) * g - n.start);
                const double e0 = n.start + n.len;
                const double e = e0 + c.quantize * (std::round (e0 / g) * g - e0);
                n.start = std::max (0.0, s);
                n.len = std::max (0.125, e - n.start);
            }
            if (c.snapKey) n.pitch = NovaMelody::snapToKey (n.pitch, a.key);
        }
        // de-duplicate notes that snapping/quantising stacked onto each other
        std::sort (a.all.begin(), a.all.end(), [] (const MNote& x, const MNote& y) { return x.start != y.start ? x.start < y.start : x.pitch < y.pitch; });
        std::vector<MNote> dedup;
        for (auto& n : a.all)
            if (dedup.empty() || ! (std::abs (dedup.back().start - n.start) < 0.06 && dedup.back().pitch == n.pitch)) dedup.push_back (n);
        a.all = std::move (dedup);
        a.all.erase (std::remove_if (a.all.begin(), a.all.end(), [&] (const MNote& n) { return n.start >= a.lengthBeats; }), a.all.end());

        a.chords = chordsPerBar (a.all, a.lengthBeats);
        a.melody = topLine (a.all);
        switch (c.readAs)
        {
            case TopMelody: a.notes = a.melody; break;
            case BassNotes: a.notes = bottomLine (a.all); break;
            case ChordsOnly:
                for (auto& ch : a.chords)
                {
                    const int root = 48 + ch.root;                       // root in the octave below middle C
                    for (int pc : ch.pcs)
                    {
                        MNote n; n.start = ch.start; n.len = std::min (ch.len, a.lengthBeats - ch.start); n.vel = 90;
                        n.pitch = pc == ch.root ? root : root + ((pc - ch.root + 12) % 12);
                        a.notes.push_back (n);
                    }
                }
                break;
            default: a.notes = a.all; break;
        }
        a.ok = true;
        return a;
    }

    // ── writing parts ───────────────────────────────────────────────────────
    static double median (const std::vector<MNote>& v)
    {
        if (v.empty()) return 60;
        std::vector<int> p; for (auto& n : v) p.push_back (n.pitch);
        std::nth_element (p.begin(), p.begin() + (long) p.size() / 2, p.end());
        return p[p.size() / 2];
    }

    std::vector<MNote> writePart (const Analysis& a, const PartParams& pp)
    {
        std::vector<MNote> out;
        const int bars = std::max (1, (int) std::round (a.lengthBeats / 4.0));
        const double sampleMid = median (a.all);
        int lowest = 127; for (auto& n : a.all) lowest = std::min (lowest, n.pitch);

        auto gen = [&] (int part, int reg, std::vector<MNote> against)
        {
            NovaMelody::GenParams g;
            g.genre = pp.genre;
            g.vibe = NovaMelody::isMinorish (a.key.scale) ? NovaMelody::Emotional : NovaMelody::Bright;
            g.part = part; g.reg = reg;
            g.density = pp.busy; g.bars = bars; g.key = a.key;
            g.chords = a.chords; g.keep = pp.keep; g.against = std::move (against); g.seed = pp.seed;
            return NovaMelody::generate (g);
        };

        switch (pp.kind)
        {
            case PCounter:
            {
                // sit above a low sample / below a high one
                const int reg = ! pp.avoidRange ? NovaMelody::Mid : (sampleMid < 64 ? NovaMelody::High : NovaMelody::Mid);
                out = gen (pp.answer ? NovaMelody::Counter : NovaMelody::Lead, reg, pp.answer ? a.melody : std::vector<MNote> {});
                // held chords leave no gaps to answer in: write a moving line in its own register instead
                if ((int) out.size() < bars * 3)
                {
                    auto line = gen (NovaMelody::Lead, reg, {});
                    for (auto& k : pp.keep) if (std::none_of (line.begin(), line.end(), [&] (const MNote& n) { return n.pitch == k.pitch && std::abs (n.start - k.start) < 1e-6; })) line.push_back (k);
                    out = std::move (line);
                }
                break;
            }
            case PBass: out = gen (NovaMelody::Bassline, NovaMelody::Low, {}); break;
            case P808:  out = gen (NovaMelody::Bass808, NovaMelody::Low, {}); break;
            case PArp:  out = gen (NovaMelody::Arp, pp.avoidRange && sampleMid < 64 ? NovaMelody::High : NovaMelody::Mid, {}); break;
            case PChords:
            {
                // the sample's chords, voiced under it; busier = rhythmic hits instead of held chords
                const double step = pp.busy < 0.35f ? 4.0 : (pp.busy < 0.7f ? 2.0 : 1.0);
                for (auto& ch : a.chords)
                    for (double t = ch.start; t < ch.start + ch.len - 1e-6 && t < a.lengthBeats; t += step)
                    {
                        const int root = 48 + ch.root;
                        for (int pc : ch.pcs)
                        {
                            MNote n; n.start = t; n.len = std::min (step * 0.95, a.lengthBeats - t); n.vel = 84;
                            n.pitch = pc == ch.root ? root : root + ((pc - ch.root + 12) % 12);
                            out.push_back (n);
                        }
                    }
                break;
            }
            case PHarmony:
            {
                // a diatonic third above the sample's top line (a sixth below if it gets too high)
                for (auto m : a.melody)
                {
                    int p = m.pitch + 3;
                    while (p < m.pitch + 5 && ! NovaMelody::inKey (p, a.key)) ++p;
                    if (! NovaMelody::inKey (p, a.key)) p = NovaMelody::snapToKey (m.pitch + 4, a.key);
                    if (p > 84) p -= 12;
                    m.pitch = p; m.vel = std::max (40, m.vel - 12);
                    out.push_back (m);
                }
                break;
            }
            default: break;
        }

        // keep generated parts out of the sample's way
        if (pp.avoidRange && ! out.empty())
        {
            if (pp.kind == PBass || pp.kind == P808)
            {
                while (median (out) >= std::min (lowest, 52) && median (out) - 12 >= 28) for (auto& n : out) n.pitch -= 12;
            }
            else if (pp.kind == PCounter || pp.kind == PArp)
            {
                const double d = median (out) - sampleMid;
                if (std::abs (d) < 7) { const int shift = sampleMid < 64 ? 12 : -12; for (auto& n : out) n.pitch = juce::jlimit (24, 108, n.pitch + shift); }
            }
        }
        out.erase (std::remove_if (out.begin(), out.end(), [&] (const MNote& n) { return n.start >= a.lengthBeats - 1e-6; }), out.end());
        for (auto& n : out) n.len = std::min (n.len, a.lengthBeats - n.start);
        return out;
    }

    // ── MIDI files ──────────────────────────────────────────────────────────
    static juce::MidiMessageSequence track (const std::vector<MNote>& notes, const juce::String& name, int channel)
    {
        constexpr int tpq = 960;
        juce::MidiMessageSequence seq;
        auto meta = juce::MidiMessage::textMetaEvent (3, name); meta.setTimeStamp (0); seq.addEvent (meta);
        for (auto& m : notes)
        {
            auto on = juce::MidiMessage::noteOn (channel, juce::jlimit (0, 127, m.pitch), (juce::uint8) juce::jlimit (1, 127, m.vel));
            on.setTimeStamp (std::round (m.start * tpq));
            auto off = juce::MidiMessage::noteOff (channel, juce::jlimit (0, 127, m.pitch));
            off.setTimeStamp (std::max (on.getTimeStamp() + 1, std::round ((m.start + m.len) * tpq) - 1));
            seq.addEvent (on); seq.addEvent (off);
        }
        seq.updateMatchedPairs();
        return seq;
    }

    static juce::MidiMessageSequence tempoTrack (double bpm)
    {
        juce::MidiMessageSequence t;
        auto tempo = juce::MidiMessage::tempoMetaEvent ((int) std::lround (60000000.0 / std::max (20.0, bpm))); tempo.setTimeStamp (0); t.addEvent (tempo);
        auto ts = juce::MidiMessage::timeSignatureMetaEvent (4, 4); ts.setTimeStamp (0); t.addEvent (ts);
        return t;
    }

    static juce::MemoryBlock write (juce::MidiFile& f)
    {
        juce::MemoryOutputStream mo;
        f.writeTo (mo, 1);
        return mo.getMemoryBlock();
    }

    juce::MemoryBlock toMidi (const std::vector<MNote>& notes, double bpm, const juce::String& name)
    {
        juce::MidiFile f; f.setTicksPerQuarterNote (960);
        auto t = tempoTrack (bpm);
        t.addSequence (track (notes, name, 1), 0);
        t.updateMatchedPairs();
        f.addTrack (t);
        return write (f);
    }

    juce::MemoryBlock toMultiTrackMidi (const std::vector<std::pair<juce::String, std::vector<MNote>>>& tracks, double bpm)
    {
        juce::MidiFile f; f.setTicksPerQuarterNote (960);
        f.addTrack (tempoTrack (bpm));
        int ch = 1;
        for (auto& [name, notes] : tracks) f.addTrack (track (notes, name, ch++ > 16 ? 16 : ch - 1));
        return write (f);
    }
}
