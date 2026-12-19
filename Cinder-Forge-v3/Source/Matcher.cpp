#include "Matcher.h"

namespace Matcher
{
static constexpr int kBands = 24, kSlices = 8;

// ------------------------------------------------------------------ pitch
static double combScore (const float* x, int n, double sr, double f0)
{
    double s = 0, wsum = 0;
    for (int h = 1; h <= 7; ++h)
    {
        if (f0 * h > sr * 0.45) break;
        const double w = std::pow (0.88, h - 1);
        s += w * Mold::bandAmplitude (x, n, sr, f0 * h, 1); wsum += w;
    }
    return wsum > 0 ? s / wsum : 0.0;
}

PitchResult detectPitch (const std::vector<float>& mono, double sr)
{
    PitchResult r;
    if (mono.size() < 4096) return r;
    // analyse the loudest steady stretch (just after the attack)
    const int hopL = (int) (sr * 0.02); double best = 0; size_t bi = 0;
    for (size_t i = 0; i + (size_t) hopL < mono.size(); i += (size_t) hopL)
    { double e = 0; for (int j = 0; j < hopL; ++j) e += (double) mono[i + (size_t) j] * mono[i + (size_t) j]; if (e > best) { best = e; bi = i; } }
    size_t start = jmin (mono.size() - 2048, bi + (size_t) (sr * 0.03));
    const int len = (int) jmin ((size_t) (sr * 0.35), mono.size() - start);
    // flatten the volume across the window: a decaying note would otherwise drag the measured pitch by a few cents
    std::vector<float> flat ((size_t) len);
    {
        const int fr = jmax (16, (int) (sr * 0.005)); const int nf = len / fr + 2; std::vector<float> env ((size_t) nf, 0.f); float emax = 1e-9f;
        for (int f = 0; f < nf; ++f) { double e = 0; int c = 0; for (int j = 0; j < fr; ++j) { const int k = f * fr + j - fr / 2; if (k >= 0 && k < len) { const float v = mono[start + (size_t) k]; e += (double) v * v; ++c; } }
                                       env[(size_t) f] = c ? (float) std::sqrt (e / c) : 0.f; emax = jmax (emax, env[(size_t) f]); }
        for (int i = 0; i < len; ++i)
        { const float t = (float) i / fr; const int f0 = (int) t; const float e = env[(size_t) f0] + (env[(size_t) jmin (nf - 1, f0 + 1)] - env[(size_t) f0]) * (t - f0);
          flat[(size_t) i] = mono[start + (size_t) i] / jmax (e, emax * 0.08f); }
    }
    const float* x = flat.data();

    // coarse: every semitone
    int bestNote = 60; double bestS = -1;
    for (int n = 24; n <= 100; ++n)
    { const double s = combScore (x, len, sr, 440.0 * std::pow (2.0, (n - 69) / 12.0)); if (s > bestS) { bestS = s; bestNote = n; } }
    // octave check: prefer the lower note when it really has its own fundamental (a comb on 2f0 hides f0)
    for (int k = 0; k < 2 && bestNote - 12 >= 24; ++k)
    {
        const double fh = 440.0 * std::pow (2.0, (bestNote - 69) / 12.0), fl = fh * 0.5;
        const double aL = Mold::bandAmplitude (x, len, sr, fl, 1), aH = Mold::bandAmplitude (x, len, sr, fh, 1);
        if (aL >= 0.3 * aH && combScore (x, len, sr, fl) >= 0.5 * combScore (x, len, sr, fh)) bestNote -= 12; else break;
    }
    // sweep every tuning offset (1 cent), then refine to 0.1 cent
    double bestC = 0; bestS = -1;
    for (double c = -50; c <= 50; c += 1.0)
    { const double s = combScore (x, len, sr, 440.0 * std::pow (2.0, (bestNote - 69 + c / 100.0) / 12.0)); if (s > bestS) { bestS = s; bestC = c; } }
    // fine pass: locate each harmonic's true peak (+-12 cents, 0.5 ct steps) and average the offsets, weighted by strength
    {
        double sum = 0, wsum = 0;
        for (int h = 1; h <= 6; ++h)
        {
            const double base = 440.0 * std::pow (2.0, (bestNote - 69 + bestC / 100.0) / 12.0) * h;
            if (base > sr * 0.45) break;
            double bo = 0, ba = -1;
            for (double o = -12.0; o <= 12.0; o += 0.5)
            { const double a = Mold::bandAmplitude (x, len, sr, base * std::pow (2.0, o / 1200.0), 1); if (a > ba) { ba = a; bo = o; } }
            if (ba > 1e-5) { sum += ba * bo; wsum += ba; }
        }
        if (wsum > 0) bestC += sum / wsum;
    }
    if (bestC > 50) { bestC -= 100; ++bestNote; } else if (bestC < -50) { bestC += 100; --bestNote; }
    r.note = bestNote; r.cents = bestC; r.hz = 440.0 * std::pow (2.0, (bestNote - 69 + bestC / 100.0) / 12.0);
    double rms = 0; for (int i = 0; i < len; ++i) rms += (double) x[i] * x[i];
    r.confidence = (float) jlimit (0.0, 1.0, bestS / (std::sqrt (rms / len) + 1e-9) * 2.0);
    return r;
}

// ------------------------------------------------------------------ features
struct Feat { std::vector<float> spec; std::vector<float> env; float rmsDb = -90.f; };

static Feat features (const std::vector<float>& x, double sr, int L)
{
    Feat f; f.spec.assign ((size_t) (kSlices * kBands), -90.f);
    static dsp::FFT fft (11); static dsp::WindowingFunction<float> win (2048, dsp::WindowingFunction<float>::hann, false);
    const double binHz = sr / 2048.0, top = jmin (12000.0, sr * 0.45);
    static const double centers[kSlices] { 0.01, 0.04, 0.1, 0.2, 0.35, 0.55, 0.8, 1.1 };
    float data[4096];
    for (int s = 0; s < kSlices; ++s)
    {
        const int c = (int) (centers[s] * sr), a = c - 1024;
        if (c >= L) break;
        std::fill (data, data + 4096, 0.f);
        for (int i = 0; i < 2048; ++i) { const int k = a + i; if (k >= 0 && k < (int) x.size()) data[i] = x[(size_t) k]; }
        win.multiplyWithWindowingTable (data, 2048);
        fft.performFrequencyOnlyForwardTransform (data);
        for (int b = 0; b < kBands; ++b)
        {
            const double f0 = 60.0 * std::pow (top / 60.0, (double) b / kBands), f1 = 60.0 * std::pow (top / 60.0, (double) (b + 1) / kBands);
            const int k0 = jlimit (1, 1022, (int) std::floor (f0 / binHz)), k1 = jlimit (k0, 1023, (int) std::ceil (f1 / binHz));
            double p = 0; for (int k = k0; k <= k1; ++k) p += (double) data[k] * data[k];
            f.spec[(size_t) (s * kBands + b)] = (float) (10.0 * std::log10 (p / (k1 - k0 + 1) / 262144.0 + 1e-9));
        }
    }
    const int fr = jmax (1, (int) (sr * 0.01)); double tot = 0; int cnt = 0;
    for (int i = 0; i + fr <= jmin (L, (int) x.size()); i += fr)
    {
        double e = 0; for (int j = 0; j < fr; ++j) e += (double) x[(size_t) (i + j)] * x[(size_t) (i + j)];
        f.env.push_back ((float) (10.0 * std::log10 (e / fr + 1e-10))); tot += e; cnt += fr;
    }
    f.rmsDb = (float) (10.0 * std::log10 (tot / jmax (1, cnt) + 1e-10));
    return f;
}

static double distance (const Feat& t, const Feat& c)
{
    const float shift = t.rmsDb - c.rmsDb;                         // compare shape, not loudness
    double sd = 0, sw = 0;
    for (size_t i = 0; i < t.spec.size(); ++i)
    {
        if (t.spec[i] <= -89.f) continue;
        const double w = jlimit (0.15, 1.0, (t.spec[i] + 75.0) / 45.0);
        sd += w * std::abs (jlimit (-90.f, 20.f, t.spec[i]) - jlimit (-90.f, 20.f, c.spec[i] + shift)); sw += w;
    }
    double ed = 0; const size_t n = jmin (t.env.size(), c.env.size());
    const float tmax = *std::max_element (t.env.begin(), t.env.end());
    for (size_t i = 0; i < n; ++i) ed += std::abs (jmax (t.env[i], tmax - 60.f) - jmax (c.env[i] + shift, tmax - 60.f));
    return 0.62 * (sw > 0 ? sd / sw : 50.0) + 0.38 * (n ? ed / (double) n : 50.0) * 0.6;
}

// ------------------------------------------------------------------ search space
struct Genome { CP::ForgeParams p; float hold = 0.5f; };
struct DimF { float CP::ForgeParams::* m; float lo, hi; bool lg; };
struct DimI { int CP::ForgeParams::* m; int lo, hi; };
static const std::vector<DimF>& dimsF()
{
    static const std::vector<DimF> d = {
        { &CP::ForgeParams::o1Lvl, 0.3f, 1.f, false }, { &CP::ForgeParams::o2Lvl, 0.f, 1.f, false }, { &CP::ForgeParams::subLvl, 0.f, 0.8f, false },
        { &CP::ForgeParams::noiseLvl, 0.f, 0.5f, false }, { &CP::ForgeParams::fmAmt, 0.f, 0.8f, false }, { &CP::ForgeParams::fold, 0.f, 0.8f, false },
        { &CP::ForgeParams::drive, 0.f, 0.8f, false }, { &CP::ForgeParams::uniDetune, 0.f, 0.8f, false }, { &CP::ForgeParams::cutoff, 80.f, 18000.f, true },
        { &CP::ForgeParams::reso, 0.f, 0.8f, false }, { &CP::ForgeParams::fEnv, -1.f, 1.f, false },
        { &CP::ForgeParams::aA, 0.001f, 2.f, true }, { &CP::ForgeParams::aD, 0.01f, 3.f, true }, { &CP::ForgeParams::aS, 0.f, 1.f, false }, { &CP::ForgeParams::aR, 0.01f, 3.f, true },
        { &CP::ForgeParams::fA, 0.001f, 2.f, true }, { &CP::ForgeParams::fD, 0.01f, 3.f, true }, { &CP::ForgeParams::fS, 0.f, 1.f, false }, { &CP::ForgeParams::fR, 0.01f, 3.f, true } };
    return d;
}
static const std::vector<DimI>& dimsI()
{
    static const std::vector<DimI> d = { { &CP::ForgeParams::o1Wave, 0, 3 }, { &CP::ForgeParams::o2Wave, 0, 4 }, { &CP::ForgeParams::o2Oct, -1, 1 },
                                         { &CP::ForgeParams::uniVoices, 1, 5 }, { &CP::ForgeParams::fType, 0, 2 } };
    return d;
}
static float toUnit (const DimF& d, float v) { return d.lg ? std::log (v / d.lo) / std::log (d.hi / d.lo) : (v - d.lo) / (d.hi - d.lo); }
static float fromUnit (const DimF& d, float u) { u = jlimit (0.f, 1.f, u); return d.lg ? d.lo * std::pow (d.hi / d.lo, u) : d.lo + u * (d.hi - d.lo); }

static std::vector<float> render (const Genome& g, int note, double sr, int L)
{
    ForgeEngine e; e.prepare (sr); e.setParams (g.p);
    AudioBuffer<float> b (2, 512); std::vector<float> out ((size_t) L, 0.f);
    const int holdS = (int) (g.hold * sr);
    for (int pos = 0; pos < L; pos += 512)
    {
        MidiBuffer m;
        if (pos == 0) m.addEvent (MidiMessage::noteOn (1, note, (uint8) 100), 0);
        if (holdS >= pos && holdS < pos + 512) m.addEvent (MidiMessage::noteOff (1, note), holdS - pos);
        e.process (b, m);
        for (int i = 0; i < 512 && pos + i < L; ++i) out[(size_t) (pos + i)] = 0.5f * (b.getSample (0, i) + b.getSample (1, i));
    }
    return out;
}

Result match (const std::vector<float>& mono, double sr, int effort, const Progress& prog)
{
    Result res;
    if (mono.size() < 4096) return res;
    // trim leading silence
    float pk = 0; for (float v : mono) pk = jmax (pk, std::abs (v));
    size_t s0 = 0; while (s0 < mono.size() && std::abs (mono[s0]) < pk * 0.003f) ++s0;
    s0 = s0 > (size_t) (sr * 0.005) ? s0 - (size_t) (sr * 0.005) : 0;
    const int L = (int) jmin ((size_t) (sr * 1.6), mono.size() - s0);
    std::vector<float> target (mono.begin() + (long) s0, mono.begin() + (long) s0 + L);
    res.length = (double) L / sr;

    res.pitch = detectPitch (target, sr);
    const Feat tf = features (target, sr, L);

    // envelope hints from the sample itself
    int pkI = 0; float pkE = -200.f; for (size_t i = 0; i < tf.env.size(); ++i) if (tf.env[i] > pkE) { pkE = tf.env[i]; pkI = (int) i; }
    int lastLoud = pkI; for (size_t i = (size_t) pkI; i < tf.env.size(); ++i) if (tf.env[i] > pkE - 12.f) lastLoud = (int) i;
    int a90 = 0; for (size_t i = 0; i < tf.env.size(); ++i) if (tf.env[i] > pkE - 4.f) { a90 = (int) i; break; }

    auto eval = [&] (const Genome& g) { return distance (tf, features (render (g, res.pitch.note, sr, L), sr, L)); };
    auto fillDefaults = [&] (CP::ForgeParams& p)
    {
        p = CP::ForgeParams(); p.o1Wave = 0; p.o1Lvl = 0.8f; p.o2Lvl = 0.f; p.cutoff = 18000.f; p.fEnv = 0.f; p.dlyMix = 0.f; p.revMix = 0.f; p.lfoDepth = 0.f; p.glide = 0.f;
        p.tuneCents = (float) res.pitch.cents; p.o1Fine = p.o2Fine = 0.f; p.keyTrk = 0.f; p.gainDb = -6.f;
        p.aA = jlimit (0.001f, 1.f, (float) a90 * 0.01f); p.aS = 0.85f; p.aR = 0.15f;
    };

    Genome best; fillDefaults (best.p);
    best.hold = jlimit (0.05f, (float) res.length, (float) (lastLoud + 1) * 0.01f);
    Random rng (1234);
    auto gauss = [&] { return (rng.nextFloat() + rng.nextFloat() + rng.nextFloat() + rng.nextFloat() - 2.f) * 1.73f; };
    double bestD = 1e9; int tried = 0;
    const int iters = effort == 0 ? 300 : effort == 1 ? 900 : 2200;
    std::vector<float> hist;
    auto note = [&] (double d) { hist.push_back ((float) (100.0 * std::exp (-d / 14.0))); };

    // seeds: each basic oscillator, with and without a filter sweep
    for (int w = 0; w < 4; ++w) for (int sweep = 0; sweep < 2; ++sweep)
    {
        Genome g = best; g.p.o1Wave = w;
        if (sweep) { g.p.cutoff = 1500.f; g.p.fEnv = 0.6f; g.p.fD = 0.3f; g.p.fS = 0.2f; }
        const double d = eval (g); ++tried;
        if (d < bestD) { bestD = d; best = g; }
        note (bestD);
    }

    for (int it = 0; it < iters; ++it)
    {
        if (prog.cancel && prog.cancel()) break;
        Genome g = best;
        const float sigma = 0.3f * (1.f - (float) it / iters) + 0.03f;
        const int muts = 1 + rng.nextInt (3);
        for (int k = 0; k < muts; ++k)
        {
            const int pick = rng.nextInt (dimsF().size() + dimsI().size() + 1);
            if (pick < (int) dimsF().size()) { auto& d = dimsF()[(size_t) pick]; g.p.*(d.m) = fromUnit (d, toUnit (d, g.p.*(d.m)) + sigma * (float) (gauss())); }
            else if (pick < (int) (dimsF().size() + dimsI().size())) { auto& d = dimsI()[(size_t) pick - dimsF().size()]; if (rng.nextFloat() < 0.35f) g.p.*(d.m) = d.lo + rng.nextInt (d.hi - d.lo + 1); }
            else g.hold = jlimit (0.05f, (float) res.length, g.hold * std::exp (sigma * (float) gauss() * 0.8f));
        }
        const double d = eval (g); ++tried;
        if (d < bestD) { bestD = d; best = g; }
        if (it % 5 == 0) note (bestD);
        if (prog.report && it % 10 == 0) prog.report ((float) it / iters, (float) (100.0 * std::exp (-bestD / 14.0)), hist);
    }

    // loudness: bring the patch to the sample's level
    { auto r = render (best, res.pitch.note, sr, L); double e = 0; for (float v : r) e += (double) v * v; e /= jmax (1, L);
      const double rd = 10.0 * std::log10 (e + 1e-10); best.p.gainDb = jlimit (-30.f, 6.f, best.p.gainDb + (tf.rmsDb - (float) rd)); }

    best.p.o1Fine = best.p.o2Fine = 0.f; best.p.tuneCents = (float) res.pitch.cents;   // the pitch correction is baked into master tune
    res.params = best.p; res.hold = best.hold; res.tried = tried; res.history = hist; res.ok = true;
    res.score = (float) (100.0 * std::exp (-bestD / 14.0));
    static const char* wn[] { "sine", "triangle", "saw", "square", "noise" }; static const char* fn[] { "low-pass", "high-pass", "band-pass" };
    res.summary = String ("Osc A ") + wn[best.p.o1Wave] + (best.p.o2Lvl > 0.08f ? String (", Osc B ") + wn[best.p.o2Wave] : String())
                + String (", ") + fn[jlimit (0, 2, best.p.fType)] + " at " + String ((int) best.p.cutoff) + " Hz"
                + (best.p.uniVoices > 1 ? ", " + String (best.p.uniVoices) + " unison voices" : String())
                + (best.p.fold > 0.15f ? ", wavefold" : String()) + (best.p.fmAmt > 0.15f ? ", FM" : String()) + (best.p.drive > 0.15f ? ", drive" : String());
    return res;
}

std::vector<std::pair<const char*, float>> toPairs (const Result& r)
{
    const auto& p = r.params;
    return { {"o1Wave",(float) p.o1Wave},{"o1Oct",0.f},{"o1Fine",0.f},{"o1Lvl",p.o1Lvl},{"o2Wave",(float) p.o2Wave},{"o2Oct",(float) p.o2Oct},{"o2Fine",0.f},{"o2Lvl",p.o2Lvl},
             {"subLvl",p.subLvl},{"noiseLvl",p.noiseLvl},{"fmAmt",p.fmAmt},{"fold",p.fold},{"drive",p.drive},{"uniVoices",(float) p.uniVoices},{"uniDetune",p.uniDetune},
             {"uniWidth",p.uniWidth},{"fType",(float) p.fType},{"cutoff",p.cutoff},{"reso",p.reso},{"fEnv",p.fEnv},{"keyTrk",0.f},
             {"aA",p.aA},{"aD",p.aD},{"aS",p.aS},{"aR",p.aR},{"fA",p.fA},{"fD",p.fD},{"fS",p.fS},{"fR",p.fR},
             {"lfoDepth",0.f},{"dlyMix",0.f},{"revMix",0.f},{"glide",0.f},{"gain",p.gainDb},{"tune",p.tuneCents} };
}
}
