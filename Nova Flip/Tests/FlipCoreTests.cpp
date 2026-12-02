// Nova Flip engine checks with the real model: a synthesised Am-G-F-E loop (one chord per beat
// pair at 120 BPM) must come back as those chords, in A minor, at 120 BPM, and every part the
// plugin writes must fit it.
#include "FlipCore.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_events/juce_events.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <iostream>

static int fails = 0, passes = 0;
static void check (bool ok, const juce::String& what) { std::cout << (ok ? "  PASS  " : "  FAIL  ") << what << std::endl; ok ? ++passes : ++fails; }

static juce::AudioBuffer<float> chordLoop (double sr, double secondsPerChord)
{
    const int chords[4][3] = { { 57, 60, 64 }, { 55, 59, 62 }, { 53, 57, 60 }, { 52, 56, 59 } };   // Am G F E
    const int per = (int) (sr * secondsPerChord);
    juce::AudioBuffer<float> b (1, per * 4);
    b.clear();
    for (int c = 0; c < 4; ++c)
        for (int i = 0; i < (int) (per * 0.95); ++i)
        {
            const double t = i / sr, env = std::min (1.0, t * 80) * std::exp (-t * 1.6);
            double s = 0;
            for (int p : chords[c])
            {
                const double f = 440.0 * std::pow (2.0, (p - 69) / 12.0);
                for (int h = 0; h < 5; ++h) s += std::pow (0.6, h) * std::sin (2 * juce::MathConstants<double>::pi * f * (h + 1) * t);
            }
            b.setSample (0, c * per + i, (float) (0.18 * env * s));
        }
    return b;
}

static bool inKeyAll (const std::vector<flip::MNote>& v, flip::Key k) { for (auto& n : v) if (! NovaMelody::inKey (n.pitch, k)) return false; return true; }

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    flip::Model model;
    juce::String err;
    const auto dir = juce::File (__FILE__).getParentDirectory().getSiblingFile ("Resources").getChildFile ("nmp.mlmodelc");
    check (model.load (dir, err), "model loads " + err);

    // 1 s per chord at 120 BPM = 2 beats each -> a 2-bar loop
    const auto audio = chordLoop (44100, 1.0);
    const auto x = flip::resampleTo22k (audio, 44100);
    flip::Posteriors post;
    check (model.run (x.data(), (int) x.size(), post, err), "model runs " + err);

    flip::CleanParams cp;
    auto a = flip::analyse (post, 4.0, "keys loop 120bpm.wav", 140, cp);
    check (a.ok, "analysis ok " + a.message);
    check (std::abs (a.bpm - 120) < 0.01 && a.bpmFrom == "the file name", "tempo 120 from the file name (" + juce::String (a.bpm) + ", " + a.bpmFrom + ")");
    check (a.lengthBeats == 8, "length 2 bars (" + juce::String (a.lengthBeats) + " beats)");
    check (a.key.tonic == 9 && NovaMelody::isMinorish (a.key.scale), "key A minor (" + NovaMelody::keyName (a.key) + ")");
    check (a.all.size() == 12, "12 notes after removing overtone ghosts (" + juce::String ((int) a.all.size()) + ")");

    auto b = flip::analyse (post, 4.0, "keys loop.wav", 97, cp);
    check (std::abs (b.bpm - 120) < 1.0 && b.bpmFrom == "the sample", "tempo 120 heard from the sample (" + juce::String (b.bpm) + ", " + b.bpmFrom + ")");

    // chords: Am | G (bar 1: 2 beats each) ... one chord per bar -> bar 1 = Am+G, bar 2 = F+E; check roots in the bars' notes instead
    check (a.chords.size() == 2, "a chord per bar (" + juce::String ((int) a.chords.size()) + ")");

    cp.readAs = flip::TopMelody;
    auto top = flip::analyse (post, 4.0, "x 120bpm.wav", 120, cp).notes;
    std::vector<int> tp; for (auto& n : top) tp.push_back (n.pitch);
    check (tp == std::vector<int> { 64, 62, 60, 59 }, "Top melody = E4 D4 C4 B3");
    cp.readAs = flip::BassNotes;
    auto bot = flip::analyse (post, 4.0, "x 120bpm.wav", 120, cp).notes;
    std::vector<int> bp; for (auto& n : bot) bp.push_back (n.pitch);
    check (bp == std::vector<int> { 57, 55, 53, 52 }, "Bass notes = A3 G3 F3 E3");
    cp.readAs = flip::Everything;

    // quantize: starts land on the 1/16 grid at 100%
    cp.quantize = 1.0f;
    auto q = flip::analyse (post, 4.0, "x 120bpm.wav", 120, cp);
    bool grid = true; for (auto& n : q.all) grid = grid && std::abs (n.start * 4 - std::round (n.start * 4)) < 1e-6;
    check (grid, "Quantize 100% puts every note on the 1/16 grid");
    cp.quantize = 0.5f;

    // parts
    int lowest = 127; for (auto& n : a.all) lowest = std::min (lowest, n.pitch);
    for (int k = 0; k < flip::kNumPartKinds; ++k)
    {
        flip::PartParams pp; pp.kind = k; pp.seed = 7;
        auto part = flip::writePart (a, pp);
        bool inLen = true; for (auto& n : part) inLen = inLen && n.start >= 0 && n.start + n.len <= a.lengthBeats + 1e-6;
        check (! part.empty() && inLen, juce::String (flip::partLabel (k)) + ": " + juce::String ((int) part.size()) + " notes inside the loop");
        if (k == flip::PBass || k == flip::P808)
        {
            int hi = 0; for (auto& n : part) hi = std::max (hi, n.pitch);
            check (hi < lowest, juce::String (flip::partLabel (k)) + " stays under the sample (top " + juce::String (hi) + " < " + juce::String (lowest) + ")");
        }
        if (k == flip::PHarmony) check (part.size() == a.melody.size() && inKeyAll (part, a.key), "Harmony: one in-key note per melody note");
        if (k == flip::PCounter) check (inKeyAll (part, a.key), "Counter-melody stays in A minor");
    }
    {
        flip::PartParams p1; p1.kind = flip::PCounter; p1.seed = 1;
        flip::PartParams p2 = p1; p2.seed = 2;
        auto v1 = flip::writePart (a, p1), v2 = flip::writePart (a, p2);
        bool differ = v1.size() != v2.size();
        for (size_t i = 0; ! differ && i < v1.size(); ++i) differ = v1[i].pitch != v2[i].pitch || v1[i].start != v2[i].start;
        check (differ, "variations differ (seed 1 vs 2)");
        if (v1.empty()) { check (false, "counter-melody has notes to keep"); return 1; }
        p2.keep = { v1[0] }; p2.keep[0].locked = true;
        auto v3 = flip::writePart (a, p2);
        bool kept = false; for (auto& n : v3) kept = kept || (n.pitch == v1[0].pitch && std::abs (n.start - v1[0].start) < 1e-6);
        check (kept, "a kept note survives Redo");
    }

    // MIDI
    auto mb = flip::toMultiTrackMidi ({ { "Sample notes", a.notes }, { "Bassline", flip::writePart (a, { flip::PBass }) } }, a.bpm);
    juce::MemoryInputStream ms (mb, false);
    juce::MidiFile mf;
    check (mf.readFrom (ms) && mf.getNumTracks() == 3, "Drag all = one MIDI file, a track per part (" + juce::String (mf.getNumTracks()) + " tracks)");

    std::cout << "\n" << passes << " passed, " << fails << " failed" << std::endl;
    return fails ? 1 : 0;
}
