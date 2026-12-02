#pragma once
// Nova Flip core: turns the model's note events into a clean, beat-based reading of the
// sample (tempo, key, chords, notes) and writes parts that fit it, using Nova Melody's
// generator. No plugin/host code: everything here is testable offline.
// Times are in beats (quarter notes) from the start of the sample.

#include "Transcriber.h"
#include "MelodyCore.h"

namespace flip
{
    using NovaMelody::MNote;
    using NovaMelody::Key;
    using NovaMelody::Chord;

    enum ReadAs { Everything, TopMelody, BassNotes, ChordsOnly, kNumReadAs };
    enum PartKind { PCounter, PBass, P808, PChords, PHarmony, PArp, kNumPartKinds };
    const char* partLabel (int kind) noexcept;

    struct CleanParams
    {
        int   readAs = Everything;
        float sensitivity = 0.55f;   // 0 = only the clearest notes .. 1 = everything it hears
        float minNoteMs = 100.f;     // shorter notes are dropped
        float quantize = 0.5f;       // 0 = exactly as played .. 1 = on the 1/16 grid
        bool  snapKey = true;        // out-of-key notes move to the nearest in-key note
    };

    struct Analysis
    {
        bool ok = false;
        juce::String message;
        double seconds = 0, bpm = 120;
        juce::String bpmFrom;                 // "the file name", "the sample", "your session"
        double lengthBeats = 16;
        Key key;
        float keyConfidence = 0;
        std::vector<MNote> all;               // every cleaned note
        std::vector<MNote> notes;             // what "Read the sample as" keeps (the Sample MIDI)
        std::vector<MNote> melody;            // its top line (what counter-melodies answer)
        std::vector<Chord> chords;            // one per bar
    };

    /// Tempo: from the file name ("..._150_..", "150bpm"), else from loop length + onsets, else the host
    double guessBpm (const std::vector<NoteEvent>& ev, double seconds, const juce::String& fileName,
                     double hostBpm, juce::String& from);
    /// Drops the quieter copies an octave/twelfth up that overtones produce
    std::vector<NoteEvent> removeGhosts (std::vector<NoteEvent> ev, float sensitivity);
    Analysis analyse (const Posteriors& p, double seconds, const juce::String& fileName, double hostBpm, const CleanParams& c);

    std::vector<MNote> topLine (const std::vector<MNote>& notes);
    std::vector<MNote> bottomLine (const std::vector<MNote>& notes);

    struct PartParams
    {
        int kind = PCounter, genre = NovaMelody::LatinUrban;
        float busy = 0.45f;
        bool answer = true, avoidRange = true;
        juce::uint32 seed = 1;
        std::vector<MNote> keep;              // locked notes
    };
    std::vector<MNote> writePart (const Analysis& a, const PartParams& p);

    juce::MemoryBlock toMidi (const std::vector<MNote>& notes, double bpm, const juce::String& name);
    juce::MemoryBlock toMultiTrackMidi (const std::vector<std::pair<juce::String, std::vector<MNote>>>& tracks, double bpm);
}
