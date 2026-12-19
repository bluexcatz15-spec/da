#pragma once
#include "Params.h"

// ---------------------------------------------------------------------------
//  ForgeEngine: 16-voice subtractive / FM / wavefold synth with unison,
//  ping-pong delay and reverb. Pure DSP, no UI, usable offline for sample casting.
// ---------------------------------------------------------------------------
class ForgeEngine
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        for (auto& v : voices) { v.amp.setSampleRate (sr); v.flt.setSampleRate (sr); v.active = false; }
        dly.setSize (2, (int) (sr * 1.2) + 8); dly.clear(); dw = 0;
        reverb.setSampleRate (sr); reverb.reset();
        lfoPhase = 0; shVal = 0;
    }

    void setParams (const CP::ForgeParams& np)
    {
        params = np;
        tuneRatio = std::pow (2.0, np.tuneCents / 1200.0);
        ampP = { np.aA, np.aD, np.aS, np.aR };
        fltP = { np.fA, np.fD, np.fS, np.fR };
        for (auto& v : voices) { v.amp.setParameters (ampP); v.flt.setParameters (fltP); }
        Reverb::Parameters rp;
        rp.roomSize = 0.3f + 0.69f * np.revSize; rp.damping = 0.45f; rp.wetLevel = np.revMix * 0.33f;
        rp.dryLevel = 1.0f - 0.25f * np.revMix; rp.width = 1.0f; rp.freezeMode = 0;
        reverb.setParameters (rp);
    }

    void allNotesOff() { for (auto& v : voices) if (v.active && ! v.released) release (v); }

    void process (AudioBuffer<float>& buf, const MidiBuffer& midi)
    {
        buf.clear();
        const int n = buf.getNumSamples();
        auto* L = buf.getWritePointer (0);
        auto* R = buf.getWritePointer (1);
        auto it = midi.begin();
        int pos = 0;
        while (pos < n)
        {
            while (it != midi.end() && (*it).samplePosition <= pos) { handle ((*it).getMessage()); ++it; }
            int next = jmin (n, pos + 32);
            if (it != midi.end()) next = jmin (next, jmax (pos + 1, (*it).samplePosition));
            renderChunk (L + pos, R + pos, next - pos); clock += next - pos;
            pos = next;
        }
        fx (L, R, n);
    }

private:
    struct SVF
    {
        float s1 = 0, s2 = 0, k = 1, a1 = 0, a2 = 0, a3 = 0;
        void set (float cutoff, float res, double sr)
        {
            cutoff = jlimit (20.f, (float) (sr * 0.45), cutoff);
            const float g = std::tan (MathConstants<float>::pi * cutoff / (float) sr);
            k = 2.f - 2.f * jlimit (0.f, 0.97f, res);
            a1 = 1.f / (1.f + g * (g + k)); a2 = g * a1; a3 = g * a2;
        }
        float process (float v0, int type)
        {
            const float v3 = v0 - s2;
            const float v1 = a1 * s1 + a2 * v3;
            const float v2 = s2 + a2 * s1 + a3 * v3;
            s1 = 2.f * v1 - s1; s2 = 2.f * v2 - s2;
            switch (type) { case 0: return v2; case 1: return v0 - k * v1 - v2; case 2: return v1; default: return v0 - k * v1; }
        }
    };
    struct Voice
    {
        bool active = false, released = false;
        int note = 0, ctr = 0, chan = 1; float vel = 0, pitch = 60.f, slideT = 0.f; uint64_t age = 0; int64_t born = 0;
        double ph1[7] {}, ph2[7] {}, phSub = 0;
        ADSR amp, flt; SVF fl, fr;
    };

    static float polyBlep (double t, double dt)
    {
        if (t < dt)       { t /= dt; return (float) (t + t - t * t - 1.0); }
        if (t > 1.0 - dt) { t = (t - 1.0) / dt; return (float) (t * t + t + t + 1.0); }
        return 0.f;
    }
    float wave (int type, double ph, double inc)
    {
        switch (type)
        {
            case 0:  return (float) std::sin (MathConstants<double>::twoPi * ph);
            case 1:  return (float) (2.0 * std::abs (2.0 * ph - 1.0) - 1.0);
            case 2:  return (float) (2.0 * ph - 1.0) - polyBlep (ph, inc);
            case 3:  { double p2 = ph + 0.5; if (p2 >= 1.0) p2 -= 1.0;
                       return (ph < 0.5 ? 1.f : -1.f) + polyBlep (ph, inc) - polyBlep (p2, inc); }
            default: return rng.nextFloat() * 2.f - 1.f;
        }
    }

    void handle (const MidiMessage& m)
    {
        if (m.isPitchWheel())          bend[jlimit (1, 16, m.getChannel())] = (m.getPitchWheelValue() - 8192) / 8192.f;
        else if (m.isNoteOn())         noteOn (m.getNoteNumber(), m.getFloatVelocity(), m.getChannel());
        else if (m.isControllerOfType (121)) { for (auto& b : bend) b = 0.f; }
        else if (m.isNoteOff())        { for (auto& v : voices) if (v.active && ! v.released && v.note == m.getNoteNumber()) release (v); }
        else if (m.isAllNotesOff() || m.isAllSoundOff()) allNotesOff();
    }
    void release (Voice& v) { v.released = true; v.amp.noteOff(); v.flt.noteOff(); }
    void noteOn (int note, float vel, int chan)
    {
        Voice* v = nullptr;
        for (auto& x : voices) if (! x.active) { v = &x; break; }
        if (v == nullptr) { v = &voices[0]; for (auto& x : voices) if (x.age < v->age) v = &x; }
        // auto slide: a note that starts while another is still held (not a chord, which starts together) takes over that voice and glides
        if (params.autoSlide)
        {
            Voice* held = nullptr;
            for (auto& x : voices) if (x.active && ! x.released && x.chan == jlimit (1, 16, chan) && (held == nullptr || x.age > held->age)) held = &x;
            if (held != nullptr && clock - held->born > (int64_t) (sr * 0.02))
            { held->note = note; held->vel = vel; held->age = ++counter; held->slideT = jmax (params.glide, 0.07f); return; }
        }
        // glide / slide: start from the pitch of the newest note that is still held down
        float startPitch = (float) note;
        if (params.glide > 0.001f)
        {
            const Voice* held = nullptr;
            for (auto& x : voices) if (x.active && ! x.released && (held == nullptr || x.age > held->age)) held = &x;
            if (held != nullptr) startPitch = held->pitch;
        }
        v->active = true; v->released = false; v->note = note; v->vel = vel; v->age = ++counter; v->ctr = 0;
        v->chan = jlimit (1, 16, chan); v->pitch = startPitch; v->slideT = params.glide; v->born = clock;
        for (int u = 0; u < 7; ++u) { v->ph1[u] = u ? rng.nextDouble() : 0.0; v->ph2[u] = u ? rng.nextDouble() : 0.0; }
        v->phSub = 0; v->fl = SVF(); v->fr = SVF();
        v->amp.setParameters (ampP); v->flt.setParameters (fltP);
        v->amp.reset(); v->flt.reset(); v->amp.noteOn(); v->flt.noteOn();
    }

    void renderChunk (float* L, float* R, int num)
    {
        const auto& p = params;
        const double twoPi = MathConstants<double>::twoPi;
        // --- LFO (shared by all voices)
        for (int i = 0; i < num; ++i)
        {
            lfoPhase += p.lfoRate / sr;
            if (lfoPhase >= 1.0) { lfoPhase -= 1.0; shVal = rng.nextFloat() * 2.f - 1.f; }
            float l;
            switch (p.lfoShape) {
                case 0:  l = (float) std::sin (twoPi * lfoPhase); break;
                case 1:  l = (float) (2.0 * std::abs (2.0 * lfoPhase - 1.0) - 1.0); break;
                case 2:  l = (float) (2.0 * lfoPhase - 1.0); break;
                case 3:  l = lfoPhase < 0.5 ? 1.f : -1.f; break;
                default: l = shVal; }
            const float d = p.lfoDepth * l;
            pitchFac[i] = p.lfoDest == 0 ? std::exp2 (d * 2.f / 12.f) : 1.f;
            cutMod[i]   = p.lfoDest == 1 ? d * 3.f : 0.f;
            foldMod[i]  = p.lfoDest == 2 ? d * 0.5f : 0.f;
            ampMod[i]   = p.lfoDest == 3 ? 1.f - p.lfoDepth * (0.5f - 0.5f * l) : 1.f;
        }

        const int nu = p.uniVoices;
        const float uniNorm = 1.f / std::sqrt ((float) nu);
        for (auto& v : voices)
        {
            if (! v.active) continue;
            if (v.slideT > 0.001f) v.pitch += ((float) v.note - v.pitch) * (1.f - std::exp (-(float) num / (float) (sr * v.slideT * 0.3)));
            else v.pitch = (float) v.note;
            const float bendNow = bend[v.chan] + (v.chan != 1 ? bend[1] : 0.f);   // per-note bend + MPE-style master bend
            const double baseHz = tuneRatio * 440.0 * std::pow (2.0, (v.pitch + bendNow * p.bendRange - 69.0) / 12.0);
            double inc1[7], inc2[7]; float gl[7], gr[7];
            for (int u = 0; u < nu; ++u)
            {
                const float spread = nu > 1 ? (u - (nu - 1) * 0.5f) / ((nu - 1) * 0.5f) : 0.f;
                const double det = spread * p.uniDetune * 40.0;
                inc1[u] = baseHz * std::exp2 ((p.o1Oct * 1200.0 + p.o1Fine + det) / 1200.0) / sr;
                inc2[u] = baseHz * std::exp2 ((p.o2Oct * 1200.0 + p.o2Fine - det * 0.5) / 1200.0) / sr;
                const float pan = 0.5f + 0.5f * spread * p.uniWidth;
                gl[u] = std::cos (pan * MathConstants<float>::halfPi) * 1.4142f;
                gr[u] = std::sin (pan * MathConstants<float>::halfPi) * 1.4142f;
            }
            const double subInc = baseHz * 0.5 / sr;

            for (int i = 0; i < num; ++i)
            {
                const float ae = v.amp.getNextSample(), fe = v.flt.getNextSample();
                const double pf = pitchFac[i];
                float oL = 0, oR = 0;
                for (int u = 0; u < nu; ++u)
                {
                    const double i2 = jmin (0.45, inc2[u] * pf);
                    v.ph2[u] += i2; if (v.ph2[u] >= 1.0) v.ph2[u] -= 1.0;
                    const float o2 = (p.o2Lvl > 0.001f || p.fmAmt > 0.001f) ? wave (p.o2Wave, v.ph2[u], i2) : 0.f;
                    const double i1 = jlimit (0.0, 0.45, inc1[u] * pf * (1.0 + p.fmAmt * 4.0 * o2));
                    v.ph1[u] += i1; if (v.ph1[u] >= 1.0) v.ph1[u] -= 1.0;
                    const float s = wave (p.o1Wave, v.ph1[u], i1) * p.o1Lvl + o2 * p.o2Lvl;
                    oL += s * gl[u]; oR += s * gr[u];
                }
                oL *= uniNorm; oR *= uniNorm;
                v.phSub += subInc * pf; if (v.phSub >= 1.0) v.phSub -= 1.0;
                const float extra = p.subLvl * (float) std::sin (twoPi * v.phSub) + p.noiseLvl * (rng.nextFloat() * 2.f - 1.f);
                oL += extra; oR += extra;

                // wavefold + drive
                const float fo = jlimit (0.f, 1.f, p.fold + foldMod[i]);
                oL = shape (oL, fo, p.drive); oR = shape (oR, fo, p.drive);

                if ((v.ctr++ & 7) == 0)
                {
                    const float oct = p.fEnv * fe * 5.f + cutMod[i] + (v.note - 60) / 12.f * p.keyTrk;
                    const float cf = p.cutoff * std::exp2 (oct);
                    v.fl.set (cf, p.reso, sr); v.fr.a1 = v.fl.a1; v.fr.a2 = v.fl.a2; v.fr.a3 = v.fl.a3; v.fr.k = v.fl.k;
                }
                const float a = ae * v.vel * ampMod[i] * 0.45f;
                L[i] += v.fl.process (oL, p.fType) * a;
                R[i] += v.fr.process (oR, p.fType) * a;
            }
            if (! v.amp.isActive()) v.active = false;
        }
    }

    static float shape (float x, float fold, float drive)
    {
        if (fold > 0.001f)
        {
            const float y = std::sin (x * (1.f + fold * 5.f) * MathConstants<float>::halfPi);
            x += (y - x) * jmin (1.f, fold * 2.f);
        }
        if (drive > 0.001f) { const float d = 1.f + drive * 8.f; x = std::tanh (x * d) / std::tanh (d); }
        return x;
    }

    void fx (float* L, float* R, int n)
    {
        const auto& p = params;
        const int size = dly.getNumSamples();
        const int dt = jlimit (1, size - 1, (int) (p.dlyTime * 0.001 * sr));
        auto* d0 = dly.getWritePointer (0); auto* d1 = dly.getWritePointer (1);
        const float gain = Decibels::decibelsToGain (p.gainDb);
        if (p.dlyMix > 0.001f)
            for (int i = 0; i < n; ++i)
            {
                const int rp = (dw - dt + size) % size;
                const float dL = d0[rp], dR = d1[rp];
                const float in = 0.5f * (L[i] + R[i]);
                d0[dw] = in + p.dlyFb * dR; d1[dw] = p.dlyFb * dL;
                L[i] += p.dlyMix * dL; R[i] += p.dlyMix * dR;
                dw = (dw + 1) % size;
            }
        else { dly.clear(); }
        if (p.revMix > 0.001f) reverb.processStereo (L, R, n);
        for (int i = 0; i < n; ++i) { L[i] = std::tanh (L[i] * gain); R[i] = std::tanh (R[i] * gain); }
    }

    std::array<Voice, 16> voices;
    CP::ForgeParams params;
    ADSR::Parameters ampP, fltP;
    double sr = 44100, tuneRatio = 1.0, lfoPhase = 0; float shVal = 0;
    uint64_t counter = 0; int64_t clock = 0; Random rng;
    float pitchFac[32], cutMod[32], foldMod[32], ampMod[32], bend[17] {};
    AudioBuffer<float> dly; int dw = 0; Reverb reverb;
};
