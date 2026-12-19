#include "MoldAnalyzer.h"
#include <cstdio>
#include <cstdlib>

namespace Mold
{
static bool inScale (int note, int root, int scale)
{
    const int pc = ((note - root) % 12 + 12) % 12;
    for (int i : CP::scaleIntervals()[(size_t) jlimit (0, 10, scale)]) if (i == pc) return true;
    return false;
}

double bandAmplitude (const float* x, int n, double sr, double f0, int harmonics)
{
    if (n < 64) return 0.0;
    double total = 0.0;
    for (int h = 1; h <= harmonics; ++h)
    {
        const double f = f0 * h;
        if (f > sr * 0.45) break;
        const double w = MathConstants<double>::twoPi * f / sr, c = 2.0 * std::cos (w);
        double s1 = 0, s2 = 0;
        for (int i = 0; i < n; ++i)
        {
            const double win = 0.5 - 0.5 * std::cos (MathConstants<double>::twoPi * i / (n - 1));
            const double s = x[i] * win + c * s1 - s2; s2 = s1; s1 = s;
        }
        total += s1 * s1 + s2 * s2 - c * s1 * s2;
    }
    return std::sqrt (total) * 4.0 / n;
}

MoldResult analyse (const std::vector<float>& mono, double sr, const MoldSettings& s,
                    const Progress& progress, const std::function<bool()>& cancel)
{
    MoldResult res;
    res.durationSec = (double) mono.size() / sr;
    if (mono.size() < 2048) return res;

    // ---- 1. decimate to ~11 kHz (long window = fine pitch resolution, cheap FFTs)
    const int dec = jmax (1, (int) std::lround (sr / 11025.0));
    const double sr2 = sr / dec;
    std::vector<float> x; x.reserve (mono.size() / (size_t) dec + 1);
    {
        IIRFilter a, b;
        const auto co = IIRCoefficients::makeLowPass (sr, jmin (0.45 * sr2, 5000.0));
        a.setCoefficients (co); b.setCoefficients (co);
        for (size_t i = 0; i < mono.size(); ++i)
        {
            const float y = b.processSingleSampleRaw (a.processSingleSampleRaw (mono[i]));
            if (i % (size_t) dec == 0) x.push_back (y);
        }
    }

    constexpr int order = 12, N = 1 << order, hop = 256, bins = N / 2;
    x.insert (x.begin(), (size_t) N, 0.f);          // lead-in so notes at t=0 are seen early enough
    x.resize (x.size() + (size_t) N, 0.f);          // and a tail, so the last note is seen to its end
    const double padSec = N / sr2;
    if ((int) x.size() < 2 * N) x.resize ((size_t) (2 * N), 0.f);
    const int frames = (int) ((x.size() - (size_t) N) / hop) + 1;
    const double binHz = sr2 / N;

    dsp::FFT fft (order);
    dsp::WindowingFunction<float> win ((size_t) N, dsp::WindowingFunction<float>::hann, false);
    std::vector<float> buf ((size_t) N * 2);
    auto computeMag = [&] (int f)
    {
        std::fill (buf.begin(), buf.end(), 0.f);
        std::copy (x.begin() + (size_t) f * hop, x.begin() + (size_t) f * hop + N, buf.begin());
        win.multiplyWithWindowingTable (buf.data(), (size_t) N);
        fft.performFrequencyOnlyForwardTransform (buf.data());
    };

    // ---- 2. pass one: global reference level + tuning estimate
    float refMax = 1e-9f;
    struct Pk { double f; float m; };
    std::vector<Pk> peaks;
    for (int f = 0; f < frames; f += 6)
    {
        if (cancel()) return res;
        computeMag (f);
        float fm = 0;
        for (int k = 1; k < bins - 1; ++k) fm = jmax (fm, buf[(size_t) k]);
        refMax = jmax (refMax, fm);
        std::vector<Pk> loc;
        for (int k = 3; k < bins - 2; ++k)
        {
            const float m = buf[(size_t) k];
            if (m > 0.25f * fm && m > buf[(size_t) k - 1] && m >= buf[(size_t) k + 1])
            {
                const float a = buf[(size_t) k - 1], g = buf[(size_t) k + 1], den = a - 2 * m + g;
                const double pk = den != 0.f ? 0.5 * (a - g) / den : 0.0;
                const double fr = (k + pk) * binHz;
                if (fr > 60.0 && fr < 2000.0) loc.push_back ({ fr, m });
            }
        }
        std::sort (loc.begin(), loc.end(), [] (const Pk& l, const Pk& r) { return l.m > r.m; });
        for (size_t i = 0; i < loc.size() && i < 6; ++i) peaks.push_back (loc[i]);
        if ((f / 6) % 50 == 0) progress (0.05f * f / frames);
    }
    res.tuningCents = s.cents;
    if (s.autoTune && ! peaks.empty())
    {
        double cs = 0, sn = 0, ws = 0;
        for (auto& pk : peaks)
        {
            const double w = pk.m / refMax; if (w < 0.05) continue;
            const double m = 12.0 * std::log2 (pk.f / 440.0), fr = m - std::round (m);
            cs += w * std::cos (MathConstants<double>::twoPi * fr); sn += w * std::sin (MathConstants<double>::twoPi * fr); ws += w;
        }
        if (ws > 0 && std::hypot (cs, sn) / ws > 0.3)
            res.tuningCents = std::atan2 (sn, cs) / MathConstants<double>::twoPi * 100.0;
    }
    const double a4 = 440.0 * std::exp2 (res.tuningCents / 1200.0);

    // ---- 3. candidates (one per semitone) with harmonic bin ranges
    struct Cand { int note; bool inKey; int nh; int k0[10], k1[10]; float w[10], cb[10], tol[10]; };
    std::vector<Cand> cands;
    const int lo = jlimit (12, 100, s.lo), hi = jlimit (lo + 1, 108, s.hi), NN = hi - lo + 1;
    for (int n = lo; n <= hi; ++n)
    {
        const double f0 = a4 * std::exp2 ((n - 69) / 12.0);
        if (f0 < 28.0 || f0 > sr2 * 0.5 * 0.8) continue;
        Cand c; c.note = n; c.inKey = inScale (n, s.rootKey, s.scale); c.nh = 0;
        for (int h = 1; h <= 10 && h * f0 < sr2 * 0.5 * 0.92; ++h)
        {
            const double cb = h * f0 / binHz;
            int k0 = jmax (1, (int) std::floor (cb * 0.984)), k1 = (int) std::ceil (cb * 1.016);
            k1 = jmin (bins - 2, jmax (k1, k0 + 1));
            c.k0[c.nh] = k0; c.k1[c.nh] = k1; c.cb[c.nh] = (float) cb; c.tol[c.nh] = 0.5f * (k1 - k0) + 0.5f; c.w[c.nh] = std::pow (0.85f, (float) (h - 1)); ++c.nh;
        }
        cands.push_back (c);
    }

    auto salience = [] (const Cand& c, const float* sp)
    {
        auto pk = [&] (int h) { float m = 0; for (int k = c.k0[h]; k <= c.k1[h]; ++k) m = jmax (m, sp[k] * (1.f - 0.6f * std::abs ((float) k - c.cb[h]) / c.tol[h])); return jmin (1.f, m); };
        const float a1 = pk (0), a2 = c.nh > 1 ? pk (1) : 0.f;
        const float base = jmax (a1, 0.7f * a2);
        float sw = 0, sa = 0;
        for (int h = 1; h < c.nh; ++h) { sa += c.w[h] * pk (h); sw += c.w[h]; }
        const float support = sw > 0 ? sa / sw : 0.f;
        return base * (0.5f + 0.5f * support);
    };

    // ---- 4. pass two: per-frame multi-pitch with iterative cancellation
    std::vector<float> act ((size_t) frames * (size_t) NN, 0.f), spec ((size_t) bins);
    const float thr = 0.08f + (1.f - s.sens) * 0.28f;
    for (int f = 0; f < frames; ++f)
    {
        if ((f & 63) == 0) { if (cancel()) return res; progress (0.05f + 0.7f * f / frames); }
        computeMag (f);
        float fm = 0;
        for (int k = 0; k < bins; ++k) { spec[(size_t) k] = std::sqrt (buf[(size_t) k] / refMax); fm = jmax (fm, spec[(size_t) k]); }
        if (fm < thr) continue;
        float firstBest = 0;
        for (int it = 0; it < s.maxPoly; ++it)
        {
            const Cand* best = nullptr; float bs = 0;
            for (auto& c : cands)
            {
                float sc = salience (c, spec.data());
                if (! c.inKey) sc *= 1.f - 0.7f * s.keySnap;
                if (sc > bs) { bs = sc; best = &c; }
            }
            if (best == nullptr || bs < thr) break;
            if (it == 0) firstBest = bs; else if (bs < 0.35f * firstBest) break;
            act[(size_t) f * (size_t) NN + (size_t) (best->note - lo)] = bs;
            for (int h = 0; h < best->nh; ++h)
                for (int k = best->k0[h]; k <= best->k1[h]; ++k) spec[(size_t) k] *= 0.12f;
        }
    }

    // ---- 5. onset envelope (used to snap note starts to real attacks)
    const int oh = 128, ow = 512;
    std::vector<float> env;
    for (size_t i = 0; i + (size_t) ow <= x.size(); i += (size_t) oh)
    {
        double e = 0; for (int j = 0; j < ow; ++j) e += (double) x[i + (size_t) j] * x[i + (size_t) j];
        env.push_back ((float) std::log (1e-5 + std::sqrt (e / ow)));
    }
    struct On { double t; float str; };
    std::vector<On> onsets;
    for (size_t i = 3; i + 3 < env.size(); ++i)
    {
        const float d = env[i] - env[i - 1];
        if (d < 0.12f) continue;
        bool pkOk = true;
        for (int j = -3; j <= 3 && pkOk; ++j) if (j != 0 && env[i + (size_t) j] - env[i + (size_t) j - 1] > d) pkOk = false;
        if (pkOk) onsets.push_back ({ ((double) i * oh + ow * 0.8) / sr2 - padSec, d });
    }

    // ---- 6. track notes through time
    const int gapFill = 3;
    struct Seg { int note, f0, f1; float peak; };
    std::vector<Seg> segs;
    for (int idx = 0; idx < NN; ++idx)
    {
        bool open = false, dipped = false; int start = 0, last = 0; float peak = 0, runMin = 0;
        for (int f = 0; f <= frames; ++f)
        {
            const float v = f < frames ? act[(size_t) f * (size_t) NN + (size_t) idx] : 0.f;
            if (v > 0.f)
            {
                if (! open) { open = true; dipped = false; start = last = f; peak = runMin = v; }
                else
                {
                    if (v < 0.7f * peak) { runMin = dipped ? jmin (runMin, v) : v; dipped = true; }   // real dip: a re-strike may follow
                    if (dipped && v > runMin * 1.6f && v > 0.25f && f - start >= 6)
                    { segs.push_back ({ lo + idx, start, last, peak }); start = last = f; peak = runMin = v; dipped = false; }
                    else { last = f; peak = jmax (peak, v); }
                }
            }
            else if (open && f - last > gapFill) { segs.push_back ({ lo + idx, start, last, peak }); open = false; }
        }
    }

    float maxPeak = 0; for (auto& sg : segs) maxPeak = jmax (maxPeak, sg.peak);
    for (auto& sg : segs)
    {
        double t0 = jmax (0.0, ((double) sg.f0 * hop + 0.75 * N) / sr2 - padSec);
        const double t1 = ((double) sg.f1 * hop + 0.2 * N) / sr2 - padSec;
        if (t1 - t0 < s.minMs * 0.001) continue;
        const On* bestOn = nullptr;
        for (auto& o : onsets) if (o.t > t0 - 0.10 && o.t < t0 + 0.06 && (bestOn == nullptr || o.str > bestOn->str)) bestOn = &o;
        if (bestOn != nullptr) t0 = jmin (bestOn->t, t1 - 0.03);
        DetectedNote dn; dn.note = sg.note; dn.t0 = t0; dn.t1 = t1; dn.peak = sg.peak;
        dn.vel = jlimit (20, 127, (int) (32 + 95 * std::pow (sg.peak / maxPeak, 0.6f)));
        res.notes.push_back (dn);
    }
    std::sort (res.notes.begin(), res.notes.end(), [] (auto& a, auto& b) { return a.t0 < b.t0 || (a.t0 == b.t0 && a.note < b.note); });
    progress (0.8f);
    return res;
}

void quantise (std::vector<DetectedNote>& notes, const MoldSettings& s)
{
    const double spb = 60.0 / jmax (1.0, s.bpm), g = CP::gridBeats (s.grid), off = s.offsetMs * 0.001;
    std::vector<DetectedNote> out;
    for (auto n : notes)
    {
        double b0 = (n.t0 - off) / spb, b1 = (n.t1 - off) / spb;
        if (g > 0.0)
        {
            b0 += (std::round (b0 / g) * g - b0) * s.quant;
            b1 += (std::round (b1 / g) * g - b1) * s.quant;
            if (s.quant > 0.5f && b1 - b0 < g * 0.99) b1 = b0 + g;   // never shorter than one grid step
        }
        if (b1 <= 0.0) continue;
        b0 = jmax (0.0, b0);
        n.startBeat = b0; n.lenBeats = jmax (0.05, b1 - b0);
        int pitch = n.note;
        if (s.keySnap >= 0.9f && ! inScale (pitch, s.rootKey, s.scale))
            for (int d = 1; d <= 2; ++d)
            { if (inScale (pitch - d, s.rootKey, s.scale)) { pitch -= d; break; } if (inScale (pitch + d, s.rootKey, s.scale)) { pitch += d; break; } }
        n.outNote = jlimit (0, 127, pitch + s.transpose);
        out.push_back (n);
    }
    // same-pitch overlaps: trim the earlier note
    std::vector<size_t> order (out.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::sort (order.begin(), order.end(), [&] (size_t a, size_t b)
               { return out[a].outNote < out[b].outNote || (out[a].outNote == out[b].outNote && out[a].startBeat < out[b].startBeat); });
    for (size_t i = 0; i + 1 < order.size(); ++i)
    {
        auto &a = out[order[i]], &b = out[order[i + 1]];
        if (a.outNote == b.outNote && a.startBeat + a.lenBeats > b.startBeat) a.lenBeats = jmax (0.02, b.startBeat - a.startBeat);
    }
    std::sort (out.begin(), out.end(), [] (auto& a, auto& b) { return a.startBeat < b.startBeat || (a.startBeat == b.startBeat && a.outNote < b.outNote); });
    notes = std::move (out);
}
} // namespace Mold
