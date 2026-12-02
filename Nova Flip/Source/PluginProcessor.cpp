#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "BinaryData.h"

namespace
{
    const juce::StringArray kReadAs { "Everything (chords + melody)", "Top melody", "Bass notes", "Chords only" };
    const juce::StringArray kSounds { "Soft Pluck", "Keys", "Lead", "Off" };
    const char* kPartIds[flip::kNumPartKinds] = { "pCounter", "pBass", "p808", "pChords", "pHarmony", "pArp" };
    juce::StringArray genreNames()
    {
        juce::StringArray g;
        for (int i = 0; i < NovaMelody::kNumGenres; ++i) g.add (NovaMelody::genreName (i));
        return g;
    }
    juce::var notesToVar (const std::vector<flip::MNote>& v)
    {
        juce::Array<juce::var> a;
        for (auto& n : v)
            a.add (juce::Array<juce::var> { std::round (n.start * 1000) / 1000, std::round (n.len * 1000) / 1000, n.pitch, n.vel, n.locked });
        return a;
    }
    std::vector<flip::MNote> notesFromVar (const juce::var& v)
    {
        std::vector<flip::MNote> out;
        if (auto* arr = v.getArray())
            for (auto& e : *arr)
                if (e.size() >= 4)
                {
                    flip::MNote n; n.start = e[0]; n.len = e[1]; n.pitch = e[2]; n.vel = e[3]; n.locked = e.size() > 4 && (bool) e[4];
                    out.push_back (n);
                }
        return out;
    }
}

NovaFlipProcessor::NovaFlipProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    for (auto& s : synths) s.prepare (44100);
}

NovaFlipProcessor::~NovaFlipProcessor()
{
    while (jobRunning.load()) juce::Thread::sleep (5);   // an analysis in progress uses this processor
    cancelPendingUpdate();
}

juce::AudioProcessorValueTreeState::ParameterLayout NovaFlipProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "readAs", 1 }, "Read the sample as", kReadAs, 0));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "sensitivity", 1 }, "Sensitivity", NormalisableRange<float> (0, 100), 55));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "minNote", 1 }, "Min note (ms)", NormalisableRange<float> (30, 400, 1, 0.6f), 100));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "quantize", 1 }, "Quantize", NormalisableRange<float> (0, 100), 50));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "snapKey", 1 }, "Snap to the key", true));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "genre", 1 }, "Genre", genreNames(), NovaMelody::LatinUrban));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "busy", 1 }, "Busy", NormalisableRange<float> (0, 100), 45));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "answer", 1 }, "Answer the sample", true));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "avoidRange", 1 }, "Stay out of the sample's range", true));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "mix", 1 }, "Sample / MIDI balance", NormalisableRange<float> (0, 100), 50));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "sound", 1 }, "Built-in sound", kSounds, 1));
    const bool on[flip::kNumPartKinds] = { true, true, false, false, false, false };
    for (int k = 0; k < flip::kNumPartKinds; ++k)
        l.add (std::make_unique<AudioParameterBool> (ParameterID { kPartIds[k], 1 }, juce::String ("Write ") + flip::partLabel (k), on[k]));
    return l;
}

bool NovaFlipProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

bool NovaFlipProcessor::isPartOn (int kind) const { return p (kPartIds[juce::jlimit (0, flip::kNumPartKinds - 1, kind)]) > 0.5f; }

void NovaFlipProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    for (auto& s : synths) s.prepare (sr);
    synths[1].setSound (NovaMelody::SubBass);
    synths[2].setSound (NovaMelody::Sound808);
    synthBuf.setSize (2, samplesPerBlock * 2);
    for (auto& a : active) { a.clear(); a.reserve (256); }
    rebuildPlaySample();
    publish();
}

// ── model ───────────────────────────────────────────────────────────────────
bool NovaFlipProcessor::ensureModel (juce::String& err)
{
    if (model.isLoaded()) return true;
    // the compiled Core ML model ships inside the plugin; unpack it once per version
    const auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                         .getChildFile ("Nova Audio").getChildFile ("Nova Flip").getChildFile ("model-" + juce::String (JucePlugin_VersionString));
    const auto mlc = dir.getChildFile ("nmp.mlmodelc");
    if (! mlc.getChildFile ("model.mil").existsAsFile())
    {
        dir.createDirectory();
        juce::MemoryInputStream zipData (nova_flip_BinaryData::nmp_mlmodelc_zip, (size_t) nova_flip_BinaryData::nmp_mlmodelc_zipSize, false);
        juce::ZipFile zip (zipData);
        if (zip.getNumEntries() == 0 || zip.uncompressTo (dir).failed()) { err = "Couldn't unpack the note model to " + dir.getFullPathName(); return false; }
    }
    return model.load (mlc, err);
}

// ── loading ─────────────────────────────────────────────────────────────────
void NovaFlipProcessor::loadFile (const juce::File& f)
{
    juce::MemoryBlock mb;
    if (f.loadFileAsData (mb)) loadBytes (f.getFileName(), mb);
    else { status = "Couldn't open " + f.getFileName(); bump(); }
}

void NovaFlipProcessor::loadBytes (const juce::String& name, const juce::MemoryBlock& data)
{
    if (analysing.load()) return;
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> rd;
    for (auto* fmt : fm)
        if (auto* r = fmt->createReaderFor (new juce::MemoryInputStream (data, false), true)) { rd.reset (r); break; }
    if (rd == nullptr) { status = "Couldn't read \"" + name + "\" - use a WAV, AIFF, FLAC or MP3."; bump(); return; }
    const int n = (int) std::min<juce::int64> (rd->lengthInSamples, (juce::int64) (kMaxSeconds * rd->sampleRate));
    if (n < (int) (rd->sampleRate * 0.25)) { status = "That sample is too short."; bump(); return; }
    juce::AudioBuffer<float> b ((int) rd->numChannels, n);
    rd->read (&b, 0, n, 0, true, true);
    const auto mono = flip::resampleTo22k (b, rd->sampleRate);
    sample22k.setSize (1, (int) mono.size());
    sample22k.copyFrom (0, 0, mono.data(), (int) mono.size());
    fileName = name;
    seconds = mono.size() / flip::kModelRate;
    written = false;
    for (auto& ps : parts) ps = {};
    havePost = false;
    rebuildPlaySample();
    status = rd->lengthInSamples > n ? "Using the first 60 seconds." : "";
    startAnalysis();
}

void NovaFlipProcessor::erase()
{
    if (analysing.load()) return;
    preview.store (false);
    cutNow.store (true);
    sample22k.setSize (0, 0);
    fileName = {}; seconds = 0; havePost = false; written = false;
    analysis = {}; post = {};
    for (auto& ps : parts) ps = {};
    status = {};
    rebuildPlaySample();
    publish();
    bump();
}

void NovaFlipProcessor::startAnalysis()
{
    if (sample22k.getNumSamples() == 0) return;
    analysing.store (true);
    status = "Listening to the sample...";
    bump();
    auto audio = std::make_shared<std::vector<float>> (sample22k.getReadPointer (0), sample22k.getReadPointer (0) + sample22k.getNumSamples());
    juce::WeakReference<NovaFlipProcessor> safe (this);
    jobRunning.store (true);
    juce::Thread::launch ([this, audio, safe]
    {
        juce::String err;
        flip::Posteriors out;
        bool ok = ensureModel (err) && model.run (audio->data(), (int) audio->size(), out, err);
        jobPost = std::move (out); jobError = err; jobOk = ok;
        triggerAsyncUpdate();
        jobRunning.store (false);     // last: the destructor waits for this
    });
}

void NovaFlipProcessor::handleAsyncUpdate()
{
    analysing.store (false);
    if (! jobOk) { status = jobError; bump(); return; }
    post = std::move (jobPost);
    havePost = true;
    status = {};
    reanalyse();
}

flip::CleanParams NovaFlipProcessor::cleanParams() const
{
    flip::CleanParams c;
    c.readAs = (int) p ("readAs");
    c.sensitivity = p ("sensitivity") / 100.f;
    c.minNoteMs = p ("minNote");
    c.quantize = p ("quantize") / 100.f;
    c.snapKey = p ("snapKey") > 0.5f;
    return c;
}

void NovaFlipProcessor::reanalyse()
{
    if (! havePost) return;
    double hostBpm = 0;
    if (auto* ph = getPlayHead()) if (auto pos = ph->getPosition()) if (auto b = pos->getBpm()) hostBpm = *b;
    analysis = flip::analyse (post, seconds, fileName, hostBpm, cleanParams());
    if (! analysis.ok) status = analysis.message;
    // parts follow the new reading (keeping the notes you chose to keep) unless restoring a saved session
    if (written && ! keepPartsOnNextAnalysis) redoRest();
    keepPartsOnNextAnalysis = false;
    publish();
    bump();
}

// ── parts ───────────────────────────────────────────────────────────────────
flip::PartParams NovaFlipProcessor::partParams (int kind, juce::uint32 seed) const
{
    flip::PartParams pp;
    pp.kind = kind; pp.seed = seed;
    pp.genre = (int) p ("genre");
    pp.busy = p ("busy") / 100.f;
    pp.answer = p ("answer") > 0.5f;
    pp.avoidRange = p ("avoidRange") > 0.5f;
    return pp;
}

void NovaFlipProcessor::writeParts()
{
    if (! analysis.ok) return;
    seedBase = (juce::uint32) juce::Random::getSystemRandom().nextInt (1 << 28) + 1;
    for (int k = 0; k < flip::kNumPartKinds; ++k)
    {
        parts[(size_t) k] = {};
        if (! isPartOn (k)) continue;
        for (int v = 0; v < kVars; ++v) parts[(size_t) k].vars[(size_t) v] = flip::writePart (analysis, partParams (k, seedBase + (juce::uint32) (v * 101 + k * 7)));
    }
    written = true;
    tab = 1;
    publish();
    bump();
}

void NovaFlipProcessor::redoRest()
{
    if (! analysis.ok) return;
    seedBase += 977;
    for (int k = 0; k < flip::kNumPartKinds; ++k)
    {
        auto& ps = parts[(size_t) k];
        if (! isPartOn (k)) { ps = {}; continue; }
        std::vector<flip::MNote> keep;
        for (auto& n : ps.vars[(size_t) ps.sel]) if (n.locked) keep.push_back (n);
        for (int v = 0; v < kVars; ++v)
        {
            auto pp = partParams (k, seedBase + (juce::uint32) (v * 101 + k * 7));
            pp.keep = keep;
            auto notes = flip::writePart (analysis, pp);
            for (auto& n : notes)
                for (auto& kk : keep) if (n.pitch == kk.pitch && std::abs (n.start - kk.start) < 1e-6) n.locked = true;
            ps.vars[(size_t) v] = std::move (notes);
        }
    }
    written = true;
    publish();
    bump();
}

void NovaFlipProcessor::selectVariation (int k, int v)
{
    if (! juce::isPositiveAndBelow (k, flip::kNumPartKinds)) return;
    parts[(size_t) k].sel = juce::jlimit (0, kVars - 1, v);
    publish(); bump();
}

void NovaFlipProcessor::toggleLock (int k, int i)
{
    if (! juce::isPositiveAndBelow (k, flip::kNumPartKinds)) return;
    auto& notes = parts[(size_t) k].vars[(size_t) parts[(size_t) k].sel];
    if (juce::isPositiveAndBelow (i, (int) notes.size())) notes[(size_t) i].locked = ! notes[(size_t) i].locked;
    publish(); bump();
}

// ── MIDI out ────────────────────────────────────────────────────────────────
juce::String NovaFlipProcessor::midiName (int what) const
{
    const auto base = fileName.upToLastOccurrenceOf (".", false, false);
    const auto key = analysis.ok ? " " + NovaMelody::keyName (analysis.key) : juce::String();
    if (what == -1) return base + " - notes" + key;
    if (what == 99) return base + " - all parts" + key;
    return base + " - " + flip::partLabel (what) + key;
}

int NovaFlipProcessor::notesIn (int what) const
{
    if (what == -1) return (int) analysis.notes.size();
    if (juce::isPositiveAndBelow (what, flip::kNumPartKinds)) return (int) parts[(size_t) what].vars[(size_t) parts[(size_t) what].sel].size();
    return 0;
}

juce::MemoryBlock NovaFlipProcessor::midiFor (int what) const
{
    if (what == -1) return flip::toMidi (analysis.notes, analysis.bpm, midiName (-1));
    if (what == 99)
    {
        std::vector<std::pair<juce::String, std::vector<flip::MNote>>> tracks { { "Sample notes", analysis.notes } };
        for (int k = 0; k < flip::kNumPartKinds; ++k)
            if (isPartOn (k) && ! parts[(size_t) k].vars[(size_t) parts[(size_t) k].sel].empty())
                tracks.push_back ({ flip::partLabel (k), parts[(size_t) k].vars[(size_t) parts[(size_t) k].sel] });
        return flip::toMultiTrackMidi (tracks, analysis.bpm);
    }
    if (juce::isPositiveAndBelow (what, flip::kNumPartKinds))
        return flip::toMidi (parts[(size_t) what].vars[(size_t) parts[(size_t) what].sel], analysis.bpm, midiName (what));
    return {};
}

// ── playback ────────────────────────────────────────────────────────────────
void NovaFlipProcessor::rebuildPlaySample()
{
    std::shared_ptr<juce::AudioBuffer<float>> b;
    if (sample22k.getNumSamples() > 0)
    {
        const double ratio = flip::kModelRate / sr;
        const int n = (int) std::floor (sample22k.getNumSamples() / ratio);
        b = std::make_shared<juce::AudioBuffer<float>> (1, n);
        juce::LagrangeInterpolator li;
        li.process (ratio, sample22k.getReadPointer (0), b->getWritePointer (0), n);
    }
    playSample = b;
}

void NovaFlipProcessor::publish()
{
    auto pl = std::make_shared<PlayList>();
    pl->sample = playSample;
    pl->bpm = analysis.ok ? analysis.bpm : 120;
    pl->length = analysis.ok ? analysis.lengthBeats : 16;
    if (tab == 0) pl->lanes[0] = analysis.notes;
    else
        for (int k = 0; k < flip::kNumPartKinds; ++k)
        {
            if (! isPartOn (k)) continue;
            auto& v = parts[(size_t) k].vars[(size_t) parts[(size_t) k].sel];
            auto& lane = pl->lanes[k == flip::PBass ? 1 : (k == flip::P808 ? 2 : 0)];
            lane.insert (lane.end(), v.begin(), v.end());
        }
    const juce::SpinLock::ScopedLockType sl (playLock);
    playList = pl;
}

void NovaFlipProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    buffer.clear();
    if (licenseGate.blocks (buffer)) return;

    std::shared_ptr<const PlayList> pl;
    { const juce::SpinLock::ScopedTryLockType sl (playLock); if (sl.isLocked()) pl = playList; }

    bool hostPlaying = false; double hostBeat = 0, hostBpm = 120;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            hostPlaying = pos->getIsPlaying();
            if (auto b = pos->getPpqPosition()) hostBeat = *b;
            if (auto b = pos->getBpm()) hostBpm = *b;
        }
    hostPlayingFlag.store (hostPlaying);
    const bool prev = preview.load();
    // preview plays the sample + MIDI at the sample's tempo; with the DAW playing, the MIDI follows the song
    const bool playing = prev || hostPlaying;
    const double bpm = prev ? (pl ? pl->bpm : 120) : hostBpm;
    const double beatsPerSample = bpm / 60.0 / sr;
    const double blockBeats = n * beatsPerSample;

    const int sound = (int) p ("sound");
    if (sound >= 3) synths[0].allOff(); else synths[0].setSound (sound == 0 ? NovaMelody::SoftPluck : (sound == 1 ? NovaMelody::Keys : NovaMelody::LeadSound));
    const float mix = p ("mix") / 100.f;
    const float sampleGain = std::min (1.f, 2.f * (1.f - mix)), midiGain = std::min (1.f, 2.f * mix);

    auto allOff = [&]
    {
        for (int l = 0; l < 3; ++l) { for (auto& a : active[l]) synths[(size_t) l].noteOff (a.first); active[l].clear(); }
    };

    if (cutNow.exchange (false))
    {
        for (int l = 0; l < 3; ++l) { active[l].clear(); synths[(size_t) l].reset(); }
        if (! prev) wasPlaying = false;
    }

    double b0 = 0;
    if (prev)
    {
        if (! wasPlaying) { allOff(); previewBeat = 0; }
        b0 = previewBeat;
        previewBeat += blockBeats;
    }
    else if (hostPlaying)
    {
        b0 = hostBeat;
        if (! wasPlaying || std::abs (hostBeat - (lastHostBeat + blockBeats)) > 0.05) allOff();
        lastHostBeat = hostBeat;
    }
    else if (wasPlaying) allOff();
    wasPlaying = playing;
    for (const auto m : midi) if (m.getMessage().isAllNotesOff()) allOff();

    // ── sample (preview only: in the song it's already on your own track) ──
    if (prev && pl != nullptr && pl->sample != nullptr && pl->sample->getNumSamples() > 0 && sampleGain > 0)
    {
        const auto& s = *pl->sample;
        const double loopSec = pl->length * 60.0 / pl->bpm;
        const int loopLen = std::max (1, std::min (s.getNumSamples(), (int) (loopSec * sr)));
        const int start = (int) std::fmod (b0 * 60.0 / pl->bpm * sr, (double) loopLen);
        const float* src = s.getReadPointer (0);
        for (int i = 0; i < n; ++i)
        {
            const float v = src[(start + i) % loopLen] * sampleGain * 0.9f;
            buffer.addSample (0, i, v); buffer.addSample (1, i, v);
        }
    }

    // ── notes ──
    struct Ev { int s, lane, pitch, vel; bool on; };
    std::array<Ev, 768> evs; int ne = 0;
    if (playing && pl != nullptr && midiGain > 0)
    {
        const double L = std::max (1.0, pl->length), b1 = b0 + blockBeats;
        for (int l = 0; l < 3; ++l)
        {
            for (size_t i = 0; i < active[l].size();)
            {
                if (active[l][i].second < b1)
                {
                    if (ne < (int) evs.size()) evs[(size_t) ne++] = { (int) juce::jlimit (0.0, (double) n - 1, (active[l][i].second - b0) / beatsPerSample), l, active[l][i].first, 0, false };
                    active[l].erase (active[l].begin() + (long) i);
                }
                else ++i;
            }
            for (auto& m : pl->lanes[(size_t) l])
            {
                const double k = std::ceil ((b0 - m.start) / L - 1e-9);
                const double t = k * L + m.start;
                if (t >= b0 && t < b1 && ne < (int) evs.size() - 1)
                {
                    const int s = (int) juce::jlimit (0.0, (double) n - 1, (t - b0) / beatsPerSample);
                    evs[(size_t) ne++] = { s, l, m.pitch, m.vel, true };
                    const double off = t + std::max (0.03, m.len);
                    if (off < b1) evs[(size_t) ne++] = { (int) juce::jlimit ((double) s, (double) n - 1, (off - b0) / beatsPerSample), l, m.pitch, 0, false };
                    else if (active[l].size() < 256) active[l].push_back ({ m.pitch, off });
                }
            }
        }
        playBeat.store (std::fmod (std::max (0.0, b0), L));
    }
    else playBeat.store (-1.0);

    std::sort (evs.begin(), evs.begin() + ne, [] (const Ev& a, const Ev& b) { return a.s != b.s ? a.s < b.s : (! a.on && b.on); });
    synthBuf.setSize (2, n, false, false, true);
    synthBuf.clear();
    int pos = 0;
    auto renderTo = [&] (int end)
    {
        if (end <= pos) return;
        for (int l = 0; l < 3; ++l)
            if (l > 0 || sound < 3)
                synths[(size_t) l].render (synthBuf.getWritePointer (0) + pos, synthBuf.getWritePointer (1) + pos, end - pos, 0.5f * midiGain);
        pos = end;
    };
    for (int e = 0; e < ne; ++e)
    {
        renderTo (evs[(size_t) e].s);
        auto& sy = synths[(size_t) evs[(size_t) e].lane];
        if (evs[(size_t) e].on) sy.noteOn (evs[(size_t) e].pitch, evs[(size_t) e].vel / 127.f, false);
        else sy.noteOff (evs[(size_t) e].pitch);
    }
    renderTo (n);
    for (int c = 0; c < 2; ++c) buffer.addFrom (c, 0, synthBuf, c, 0, n);
    for (int c = 0; c < 2; ++c)
    {
        auto* d = buffer.getWritePointer (c);
        for (int i = 0; i < n; ++i) d[i] = std::isfinite (d[i]) ? juce::jlimit (-1.f, 1.f, d[i]) : 0.f;
    }
    midi.clear();
}

// ── UI state ────────────────────────────────────────────────────────────────
juce::String NovaFlipProcessor::getStateJson() const
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("analysing", analysing.load());
    o->setProperty ("status", status);
    o->setProperty ("hasSample", hasSample());
    o->setProperty ("file", fileName);
    o->setProperty ("seconds", seconds);
    o->setProperty ("tab", tab);
    o->setProperty ("written", written);
    if (hasSample())
    {
        juce::Array<juce::var> peaks;
        const int N = 400, len = sample22k.getNumSamples();
        for (int i = 0; i < N; ++i)
        {
            const int a = (int) ((juce::int64) i * len / N), b = (int) ((juce::int64) (i + 1) * len / N);
            peaks.add (std::round (sample22k.getMagnitude (0, a, std::max (1, b - a)) * 1000) / 1000);
        }
        o->setProperty ("peaks", peaks);
    }
    if (analysis.ok)
    {
        o->setProperty ("bpm", analysis.bpm);
        o->setProperty ("bpmFrom", analysis.bpmFrom);
        o->setProperty ("key", NovaMelody::keyName (analysis.key));
        o->setProperty ("keySure", analysis.keyConfidence > 0.6f);
        o->setProperty ("length", analysis.lengthBeats);
        o->setProperty ("notes", notesToVar (analysis.notes));
        o->setProperty ("all", notesToVar (analysis.all));
        juce::Array<juce::var> chords;
        for (auto& c : analysis.chords) chords.add (NovaMelody::chordName (c));
        o->setProperty ("chords", chords);
    }
    juce::Array<juce::var> ps;
    for (int k = 0; k < flip::kNumPartKinds; ++k)
    {
        auto* po = new juce::DynamicObject();
        po->setProperty ("kind", k);
        po->setProperty ("label", flip::partLabel (k));
        po->setProperty ("on", isPartOn (k));
        po->setProperty ("sel", parts[(size_t) k].sel);
        juce::Array<juce::var> vars;
        for (auto& v : parts[(size_t) k].vars) vars.add (notesToVar (v));
        po->setProperty ("vars", vars);
        ps.add (juce::var (po));
    }
    o->setProperty ("parts", ps);
    return juce::JSON::toString (juce::var (o), true);
}

juce::String NovaFlipProcessor::getFrameJson() const
{
    return "{\"preview\":" + juce::String (preview.load() ? "true" : "false")
         + ",\"beat\":" + juce::String (playBeat.load(), 3)
         + ",\"analysing\":" + juce::String (analysing.load() ? "true" : "false") + "}";
}

// ── project state ───────────────────────────────────────────────────────────
void NovaFlipProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    juce::ValueTree extra ("FLIP");
    extra.setProperty ("file", fileName, nullptr);
    extra.setProperty ("tab", tab, nullptr);
    extra.setProperty ("written", written, nullptr);
    juce::Array<juce::var> ps;
    for (auto& p : parts)
    {
        auto* po = new juce::DynamicObject();
        juce::Array<juce::var> vars; for (auto& v : p.vars) vars.add (notesToVar (v));
        po->setProperty ("vars", vars); po->setProperty ("sel", p.sel);
        ps.add (juce::var (po));
    }
    extra.setProperty ("parts", juce::JSON::toString (juce::var (ps), true), nullptr);
    if (hasSample())
    {
        // the sample travels with the project (mono FLAC at the model's rate: ~1 MB per 30 s)
        juce::MemoryBlock mb;
        {
            juce::FlacAudioFormat flac;
            std::unique_ptr<juce::AudioFormatWriter> w (flac.createWriterFor (new juce::MemoryOutputStream (mb, false), flip::kModelRate, 1, 16, {}, 0));
            if (w != nullptr) w->writeFromAudioSampleBuffer (sample22k, 0, sample22k.getNumSamples());
        }
        extra.setProperty ("audio", mb.toBase64Encoding(), nullptr);
    }
    state.appendChild (extra, nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void NovaFlipProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr) return;
    auto state = juce::ValueTree::fromXml (*xml);
    auto extra = state.getChildWithName ("FLIP");
    if (extra.isValid()) state.removeChild (extra, nullptr);
    apvts.replaceState (state);
    if (! extra.isValid()) return;
    fileName = extra["file"].toString();
    tab = (int) extra["tab"];
    written = (bool) extra["written"];
    const auto ps = juce::JSON::parse (extra["parts"].toString());
    if (auto* arr = ps.getArray())
        for (int k = 0; k < std::min (arr->size(), (int) flip::kNumPartKinds); ++k)
        {
            auto& p = parts[(size_t) k];
            p.sel = (int) (*arr)[k]["sel"];
            if (auto* vars = (*arr)[k]["vars"].getArray())
                for (int v = 0; v < std::min (vars->size(), kVars); ++v) p.vars[(size_t) v] = notesFromVar ((*vars)[v]);
        }
    juce::MemoryBlock mb;
    if (mb.fromBase64Encoding (extra["audio"].toString()) && mb.getSize() > 0)
    {
        juce::FlacAudioFormat flac;
        std::unique_ptr<juce::AudioFormatReader> rd (flac.createReaderFor (new juce::MemoryInputStream (mb, true), true));
        if (rd != nullptr)
        {
            sample22k.setSize (1, (int) rd->lengthInSamples);
            rd->read (&sample22k, 0, (int) rd->lengthInSamples, 0, true, false);
            seconds = sample22k.getNumSamples() / flip::kModelRate;
            rebuildPlaySample();
            keepPartsOnNextAnalysis = written;
            startAnalysis();
        }
    }
    publish();
    bump();
}

juce::AudioProcessorEditor* NovaFlipProcessor::createEditor() { return new NovaFlipEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new NovaFlipProcessor(); }
