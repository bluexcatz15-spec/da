#pragma once
#include "Forge.h"
#include "MoldAnalyzer.h"

// ---------------------------------------------------------------------------
//  Matcher: given a sample of an instrument, find its exact pitch (sweeping tuning
//  offsets until the harmonics line up), then search Forge patches until one
//  sounds as close to the sample as it can get.
// ---------------------------------------------------------------------------
namespace Matcher
{
    struct PitchResult { int note = 60; double cents = 0; double hz = 261.6; float confidence = 0; };

    struct Result
    {
        bool ok = false;
        PitchResult pitch;
        CP::ForgeParams params;       // fine knobs are 0; the pitch correction lives in tuneCents
        double hold = 0.5, length = 1.0;
        float score = 0;              // 0..100 "how close"
        int tried = 0;
        std::vector<float> history;   // best score over time, for the graph
        String summary;
    };

    struct Progress { std::function<void (float frac, float bestScore, const std::vector<float>& history)> report; std::function<bool()> cancel; };

    PitchResult detectPitch (const std::vector<float>& mono, double sr);
    Result match (const std::vector<float>& mono, double sr, int effort /*0 quick, 1 normal, 2 deep*/, const Progress& progress);
    // list of (parameter id, plain value) so the result can be pushed into the plugin
    std::vector<std::pair<const char*, float>> toPairs (const Result& r);
}
