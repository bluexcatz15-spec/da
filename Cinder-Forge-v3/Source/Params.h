#pragma once
#include "Common.h"

// ---------------------------------------------------------------------------
//  All parameters + the plain-struct snapshot the synth engine reads.
// ---------------------------------------------------------------------------
namespace CP
{
inline StringArray waveNames()      { return { "Sine", "Triangle", "Saw", "Square", "Noise" }; }
inline StringArray lfoShapeNames()  { return { "Sine", "Triangle", "Saw", "Square", "Sample & hold" }; }
inline StringArray lfoDestNames()   { return { "Pitch", "Cutoff", "Fold", "Amp" }; }
inline StringArray filterNames()    { return { "Low-pass", "High-pass", "Band-pass", "Notch" }; }
inline StringArray keyNames()       { return { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }; }
inline StringArray scaleNames()     { return { "Any note", "Major", "Minor", "Harmonic minor", "Dorian", "Phrygian",
                                               "Lydian", "Mixolydian", "Major pentatonic", "Minor pentatonic", "Blues" }; }
inline StringArray gridNames()      { return { "Off", "1/4", "1/8", "1/8 triplet", "1/16", "1/16 triplet", "1/32" }; }
inline StringArray sourceNames()    { return { "Forge synth", "Hosted plugin" }; }

inline const std::vector<std::vector<int>>& scaleIntervals()
{
    static const std::vector<std::vector<int>> s = {
        { 0,1,2,3,4,5,6,7,8,9,10,11 }, { 0,2,4,5,7,9,11 }, { 0,2,3,5,7,8,10 }, { 0,2,3,5,7,8,11 },
        { 0,2,3,5,7,9,10 }, { 0,1,3,5,7,8,10 }, { 0,2,4,6,7,9,11 }, { 0,2,4,5,7,9,10 },
        { 0,2,4,7,9 }, { 0,3,5,7,10 }, { 0,3,5,6,7,10 } };
    return s;
}
inline double gridBeats (int i)
{
    static const double g[] = { 0.0, 1.0, 0.5, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125 };
    return g[jlimit (0, 6, i)];
}
inline String noteName (int n)
{
    static const char* nm[] = { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B" };
    return String (nm[((n % 12) + 12) % 12]) + String (n / 12 - 1);
}

inline const StringArray& forgeIDs()
{
    static const StringArray ids {
        "o1Wave","o1Oct","o1Fine","o1Lvl","o2Wave","o2Oct","o2Fine","o2Lvl","subLvl","noiseLvl","fmAmt","fold","drive",
        "uniVoices","uniDetune","uniWidth","fType","cutoff","reso","fEnv","keyTrk",
        "aA","aD","aS","aR","fA","fD","fS","fR","lfoShape","lfoRate","lfoDepth","lfoDest",
        "dlyMix","dlyTime","dlyFb","revMix","revSize","glide" };
    return ids;
}

inline AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    std::vector<std::unique_ptr<RangedAudioParameter>> v;

    auto fmt = [] (const String& suffix) {
        return [suffix] (float x, int) {
            auto a = std::abs (x);
            return String (x, a >= 100.f ? 0 : (a >= 10.f ? 1 : 2)) + (suffix.isEmpty() ? "" : " " + suffix);
        };
    };
    auto F = [&] (const String& id, const String& name, float lo, float hi, float def, float centre = 0.f, const String& suffix = {})
    {
        NormalisableRange<float> r (lo, hi);
        if (centre > 0.f) r.setSkewForCentre (centre);
        v.push_back (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, r, def,
                     AudioParameterFloatAttributes().withStringFromValueFunction (fmt (suffix))));
    };
    auto I = [&] (const String& id, const String& name, int lo, int hi, int def, bool asNote = false)
    {
        AudioParameterIntAttributes at;
        if (asNote) at = at.withStringFromValueFunction ([] (int x, int) { return noteName (x); });
        v.push_back (std::make_unique<AudioParameterInt> (ParameterID { id, 1 }, name, lo, hi, def, at));
    };
    auto C = [&] (const String& id, const String& name, const StringArray& c, int def)
    { v.push_back (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, c, def)); };
    auto B = [&] (const String& id, const String& name, bool def)
    { v.push_back (std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, name, def)); };

    // ---- Forge: oscillators
    C ("o1Wave", "Osc A wave", waveNames(), 0);  I ("o1Oct", "Osc A octave", -2, 2, 0);
    F ("o1Fine", "Osc A fine", -100, 100, 0, 0, "ct");  F ("o1Lvl", "Osc A level", 0, 1, 0.8f);
    C ("o2Wave", "Osc B wave", waveNames(), 3);  I ("o2Oct", "Osc B octave", -2, 2, 0);
    F ("o2Fine", "Osc B fine", -100, 100, 0, 0, "ct");  F ("o2Lvl", "Osc B level", 0, 1, 0.0f);
    F ("subLvl", "Sub", 0, 1, 0.0f);  F ("noiseLvl", "Noise", 0, 1, 0.0f);
    F ("fmAmt", "FM (B into A)", 0, 1, 0.0f);  F ("fold", "Fold", 0, 1, 0.0f);  F ("drive", "Drive", 0, 1, 0.0f);
    I ("uniVoices", "Unison voices", 1, 7, 1);  F ("uniDetune", "Unison detune", 0, 1, 0.3f);
    F ("uniWidth", "Unison width", 0, 1, 0.6f);
    // ---- filter
    C ("fType", "Filter type", filterNames(), 0);
    F ("cutoff", "Cutoff", 20, 20000, 18000, 1000, "Hz");  F ("reso", "Resonance", 0, 0.95f, 0.2f);
    F ("fEnv", "Filter env amount", -1, 1, 0.0f);  F ("keyTrk", "Key tracking", 0, 1, 0.0f);
    // ---- envelopes
    F ("aA", "Amp attack", 0.001f, 6, 0.004f, 0.3f, "s");  F ("aD", "Amp decay", 0.001f, 6, 0.3f, 0.5f, "s");
    F ("aS", "Amp sustain", 0, 1, 0.85f);                   F ("aR", "Amp release", 0.001f, 10, 0.2f, 0.6f, "s");
    F ("fA", "Filter attack", 0.001f, 6, 0.004f, 0.3f, "s"); F ("fD", "Filter decay", 0.001f, 6, 0.4f, 0.5f, "s");
    F ("fS", "Filter sustain", 0, 1, 0.3f);                  F ("fR", "Filter release", 0.001f, 10, 0.3f, 0.6f, "s");
    // ---- LFO
    C ("lfoShape", "LFO shape", lfoShapeNames(), 0);  F ("lfoRate", "LFO rate", 0.05f, 30, 3, 2, "Hz");
    F ("lfoDepth", "LFO depth", 0, 1, 0);  C ("lfoDest", "LFO target", lfoDestNames(), 0);
    // ---- fx / master
    F ("dlyMix", "Delay mix", 0, 1, 0);  F ("dlyTime", "Delay time", 20, 1000, 320, 250, "ms");
    F ("dlyFb", "Delay feedback", 0, 0.95f, 0.35f);  F ("revMix", "Reverb mix", 0, 1, 0);  F ("revSize", "Reverb size", 0, 1, 0.5f);
    F ("gain", "Master", -30, 6, -6, 0, "dB");  F ("tune", "Master tune", -100, 100, 0, 0, "ct");
    C ("source", "Sound source", sourceNames(), 0);
    F ("glide", "Glide", 0, 2, 0, 0.25f, "s");  I ("bendRange", "Bend range", 1, 24, 2);  B ("autoSlide", "Auto slide", true);

    C ("matchEffort", "Match effort", StringArray { "Quick", "Normal", "Deep" }, 1);

    // ---- Mold (MIDI recreation)
    F ("mBpm", "BPM", 40, 240, 120, 120, "bpm");  C ("mKey", "Key", keyNames(), 0);  C ("mScale", "Scale", scaleNames(), 0);
    F ("mCents", "Master pitch", -100, 100, 0, 0, "ct");  B ("mAutoTune", "Auto-detect tuning", true);
    I ("mTranspose", "Transpose", -24, 24, 0);
    C ("mGrid", "Grid", gridNames(), 4);  F ("mQuant", "Quantise strength", 0, 1, 1);
    F ("mKeySnap", "Key snap", 0, 1, 0.6f);  F ("mSens", "Sensitivity", 0, 1, 0.5f);
    I ("mPoly", "Max voices", 1, 8, 4);  F ("mMinMs", "Shortest note", 20, 400, 80, 100, "ms");
    I ("mLow", "Lowest note", 12, 96, 28, true);  I ("mHigh", "Highest note", 36, 108, 96, true);
    F ("mOffset", "Start offset", -500, 500, 0, 0, "ms");
    B ("mRefine", "Refine against sound", true);  B ("mMonRef", "Hear original", true);  B ("mMonMidi", "Hear MIDI", true);

    return { v.begin(), v.end() };
}

struct ForgeParams
{
    bool autoSlide = true; int o1Wave = 0, o1Oct = 0, o2Wave = 3, o2Oct = 0, uniVoices = 1, fType = 0, lfoShape = 0, lfoDest = 0, bendRange = 2;
    float o1Fine = 0, o1Lvl = 0.8f, o2Fine = 0, o2Lvl = 0.0f, glide = 0, subLvl = 0, noiseLvl = 0, fmAmt = 0, fold = 0, drive = 0;
    float uniDetune = 0.3f, uniWidth = 0.6f, cutoff = 18000, reso = 0.2f, fEnv = 0.0f, keyTrk = 0.0f;
    float aA = 0.004f, aD = 0.3f, aS = 0.85f, aR = 0.2f, fA = 0.004f, fD = 0.4f, fS = 0.3f, fR = 0.3f;
    float lfoRate = 3, lfoDepth = 0, dlyMix = 0, dlyTime = 320, dlyFb = 0.35f, revMix = 0, revSize = 0.5f, gainDb = -6, tuneCents = 0;
};

inline ForgeParams readForgeParams (AudioProcessorValueTreeState& s)
{
    auto g = [&] (const char* id) { return s.getRawParameterValue (id)->load(); };
    ForgeParams p;
    p.o1Wave = (int) g ("o1Wave"); p.o1Oct = (int) g ("o1Oct"); p.o1Fine = g ("o1Fine"); p.o1Lvl = g ("o1Lvl");
    p.o2Wave = (int) g ("o2Wave"); p.o2Oct = (int) g ("o2Oct"); p.o2Fine = g ("o2Fine"); p.o2Lvl = g ("o2Lvl");
    p.subLvl = g ("subLvl"); p.noiseLvl = g ("noiseLvl"); p.fmAmt = g ("fmAmt"); p.fold = g ("fold"); p.drive = g ("drive");
    p.uniVoices = (int) g ("uniVoices"); p.uniDetune = g ("uniDetune"); p.uniWidth = g ("uniWidth");
    p.fType = (int) g ("fType"); p.cutoff = g ("cutoff"); p.reso = g ("reso"); p.fEnv = g ("fEnv"); p.keyTrk = g ("keyTrk");
    p.aA = g ("aA"); p.aD = g ("aD"); p.aS = g ("aS"); p.aR = g ("aR");
    p.fA = g ("fA"); p.fD = g ("fD"); p.fS = g ("fS"); p.fR = g ("fR");
    p.lfoShape = (int) g ("lfoShape"); p.lfoRate = g ("lfoRate"); p.lfoDepth = g ("lfoDepth"); p.lfoDest = (int) g ("lfoDest");
    p.dlyMix = g ("dlyMix"); p.dlyTime = g ("dlyTime"); p.dlyFb = g ("dlyFb"); p.revMix = g ("revMix"); p.revSize = g ("revSize");
    p.gainDb = g ("gain"); p.tuneCents = g ("tune"); p.glide = g ("glide"); p.bendRange = (int) g ("bendRange"); p.autoSlide = g ("autoSlide") > 0.5f;
    return p;
}
} // namespace CP
