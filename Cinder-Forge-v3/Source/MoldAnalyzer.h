#pragma once
#include "Params.h"

// ---------------------------------------------------------------------------
//  Mold: audio -> MIDI. Multi-pitch estimation (harmonic salience with
//  iterative cancellation), note tracking, onset snapping, key + grid fitting.
// ---------------------------------------------------------------------------
struct DetectedNote
{
    int note = 60;          // pitch heard in the audio
    int outNote = 60;       // pitch after transpose + key snap
    double t0 = 0, t1 = 0;  // seconds in the source audio
    double startBeat = 0, lenBeats = 0;
    int vel = 90;
    float peak = 0;
};

struct MoldSettings
{
    double bpm = 120; int rootKey = 0, scale = 0; double cents = 0; bool autoTune = true; int transpose = 0;
    int grid = 4; float quant = 1.f, keySnap = 0.6f, sens = 0.5f; int maxPoly = 4; float minMs = 80.f;
    int lo = 28, hi = 96; float offsetMs = 0.f;
};

struct MoldResult
{
    std::vector<DetectedNote> notes;
    double tuningCents = 0, durationSec = 0;
};

namespace Mold
{
    using Progress = std::function<void (float)>;
    MoldResult analyse (const std::vector<float>& mono, double sr, const MoldSettings& s,
                        const Progress& progress, const std::function<bool()>& cancel);
    // fills startBeat / lenBeats / outNote from the raw seconds + settings
    void quantise (std::vector<DetectedNote>& notes, const MoldSettings& s);
    double bandAmplitude (const float* x, int n, double sr, double f0, int harmonics);
}
