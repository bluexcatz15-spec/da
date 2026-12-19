#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Presets.h"

// ===========================================================================
CinderProcessor::CinderProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "CINDER", CP::createLayout())
{
}

CinderProcessor::~CinderProcessor()
{
    *alive = false;
    cancelMatch();
    cancelMold();
    if (moldThread) moldThread->stopThread (4000);
    const ScopedLock sl (hostLock);
    hosted.reset();
}

AudioProcessorEditor* CinderProcessor::createEditor() { return new CinderEditor (*this); }

void CinderProcessor::prepareToPlay (double sr, int block)
{
    currentSr = sr; currentBlock = block;
    forge.prepare (sr);
    hostScratch.setSize (8, jmax (block, 4096) * 2);
    const ScopedLock sl (hostLock);
    if (hosted != nullptr)
    {
        hosted->releaseResources();
        hostSr = sr; hostBlock = jmin (block, 4096);
        hosted->setPlayConfigDetails (hosted->getTotalNumInputChannels(), hosted->getTotalNumOutputChannels(), hostSr, hostBlock);
        hosted->prepareToPlay (hostSr, hostBlock);
    }
}

// ===========================================================================
//  Real-time audio
// ===========================================================================
void CinderProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    ScopedNoDenormals nd;
    const int n = buffer.getNumSamples();
    const double sr = getSampleRate();
    MidiBuffer in;
    in.addEvents (midi, 0, n, 0);
    keyboardState.processNextMidiBuffer (in, 0, n, true);

    // --- Mold preview transport
    const bool monMidi = *apvts.getRawParameterValue ("mMonMidi") > 0.5f;
    const bool monRef  = *apvts.getRawParameterValue ("mMonRef") > 0.5f;
    auto evs = std::atomic_load (&previewEvents);
    auto ref = std::atomic_load (&refBuf);
    if (previewStart.exchange (false)) { previewPos = 0; previewIdx = 0; in.addEvent (MidiMessage::allNotesOff (1), 0); }
    const bool playing = previewing.load();
    if (playing && evs != nullptr)
    {
        const double t0 = (double) previewPos / sr, t1 = (double) (previewPos + n) / sr;
        while (previewIdx < evs->size() && (*evs)[previewIdx].sec < t1)
        {
            const auto& e = (*evs)[previewIdx++];
            if (monMidi || e.m.isNoteOff()) in.addEvent (e.m, jlimit (0, n - 1, (int) ((e.sec - t0) * sr)));
        }
        if (t0 > refDuration.load() + 2.0) { previewing = false; in.addEvent (MidiMessage::allNotesOff (1), n - 1); }
    }
    else if (! playing && previewPos > 0) { in.addEvent (MidiMessage::allNotesOff (1), 0); previewPos = 0; }

    // --- sound source
    const bool useHosted = *apvts.getRawParameterValue ("source") > 0.5f;
    bool done = false;
    if (useHosted && hosted != nullptr)
    {
        const ScopedTryLock tl (hostLock);
        if (tl.isLocked() && hosted != nullptr && n <= hostScratch.getNumSamples())
        {
            AudioBuffer<float> view (hostScratch.getArrayOfWritePointers(), jmin (hostCh, hostScratch.getNumChannels()), n);
            view.clear();
            hosted->processBlock (view, in);
            for (int c = 0; c < 2; ++c) buffer.copyFrom (c, 0, view, jmin (c, view.getNumChannels() - 1), 0, n);
        }
        else buffer.clear();
        done = true;
    }
    if (! done)
    {
        forge.setParams (CP::readForgeParams (apvts));
        forge.process (buffer, in);
    }

    // --- original audio monitor
    if (playing && monRef && ref != nullptr)
    {
        const int rn = ref->getNumSamples();
        for (int i = 0; i < n; ++i)
        {
            const double rp = ((double) (previewPos + i) / sr) * refSr;
            if (rp < 0 || rp >= rn - 1) continue;
            const int i0 = (int) rp; const float fr = (float) (rp - i0);
            for (int c = 0; c < 2; ++c)
            {
                const auto* d = ref->getReadPointer (jmin (c, ref->getNumChannels() - 1));
                buffer.getWritePointer (c)[i] += 0.7f * (d[i0] + (d[i0 + 1] - d[i0]) * fr);
            }
        }
    }
    if (playing) { previewPos += n; previewSec = (double) previewPos / sr; }

    // --- scope feed
    int sp = fftPos.load(); float pk = 0.f;
    const auto* l = buffer.getReadPointer (0); const auto* r = buffer.getReadPointer (1);
    for (int i = 0; i < n; ++i) { const float m = 0.5f * (l[i] + r[i]); fftRing[sp] = m; sp = (sp + 1) & 2047; pk = jmax (pk, std::abs (m)); }
    fftPos = sp;
    level = jmax (pk, level.load() * 0.9f);
}

// ===========================================================================
//  Offline rendering (used by Cast, and by Mold's refine pass)
// ===========================================================================
AudioBuffer<float> CinderProcessor::renderOffline (std::vector<SeqEv> evs, double totalSec, bool useHosted,
                                                   const std::function<bool()>& cancel, double* srOut)
{
    std::sort (evs.begin(), evs.end(), [] (const SeqEv& a, const SeqEv& b) { return a.t < b.t; });
    const bool hostedOk = useHosted && hosted != nullptr;
    const double sr = hostedOk ? hostSr : (currentSr > 0 ? currentSr : 44100.0);
    if (srOut) *srOut = sr;
    const int total = (int) (totalSec * sr);
    AudioBuffer<float> out (2, jmax (1, total)); out.clear();
    MidiBuffer mb;
    size_t ei = 0;

    ForgeEngine local;
    std::unique_ptr<CriticalSection::ScopedLockType> hl;
    int bs = 512;
    if (hostedOk) { hl = std::make_unique<CriticalSection::ScopedLockType> (hostLock); bs = jmin (512, hostBlock); hosted->reset(); }
    else { local.prepare (sr); local.setParams (CP::readForgeParams (apvts)); }

    for (int pos = 0; pos < total; pos += bs)
    {
        if (cancel && cancel()) break;
        const int n = jmin (bs, total - pos);
        mb.clear();
        while (ei < evs.size() && evs[ei].t * sr < pos + n)
        { mb.addEvent (evs[ei].m, jmax (0, (int) (evs[ei].t * sr) - pos)); ++ei; }
        if (hostedOk)
        {
            AudioBuffer<float> view (hostScratch.getArrayOfWritePointers(), jmin (hostCh, hostScratch.getNumChannels()), n);
            view.clear();
            hosted->processBlock (view, mb);
            for (int c = 0; c < 2; ++c) out.copyFrom (c, pos, view, jmin (c, view.getNumChannels() - 1), 0, n);
        }
        else
        {
            AudioBuffer<float> tmp (2, n);
            local.process (tmp, mb);
            for (int c = 0; c < 2; ++c) out.copyFrom (c, pos, tmp, c, 0, n);
        }
    }
    if (hostedOk) hosted->reset();
    return out;
}

// ===========================================================================
//  Hosted plugin
// ===========================================================================
String CinderProcessor::loadHostedPlugin (const File& f)
{
    AudioPluginFormatManager fm; fm.addDefaultFormats();
    OwnedArray<PluginDescription> descs;
    for (auto* fmt : fm.getFormats())
        if (fmt->getName() == "VST3") fmt->findAllTypesForFile (descs, f.getFullPathName());
    if (descs.isEmpty()) return "No VST3 plugin found in that file.";
    PluginDescription* pick = descs[0];
    for (auto* d : descs) if (d->isInstrument) { pick = d; break; }
    if (pick->name.containsIgnoreCase ("Cinder Forge")) return "A plugin can't host itself.";

    const double sr = currentSr > 0 ? currentSr : 44100.0; const int bs = jmin (currentBlock > 0 ? currentBlock : 512, 4096);
    String err;
    auto inst = fm.createPluginInstance (*pick, sr, bs, err);
    if (inst == nullptr) return err.isEmpty() ? "Couldn't load that plugin." : err;

    if (onHostedWillChange) onHostedWillChange();
    inst->enableAllBuses();
    inst->setPlayConfigDetails (inst->getTotalNumInputChannels(), inst->getTotalNumOutputChannels(), sr, bs);
    inst->prepareToPlay (sr, bs);
    {
        const ScopedLock sl (hostLock);
        hosted = std::move (inst);
        hostSr = sr; hostBlock = bs;
        hostCh = jmax (2, hosted->getTotalNumInputChannels(), hosted->getTotalNumOutputChannels());
        hostedName = pick->name; hostedPath = f.getFullPathName();
    }
    sendChangeMessage();
    return {};
}

void CinderProcessor::unloadHostedPlugin()
{
    if (onHostedWillChange) onHostedWillChange();
    { const ScopedLock sl (hostLock); hosted.reset(); hostedName = {}; hostedPath = {}; }
    sendChangeMessage();
}

// ===========================================================================
//  Mold
// ===========================================================================
MoldSettings CinderProcessor::readMoldSettings() const
{
    auto g = [&] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    MoldSettings s;
    s.bpm = g ("mBpm"); s.rootKey = (int) g ("mKey"); s.scale = (int) g ("mScale"); s.cents = g ("mCents");
    s.autoTune = g ("mAutoTune") > 0.5f; s.transpose = (int) g ("mTranspose"); s.grid = (int) g ("mGrid");
    s.quant = g ("mQuant"); s.keySnap = g ("mKeySnap"); s.sens = g ("mSens"); s.maxPoly = (int) g ("mPoly");
    s.minMs = g ("mMinMs"); s.lo = (int) g ("mLow"); s.hi = (int) g ("mHigh"); s.offsetMs = g ("mOffset");
    return s;
}

void CinderProcessor::loadAudioFile (const File& f)
{
    cancelMold();
    AudioFormatManager afm; afm.registerBasicFormats();
    std::unique_ptr<AudioFormatReader> r (afm.createReaderFor (f));
    if (r == nullptr) { setStatus ("Couldn't read " + f.getFileName() + ". Try wav, mp3, ogg, flac or aiff."); return; }
    if (r->lengthInSamples > (int64) (r->sampleRate * 60 * 12)) { setStatus ("That file is longer than 12 minutes. Trim it first."); return; }
    auto buf = std::make_shared<AudioBuffer<float>> (jmin (2, (int) r->numChannels), (int) r->lengthInSamples);
    r->read (buf.get(), 0, (int) r->lengthInSamples, 0, true, true);

    // overview for the display
    const int cols = 2400, len = buf->getNumSamples();
    auto wf = std::make_shared<std::vector<float>> ((size_t) cols * 2, 0.f);
    for (int c = 0; c < cols; ++c)
    {
        const int a = (int) ((int64) len * c / cols), b = jmax (a + 1, (int) ((int64) len * (c + 1) / cols));
        float mn = 0, mx = 0;
        for (int i = a; i < b && i < len; ++i)
        { float s = 0; for (int ch = 0; ch < buf->getNumChannels(); ++ch) s += buf->getSample (ch, i); s /= buf->getNumChannels(); mn = jmin (mn, s); mx = jmax (mx, s); }
        (*wf)[(size_t) c * 2] = mn; (*wf)[(size_t) c * 2 + 1] = mx;
    }
    audioFile = f; refSr = r->sampleRate;
    refDuration = (double) len / refSr;
    std::atomic_store (&refBuf, buf);
    std::atomic_store (&waveform, std::shared_ptr<const std::vector<float>> (wf));
    std::atomic_store (&mold, std::shared_ptr<const MoldSnapshot>());
    std::atomic_store (&previewEvents, std::shared_ptr<const std::vector<PEv>>());
    { const ScopedLock sl (rawLock); rawNotes.clear(); }
    setStatus (f.getFileName() + " loaded. Set the BPM and key, then hit Cast MIDI.");
}

class MatchThread : public Thread
{
public:
    MatchThread (CinderProcessor& o, int eff) : Thread ("Sample match"), p (o), effort (eff) {}
    void run() override
    {
        auto buf = std::atomic_load (&p.refBuf);
        if (buf == nullptr) return;
        std::vector<float> mono ((size_t) buf->getNumSamples());
        for (int i = 0; i < buf->getNumSamples(); ++i)
        { float v = 0; for (int c = 0; c < buf->getNumChannels(); ++c) v += buf->getSample (c, i); mono[(size_t) i] = v / buf->getNumChannels(); }
        auto publish = [this] (bool run, bool done, float prog, float score, const std::vector<float>& h, const Matcher::Result* r)
        {
            auto mi = std::make_shared<MatchInfo>(); mi->running = run; mi->done = done; mi->progress = prog; mi->liveScore = score; mi->hist = h; if (r) mi->r = *r;
            std::atomic_store (&p.matchInfo, std::shared_ptr<const MatchInfo> (mi)); p.sendChangeMessage();
        };
        p.setStatus ("Finding the exact pitch, then trying patches...", 0.f);
        publish (true, false, 0.f, 0.f, {}, nullptr);
        Matcher::Progress pr;
        pr.report = [&] (float f, float score, const std::vector<float>& h) { publish (true, false, f, score, h, nullptr); p.setStatus ("Trying patches... " + String ((int) (score + 0.5f)) + "% close so far", f); };
        pr.cancel = [this] { return threadShouldExit(); };
        auto res = Matcher::match (mono, p.refSr, effort, pr);
        if (threadShouldExit() || ! res.ok) { publish (false, false, 0.f, 0.f, {}, nullptr); p.setStatus (res.ok ? "Stopped." : "That sample is too short to match."); return; }
        publish (false, true, 1.f, res.score, res.history, &res);
        auto alive = p.alive; auto* pp = &p;
        MessageManager::callAsync ([alive, pp, res] { if (*alive) pp->applyMatch (res); });
    }
private:
    CinderProcessor& p; int effort;
};

void CinderProcessor::startMatch()
{
    if (refBuf == nullptr) { setStatus ("Load a sample first."); return; }
    cancelMatch();
    matchThread = std::make_unique<MatchThread> (*this, (int) *apvts.getRawParameterValue ("matchEffort"));
    matchThread->startThread();
}
void CinderProcessor::cancelMatch() { if (matchThread) { matchThread->signalThreadShouldExit(); matchThread->stopThread (4000); } }

void CinderProcessor::applyMatch (const Matcher::Result& r)
{
    for (auto& kv : Matcher::toPairs (r)) setParamPlain (kv.first, kv.second);
    setParamPlain ("source", 0.f);
    setStatus ("Matched " + CP::noteName (r.pitch.note) + String (r.pitch.cents >= 0 ? " +" : " ") + String (r.pitch.cents, 1) + " cents, "
               + String ((int) (r.score + 0.5f)) + "% close. Play " + CP::noteName (r.pitch.note) + " in Forge, or use the Hear buttons.");
}

void CinderProcessor::playMatch (int mode)
{
    auto mi = getMatch(); if (mi == nullptr || ! mi->done) { setStatus ("Run a match first."); return; }
    setParamPlain ("mMonRef", mode != 1 ? 1.f : 0.f); setParamPlain ("mMonMidi", mode != 0 ? 1.f : 0.f);
    auto evs = std::make_shared<std::vector<PEv>>();
    evs->push_back ({ 0.0, MidiMessage::noteOn (1, mi->r.pitch.note, (uint8) 100) });
    evs->push_back ({ mi->r.hold, MidiMessage::noteOff (1, mi->r.pitch.note) });
    std::atomic_store (&previewEvents, std::shared_ptr<const std::vector<PEv>> (evs));
    startPreview();
}

class MoldThread : public Thread
{
public:
    MoldThread (CinderProcessor& o) : Thread ("Mold analysis"), p (o) {}
    void run() override
    {
        auto buf = std::atomic_load (&p.refBuf);
        if (buf == nullptr) return;
        const auto s = p.readMoldSettings();
        const bool useHosted = *p.apvts.getRawParameterValue ("source") > 0.5f && p.hosted != nullptr;
        const bool refine = *p.apvts.getRawParameterValue ("mRefine") > 0.5f;

        std::vector<float> mono ((size_t) buf->getNumSamples());
        for (int i = 0; i < buf->getNumSamples(); ++i)
        { float v = 0; for (int c = 0; c < buf->getNumChannels(); ++c) v += buf->getSample (c, i); mono[(size_t) i] = v / buf->getNumChannels(); }

        p.setStatus ("Listening to the audio...", 0.02f);
        auto res = Mold::analyse (mono, p.refSr, s, [this] (float f) { p.setStatus ("Listening to the audio...", f); },
                                  [this] { return threadShouldExit(); });
        if (threadShouldExit()) { p.setStatus ("Cancelled."); return; }
        if (res.notes.empty()) { p.setStatus ("No notes found. Raise sensitivity or widen the note range."); return; }

        if (refine)
        {
            p.setStatus (String ("Refining ") + String ((int) res.notes.size()) + " notes against the sound...", 0.82f);
            p.refineVelocities (res.notes, mono, p.refSr, res.tuningCents, useHosted, [this] { return threadShouldExit(); });
        }
        if (threadShouldExit()) return;
        p.publishMold (res.notes, s, res.tuningCents, res.durationSec);
        if (s.autoTune)
            MessageManager::callAsync ([&pp = p, c = res.tuningCents]
            { if (auto* prm = pp.apvts.getParameter ("mCents")) prm->setValueNotifyingHost (prm->convertTo0to1 ((float) jlimit (-100.0, 100.0, c))); });
        p.setStatus (String ((int) res.notes.size()) + " notes cast. Press play to compare, or drag the MIDI into FL.", -1.f);
    }
private:
    CinderProcessor& p;
};

void CinderProcessor::startMold()
{
    if (refBuf == nullptr) { setStatus ("Load an audio file first."); return; }
    cancelMold();
    moldThread = std::make_unique<MoldThread> (*this);
    moldThread->startThread();
}
void CinderProcessor::cancelMold() { if (moldThread) { moldThread->signalThreadShouldExit(); moldThread->stopThread (3000); } }

void CinderProcessor::refineVelocities (std::vector<DetectedNote>& notes, const std::vector<float>& ref, double rSr,
                                        double tuning, bool useHosted, const std::function<bool()>& cancel)
{
    const double a4 = 440.0 * std::exp2 (tuning / 1200.0);
    for (int pass = 0; pass < 2; ++pass)
    {
        std::vector<SeqEv> evs; double maxT = 0;
        for (auto& n : notes)
        {
            evs.push_back ({ n.t0, MidiMessage::noteOn (1, n.note, (uint8) n.vel) });
            evs.push_back ({ n.t1, MidiMessage::noteOff (1, n.note) });
            maxT = jmax (maxT, n.t1);
        }
        double rsr = 44100;
        auto out = renderOffline (evs, maxT + 1.0, useHosted, cancel, &rsr);
        if (cancel()) return;
        std::vector<float> rend ((size_t) out.getNumSamples());
        for (int i = 0; i < out.getNumSamples(); ++i) rend[(size_t) i] = 0.5f * (out.getSample (0, i) + out.getSample (1, i));

        std::vector<DetectedNote> kept;
        for (auto& n : notes)
        {
            const double a = n.t0 + 0.03, b = jmin (n.t1, n.t0 + 0.5);
            if (b - a < 0.05) { kept.push_back (n); continue; }
            const double f0 = a4 * std::exp2 ((n.note - 69) / 12.0);
            const int ra = (int) (a * rSr), rn = (int) ((b - a) * rSr), ga = (int) (a * rsr), gn = (int) ((b - a) * rsr);
            if (ra + rn > (int) ref.size() || ga + gn > (int) rend.size()) { kept.push_back (n); continue; }
            const double aRef = Mold::bandAmplitude (ref.data() + ra, rn, rSr, f0, 4);
            const double aRen = Mold::bandAmplitude (rend.data() + ga, gn, rsr, f0, 4);
            if (aRen < 1e-6) { kept.push_back (n); continue; }
            const double g = aRef / aRen;
            if (pass == 1 && g < 0.08) continue;                       // the reference barely contains this note: ghost
            n.vel = jlimit (8, 127, (int) std::lround (n.vel * std::pow (jlimit (0.4, 2.5, g), 0.75)));
            kept.push_back (n);
        }
        notes = std::move (kept);
    }
}

void CinderProcessor::publishMold (const std::vector<DetectedNote>& raw, const MoldSettings& s, double tuning, double duration)
{
    { const ScopedLock sl (rawLock); rawNotes = raw; rawTuning = tuning; rawDuration = duration; }
    requantise();
}

void CinderProcessor::requantise()
{
    std::vector<DetectedNote> notes; double tuning, dur;
    { const ScopedLock sl (rawLock); notes = rawNotes; tuning = rawTuning; dur = rawDuration; }
    if (notes.empty()) return;
    auto s = readMoldSettings();
    Mold::quantise (notes, s);
    auto snap = std::make_shared<MoldSnapshot>();
    snap->notes = std::move (notes); snap->bpm = s.bpm; snap->offsetSec = s.offsetMs * 0.001;
    snap->duration = dur; snap->tuning = tuning; snap->transpose = s.transpose;
    std::atomic_store (&mold, std::shared_ptr<const MoldSnapshot> (snap));
    rebuildPreviewEvents();
    sendChangeMessage();
}

void CinderProcessor::rebuildPreviewEvents()
{
    auto m = getMold(); if (m == nullptr) return;
    auto evs = std::make_shared<std::vector<PEv>>();
    const double spb = 60.0 / m->bpm;
    for (auto& n : m->notes)
    {
        evs->push_back ({ n.startBeat * spb + m->offsetSec, MidiMessage::noteOn (1, n.outNote, (uint8) n.vel) });
        evs->push_back ({ (n.startBeat + n.lenBeats) * spb + m->offsetSec, MidiMessage::noteOff (1, n.outNote) });
    }
    std::sort (evs->begin(), evs->end(), [] (const PEv& a, const PEv& b) { return a.sec < b.sec; });
    std::atomic_store (&previewEvents, std::shared_ptr<const std::vector<PEv>> (evs));
}

bool CinderProcessor::writeMidiFile (const File& f)
{
    auto m = getMold(); if (m == nullptr || m->notes.empty()) return false;
    constexpr int ppq = 960;
    MidiMessageSequence seq, tempo;
    tempo.addEvent (MidiMessage::tempoMetaEvent ((int) (60000000.0 / m->bpm)), 0);
    tempo.addEvent (MidiMessage::timeSignatureMetaEvent (4, 4), 0);
    for (auto& n : m->notes)
    {
        seq.addEvent (MidiMessage::noteOn (1, n.outNote, (uint8) n.vel), std::round (n.startBeat * ppq));
        seq.addEvent (MidiMessage::noteOff (1, n.outNote), std::round ((n.startBeat + n.lenBeats) * ppq));
    }
    seq.updateMatchedPairs();
    MidiFile mf; mf.setTicksPerQuarterNote (ppq); mf.addTrack (tempo); mf.addTrack (seq);
    f.deleteFile();
    FileOutputStream out (f);
    return out.openedOk() && mf.writeTo (out);
}

// ===========================================================================
//  Presets / randomiser
// ===========================================================================
void CinderProcessor::setParamPlain (const String& id, float v)
{ if (auto* p = apvts.getParameter (id)) p->setValueNotifyingHost (p->convertTo0to1 (v)); }

StringArray CinderProcessor::presetNames()
{
    StringArray n { "Raw iron", "Twin slag", "Slag bass", "Ember pluck", "Cast-iron lead", "Furnace pad", "Anvil strike", "Rust keys" };
    for (auto& u : userPresets()) n.add (u.name);
    return n;
}

void CinderProcessor::loadPreset (int idx)
{
    for (auto& id : CP::forgeIDs()) if (auto* p = apvts.getParameter (id)) p->setValueNotifyingHost (p->getDefaultValue());
    if (idx == 0) return;                                   // Raw iron: the untouched default, a plain sine
    using V = std::vector<std::pair<const char*, float>>;
    if (idx >= factoryPresetCount())
    {
        const auto& up = userPresets();
        if (idx - factoryPresetCount() < (int) up.size()) for (auto& kv : up[(size_t) (idx - factoryPresetCount())].v) setParamPlain (kv.first, kv.second);
        return;
    }
    const V twin { {"o1Wave",2},{"o2Wave",3},{"o2Lvl",0.45f},{"o2Fine",7},{"cutoff",7000},{"fEnv",0.3f},{"keyTrk",0.3f},{"aD",0.35f},{"aS",0.7f},{"aR",0.3f} };
    for (auto& kv : twin) setParamPlain (kv.first, kv.second);   // base for every saw/square patch below
    V v;
    switch (idx)
    {
        case 2: v = { {"o1Lvl",0.9f},{"o2Oct",-1},{"o2Lvl",0.6f},{"subLvl",0.55f},{"cutoff",420},{"reso",0.35f},{"fEnv",0.55f},
                      {"fD",0.22f},{"fS",0.15f},{"aS",0.9f},{"aR",0.12f},{"drive",0.35f},{"fold",0.12f} }; break;
        case 3: v = { {"o1Wave",3},{"o2Wave",2},{"o2Lvl",0.5f},{"cutoff",1800},{"reso",0.3f},{"fEnv",0.75f},{"fD",0.18f},{"fS",0},{"aD",0.3f},{"aS",0},{"aR",0.25f},
                      {"dlyMix",0.25f},{"dlyTime",290},{"revMix",0.2f} }; break;
        case 4: v = { {"o1Lvl",0.8f},{"o2Wave",2},{"o2Fine",12},{"o2Lvl",0.7f},{"uniVoices",3},{"uniDetune",0.35f},{"cutoff",3800},{"reso",0.25f},
                      {"fEnv",0.25f},{"aA",0.01f},{"aS",0.8f},{"aR",0.25f},{"lfoRate",5.2f},{"lfoDepth",0.12f},{"lfoDest",0},{"dlyMix",0.2f},{"revMix",0.15f},{"drive",0.2f},{"glide",0.08f} }; break;
        case 5: v = { {"o2Wave",2},{"o2Fine",-9},{"o2Lvl",0.7f},{"uniVoices",6},{"uniDetune",0.5f},{"uniWidth",1},{"cutoff",1400},{"reso",0.18f},{"fEnv",0.3f},
                      {"fA",1.2f},{"fD",2.5f},{"fS",0.6f},{"aA",0.9f},{"aD",1},{"aS",0.85f},{"aR",2.2f},{"lfoRate",0.25f},{"lfoDepth",0.3f},{"lfoDest",1},{"revMix",0.4f},{"revSize",0.8f} }; break;
        case 6: v = { {"o1Wave",0},{"o1Oct",-1},{"o1Lvl",1},{"o2Wave",4},{"o2Lvl",0.35f},{"noiseLvl",0.2f},{"fmAmt",0.45f},{"cutoff",2600},{"fEnv",0.6f},{"fD",0.08f},{"fS",0},
                      {"aD",0.18f},{"aS",0},{"aR",0.4f},{"drive",0.5f},{"fold",0.3f},{"revMix",0.25f},{"revSize",0.4f} }; break;
        case 7: v = { {"o1Wave",1},{"o1Lvl",0.9f},{"o2Wave",0},{"o2Oct",1},{"o2Lvl",0.5f},{"fmAmt",0.22f},{"cutoff",5200},{"fEnv",0.1f},{"aD",0.9f},{"aS",0.35f},{"aR",0.5f},
                      {"lfoRate",4.5f},{"lfoDepth",0.08f},{"lfoDest",3},{"revMix",0.2f},{"dlyMix",0.15f} }; break;
        default: break;
    }
    for (auto& kv : v) setParamPlain (kv.first, kv.second);
}

void CinderProcessor::randomise()
{
    Random r;
    auto norm = [&] (const char* id, float lo, float hi) { if (auto* p = apvts.getParameter (id)) p->setValueNotifyingHost (lo + (hi - lo) * r.nextFloat()); };
    auto plain = [&] (const char* id, float lo, float hi) { setParamPlain (id, lo + (hi - lo) * r.nextFloat()); };
    plain ("o1Wave", 0, 3.99f); plain ("o2Wave", 0, 4.99f); setParamPlain ("o1Oct", (float) r.nextInt (3) - 1); setParamPlain ("o2Oct", (float) r.nextInt (3) - 1);
    plain ("o1Fine", -12, 12); plain ("o2Fine", -25, 25); plain ("o1Lvl", 0.6f, 1.f); plain ("o2Lvl", 0.f, 0.8f);
    plain ("subLvl", 0.f, r.nextBool() ? 0.6f : 0.f); plain ("noiseLvl", 0.f, r.nextInt (3) == 0 ? 0.25f : 0.f);
    plain ("fmAmt", 0.f, r.nextBool() ? 0.5f : 0.f); plain ("fold", 0.f, r.nextBool() ? 0.6f : 0.f); plain ("drive", 0.f, 0.45f);
    setParamPlain ("uniVoices", (float) (1 + r.nextInt (5))); plain ("uniDetune", 0.1f, 0.6f); plain ("uniWidth", 0.2f, 1.f);
    setParamPlain ("fType", r.nextInt (5) == 0 ? (float) (1 + r.nextInt (3)) : 0.f);
    norm ("cutoff", 0.3f, 0.85f); plain ("reso", 0.f, 0.55f); plain ("fEnv", -0.3f, 0.9f); plain ("keyTrk", 0.f, 0.8f);
    norm ("aA", 0.f, 0.25f); norm ("aD", 0.2f, 0.7f); plain ("aS", 0.f, 1.f); norm ("aR", 0.1f, 0.6f);
    norm ("fA", 0.f, 0.2f); norm ("fD", 0.2f, 0.7f); plain ("fS", 0.f, 0.8f); norm ("fR", 0.1f, 0.6f);
    plain ("lfoShape", 0, 4.99f); norm ("lfoRate", 0.1f, 0.7f); plain ("lfoDepth", 0.f, r.nextBool() ? 0.35f : 0.f); plain ("lfoDest", 0, 3.99f);
    plain ("dlyMix", 0.f, r.nextBool() ? 0.35f : 0.f); plain ("revMix", 0.f, r.nextBool() ? 0.4f : 0.f); plain ("revSize", 0.3f, 0.9f);
}

// ===========================================================================
//  State
// ===========================================================================
void CinderProcessor::getStateInformation (MemoryBlock& dest)
{
    auto xml = apvts.copyState().createXml();
    if (xml == nullptr) return;
    xml->setAttribute ("audioFile", audioFile.getFullPathName());
    xml->setAttribute ("hostedPath", hostedPath);
    if (hosted != nullptr)
    {
        MemoryBlock mb; hosted->getStateInformation (mb);
        xml->setAttribute ("hostedState", mb.toBase64Encoding());
    }
    copyXmlToBinary (*xml, dest);
}

void CinderProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return;
    apvts.replaceState (ValueTree::fromXml (*xml));
    const File hp (xml->getStringAttribute ("hostedPath"));
    if (hp.getFullPathName().isNotEmpty() && hp.exists() && hp.getFullPathName() != hostedPath)
    {
        if (loadHostedPlugin (hp).isEmpty() && hosted != nullptr)
        {
            MemoryBlock mb;
            if (mb.fromBase64Encoding (xml->getStringAttribute ("hostedState")) && mb.getSize() > 0)
            { const ScopedLock sl (hostLock); hosted->setStateInformation (mb.getData(), (int) mb.getSize()); }
        }
    }
    const File af (xml->getStringAttribute ("audioFile"));
    if (af.existsAsFile() && af != audioFile) loadAudioFile (af);
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new CinderProcessor(); }
