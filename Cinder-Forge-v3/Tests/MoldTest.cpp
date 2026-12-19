#include "../Source/MoldAnalyzer.h"
#include "../Source/Forge.h"
#include "../Source/Matcher.h"
#include <cstdio>
// Synthesise a known tune (rich harmonic tone, 120 bpm) and check what Mold recovers.
int main()
{
    const double sr = 44100; const int total = (int) (sr * 6.0);
    std::vector<float> a ((size_t) total, 0.f);
    struct N { int note; double beat, len; };
    std::vector<N> truth = { {60,0,1},{64,1,1},{67,2,1},{72,3,0.5},{71,3.5,0.5},   // melody (beats)
                             {48,4,2},{52,4,2},{55,4,2},                              // chord
                             {45,6,1},{57,7,1} };                                     // bass + octave
    for (auto& n : truth)
    {
        const double f0 = 440.0 * std::pow (2.0, (n.note - 69) / 12.0), t0 = n.beat * 0.5, t1 = (n.beat + n.len) * 0.5;
        for (int i = (int) (t0 * sr); i < (int) (t1 * sr) + (int) (0.05 * sr) && i < total; ++i)
        {
            const double t = i / sr - t0; double env = t < 0.01 ? t / 0.01 : 1.0;
            if (i / sr > t1) env *= jmax (0.0, 1.0 - (i / sr - t1) / 0.05);
            double v = 0; for (int h = 1; h <= 8; ++h) v += std::sin (6.2831853 * f0 * h * t) / h;
            a[(size_t) i] += (float) (0.18 * v * env);
        }
    }
    MoldSettings s; s.bpm = 120; s.maxPoly = 4; s.grid = 4; s.rootKey = 0; s.scale = 1; s.sens = 0.6f;
    std::atomic<bool> dummy { false };
    auto res = Mold::analyse (a, sr, s, [] (float) {}, [] { return false; });
    Mold::quantise (res.notes, s);
    std::printf ("tuning %.1f cents, %d notes\n", res.tuningCents, (int) res.notes.size());
    for (auto& n : res.notes) std::printf ("  %-4s beat %.2f len %.2f vel %d\n", CP::noteName (n.outNote).toRawUTF8(), n.startBeat, n.lenBeats, n.vel);
    std::printf ("expected:\n");
    for (auto& n : truth) std::printf ("  %-4s beat %.2f len %.2f\n", CP::noteName (n.note).toRawUTF8(), n.beat, n.len);

    // ---- synth sanity: every wave, unison, FM, fold, all filter types
    for (int w = 0; w < 5; ++w)
    {
        ForgeEngine e; e.prepare (44100); CP::ForgeParams p; p.o1Wave = w; p.uniVoices = 5; p.fmAmt = 0.3f; p.fold = 0.3f; p.o1Wave = w; p.fType = w % 4; p.dlyMix = 0.2f; p.revMix = 0.2f;
        e.setParams (p); AudioBuffer<float> b (2, 512); MidiBuffer m; m.addEvent (MidiMessage::noteOn (1, 48, (uint8) 100), 0);
        float pk = 0; bool bad = false;
        for (int blk = 0; blk < 60; ++blk) { e.process (b, m); m.clear(); for (int i = 0; i < 512; ++i) { float v = b.getSample (0, i); if (! std::isfinite (v)) bad = true; pk = jmax (pk, std::abs (v)); } }
        std::printf ("wave %d peak %.3f %s\n", w, pk, bad ? "NaN!" : "ok");
    }
    // ---- slide support: pitch bend range and glide, measured by counting zero crossings
    {
        auto measure = [] (const CP::ForgeParams& p, std::vector<MidiMessage> msgs, int skipBlocks)
        {
            ForgeEngine e; e.prepare (44100); e.setParams (p); AudioBuffer<float> b (2, 512); MidiBuffer mb; int idx = 0;
            for (auto& mm : msgs) mb.addEvent (mm, idx++);
            int zc = 0; float prev = 0; const int blocks = 40; double ssr = 44100;
            for (int blk = 0; blk < blocks + skipBlocks; ++blk)
            { e.process (b, mb); mb.clear(); if (blk < skipBlocks) continue; for (int i = 0; i < 512; ++i) { float v = b.getSample (0, i); if (prev <= 0 && v > 0) ++zc; prev = v; } }
            return zc / (blocks * 512 / ssr);
        };
        CP::ForgeParams p; p.aA = 0.001f; p.aS = 1.f;
        const double plain = measure (p, { MidiMessage::noteOn (1, 60, (uint8) 100) }, 4);
        const double up2 = measure (p, { MidiMessage::pitchWheel (1, 16383), MidiMessage::noteOn (1, 60, (uint8) 100) }, 4);
        p.bendRange = 12; const double up12 = measure (p, { MidiMessage::pitchWheel (1, 16383), MidiMessage::noteOn (1, 60, (uint8) 100) }, 4);
        p.bendRange = 2; p.glide = 0.3f;
        const double slid = measure (p, { MidiMessage::noteOn (1, 60, (uint8) 100), MidiMessage::noteOn (1, 67, (uint8) 100) }, 0);
        std::printf ("middle C %.1f Hz | bend +2st %.1f (want 293.7) | bend +12st %.1f (want 523.3) | glide C->G averaged over 0.46s %.1f (between 261.6 and 392)\n", plain, up2, up12, slid);
    }
    // ---- auto slide: C4 held, G4 starts 100 ms later while C4 is still down -> same voice glides up
    {
        CP::ForgeParams sp; sp.aA = 0.001f; sp.aS = 1.f; ForgeEngine e; e.prepare (44100); e.setParams (sp);
        AudioBuffer<float> b (2, 512); std::vector<float> o; MidiBuffer m;
        for (int blk = 0; blk < 60; ++blk)
        {
            m.clear(); if (blk == 0) m.addEvent (MidiMessage::noteOn (1, 60, (uint8) 100), 0);
            if (blk == 9) m.addEvent (MidiMessage::noteOn (1, 67, (uint8) 100), 0);      // ~100 ms later, C4 still held
            if (blk == 12) m.addEvent (MidiMessage::noteOff (1, 60), 0);                 // the old note ends: must not cut the slid note
            e.process (b, m); for (int i = 0; i < 512; ++i) o.push_back (b.getSample (0, i));
        }
        auto hz = [&] (int a, int c) { int zc = 0; for (int i = a + 1; i < c; ++i) if (o[(size_t) i - 1] <= 0 && o[(size_t) i] > 0) ++zc; return zc / ((c - a) / 44100.0); };
        float lateRms = 0; for (int i = 40 * 512; i < 55 * 512; ++i) lateRms += o[(size_t) i] * o[(size_t) i];
        std::printf ("auto slide: before %.1f Hz | after %.1f Hz (want 261.6 -> 392.0) | still sounding after old note-off: %s\n", hz (4 * 512, 8 * 512), hz (45 * 512, 58 * 512), lateRms > 0.5f ? "yes" : "NO");
    }
    // ---- sample matcher: a 'pluck' made with known settings, played 17 cents sharp
    {
        CP::ForgeParams tp; tp.o1Wave = 2; tp.o2Wave = 3; tp.o2Lvl = 0.2f; tp.cutoff = 900; tp.fEnv = 0.7f; tp.fD = 0.15f; tp.fS = 0; tp.aD = 0.25f; tp.aS = 0.f; tp.aR = 0.2f; tp.tuneCents = 17.f;
        ForgeEngine e; e.prepare (44100); e.setParams (tp); AudioBuffer<float> b (2, 512); std::vector<float> smp; MidiBuffer m; m.addEvent (MidiMessage::noteOn (1, 57, (uint8) 100), 0);
        for (int i = 0; i < 90; ++i) { e.process (b, m); m.clear(); for (int k = 0; k < 512; ++k) smp.push_back (b.getSample (0, k)); }
        Matcher::Progress pr; pr.report = [] (float, float, const std::vector<float>&) {};
        auto r = Matcher::match (smp, 44100, 0, pr);
        std::printf ("match: pitch %s %+.1f cents (true A3 +17.0), score %.1f%% after %d tries (seed-only %.1f%%)\n  %s\n", CP::noteName (r.pitch.note).toRawUTF8(), r.pitch.cents, r.score, r.tried, r.history.empty() ? 0.f : r.history[7], r.summary.toRawUTF8());
    }
    // ---- detuned (-20 cents) sine bass
    {
        std::vector<float> b ((size_t) (sr * 4));
        const int notes[] = { 36, 43, 41, 38 };
        for (int k = 0; k < 4; ++k) for (int i = 0; i < (int) sr; ++i)
        { double f = 440.0 * std::pow (2.0, (notes[k] - 69) / 12.0 - 20.0 / 1200.0); b[(size_t) (k * sr + i)] = (float) (0.4 * std::sin (6.2831853 * f * i / sr) * (i > sr * 0.97 ? 0.0 : 1.0)); }
        MoldSettings s2; s2.bpm = 60; s2.grid = 1; s2.autoTune = true; s2.maxPoly = 1; s2.lo = 24;
        auto r2 = Mold::analyse (b, sr, s2, [] (float) {}, [] { return false; }); Mold::quantise (r2.notes, s2);
        std::printf ("bass: tuning %.1f cents (true -20)\n", r2.tuningCents);
        for (auto& n : r2.notes) std::printf ("  %-4s beat %.2f len %.2f\n", CP::noteName (n.outNote).toRawUTF8(), n.startBeat, n.lenBeats);
        std::printf ("expected C2 G2 F2 D2 on beats 0,1,2,3\n");
    }
    return 0;
}
