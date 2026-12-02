// nova-flip-transcribe <audio file> [out.mid]  - runs the engine on a file, prints the notes,
// optionally writes a MIDI file. Also used by the engine test with a synthesised chord loop.
#include "../Source/Transcriber.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_events/juce_events.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <iostream>

static const char* nm (int p) { static const char* n[] { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B" }; return n[p % 12]; }

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc < 2) { std::cout << "usage: TranscribeCLI <audio> [out.mid]\n"; return 2; }
    const juce::File in (juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]));
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (in));
    if (rd == nullptr) { std::cout << "can't read " << in.getFullPathName() << "\n"; return 1; }
    juce::AudioBuffer<float> buf ((int) rd->numChannels, (int) rd->lengthInSamples);
    rd->read (&buf, 0, (int) rd->lengthInSamples, 0, true, true);

    flip::Model model;
    juce::String err;
    const auto dir = juce::File (__FILE__).getParentDirectory().getSiblingFile ("Resources").getChildFile ("nmp.mlmodelc");
    if (! model.load (dir, err)) { std::cout << err << "\n"; return 1; }
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    const auto x = flip::resampleTo22k (buf, rd->sampleRate);
    flip::Posteriors post;
    if (! model.run (x.data(), (int) x.size(), post, err)) { std::cout << err << "\n"; return 1; }
    const auto notes = flip::toNotes (post, {});
    const auto ms = juce::Time::getMillisecondCounterHiRes() - t0;
    std::cout << in.getFileName() << ": " << buf.getNumSamples() / rd->sampleRate << " s audio, " << post.frames << " frames, "
              << notes.size() << " notes in " << (int) ms << " ms\n";
    for (size_t i = 0; i < std::min<size_t> (notes.size(), 40); ++i)
        std::cout << "  " << juce::String (notes[i].start, 2) << "-" << juce::String (notes[i].end, 2) << "s  "
                  << nm (notes[i].pitch) << (notes[i].pitch / 12 - 1) << " (" << notes[i].pitch << ")  amp " << juce::String (notes[i].amplitude, 2) << "\n";
    if (argc > 2)
    {
        juce::MidiMessageSequence seq;
        for (auto& n : notes)
        {
            const int v = juce::jlimit (1, 127, (int) std::lround (n.amplitude * 127));
            seq.addEvent (juce::MidiMessage::noteOn (1, n.pitch, (juce::uint8) v), n.start * 960.0 * 2);   // 120 bpm
            seq.addEvent (juce::MidiMessage::noteOff (1, n.pitch), n.end * 960.0 * 2);
        }
        seq.updateMatchedPairs();
        juce::MidiFile mf; mf.setTicksPerQuarterNote (960); mf.addTrack (seq);
        juce::File out (juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]));
        out.deleteFile();
        juce::FileOutputStream os (out);
        mf.writeTo (os);
        std::cout << "wrote " << out.getFullPathName() << "\n";
    }
    return 0;
}
