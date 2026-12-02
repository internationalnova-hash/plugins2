// Drives the real Nova Flip processor like a DAW + a user: drop a sample, wait for it to be
// read, write parts, play, drag MIDI out, erase, and save/reload a project.
#include "PluginProcessor.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <iostream>

static int fails = 0, passes = 0;
static void check (bool ok, const juce::String& what) { std::cout << (ok ? "  PASS  " : "  FAIL  ") << what << std::endl; ok ? ++passes : ++fails; }
static bool pump (int ms, std::function<bool()> done)
{
    const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) ms;
    while (juce::Time::getMillisecondCounter() < end) { if (done()) return true; juce::MessageManager::getInstance()->runDispatchLoopUntil (20); }
    return done();
}

static juce::MemoryBlock chordWav()
{
    const double sr = 44100;
    const int chords[4][3] = { { 57, 60, 64 }, { 55, 59, 62 }, { 53, 57, 60 }, { 52, 56, 59 } };
    juce::AudioBuffer<float> b (1, (int) sr * 4); b.clear();
    for (int c = 0; c < 4; ++c)
        for (int i = 0; i < (int) (sr * 0.95); ++i)
        {
            const double t = i / sr, env = std::min (1.0, t * 80) * std::exp (-t * 1.6);
            double s = 0;
            for (int p : chords[c]) { const double f = 440.0 * std::pow (2.0, (p - 69) / 12.0); for (int h = 0; h < 5; ++h) s += std::pow (0.6, h) * std::sin (2 * juce::MathConstants<double>::pi * f * (h + 1) * t); }
            b.setSample (0, c * (int) sr + i, (float) (0.18 * env * s));
        }
    juce::MemoryBlock mb;
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::MemoryOutputStream (mb, false), sr, 1, 16, {}, 0));
    w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    w.reset();
    return mb;
}

static float playRms (NovaFlipProcessor& p, int blocks)
{
    juce::AudioBuffer<float> buf (2, 512); juce::MidiBuffer midi; double sum = 0; int n = 0;
    for (int i = 0; i < blocks; ++i) { p.processBlock (buf, midi); for (int c = 0; c < 2; ++c) for (int s = 0; s < 512; ++s) { sum += buf.getSample (c, s) * buf.getSample (c, s); ++n; } }
    return (float) std::sqrt (sum / std::max (1, n));
}

static int tracksIn (const juce::MemoryBlock& mb) { juce::MemoryInputStream ms (mb, false); juce::MidiFile f; return f.readFrom (ms) ? f.getNumTracks() : -1; }

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    auto proc = std::make_unique<NovaFlipProcessor>();
    auto& p = *proc;
    p.setRateAndBufferSizeDetails (48000, 512);
    p.prepareToPlay (48000, 512);

    p.loadBytes ("keys loop 120bpm.wav", chordWav());
    const bool read = pump (20000, [&] { return p.notesIn (-1) > 0 && ! juce::JSON::parse (p.getStateJson())["analysing"]; });
    const auto st = juce::JSON::parse (p.getStateJson());
    check (read, "the dropped sample is read (" + st["status"].toString() + ")");
    check (p.notesIn (-1) == 12, "12 notes in the sample (" + juce::String (p.notesIn (-1)) + ")");
    check (st["key"].toString() == "A minor" && std::abs ((double) st["bpm"] - 120) < 0.01, "A minor at 120 BPM (" + st["key"].toString() + ", " + st["bpm"].toString() + ")");
    check (tracksIn (p.midiFor (-1)) == 1, "Sample notes drag out as a MIDI file");

    // hearing it: preview plays the sample + its MIDI
    p.setPreview (true);
    check (playRms (p, 200) > 0.01f, "Play: you hear the sample and its notes");
    p.setPreview (false);
    playRms (p, 10);
    check (playRms (p, 20) < 1e-4f, "stopped = silent");

    // write parts
    p.writeParts();
    const int counter = p.notesIn (flip::PCounter), bass = p.notesIn (flip::PBass);
    check (p.partsWritten() && counter > 0 && bass > 0, "Write parts: counter-melody (" + juce::String (counter) + ") and bassline (" + juce::String (bass) + ")");
    check (p.notesIn (flip::P808) == 0, "parts that are off aren't written");
    check (tracksIn (p.midiFor (99)) == 4, "Drag all MIDI: tempo + sample + 2 parts = 4 tracks (" + juce::String (tracksIn (p.midiFor (99))) + ")");
    p.selectVariation (flip::PBass, 2);
    check (juce::JSON::parse (p.getStateJson())["parts"][1]["sel"].toString() == "2", "pick variation C of the bassline");
    p.toggleLock (flip::PCounter, 0);
    const auto keptJson = juce::JSON::parse (p.getStateJson())["parts"][0];
    const auto kept = keptJson["vars"][(int) keptJson["sel"]][0];
    p.redoRest();
    const auto after = juce::JSON::parse (p.getStateJson())["parts"][0];
    bool still = false;
    if (auto* arr = after["vars"][(int) after["sel"]].getArray())
        for (auto& n : *arr) still = still || ((int) n[2] == (int) kept[2] && std::abs ((double) n[0] - (double) kept[0]) < 1e-6 && (bool) n[4]);
    check (still, "Redo the rest keeps the note you clicked to keep");
    p.setPreview (true);
    check (playRms (p, 200) > 0.01f, "Play on the Write parts tab: sample + parts");
    p.setPreview (false);

    // a cleanup setting re-reads the sample without the model
    auto* rp = p.apvts.getParameter ("readAs");
    rp->setValueNotifyingHost (rp->convertTo0to1 (1.0f));
    p.reanalyse();
    check (p.notesIn (-1) == 4, "Top melody reading: 4 notes (" + juce::String (p.notesIn (-1)) + ")");
    rp->setValueNotifyingHost (rp->convertTo0to1 (0.0f));
    p.reanalyse();

    // project save / reload keeps the sample and the parts you picked
    juce::MemoryBlock state;
    p.getStateInformation (state);
    std::cout << "        project state: " << state.getSize() / 1024 << " KB" << std::endl;
    const auto before = juce::JSON::parse (p.getStateJson())["parts"];
    auto p2 = std::make_unique<NovaFlipProcessor>();
    p2->setRateAndBufferSizeDetails (48000, 512); p2->prepareToPlay (48000, 512);
    p2->setStateInformation (state.getData(), (int) state.getSize());
    pump (20000, [&] { return p2->notesIn (-1) > 0 && ! juce::JSON::parse (p2->getStateJson())["analysing"]; });
    const auto st2 = juce::JSON::parse (p2->getStateJson());
    check (p2->hasSample() && p2->notesIn (-1) == 12, "reopened project: the sample is back and read again");
    check (juce::JSON::toString (st2["parts"]) == juce::JSON::toString (before), "reopened project: the same parts and variations");

    p.erase();
    check (! p.hasSample() && p.notesIn (-1) == 0 && ! p.partsWritten(), "Erase clears the sample and everything made from it");
    p.setPreview (true);
    check (playRms (p, 50) < 1e-4f, "after Erase nothing plays");

    p2.reset(); proc.reset();
    std::cout << "\n" << passes << " passed, " << fails << " failed" << std::endl;
    return fails ? 1 : 0;
}
