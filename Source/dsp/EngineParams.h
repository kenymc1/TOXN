#pragma once
// TOXN - every setting the engine needs for one block, in plain values (read from the parameters once per block).
#include <array>
#include <cmath>
#include "../ParamDefs.h"

namespace toxn
{
/** OSC A or OSC B. */
struct OscParams
{
    bool on = false;
    int type = 0;                 // 0 table, 1 saw, 2 square, 3 triangle, 4 sine
    int table = 0;                // the factory tables, then kUserTable for your own
    float pos = 0.0f;             // table position, 0..1
    float shape = 0.0f;           // classic waves: second saw, pulse width or drive, 0..1
    float pitchSt = 0.0f;         // octave, semi and fine together, in semitones
    int uni = 1;                  // 1..7 copies
    float detune = 0.2f;          // unison spread, 0..1
    float level = 0.7f;
};

struct EngineParams
{
    // voice
    bool poly = false;
    float glideMs = 60.0f;
    bool glideAlways = false;     // every new note slides from the last one, not only overlapping ones
    int glideCurve = 0;           // 0 smooth, 1 linear, 2 swoop
    int bendRange = 12;

    // 808
    bool coreOn = true;
    float coreLevel = 0.85f;
    int wave = 0;                 // sine, triangle, square, saw, fm
    float shape = 0.0f;           // 0..1
    float tuneSt = 0.0f;          // tune + fine, in semitones (moves everything)
    float dropSt = 12.0f, dropMs = 70.0f;
    float sustain = 0.0f;         // 0..1: the level the sound settles at while the key is down (1 holds full)
    bool oneShot = false;         // every hit plays its whole DECAY, whatever the note length
    float attackMs = 0.0f, decayMs = 1400.0f, releaseMs = 120.0f;
    float click = 0.25f;
    float body = 0.0f;            // warm 2nd, 3rd and 4th harmonics locked to the 808's own phase

    // OSC A and B
    std::array<OscParams, 2> osc = []
    {
        std::array<OscParams, 2> o {};
        o[1].type = 1; o[1].pitchSt = 0.07f;
        return o;
    }();
    float oscLowCut = 0.0f;       // Hz, 0 = off
    float oscDetune = 0.0f;       // spreads A and B apart and widens their unison, 0..1

    // SUB
    bool subOn = false;
    float subLevel = 0.6f;
    int subWave = 0;              // sine, triangle, round square
    int subOct = 1;               // same, -1, -2

    // SAMPLE: your own sound, played with each note
    bool smpOn = false;
    float smpLevelDb = -6.0f;
    int smpRoute = 0;             // 0 clean (beside the chain), 1 through DRIVE and FILTER
    bool smpFollow = true;        // follow the keys from smpRoot, or always play at its own pitch
    int smpRoot = 36;
    float smpTune = 0.0f;         // semitones
    bool smpHold = false;         // one-shot, or stop when the note is let go
    float smpStart = 0.0f;        // 0..0.9 of the file
    float smpLowCut = 0.0f;       // Hz, 0 = off

    // DRIVE
    bool drvOn = false;
    int drvType = 0;              // index into driveTypes()
    float drvAmt = 0.3f, drvTone = 0.0f, drvMix = 1.0f, drvLow = 0.0f;

    // FILTER
    bool filtOn = false;
    int filtType = 0;             // low-pass, band-pass, high-pass, notch
    float filtHz = 1200.0f, filtReso = 0.2f, filtDrive = 0.0f, filtKey = 0.5f;

    // MOD
    int lfoRate = 3, lfoWave = 0;
    bool lfoEachNote = false;
    float envAttackMs = 0.0f, envDecayMs = 400.0f;
    /** The mod matrix, [source][destination] (see modSourceName / modDestName). PITCH and FILTER in semitones,
        the rest as fractions (1 = 100 %). */
    std::array<std::array<float, kModDests>, kModSources> mod {};

    // MASTER
    bool duckOn = false;          // DUCK: the bass dips at the start of each hit and swells back
    float duckDepth = 0.65f, duckMs = 90.0f;
    float squashAmt = 0.0f;
    int squashStyle = 1;          // light, medium, heavy
    float monoBelow = 120.0f, width = 0.3f, outDb = 0.0f;
    int clip = 1;
};

/** Where the host's song is, for one block. */
struct Transport
{
    bool hasHost = false, playing = false;
    double bpm = 120.0, ppq = 0.0;
    int numerator = 4, denominator = 4;
};

/** The LFO's shape at phase x (0..1), 0..1. RANDOM is handled by the engine (it holds one value per cycle). */
inline float lfoShape (int wave, double x) noexcept
{
    x = x - std::floor (x);
    switch (wave)
    {
        case 1:  return (float) (x < 0.5 ? 2.0 * x : 2.0 - 2.0 * x);   // triangle
        case 2:  return (float) (1.0 - x);                             // saw (falls, like a wobble's "wub")
        case 3:  return x < 0.5 ? 1.0f : 0.0f;                         // square
        default: return (float) (0.5 - 0.5 * std::cos (6.283185307 * x));   // sine
    }
}
} // namespace toxn
