#pragma once
// TOXN - every parameter, its range, default and the plain-language tooltip shown when you hover it.
// One table drives the plugin, the screen, presets and RANDOM.
#include <array>
#include <string>
#include <vector>
#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace toxn
{
/** The FULL view's tiles, left to right. */
enum Module { kCore = 0, kOscA, kOscB, kSub, kSample, kDrive, kFilter, kMod, kNumModules };
inline int displaySlot (int m) { return std::clamp (m, 0, (int) kNumModules - 1); }
inline int moduleAtSlot (int slot) { return std::clamp (slot, 0, (int) kNumModules - 1); }

/** The mod matrix: sources (rows) and what they can push (columns). */
constexpr int kModSources = 4;   // LFO, ENV, VELOCITY, WHEEL
constexpr int kSrcLfo = 0, kSrcEnv = 1, kSrcVel = 2, kSrcWheel = 3;
constexpr int kModDests = 6;     // PITCH, POSITION, FILTER, DRIVE, DETUNE, LEVEL
enum ModDest { kDestPitch = 0, kDestPos, kDestFilter, kDestDrive, kDestDetune, kDestLevel };
inline const char* modSourceName (int s) { static const char* k[] = { "LFO", "ENV", "VELOCITY", "WHEEL" }; return k[s]; }
inline const char* modDestName (int d) { static const char* k[] = { "PITCH", "POSITION", "FILTER", "DRIVE", "DETUNE", "LEVEL" }; return k[d]; }
/** The parameter id for one cell of the matrix. */
inline std::string modId (int s, int d)
{
    static const char* src[] = { "lfo", "env", "vel", "wheel" };
    static const char* dst[] = { "pitch", "pos", "filter", "drive", "detune", "level" };
    return std::string (src[s]) + "_to_" + dst[d];
}

struct ParamDef
{
    enum Kind { Float, Bool, Choice, Int };
    std::string id, name;
    Kind kind = Float;
    float min = 0, max = 1, def = 0, centre = 0;   // centre != 0 gives a skewed knob
    std::string unit;
    std::vector<std::string> choices;
    std::string tip;
};

/** DRIVE's types, and the distortion stage each one plays. */
inline const std::vector<std::string>& driveTypes()
{
    // new types only ever go on the end: sessions keep the type as its place in this list
    static const std::vector<std::string> t { "Tube", "Hard Clip", "Fold", "Bitcrush", "Grit", "Fuzz", "Tape" };
    return t;
}
inline int driveStageType (int t) { static const int k[] = { 1, 2, 3, 4, 6, 7, 8 }; return k[std::clamp (t, 0, 6)]; }
/** The DRIVE flavours in the order the SIMPLE picker lists them (as places in driveTypes()). */
inline const std::vector<int>& driveFlavourOrder() { static const std::vector<int> k { 6, 0, 1, 2, 3, 4, 5 }; return k; }

/** RELEASE SYNC: the note lengths it snaps to, from the RELEASE knob's time. */
inline const char* releaseSyncName (int i) { static const char* k[] = { "1/32", "1/16", "1/8", "1/4", "1/2", "1 BAR", "2 BARS" }; return k[std::clamp (i, 0, 6)]; }
inline double releaseSyncQuarters (int i) { static const double q[] = { 0.125, 0.25, 0.5, 1.0, 2.0, 4.0, 8.0 }; return q[std::clamp (i, 0, 6)]; }
inline int releaseSyncIndex (float releaseMs)
{
    static const float edge[] = { 40, 90, 180, 350, 700, 1400 };
    int i = 0;
    while (i < 6 && releaseMs >= edge[i]) ++i;
    return i;
}

inline const std::vector<std::string>& lfoRates()
{
    static const std::vector<std::string> t { "1 Bar", "1/2", "1/4", "1/8", "1/8 T", "1/16" };
    return t;
}
/** Length of one LFO cycle in quarter notes. */
inline double lfoRateQuarters (int i)
{
    static const double q[] = { 4.0, 2.0, 1.0, 0.5, 1.0 / 3.0, 0.25 };
    return q[std::clamp (i, 0, 5)];
}

/** The table menus: the factory tables, then YOURS (a WAV you load, shared by OSC A and B). */
inline const std::vector<std::string>& tableNames()
{
    static const std::vector<std::string> t { "Warm Saw", "Hollow", "Organ", "Reso Saw", "Pulse", "Grind", "Vocal", "Fold", "Metal", "Yours" };
    return t;
}
inline std::string oscId (int osc, const char* suffix) { return std::string (osc == 0 ? "oa_" : "ob_") + suffix; }

inline const std::vector<ParamDef>& paramDefs()
{
    static const std::vector<ParamDef> defs = []
    {
        using P = ParamDef;
        std::vector<P> d;
        auto F = [&] (std::string id, std::string name, float mn, float mx, float df, std::string unit, std::string tip, float centre = 0)
        { P p; p.id = id; p.name = name; p.min = mn; p.max = mx; p.def = df; p.unit = unit; p.tip = tip; p.centre = centre; d.push_back (p); };
        auto B = [&] (std::string id, std::string name, bool df, std::string tip)
        { P p; p.id = id; p.name = name; p.kind = P::Bool; p.max = 1; p.def = df ? 1.0f : 0.0f; p.tip = tip; d.push_back (p); };
        auto C = [&] (std::string id, std::string name, std::vector<std::string> ch, int df, std::string tip)
        { P p; p.id = id; p.name = name; p.kind = P::Choice; p.max = (float) ch.size() - 1; p.def = (float) df; p.choices = ch; p.tip = tip; d.push_back (p); };
        auto I = [&] (std::string id, std::string name, int mn, int mx, int df, std::string unit, std::string tip)
        { P p; p.id = id; p.name = name; p.kind = P::Int; p.min = (float) mn; p.max = (float) mx; p.def = (float) df; p.unit = unit; p.tip = tip; d.push_back (p); };

        // ---- voice (header)
        C ("voice_mode", "Voice", { "Mono", "Poly" }, 0,
           "MONO: one note at a time. Overlap two notes in your MIDI clip and the bass glides between them. POLY: up to 8 notes at once.");
        F ("glide", "Glide", 0, 1000, 60, "ms", "How long the bass takes to slide to the next note when notes overlap (MONO only).", 120);
        I ("bend", "Bend Range", 1, 24, 12, "st", "How far your pitch wheel bends, in semitones.");
        C ("glide_mode", "Glide Mode", { "Overlap", "Always" }, 0,
           "OVERLAP: the bass only slides when notes overlap (MONO). ALWAYS: every new note slides from the last one, even with a gap "
           "between them, and in POLY too.");
        C ("glide_curve", "Glide Curve", { "Smooth", "Linear", "Swoop" }, 0,
           "How the slide moves. SMOOTH rushes away and eases into the note. LINEAR moves at an even speed. "
           "SWOOP hangs on the old note, then dives into the new one.");

        // ---- 808
        B ("core_on", "808 On", true, "808: the classic 808 voice, with its pitch drop and click. Switch it off to play only the oscillators.");
        F ("core_level", "808 Level", 0, 100, 85, "%", "How loud the 808 voice plays.");
        C ("osc_wave", "Wave", { "Sine", "Triangle", "Square", "Saw", "FM" }, 0,
           "The 808's waveform. SINE is the classic boom. The others have more top end, so the 808 cuts through on small speakers.");
        F ("osc_shape", "Shape", 0, 100, 0, "%",
           "Adds harmonics to the 808's wave: drive on SINE and TRIANGLE, pulse width on SQUARE, a detuned second saw on SAW, FM depth on FM.");
        I ("osc_tune", "Tune", -24, 24, 0, "st", "Tunes the whole bass up or down in semitones.");
        F ("osc_fine", "Fine", -100, 100, 0, "ct", "Fine tuning in cents.");
        F ("drop_amt", "Drop", 0, 48, 12, "st",
           "The pitch drop at the start of each note: how far above the note it starts, in semitones. This is the 808's punch. OSC A and B drop with it.");
        F ("drop_time", "Drop Time", 5, 1000, 70, "ms", "How long the pitch takes to fall to the note.", 120);
        F ("amp_attack", "Attack", 0, 200, 0, "ms", "Fade-in at the start of each note. 0 is the hardest hit.", 20);
        F ("amp_decay", "Decay", 50, 10000, 1400, "ms", "How long the sound takes to fall from the hit to the SUSTAIN level.", 1200);
        F ("amp_sustain", "Sustain", 0, 100, 0, "%",
           "SUSTAIN: how loud the bass stays while you hold the key. 0% rings out over DECAY like a classic 808, 100% holds full "
           "for as long as the note does.");
        F ("amp_release", "Release", 5, 3000, 120, "ms", "RELEASE: how long it keeps ringing after you let go of the key.", 250);
        C ("note_mode", "Note Mode", { "Hold", "One-Shot" }, 0,
           "HOLD: the note stops when your MIDI note ends (then RELEASE). ONE-SHOT: every hit plays out its whole DECAY, "
           "however short the MIDI note, like a drum.");
        C ("rel_sync", "Release Sync", { "Free", "Sync" }, 0,
           "RELEASE SYNC: the release snaps to a note length in time with your track (1/32 up to 2 bars) instead of a time.");
        F ("click", "Click", 0, 100, 25, "%", "A short click on the attack, so the 808 cuts through on small speakers.");
        F ("body", "Body", 0, 100, 0, "%", "Warm harmonics from the 808 itself in the low mids (about 100 to 300 Hz), so it's heard on laptops and phones.");

        // ---- OSC A and OSC B
        for (int o = 0; o < 2; ++o)
        {
            const std::string n = o == 0 ? "Osc A " : "Osc B ";
            const std::string N = o == 0 ? "OSC A" : "OSC B";
            B (oscId (o, "on"), n + "On", false, N + ": a synth oscillator that plays with the 808, for reese, saw and square basses.");
            C (oscId (o, "type"), n + "Type", { "Table", "Saw", "Square", "Triangle", "Sine" }, o == 0 ? 0 : 1,
               "TABLE plays through a wavetable (POSITION sweeps it). SAW, SQUARE, TRIANGLE and SINE are the classic shapes (SHAPE adds a second saw or pulse width).");
            C (oscId (o, "table"), n + "Table", tableNames(), 0,
               "Which wavetable " + N + " plays. WARM SAW opens from round to bright, HOLLOW from round to square, ORGAN adds drawbars, "
               "RESO SAW sweeps a resonant peak, PULSE narrows a square. YOURS plays a WAV you load.");
            F (oscId (o, "pos"), n + "Position", 0, 100, 0, "%", "Where in the wavetable " + N + " plays, from its first wave to its last.");
            F (oscId (o, "shape"), n + "Shape", 0, 100, 0, "%",
               "SAW: a detuned second saw. SQUARE: pulse width. TRIANGLE and SINE: drive, for more harmonics.");
            I (oscId (o, "oct"), n + "Octave", -3, 3, 0, "oct", "Moves " + N + " up or down in octaves.");
            I (oscId (o, "semi"), n + "Semi", -12, 12, 0, "st", "Moves " + N + " up or down in semitones. +7 is a fifth, +12 an octave.");
            F (oscId (o, "fine"), n + "Fine", -100, 100, o == 0 ? 0.0f : 7.0f, "ct", "Fine tuning in cents. Detune B a few cents against A for a slow, phasing reese.");
            I (oscId (o, "uni"), n + "Unison", 1, 7, 1, "", "How many detuned copies of " + N + " play at once. 1 is off. They spread left and right above SUB MONO.");
            F (oscId (o, "detune"), n + "Detune", 0, 100, 20, "%", "How far apart the unison copies are tuned. Low is a thick chorus, high is a wide, sour tear.");
            F (oscId (o, "level"), n + "Level", 0, 100, 70, "%", "How loud " + N + " plays.");
        }
        F ("osc_lowcut", "Osc Low Cut", 0, 400, 0, "Hz",
           "Cuts OSC A and B below this, so the low end stays the 808's and the SUB's. All the way down is off.", 120);
        F ("osc_detune", "Detune", 0, 100, 0, "%",
           "Spreads OSC A and B apart in pitch and widens their unison, for a thicker, moving reese. 0% plays them as set.");

        // ---- SUB
        B ("sub_on", "Sub On", false, "SUB: a clean sine (or triangle) underneath, so the low end stays solid whatever the top does.");
        F ("sub_level", "Sub", 0, 100, 60, "%", "How loud the SUB plays.");
        C ("sub_wave", "Sub Wave", { "Sine", "Triangle", "Round Square" }, 0,
           "SINE is the cleanest. TRIANGLE and ROUND SQUARE add a little edge, so the sub shows up on small speakers.");
        C ("sub_oct", "Sub Octave", { "Same", "-1 Oct", "-2 Oct" }, 1, "Plays the sub at the note, an octave below or two octaves below.");

        // ---- SAMPLE: your own sound, played with each note
        B ("smp_autotune", "Auto Tune", true,
           "AUTO TUNE: when you load a sound, TOXN finds its pitch and tunes it, so it plays the note you play.");
        B ("smp_on", "Sample On", false, "SAMPLE: load your own sound and TOXN plays it with each note, as a layer beside the 808.");
        F ("smp_level", "Sample Level", -36, 6, -6, "dB", "How loud your sample plays.");
        C ("smp_route", "Sample Route", { "Clean", "Through Drive" }, 0,
           "CLEAN: your sample plays beside the bass, untouched. THROUGH DRIVE: it goes through DRIVE and FILTER with the bass.");
        C ("smp_keys", "Sample Keys", { "Follow", "Fixed" }, 0,
           "FOLLOW: the sample plays at the note you play, tuned from ROOT. FIXED: it always plays at its own pitch, like a drum hit.");
        I ("smp_root", "Sample Root", 24, 84, 36, "note", "The note your sample sounds at its own pitch. C1 (Ableton's naming) is where TOXN's 808 sits.");
        F ("smp_tune", "Sample Tune", -24, 24, 0, "st", "Tunes your sample up or down, in semitones.");
        C ("smp_mode", "Sample Length", { "One-Shot", "Hold" }, 0,
           "ONE-SHOT: the sample plays to its end on every hit. HOLD: it stops when you let go of the note (with RELEASE).");
        F ("smp_start", "Sample Start", 0, 90, 0, "%", "Where in the file the sample starts, to skip a silent or soft beginning.");
        F ("smp_lowcut", "Sample Low Cut", 0, 400, 0, "Hz", "Cuts your sample's lows below this, so it doesn't fight the 808. All the way down is off.", 120);

        // ---- DRIVE
        B ("drv_on", "Drive On", false, "DRIVE: one distortion for the whole bass, from warm tube to broken fuzz.");
        C ("drv_type", "Drive Type", driveTypes(), 0,
           "TAPE soft and thick, TUBE warm and round, HARD CLIP loud and brutal, FOLD metallic, BITCRUSH lo-fi, GRIT buzzy, FUZZ fat and broken.");
        F ("drv_amt", "Drive", 0, 100, 30, "%", "How hard the bass is pushed into DRIVE.");
        F ("drv_tone", "Drive Tone", -100, 100, 0, "%", "Darker to brighter after the drive.");
        F ("drv_mix", "Drive Mix", 0, 100, 100, "%", "Blend of the driven sound with the clean one.");
        F ("drv_low", "Drive Low Keep", 0, 300, 0, "Hz",
           "Keeps everything below this clean, so the sub stays round while the top gets dirty. All the way down drives it all.");

        // ---- FILTER
        B ("filt_on", "Filter On", false, "FILTER: a resonant filter with drive. Sweep it with the LFO, the envelope or your mod wheel.");
        C ("filt_type", "Filter Type", { "Low-pass", "Band-pass", "High-pass", "Notch" }, 0,
           "LOW-PASS: keeps the lows and darkens the top. BAND-PASS: a band around the cutoff, nasal and vocal. "
           "HIGH-PASS: thins the bass from below. NOTCH: cuts a hole at the cutoff, for hollow, phasey sweeps.");
        F ("filt_cutoff", "Cutoff", 30, 18000, 1200, "Hz", "Where the filter cuts.", 1000);
        F ("filt_reso", "Resonance", 0, 100, 20, "%", "How much the filter rings at the cutoff. High settings whistle, the acid sound.");
        F ("filt_drive", "Filter Drive", 0, 100, 0, "%", "Pushes the sound into the filter for a thicker, dirtier sweep.");
        F ("filt_key", "Key Follow", 0, 100, 50, "%", "Moves the cutoff with the note you play, so the filter sounds the same up and down the keys.");

        // ---- MOD: one LFO in time with your track, an envelope, velocity and the mod wheel
        C ("lfo_rate", "LFO Rate", lfoRates(), 3, "How long the LFO takes to go round once, in time with your track.");
        C ("lfo_wave", "LFO Wave", { "Sine", "Triangle", "Saw", "Square", "Random" }, 0, "The LFO's shape. RANDOM jumps to a new value every step.");
        C ("lfo_retrig", "LFO Start", { "Song", "Each Note" }, 0, "SONG: the LFO locks to your track's bars. EACH NOTE: it starts over on every new note.");
        F ("menv_attack", "Env Attack", 0, 2000, 0, "ms", "MOD ENV: how long the envelope takes to rise at the start of each note.", 200);
        F ("menv_decay", "Env Decay", 10, 5000, 400, "ms", "MOD ENV: how long the envelope takes to fall back to zero.", 600);
        const char* who[] = { "the LFO", "the MOD ENV", "how hard you hit the key", "your mod wheel" };
        const char* shortName[] = { "LFO", "Env", "Vel", "Wheel" };
        for (int s = 0; s < kModSources; ++s)
            for (int dd = 0; dd < kModDests; ++dd)
            {
                const std::string id = modId (s, dd), nm = std::string (shortName[s]) + " > ", by = who[s];
                switch (dd)
                {
                    case kDestPitch:  F (id, nm + "Pitch", -24, 24, 0, "st", "How far " + by + " bends the pitch, in semitones."); break;
                    case kDestPos:    F (id, nm + "Position", -100, 100, 0, "%", "How far " + by + " sweeps OSC A and B's table POSITION (or SHAPE on a classic wave)."); break;
                    case kDestFilter: F (id, nm + "Filter", -60, 60, 0, "st", "How far " + by + " sweeps the FILTER cutoff, in semitones (12 is an octave)."); break;
                    case kDestDrive:  F (id, nm + "Drive", -100, 100, 0, "%", "How far " + by + " pushes DRIVE."); break;
                    case kDestDetune: F (id, nm + "Detune", -100, 100, 0, "%", "How far " + by + " spreads OSC A and B apart (DETUNE)."); break;
                    default:          F (id, nm + "Level", -100, 100, 0, "%", "How far " + by + " moves the volume. A negative LFO amount chops it in time with your track."); break;
                }
            }

        // ---- MASTER
        F ("squash_amt", "Comp", 0, 100, 0, "%", "COMP: three-band compression after everything, thick and even, the quiet parts come up. 0% is off.");
        C ("squash_style", "Squash Style", { "Light", "Medium", "Heavy" }, 1,
           "LIGHT keeps the punch, MEDIUM evens it out, HEAVY squeezes hard and lifts every detail.");
        F ("mono_below", "Sub Mono", 0, 400, 120, "Hz", "Keeps everything below this frequency in mono, so the low end is solid on any system.", 150);
        F ("width", "Width", 0, 100, 30, "%", "Spreads the sound above SUB MONO across the speakers.");
        C ("clip", "Clip", { "Off", "Soft", "Hard" }, 1, "A last clipper so TOXN never goes over 0 dB. SOFT is smooth, HARD is louder and rougher.");
        F ("out_gain", "Output", -24, 12, 0, "dB", "Level coming out of TOXN.");
        B ("duck_on", "Duck", false,
           "DUCK: the bass dips for a moment at the start of every hit, so your kick comes through, then swells back.");
        F ("duck_depth", "Duck Depth", 0, 100, 65, "%", "How far DUCK dips the bass at the start of each hit.");
        F ("duck_time", "Duck Time", 10, 400, 90, "ms", "How long DUCK takes to swell back up after each hit.", 100);

        // ---- SIMPLE: five big knobs, each moving several settings. They add to what is set, so 0 (or the middle) plays it as set.
        F ("simple_sub", "Sub Amount", 0, 100, 0, "%", "SUB: brings in the clean sub, keeps the lows in mono and keeps them out of the drive.");
        F ("simple_punch", "Punch", 0, 100, 0, "%", "PUNCH: more click, a bigger pitch drop and a harder attack.");
        // LENGTH left the first page in 0.6 (SUSTAIN and RELEASE took its place). It stays so older sets load, folded into DECAY and RELEASE.
        F ("simple_length", "Length", 0, 100, 50, "%", "LENGTH: shorter to the left, longer to the right. The middle plays DECAY and RELEASE as set.");
        F ("simple_drive", "Drive Amount", 0, 100, 0, "%", "DRIVE: warmth up to grit. Pushes the drive, the clipper and the 808's BODY.");
        F ("simple_tone", "Tone", 0, 100, 50, "%", "TONE: darker to the left, brighter to the right. Moves the filter, its resonance and how much of the oscillators you hear.");

        // ---- MACROS: four knobs, each moving any knobs you assign to it (right-click a knob)
        for (int k = 1; k <= 4; ++k)
            F ("macro" + std::to_string (k), "Macro " + std::to_string (k), 0, 100, 0, "%",
               "MACRO " + std::to_string (k) + ": turns every knob you assigned to it at once. Right-click any knob and pick Assign to Macro.");

        // The eight on the first page come first, so a controller that maps the first eight parameters by itself
        // (like the Komplete Kontrol S49 in Ableton Live) puts them on its eight knobs. The order is only for hosts:
        // sessions, presets and snapshots find every parameter by its name, so moving them breaks nothing.
        static const char* const firstEight[] = { "simple_punch", "amp_sustain", "amp_release", "glide", "simple_drive", "simple_tone", "squash_amt", "simple_sub" };
        auto rank = [] (const P& p)
        {
            for (int i = 0; i < 8; ++i) if (p.id == firstEight[i]) return i;
            return 8;
        };
        std::stable_sort (d.begin(), d.end(), [&] (const P& a, const P& b) { return rank (a) < rank (b); });
        return d;
    }();
    return defs;
}

/** The eight big knobs: the first eight parameters, as the S49 sees them. */
inline const char* playRowId (int i)
{
    static const char* const k[] = { "simple_punch", "amp_sustain", "amp_release", "glide", "simple_drive", "simple_tone", "squash_amt", "simple_sub" };
    return k[std::clamp (i, 0, 7)];
}

inline int paramIndex (const std::string& id)
{
    const auto& d = paramDefs();
    for (size_t i = 0; i < d.size(); ++i) if (d[i].id == id) return (int) i;
    return -1;
}

/** paramIndex without the search: a lookup table built the first time it's used (call it once off the audio thread). */
inline int paramIndexFast (const std::string& id)
{
    static const std::unordered_map<std::string, int> m = []
    {
        std::unordered_map<std::string, int> r;
        const auto& d = paramDefs();
        for (size_t i = 0; i < d.size(); ++i) r[d[i].id] = (int) i;
        return r;
    }();
    const auto it = m.find (id);
    return it == m.end() ? -1 : it->second;
}

constexpr int kNumMacros = 4, kMacroSlots = 8;
inline bool isMacroId (const std::string& id) { return id.rfind ("macro", 0) == 0; }

inline const ParamDef* findDef (const std::string& id)
{
    for (auto& p : paramDefs()) if (p.id == id) return &p;
    return nullptr;
}

inline const char* moduleTitle (int m) { static const char* k[] = { "808", "OSC A", "OSC B", "SUB", "SAMPLE", "DRIVE", "FILTER", "MOD" }; return k[m]; }
/** The on/off parameter of each tile ("" for MOD, which is on whenever something is routed). */
inline const char* moduleOnId (int m) { static const char* k[] = { "core_on", "oa_on", "ob_on", "sub_on", "smp_on", "drv_on", "filt_on", "" }; return k[m]; }

/** Settings saved before 0.6, brought up to date. Works on a list of (id, value) pairs, as found in a
    session, a preset file or a snapshot:
    - LENGTH MODE (808 DECAY or HOLD NOTE) became SUSTAIN: HOLD NOTE is SUSTAIN 100%, 808 DECAY is 0%.
    - the SIMPLE LENGTH knob is folded into DECAY and RELEASE (the same sums it used), then sits back in the middle.
    Returns true if anything changed. */
template <typename Get, typename Set, typename Has>
inline bool migrateLegacy (Get get, Set set, Has has)
{
    bool changed = false;
    if (has ("amp_mode") && ! has ("amp_sustain"))
    {
        set ("amp_sustain", get ("amp_mode") > 0.5f ? 100.0f : 0.0f);
        changed = true;
    }
    if (has ("simple_length"))
    {
        const float len = std::clamp ((get ("simple_length") * 0.01f - 0.5f) * 2.0f, -1.0f, 1.0f);
        if (std::abs (len) > 0.001f)
        {
            const float dec = has ("amp_decay") ? get ("amp_decay") : 1400.0f, rel = has ("amp_release") ? get ("amp_release") : 120.0f;
            set ("amp_decay", std::clamp (dec * std::exp2 (len * 2.0f), 50.0f, 10000.0f));
            set ("amp_release", std::clamp (rel * std::exp2 (len * 1.3f), 5.0f, 3000.0f));
            set ("simple_length", 50.0f);
            changed = true;
        }
    }
    return changed;
}

inline void migrateLegacy (std::vector<std::pair<std::string, float>>& v)
{
    auto find = [&v] (const std::string& id) { for (auto& kv : v) if (kv.first == id) return &kv; return (std::pair<std::string, float>*) nullptr; };
    migrateLegacy ([&] (const std::string& id) { auto* kv = find (id); return kv != nullptr ? kv->second : 0.0f; },
                   [&] (const std::string& id, float x) { if (auto* kv = find (id)) kv->second = x; else v.emplace_back (id, x); },
                   [&] (const std::string& id) { return find (id) != nullptr; });
}

/** A MIDI note as Ableton names it: 36 is C1. */
inline std::string noteName (int n)
{
    static const char* k[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return std::string (k[((n % 12) + 12) % 12]) + std::to_string (n / 12 - 2);
}
} // namespace toxn
