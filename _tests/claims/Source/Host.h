#pragma once
// Nova claims host: loads a built Nova plugin (VST3, exactly what customers get), sets its
// controls by name, runs test signals through it and measures the result.
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>
#include <functional>
#include <map>

namespace claims
{
    using Buffer = juce::AudioBuffer<float>;
    constexpr double kSR = 48000.0;
    constexpr int kBlock = 512;

    // ── test signals (stereo) ───────────────────────────────────────────────
    Buffer sine (double hz, double seconds, float amp = 0.1f, double sr = kSR);
    Buffer noise (double seconds, float amp = 0.1f, juce::uint32 seed = 1);          // white
    Buffer pink (double seconds, float amp = 0.1f, juce::uint32 seed = 1);
    Buffer impulse (double seconds, int at = 0);
    Buffer silence (double seconds);
    Buffer drumLoop (double seconds, double bpm = 120);                               // kick/snare/hat, punchy transients
    Buffer burst (double hz, double onSec, double offSec, int reps, float loud, float quiet);   // loud/quiet alternation (dynamics)
    Buffer chord (std::vector<int> midi, double seconds, float amp = 0.06f);          // harmonic-rich notes
    Buffer stereoDecor (double seconds, float amp = 0.1f);                            // L/R uncorrelated noise
    Buffer monoNoise (double seconds, float amp = 0.1f);                              // L == R
    Buffer voiceLike (double seconds, double hz = 220, float amp = 0.15f);            // pulse-train vowel with formants
    Buffer loadWav (const juce::File&, double seconds = 0);
    void saveWav (const Buffer&, const juce::String& name);                          // _tests/claims/listen/<name>.wav
    Buffer realVocal (double seconds = 12, double startSec = 0);   // _tests/claims/audio: a real dry vocal
    Buffer realDrums (double seconds = 12, double startSec = 0);   //   a real drum loop
    Buffer realMix   (double seconds = 12, double startSec = 30);  //   a real full mix
    Buffer withClicks (const Buffer&, int count, float size, juce::uint32 seed = 5);   // adds sharp clicks; positions -> clickPositions()
    std::vector<int>& clickPositions();

    // ── measurements ───────────────────────────────────────────────────────
    double rmsDb (const Buffer&, int from = 0, int to = -1);
    double peakDb (const Buffer&, int from = 0, int to = -1);
    double toneDb (const Buffer& b, double hz, int from = 0, int to = -1);           // level of one frequency (Goertzel, both channels)
    double bandDb (const Buffer& b, double lo, double hi, int from = 0, int to = -1); // energy in a band (FFT)
    double thdDb (const Buffer& b, double f0, int from = 0, int to = -1);            // harmonics 2..8 vs fundamental
    double evenOddDb (const Buffer& b, double f0, int from = 0, int to = -1);        // 2nd+4th vs 3rd+5th
    double correlation (const Buffer&, int from = 0, int to = -1);                    // L/R, 1 = mono
    double sideToMidDb (const Buffer&, int from = 0, int to = -1);                    // width
    int    latencySamples (const Buffer& in, const Buffer& out);                     // cross-correlation peak
    double decaySeconds (const Buffer&, double dropDb, int from);                     // time for the envelope to fall by dropDb
    std::vector<int> echoTimes (const Buffer&, double minGapMs, double thresholdDb);  // sample positions of distinct echoes
    double pitchHz (const Buffer&, int from = 0, int to = -1, double lo = 60, double hi = 1200);
    bool   finite (const Buffer&);
    double crestDb (const Buffer&, int from = 0, int to = -1);
    double lufsI (const Buffer&);                                                     // simplified BS.1770 integrated
    double diffDb (const Buffer& a, const Buffer& b);                                // level of a-b relative to a

    // ── a loaded plugin ────────────────────────────────────────────────────
    class Plugin
    {
    public:
        ~Plugin();
        static std::unique_ptr<Plugin> load (const juce::File& vst3, juce::String& error, double sr = kSR);
        juce::AudioProcessor& proc() { return *p; }
        juce::StringArray paramNames() const;
        juce::AudioProcessorParameter* find (const juce::String& name) const;     // case-insensitive, exact then contains
        bool set (const juce::String& name, float realValue);                      // real units (dB, Hz, %), via the plugin's own text
        bool setText (const juce::String& name, const juce::String& text);        // "1/8", "Bell", "On"
        bool setNorm (const juce::String& name, float norm);
        bool pct (const juce::String& name, float percentOfTravel) { return setNorm (name, juce::jlimit (0.f, 100.f, percentOfTravel) / 100.f); }
        juce::String text (const juce::String& name) const;
        void reset();                                                              // all params to default + clear state
        Buffer run (const Buffer& in, juce::MidiBuffer* midi = nullptr, double bpm = 120, bool playing = true);
        Buffer runMidiNotes (std::vector<std::tuple<double, int, int, double>> notes, double seconds, double bpm = 120);   // (startSec, pitch, vel, lenSec)
        int latency() { return p->getLatencySamples(); }
        juce::MidiBuffer midiOut;                                                  // every MIDI event the plugin sent in the last run (absolute positions)
        std::vector<int> notesOut (int from = 0, int to = 1 << 30) const;        // note-on pitches sent in [from,to)
        juce::MemoryBlock state();
        void restore (const juce::MemoryBlock&);
        void settle();
        bool hasEditor() { return p->hasEditor(); }
        juce::String dumpParams() const;
        int numIn() const { return p->getTotalNumInputChannels(); }
        int numOut() const { return p->getTotalNumOutputChannels(); }
    private:
        std::unique_ptr<juce::AudioPluginInstance> p;
        double sr = kSR;
        struct PlayHead;
        std::unique_ptr<PlayHead> head;
    };

    // ── reporting ──────────────────────────────────────────────────────────
    struct Result { juce::String plugin, claim; bool pass; juce::String detail; };
    class Report
    {
    public:
        void begin (const juce::String& plugin) { current = plugin; }
        bool check (bool ok, const juce::String& claim, const juce::String& detail = {});
        bool near (double got, double want, double tol, const juce::String& claim, const juce::String& unit = "dB");
        bool above (double got, double min, const juce::String& claim, const juce::String& unit = "dB");
        bool below (double got, double max, const juce::String& claim, const juce::String& unit = "dB");
        std::vector<Result> results;
        juce::String current;
    };

    // each plugin's claims: registered by store id
    using Spec = std::function<void (Plugin&, Report&)>;
    std::map<juce::String, Spec>& specs();
    struct Register { Register (const char* id, Spec s) { specs()[id] = std::move (s); } };
}
