// TOXN - DSP tests. Run: ./ToxnDspTests  (exit code 0 = all passed)
#include "dsp/Engine.h"
#include <cstdio>

JUCE_BEGIN_IGNORE_WARNINGS_GCC_LIKE ("-Wfloat-equal")

using namespace toxn;

static int failures = 0, checks = 0;
#define CHECK(cond, ...) do { ++checks; if (! (cond)) { ++failures; std::printf ("  FAIL: " __VA_ARGS__); std::printf ("   [line %d]\n", __LINE__); } else { std::printf ("  ok: " __VA_ARGS__); std::printf ("\n"); } } while (0)

struct Note { double start, length; int note; float vel = 0.8f; };

static EngineParams defaults() { return EngineParams(); }

/** Only the named oscillator (0 A, 1 B) sounding, the 808 off, no pitch drop. */
static EngineParams oscOnly (int o, int type)
{
    auto p = defaults();
    p.coreOn = false; p.dropSt = 0.0f; p.sustain = 1.0f;
    p.osc[(size_t) o].on = true; p.osc[(size_t) o].type = type; p.osc[(size_t) o].pitchSt = 0.0f;
    return p;
}

template <typename F>
static juce::AudioBuffer<float> renderF (const EngineParams& p0, const std::vector<Note>& notes, double seconds, F&& onBlock,
                                         double sr = 48000.0, int block = 512, Engine* useEngine = nullptr)
{
    std::unique_ptr<Engine> local;   // on the heap: an Engine is ~140 KB and Windows gives main 1 MB of stack
    if (useEngine == nullptr) local = std::make_unique<Engine>();
    Engine& e = useEngine != nullptr ? *useEngine : *local;
    e.prepare (sr, block);
    const int total = (int) (sr * seconds);
    juce::AudioBuffer<float> out (2, total);
    out.clear();
    Transport t; t.hasHost = true; t.playing = true; t.bpm = 120.0;
    const double qps = t.bpm / 60.0 / sr;
    EngineParams p = p0;
    for (int pos = 0; pos < total; pos += block)
    {
        const int len = std::min (block, total - pos);
        juce::AudioBuffer<float> view (out.getArrayOfWritePointers(), 2, pos, len);
        juce::MidiBuffer midi;
        for (auto& n : notes)
        {
            const int on = (int) (n.start * sr), off = (int) ((n.start + n.length) * sr);
            if (on >= pos && on < pos + len) midi.addEvent (juce::MidiMessage::noteOn (1, n.note, n.vel), on - pos);
            if (off >= pos && off < pos + len) midi.addEvent (juce::MidiMessage::noteOff (1, n.note), off - pos);
        }
        t.ppq = pos * qps;
        onBlock (p, pos);
        e.process (view, midi, p, t);
    }
    return out;
}
static juce::AudioBuffer<float> render (const EngineParams& p, const std::vector<Note>& notes, double seconds, double sr = 48000.0, int block = 512,
                                        Engine* e = nullptr)
{
    return renderF (p, notes, seconds, [] (EngineParams&, int) {}, sr, block, e);
}

static float peak (const juce::AudioBuffer<float>& b, double sr, double from, double to)
{
    float m = 0.0f;
    for (int c = 0; c < 2; ++c)
        for (int i = (int) (from * sr); i < std::min (b.getNumSamples(), (int) (to * sr)); ++i) m = std::max (m, std::abs (b.getSample (c, i)));
    return m;
}
static float rms (const juce::AudioBuffer<float>& b, double sr, double from, double to, int ch = 0)
{
    double s = 0.0; int n = 0;
    for (int i = (int) (from * sr); i < std::min (b.getNumSamples(), (int) (to * sr)); ++i) { s += b.getSample (ch, i) * b.getSample (ch, i); ++n; }
    return n > 0 ? (float) std::sqrt (s / n) : 0.0f;
}
/** Pitch from upward zero crossings. */
static float pitchHz (const juce::AudioBuffer<float>& b, double sr, double from, double to)
{
    int first = -1, last = -1, count = 0;
    for (int i = (int) (from * sr) + 1; i < (int) (to * sr); ++i)
        if (b.getSample (0, i - 1) < 0.0f && b.getSample (0, i) >= 0.0f) { if (first < 0) first = i; last = i; ++count; }
    return count > 1 ? (float) ((count - 1) * sr / (last - first)) : 0.0f;
}
/** Share of the energy above 1 kHz: a rough brightness. */
static float brightness (const juce::AudioBuffer<float>& b, double sr, double from, double to)
{
    OnePoleHP hp; hp.setCutoff (sr, 1000.0);
    double hi = 0.0, all = 0.0;
    for (int i = 0; i < (int) (to * sr); ++i)
    {
        const float x = b.getSample (0, i);
        const float h = hp.process (hp.process (x, 0), 1);
        if (i >= (int) (from * sr)) { hi += h * h; all += x * x; }
    }
    return all > 0.0 ? (float) (hi / all) : 0.0f;
}
static bool allFinite (const juce::AudioBuffer<float>& b)
{
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = 0; i < b.getNumSamples(); ++i) if (! std::isfinite (b.getSample (c, i))) return false;
    return true;
}
static float maxDiff (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
{
    float m = 0.0f;
    for (int c = 0; c < 2; ++c) for (int i = 0; i < a.getNumSamples(); ++i) m = std::max (m, std::abs (a.getSample (c, i) - b.getSample (c, i)));
    return m;
}

/** RMS of the side (L - R) and of the middle below about 90 Hz: is the low end mono? */
static void lowBand (const juce::AudioBuffer<float>& b, double sr, double from, double to, float& midLow, float& sideLow)
{
    LR4 a1, a2, c1, c2;   // a steep 48 dB/oct low-pass at 90 Hz, so the wide top end doesn't leak into the reading
    for (auto* f : { &a1, &a2, &c1, &c2 }) f->set (Biquad::Type::lowpass, sr, 90.0);
    double m = 0.0, s = 0.0; int n = 0;
    for (int i = 0; i < std::min (b.getNumSamples(), (int) (to * sr)); ++i)
    {
        const float l = b.getSample (0, i), r = b.getSample (1, i);
        const float ml = a2.process (a1.process (0.5f * (l + r))), sl = c2.process (c1.process (0.5f * (l - r)));
        if (i >= (int) (from * sr)) { m += ml * ml; s += sl * sl; ++n; }
    }
    midLow = n > 0 ? (float) std::sqrt (m / n) : 0.0f; sideLow = n > 0 ? (float) std::sqrt (s / n) : 0.0f;
}
static float sideRms (const juce::AudioBuffer<float>& b, double sr, double from, double to)
{
    double s = 0.0; int n = 0;
    for (int i = (int) (from * sr); i < std::min (b.getNumSamples(), (int) (to * sr)); ++i)
    { const float d = 0.5f * (b.getSample (0, i) - b.getSample (1, i)); s += d * d; ++n; }
    return n > 0 ? (float) std::sqrt (s / n) : 0.0f;
}

/** Like render, with mod wheel moves: (seconds, CC 1 value). */
static juce::AudioBuffer<float> renderCc (const EngineParams& p, const std::vector<Note>& notes, const std::vector<std::pair<double, int>>& ccs,
                                          double seconds, double sr = 48000.0, int block = 512)
{
    auto ep = std::make_unique<Engine>(); auto& e = *ep;
    e.prepare (sr, block);
    const int total = (int) (sr * seconds);
    juce::AudioBuffer<float> out (2, total);
    out.clear();
    Transport t; t.hasHost = true; t.playing = true; t.bpm = 120.0;
    for (int pos = 0; pos < total; pos += block)
    {
        const int len = std::min (block, total - pos);
        juce::AudioBuffer<float> view (out.getArrayOfWritePointers(), 2, pos, len);
        juce::MidiBuffer midi;
        for (auto& [at, v] : ccs) { const int i = (int) (at * sr); if (i >= pos && i < pos + len) midi.addEvent (juce::MidiMessage::controllerEvent (1, 1, v), i - pos); }
        for (auto& n : notes)
        {
            const int on = (int) (n.start * sr), off = (int) ((n.start + n.length) * sr);
            if (on >= pos && on < pos + len) midi.addEvent (juce::MidiMessage::noteOn (1, n.note, n.vel), on - pos);
            if (off >= pos && off < pos + len) midi.addEvent (juce::MidiMessage::noteOff (1, n.note), off - pos);
        }
        t.ppq = pos * t.bpm / 60.0 / sr;
        e.process (view, midi, p, t);
    }
    return out;
}

int main()
{
    std::setvbuf (stdout, nullptr, _IONBF, 0);   // every line shows in the log, even if a test crashes
    const double sr = 48000.0;

    std::printf ("808 core\n");
    {
        auto p = defaults();
        auto b = render (p, { { 0.0, 1.0, 36 } }, 1.5);
        const float f = pitchHz (b, sr, 0.4, 0.9);
        CHECK (std::abs (f - 65.41f) < 1.0f, "MIDI 36 (C1 in Ableton) settles at 65.4 Hz (got %.2f)", f);
        const float early = pitchHz (b, sr, 0.0, 0.03);
        CHECK (early > 90.0f, "the pitch drop starts high (got %.1f Hz in the first 30 ms)", early);
        CHECK (peak (b, sr, 0, 1.5) < 1.0f && peak (b, sr, 0, 0.2) > 0.3f, "a clean 808 is loud and below 0 dB (peak %.2f)", peak (b, sr, 0, 1.5));
        CHECK (rms (b, sr, 0.9, 1.0) < rms (b, sr, 0.1, 0.2) * 0.5f, "808 DECAY fades while the note is held");
        CHECK (peak (b, sr, 1.3, 1.5) < 0.001f, "the note stops after its release");
        CHECK (std::abs (b.getSample (0, 0)) < 0.05f, "the first sample has no click with CLICK at 0 by default (got %.3f)", b.getSample (0, 0));
    }
    {
        auto p = defaults(); p.sustain = 1.0f;
        auto b = render (p, { { 0.0, 2.0, 36 } }, 2.5);
        CHECK (rms (b, sr, 1.8, 1.95) > rms (b, sr, 0.3, 0.45) * 0.9f, "HOLD NOTE sustains as long as the MIDI note");
        CHECK (peak (b, sr, 2.3, 2.5) < 0.001f, "HOLD NOTE releases after the note ends");
    }
    {
        auto p = defaults(); p.glideMs = 80.0f; p.dropSt = 0.0f;
        auto b = render (p, { { 0.0, 0.6, 36 }, { 0.4, 0.6, 48 } }, 1.1);
        const float f = pitchHz (b, sr, 0.75, 0.95);
        CHECK (std::abs (f - 130.8f) < 2.0f, "overlapping notes glide to the new note (got %.1f Hz)", f);
        auto q = p; q.dropSt = 24.0f;
        auto d = render (q, { { 0.0, 0.6, 36 }, { 0.4, 0.6, 48 } }, 1.1);
        const float slide = pitchHz (d, sr, 0.40, 0.45);
        CHECK (slide < 135.0f, "a glide slides up without a new pitch drop (got %.1f Hz)", slide);
    }
    {
        auto p = defaults(); p.poly = true; p.dropSt = 0.0f; p.sustain = 1.0f;
        auto mono = render (defaults(), { { 0.0, 0.5, 36 } }, 0.5);
        auto b = render (p, { { 0.0, 0.5, 36 }, { 0.0, 0.5, 43 }, { 0.0, 0.5, 48 } }, 0.5);
        CHECK (rms (b, sr, 0.2, 0.4) > rms (mono, sr, 0.2, 0.4) * 1.2f, "POLY plays a chord");
    }
    for (int w = 0; w < 5; ++w)
    {
        auto p = defaults(); p.wave = w; p.shape = 0.6f;
        auto b = render (p, { { 0.0, 0.5, 36 } }, 0.6);
        CHECK (allFinite (b) && peak (b, sr, 0, 0.6) < 1.0f && rms (b, sr, 0.1, 0.4) > 0.05f, "wave %d plays cleanly", w);
    }

    std::printf ("OSC A and OSC B\n");
    {
        for (int type = 0; type < 5; ++type)
            for (int o = 0; o < 2; ++o)
            {
                auto p = oscOnly (o, type);
                auto b = render (p, { { 0.0, 0.8, 36 } }, 1.0);
                const float f = pitchHz (b, sr, 0.3, 0.7);
                const bool pitchOk = type <= 1 || std::abs (f - 65.41f) < 2.5f;
                CHECK (allFinite (b) && rms (b, sr, 0.2, 0.7) > 0.03f && peak (b, sr, 0, 1.0) < 1.0f && pitchOk,
                       "OSC %c type %d plays at the note, finite and under 0 dB (%.1f Hz)", o == 0 ? 'A' : 'B', type, f);
            }
        auto p = oscOnly (0, 4);   // a sine
        p.osc[0].pitchSt = 12.0f;
        auto up = render (p, { { 0.0, 0.8, 36 } }, 1.0);
        CHECK (std::abs (pitchHz (up, sr, 0.3, 0.7) - 130.8f) < 2.5f, "OCT +1 plays an octave up (%.1f Hz)", pitchHz (up, sr, 0.3, 0.7));
        auto q = oscOnly (0, 1);
        auto one = render (q, { { 0.0, 0.8, 48 } }, 1.0);
        q.osc[0].uni = 5; q.osc[0].detune = 0.6f;
        auto five = render (q, { { 0.0, 0.8, 48 } }, 1.0);
        CHECK (sideRms (five, sr, 0.2, 0.7) > sideRms (one, sr, 0.2, 0.7) + 0.005f, "UNISON spreads the oscillator across the speakers");
        auto r = oscOnly (0, 1);
        auto dry = render (r, { { 0.0, 0.8, 36 } }, 1.0);
        r.oscLowCut = 300.0f;
        auto cut = render (r, { { 0.0, 0.8, 36 } }, 1.0);
        float m0, s0, m1, s1; lowBand (dry, sr, 0.2, 0.7, m0, s0); lowBand (cut, sr, 0.2, 0.7, m1, s1);
        CHECK (m1 < m0 * 0.5f, "OSC LOW CUT keeps the oscillators out of the lows (%.4f < %.4f)", m1, m0);
        // a reese: B detuned against A beats
        auto z = oscOnly (0, 1); z.osc[1] = z.osc[0]; z.osc[1].pitchSt = 0.3f;
        auto rz = render (z, { { 0.0, 1.5, 36 } }, 1.5);
        float lo = 1.0f, hi = 0.0f;
        for (int k = 0; k < 10; ++k) { const float v = rms (rz, sr, 0.3 + k * 0.1, 0.35 + k * 0.1); lo = std::min (lo, v); hi = std::max (hi, v); }
        CHECK (hi > lo * 1.15f, "OSC B detuned against A moves like a reese (%.3f to %.3f)", lo, hi);
        auto w = oscOnly (0, 0); w.osc[0].pos = 0.0f;
        auto w0 = render (w, { { 0.0, 0.8, 36 } }, 1.0);
        w.osc[0].pos = 1.0f;
        auto w1 = render (w, { { 0.0, 0.8, 36 } }, 1.0);
        CHECK (maxDiff (w0, w1) > 0.05f, "POSITION moves through the table");
        auto d = defaults(); d.osc[0].on = true;
        auto withA = render (d, { { 0.0, 0.8, 36 } }, 1.0);
        auto alone = render (defaults(), { { 0.0, 0.8, 36 } }, 1.0);
        CHECK (maxDiff (withA, alone) > 0.01f && peak (withA, sr, 0, 1.0) < 1.0f, "OSC A plays with the 808, under 0 dB");
    }

    std::printf ("SUB\n");
    {
        auto p = defaults(); p.coreOn = false; p.dropSt = 0.0f; p.subOn = true; p.subLevel = 1.0f; p.subOct = 1; p.sustain = 1.0f;
        auto b = render (p, { { 0.0, 0.8, 48 } }, 1.0);
        const float f = pitchHz (b, sr, 0.3, 0.7);
        CHECK (std::abs (f - 65.41f) < 1.5f, "SUB -1 OCT plays an octave under the note (%.1f Hz)", f);
        CHECK (allFinite (b) && rms (b, sr, 0.2, 0.7) > 0.1f && peak (b, sr, 0, 1.0) < 1.0f, "SUB is loud, finite and under 0 dB");
        p.subOct = 0;
        auto same = render (p, { { 0.0, 0.8, 48 } }, 1.0);
        CHECK (std::abs (pitchHz (same, sr, 0.3, 0.7) - 130.8f) < 2.5f, "SUB SAME plays at the note");
        for (int w = 0; w < 3; ++w)
        {
            auto q = p; q.subWave = w; q.subOct = 2;
            auto c = render (q, { { 0.0, 0.8, 60 } }, 1.0);
            float m, sd; lowBand (c, sr, 0.2, 0.7, m, sd);
            CHECK (allFinite (c) && sd < m * 0.05f, "SUB wave %d keeps its lows in mono (side %.5f, middle %.4f)", w, sd, m);
        }
        auto off = defaults(); off.subOn = false; off.subLevel = 1.0f;
        auto on = off; on.subOn = true;
        CHECK (maxDiff (render (off, { { 0.0, 0.5, 36 } }, 0.6), render (defaults(), { { 0.0, 0.5, 36 } }, 0.6)) == 0.0f, "SUB off changes nothing");
    }

    std::printf ("DRIVE\n");
    {
        auto clean = defaults(); clean.wave = 0;
        auto a = render (clean, { { 0.0, 0.8, 36 } }, 1.0);
        for (int t = 0; t < (int) driveTypes().size(); ++t)
        {
            auto p = clean; p.drvOn = true; p.drvType = t; p.drvAmt = 0.8f;
            auto b = render (p, { { 0.0, 0.8, 36 } }, 1.0);
            CHECK (allFinite (b) && peak (b, sr, 0, 1.0) < 1.0f && brightness (b, sr, 0.2, 0.7) > brightness (a, sr, 0.2, 0.7) * 1.5f,
                   "DRIVE %s adds harmonics, finite and under 0 dB", driveTypes()[(size_t) t].c_str());
        }
        auto p = clean; p.drvOn = true; p.drvType = 1; p.drvAmt = 1.0f; p.drvMix = 0.0f;
        auto mix0 = render (p, { { 0.0, 0.8, 36 } }, 1.0);
        CHECK (brightness (mix0, sr, 0.2, 0.7) < brightness (a, sr, 0.2, 0.7) * 1.3f + 1.0e-4f, "DRIVE MIX at 0 plays it clean");
        auto keep = clean; keep.wave = 3; keep.drvOn = true; keep.drvType = 1; keep.drvAmt = 1.0f;
        auto all = render (keep, { { 0.0, 0.8, 36 } }, 1.0);
        keep.drvLow = 200.0f;
        auto kept = render (keep, { { 0.0, 0.8, 36 } }, 1.0);
        CHECK (allFinite (kept) && maxDiff (all, kept) > 0.01f, "LOW KEEP changes what gets driven");
    }

    std::printf ("FILTER\n");
    {
        auto base = defaults(); base.wave = 3; base.shape = 0.3f;
        auto a = render (base, { { 0.0, 0.8, 36 } }, 1.0);
        auto p = base; p.filtOn = true; p.filtType = 0; p.filtHz = 200.0f; p.filtKey = 0.0f;
        auto b = render (p, { { 0.0, 0.8, 36 } }, 1.0);
        CHECK (brightness (b, sr, 0.2, 0.7) < brightness (a, sr, 0.2, 0.7) * 0.3f, "LOW-PASS at 200 Hz darkens a saw");
        for (int t = 0; t < 4; ++t)
        {
            auto q = base; q.filtOn = true; q.filtType = t; q.filtReso = 0.95f; q.filtDrive = 0.7f;
            auto c = render (q, { { 0.0, 0.8, 36 }, { 0.8, 0.4, 72 } }, 1.4);
            CHECK (allFinite (c) && peak (c, sr, 0, 1.4) < 1.0f, "filter type %d with high resonance stays finite and under 0 dB", t);
        }
    }

    std::printf ("MOD\n");
    {
        auto p = defaults(); p.wave = 3; p.sustain = 1.0f; p.dropSt = 0.0f; p.filtOn = true; p.filtHz = 300.0f; p.filtKey = 0.0f;
        p.lfoRate = 2;   // 1/4 at 120 BPM: twice a second
        auto still = render (p, { { 0.0, 2.0, 36 } }, 2.0);
        p.mod[kSrcLfo][kDestFilter] = 36.0f;
        auto moving = render (p, { { 0.0, 2.0, 36 } }, 2.0);
        float lo = 1.0f, hi = 0.0f;
        for (int k = 0; k < 12; ++k) { const float v = brightness (moving, sr, 0.5 + k * 0.1, 0.55 + k * 0.1); lo = std::min (lo, v); hi = std::max (hi, v); }
        CHECK (maxDiff (still, moving) > 0.01f && hi > lo * 1.5f, "LFO > FILTER sweeps the cutoff");
        auto c = defaults(); c.sustain = 1.0f; c.dropSt = 0.0f; c.lfoRate = 3; c.lfoWave = 3; c.mod[kSrcLfo][kDestLevel] = -1.0f;
        auto chop = render (c, { { 0.0, 2.0, 36 } }, 2.0);
        float q = 1.0f;
        for (int k = 0; k < 16; ++k) q = std::min (q, rms (chop, sr, 0.5 + k * 0.05, 0.52 + k * 0.05));
        CHECK (q < rms (chop, sr, 0.5, 1.3) * 0.3f, "LFO > LEVEL -100%% with a square chops the sound in time");
        auto e = defaults(); e.sustain = 1.0f; e.dropSt = 0.0f; e.envDecayMs = 200.0f; e.mod[kSrcEnv][kDestPitch] = 12.0f;
        auto env = render (e, { { 0.0, 1.0, 36 } }, 1.0);
        CHECK (pitchHz (env, sr, 0.0, 0.04) > 90.0f && std::abs (pitchHz (env, sr, 0.6, 0.9) - 65.4f) < 1.5f, "ENV > PITCH drops in, then settles");
        auto v = defaults(); v.mod[kSrcVel][kDestLevel] = 0.8f;
        auto soft = render (v, { { 0.0, 0.5, 36, 0.2f } }, 0.6), hard = render (v, { { 0.0, 0.5, 36, 1.0f } }, 0.6);
        CHECK (rms (hard, sr, 0.05, 0.4) > rms (soft, sr, 0.05, 0.4) * 1.3f, "VELOCITY > LEVEL: harder hits are louder");
        auto pos = oscOnly (0, 0); pos.lfoRate = 2; pos.mod[kSrcLfo][kDestPos] = 1.0f;
        auto pm = render (pos, { { 0.0, 1.5, 36 } }, 1.5);
        CHECK (allFinite (pm) && maxDiff (pm, render (oscOnly (0, 0), { { 0.0, 1.5, 36 } }, 1.5)) > 0.02f, "LFO > POSITION moves the table");
        auto dt = oscOnly (0, 1); dt.osc[1] = dt.osc[0]; dt.mod[kSrcLfo][kDestDetune] = 1.0f;
        auto dm = render (dt, { { 0.0, 1.5, 36 } }, 1.5);
        CHECK (allFinite (dm) && peak (dm, sr, 0, 1.5) < 1.0f, "LFO > DETUNE stays finite");
    }

    std::printf ("MOD WHEEL\n");
    {
        auto p = defaults(); p.dropSt = 0.0f; p.sustain = 1.0f;
        p.mod[kSrcWheel][kDestPitch] = 12.0f;
        auto b = renderCc (p, { { 0.0, 1.5, 36 } }, { { 0.5, 127 } }, 1.5);
        CHECK (std::abs (pitchHz (b, sr, 0.2, 0.45) - 65.4f) < 1.5f, "wheel down: the note as played");
        const float up = pitchHz (b, sr, 1.0, 1.4);
        CHECK (std::abs (up - 130.8f) < 2.0f, "WHEEL > PITCH +12 with the wheel up: an octave higher (%.1f Hz)", up);
        auto g = defaults(); g.drvOn = true; g.drvAmt = 0.0f; g.mod[kSrcWheel][kDestDrive] = 1.0f;
        auto w0 = renderCc (g, { { 0.0, 1.5, 36 } }, {}, 1.5);
        auto w1 = renderCc (g, { { 0.0, 1.5, 36 } }, { { 0.0, 127 } }, 1.5);
        CHECK (brightness (w1, sr, 0.3, 1.2) > brightness (w0, sr, 0.3, 1.2) * 1.5f, "WHEEL > DRIVE with the wheel up drives it harder");
        auto a = defaults();
        auto r = a; r.mod[kSrcWheel][kDestFilter] = 24.0f; r.mod[kSrcWheel][kDestDrive] = 0.5f;
        CHECK (maxDiff (render (a, { { 0.0, 1.0, 36 } }, 1.0), render (r, { { 0.0, 1.0, 36 } }, 1.0)) == 0.0f,
               "with the mod wheel down, WHEEL routes change nothing");
    }

    std::printf ("MASTER\n");
    {
        auto p = oscOnly (0, 1); p.osc[0].uni = 7; p.osc[0].detune = 0.8f; p.width = 1.0f; p.monoBelow = 200.0f;
        auto b = render (p, { { 0.0, 1.0, 36 } }, 1.0);
        float m, s; lowBand (b, sr, 0.2, 0.9, m, s);
        CHECK (s < m * 0.05f, "SUB MONO keeps the lows of a wide unison in mono (side %.5f, middle %.4f)", s, m);
        CHECK (sideRms (b, sr, 0.2, 0.9) > 0.01f, "and the top stays wide");
        auto q = p; q.width = 0.0f; q.osc[0].uni = 1;
        CHECK (sideRms (render (q, { { 0.0, 1.0, 36 } }, 1.0), sr, 0.2, 0.9) < 0.002f, "WIDTH 0 with one voice is mono");
        auto sq = defaults(); sq.sustain = 1.0f;
        auto dry = render (sq, { { 0.0, 1.5, 36 } }, 1.5);
        sq.squashAmt = 1.0f; sq.squashStyle = 2;
        auto squashed = render (sq, { { 0.0, 1.5, 36 } }, 1.5);
        CHECK (allFinite (squashed) && peak (squashed, sr, 0, 1.5) < 1.0f && maxDiff (dry, squashed) > 0.01f, "SQUASH HEAVY works and stays under 0 dB");
        auto loud = defaults(); loud.outDb = 12.0f; loud.drvOn = true; loud.drvAmt = 1.0f; loud.drvType = 1;
        for (int c = 1; c <= 2; ++c)
        {
            loud.clip = c;
            CHECK (peak (render (loud, { { 0.0, 0.8, 36 } }, 1.0), sr, 0, 1.0) <= 1.0f, "CLIP %s keeps a +12 dB bass at 0 dB or under", c == 1 ? "SOFT" : "HARD");
        }
    }

    std::printf ("SAMPLE\n");
    {
        auto sd = std::make_shared<SampleData>();
        sd->sampleRate = 48000.0; sd->name = "sine";
        sd->samples.resize (48000);
        for (int i = 0; i < 48000; ++i) sd->samples[(size_t) i] = 0.5f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 220.0 * i / 48000.0);
        auto ep = std::make_unique<Engine>(); auto& e = *ep; e.setSample (sd);
        auto p = defaults(); p.coreOn = false; p.smpOn = true; p.smpRoot = 57; p.smpLevelDb = 0.0f;
        auto b = render (p, { { 0.0, 0.5, 57 } }, 0.6, sr, 512, &e);
        CHECK (std::abs (pitchHz (b, sr, 0.1, 0.4) - 220.0f) < 3.0f, "SAMPLE plays at its own pitch on its ROOT (%.1f Hz)", pitchHz (b, sr, 0.1, 0.4));
        auto ep2 = std::make_unique<Engine>(); ep2->setSample (sd);
        auto c = render (p, { { 0.0, 0.5, 69 } }, 0.6, sr, 512, ep2.get());
        CHECK (std::abs (pitchHz (c, sr, 0.1, 0.4) - 440.0f) < 6.0f, "FOLLOW: an octave up plays an octave up (%.1f Hz)", pitchHz (c, sr, 0.1, 0.4));
        auto ep3 = std::make_unique<Engine>(); ep3->setSample (sd);
        auto f = p; f.smpFollow = false;
        auto d = render (f, { { 0.0, 0.5, 69 } }, 0.6, sr, 512, ep3.get());
        CHECK (std::abs (pitchHz (d, sr, 0.1, 0.4) - 220.0f) < 3.0f, "FIXED: always its own pitch");
    }

    std::printf ("BODY\n");
    {
        auto a = render (defaults(), { { 0.0, 1.5, 29 } }, 1.5);
        auto c = defaults(); c.body = 0.6f;
        auto bb = render (c, { { 0.0, 1.5, 29 } }, 1.5);
        CHECK (allFinite (bb) && peak (bb, sr, 0, 1.5) < 1.0f, "BODY stays finite and under 0 dB");
        auto band = [&] (const juce::AudioBuffer<float>& x)
        {
            juce::dsp::IIR::Filter<float> f; f.coefficients = juce::dsp::IIR::Coefficients<float>::makeBandPass (sr, 175.0, 0.9);
            double s2 = 0.0; int n = 0;
            for (int i = 0; i < x.getNumSamples(); ++i) { const float y = f.processSample (x.getSample (0, i)); if (i > (int) (0.3 * sr)) { s2 += y * y; ++n; } }
            return (float) std::sqrt (s2 / std::max (1, n));
        };
        CHECK (band (bb) > band (a) * 1.2f, "BODY fills the low mids (%.4f > %.4f)", band (bb), band (a));
    }

    std::printf ("GLIDE\n");
    {
        auto p = defaults(); p.dropSt = 0.0f; p.glideMs = 300.0f; p.sustain = 1.0f;
        auto gap = render (p, { { 0.0, 0.4, 36 }, { 0.5, 1.0, 48 } }, 1.5);
        const float f0 = pitchHz (gap, sr, 0.55, 0.62);
        CHECK (f0 > 120.0f, "OVERLAP: a note after a gap starts on its own pitch (%.1f Hz)", f0);
        auto q = p; q.glideAlways = true;
        auto alw = render (q, { { 0.0, 0.4, 36 }, { 0.5, 1.0, 48 } }, 1.5);
        const float f1 = pitchHz (alw, sr, 0.52, 0.58);
        CHECK (f1 < 100.0f, "ALWAYS: a note after a gap slides in from the last note (%.1f Hz)", f1);
        CHECK (std::abs (pitchHz (alw, sr, 1.1, 1.4) - 130.8f) < 2.0f, "ALWAYS: and lands on its own pitch");
        auto pp = q; pp.poly = true;
        auto poly = render (pp, { { 0.0, 0.4, 36 }, { 0.5, 1.0, 48 } }, 1.5);
        CHECK (pitchHz (poly, sr, 0.52, 0.58) < 100.0f, "ALWAYS works in POLY too");

        auto curve = [&] (int c)
        {
            auto r = defaults(); r.dropSt = 0.0f; r.glideMs = 600.0f; r.sustain = 1.0f; r.glideCurve = c;
            auto b = render (r, { { 0.0, 1.2, 48 }, { 0.5, 1.0, 60 } }, 1.5);
            return pitchHz (b, sr, 0.78, 0.82);
        };
        const float smooth = curve (0), linear = curve (1), swoop = curve (2);
        CHECK (swoop < linear && linear < smooth, "SWOOP hangs back, LINEAR is in between, SMOOTH rushes (%.0f < %.0f < %.0f Hz)", swoop, linear, smooth);
        auto r = defaults(); r.dropSt = 0.0f; r.glideMs = 600.0f; r.sustain = 1.0f; r.glideCurve = 1;
        auto b = render (r, { { 0.0, 2.0, 48 }, { 0.5, 1.5, 60 } }, 2.0);
        CHECK (std::abs (pitchHz (b, sr, 1.3, 1.6) - 261.6f) < 3.0f, "LINEAR lands on the note");
    }


    std::printf ("WAVETABLE\n");
    {
        const auto& tables = factoryWavetables();
        CHECK ((int) tables.size() == kNumFactoryTables, "%d factory wavetables", (int) tables.size());
        bool ok = true;
        for (auto& t : tables) ok = ok && t != nullptr && t->numFrames >= 8;
        CHECK (ok, "each has its waves");
        float lastB = -1.0f; bool differ = true;
        for (int k = 0; k < kNumFactoryTables; ++k)
        {
            auto p = oscOnly (0, 0); p.osc[0].table = k; p.osc[0].pos = 0.7f;
            auto b = render (p, { { 0.0, 0.8, 36 }, { 0.8, 0.7, 84 } }, 1.5);
            ok = ok && allFinite (b) && rms (b, sr, 0.2, 0.7) > 0.02f && peak (b, sr, 0, 1.5) < 1.0f;
            const float br = brightness (b, sr, 0.2, 0.7);
            if (std::abs (br - lastB) < 1.0e-5f) differ = false;
            lastB = br;
        }
        CHECK (ok, "every table plays, low and high, finite and under 0 dB");
        CHECK (differ, "the tables sound different from each other");
        {
            std::vector<float> raw ((size_t) Wavetable::frameLen);
            for (int i = 0; i < Wavetable::frameLen; ++i) raw[(size_t) i] = (float) (2.0 * i / Wavetable::frameLen - 1.0);   // a saw
            auto saw = makeWavetable (raw, 1, "saw");
            double s2 = 0.0; float mx = 0.0f;
            const double dt = 4000.0 / 44100.0;
            double ph = 0.0;
            for (int i = 0; i < 44100; ++i) { const float y = saw->read (ph, 0.0f, dt, 0.0f); mx = std::max (mx, std::abs (y)); s2 += y * y; ph += dt; if (ph >= 1.0) ph -= 1.0; }
            CHECK (mx < 1.3f && s2 > 100.0, "a saw at 4 kHz plays band-limited (peak %.2f)", mx);
            auto ep = std::make_unique<Engine>(); auto& e = *ep; e.setUserWavetable (saw);
            auto p = oscOnly (0, 0); p.osc[0].table = kUserTable;
            auto b = render (p, { { 0.0, 1.0, 36 } }, 1.0, sr, 512, &e);
            auto q = p; q.osc[0].table = 0;
            auto c = render (q, { { 0.0, 1.0, 36 } }, 1.0);
            CHECK (allFinite (b) && maxDiff (b, c) > 0.01f, "YOURS plays your own table");
        }
        std::vector<float> raw;
        std::vector<float> src (3 * Wavetable::frameLen + 100, 0.25f);
        CHECK (wavesFromAudio (src.data(), (int) src.size(), raw) == 3, "a WAV of three 2048-sample waves loads as three");
        std::vector<float> one (600, 0.1f);
        CHECK (wavesFromAudio (one.data(), 600, raw) == 1 && raw.size() == (size_t) Wavetable::frameLen, "a single cycle is stretched to 2048");
    }

    std::printf ("0.6: SUSTAIN, ONE-SHOT, DUCK and TAPE\n");
    {
        auto clean = defaults(); clean.dropSt = 0.0f; clean.click = 0.0f; clean.decayMs = 300.0f; clean.clip = 0;
        auto s0 = clean; s0.sustain = 0.0f;
        auto sh = clean; sh.sustain = 0.5f;
        auto s1 = clean; s1.sustain = 1.0f;
        const std::vector<Note> held { { 0.0, 2.0, 36 } };
        auto b0 = render (s0, held, 2.2), bh = render (sh, held, 2.2), b1 = render (s1, held, 2.2);
        CHECK (rms (b0, 48000.0, 1.2, 1.4) < 0.002f, "SUSTAIN 0%%: the note rings out over DECAY while the key is down");
        const float ratio = rms (bh, 48000.0, 1.2, 1.4) / std::max (1.0e-6f, rms (b1, 48000.0, 1.2, 1.4));
        CHECK (ratio > 0.4f && ratio < 0.6f, "SUSTAIN 50%% settles at half the level of 100%% (%.2f)", ratio);
        CHECK (rms (b1, 48000.0, 1.2, 1.4) > 0.5f * rms (b1, 48000.0, 0.05, 0.25), "SUSTAIN 100%% holds the note like the old HOLD NOTE");
        CHECK (rms (b1, 48000.0, 2.15, 2.2) < 0.01f, "and lets go with RELEASE when the note ends");

        auto hold = clean; hold.decayMs = 800.0f;
        auto one = hold; one.oneShot = true;
        const std::vector<Note> blip { { 0.0, 0.05, 36 } };
        auto bh2 = render (hold, blip, 1.2), bo = render (one, blip, 1.2);
        CHECK (rms (bh2, 48000.0, 0.4, 0.5) < 0.003f, "HOLD: a short MIDI note stops short");
        CHECK (rms (bo, 48000.0, 0.4, 0.5) > 0.003f && rms (bo, 48000.0, 0.4, 0.5) > 20.0f * rms (bh2, 48000.0, 0.4, 0.5),
               "ONE-SHOT: the same short note plays out its DECAY (%.4f, held %.4f)", rms (bo, 48000.0, 0.4, 0.5), rms (bh2, 48000.0, 0.4, 0.5));
        auto oneSus = clean; oneSus.oneShot = true; oneSus.sustain = 1.0f; oneSus.decayMs = 400.0f;
        auto bos = render (oneSus, { { 0.0, 3.0, 36 } }, 1.5);
        CHECK (rms (bos, 48000.0, 1.2, 1.5) < 0.003f, "ONE-SHOT lets go by itself after DECAY, even with the key held");

        auto nd = clean; nd.sustain = 1.0f;
        auto dk = nd; dk.duckOn = true; dk.duckDepth = 0.8f; dk.duckMs = 100.0f;
        auto bn = render (nd, held, 0.6), bd = render (dk, held, 0.6);
        CHECK (rms (bd, 48000.0, 0.005, 0.03) < 0.5f * rms (bn, 48000.0, 0.005, 0.03), "DUCK dips the start of each hit");
        const float back = rms (bd, 48000.0, 0.3, 0.5) / std::max (1.0e-6f, rms (bn, 48000.0, 0.3, 0.5));
        CHECK (back > 0.97f && back < 1.03f, "and swells back after DUCK TIME (%.3f)", back);
        auto two = render (dk, { { 0.0, 0.2, 36 }, { 0.3, 0.2, 36 } }, 0.6), twoN = render (nd, { { 0.0, 0.2, 36 }, { 0.3, 0.2, 36 } }, 0.6);
        CHECK (rms (two, 48000.0, 0.305, 0.33) < 0.5f * rms (twoN, 48000.0, 0.305, 0.33), "it ducks again on the next hit");

        auto tp = nd; tp.drvOn = true; tp.drvType = 6; tp.drvAmt = 0.7f; tp.clip = 1;
        auto bt = render (tp, held, 0.6);
        CHECK (allFinite (bt) && maxDiff (bt, bn) > 0.02f && peak (bt, 48000.0, 0.0, 0.6) <= 1.0f, "TAPE drive colours the sound and stays under 0 dB");
        CHECK (brightness (bt, 48000.0, 0.2, 0.5) > brightness (bn, 48000.0, 0.2, 0.5), "TAPE adds harmonics");
    }

    std::printf ("EVERYTHING ON, any sample rate and block size\n");
    {
        auto p = defaults();
        p.osc[0].on = p.osc[1].on = true; p.osc[0].uni = 7; p.osc[1].uni = 3; p.subOn = true; p.drvOn = true; p.filtOn = true;
        p.filtReso = 0.9f; p.squashAmt = 1.0f; p.oscDetune = 1.0f; p.poly = true; p.width = 1.0f;
        for (int s = 0; s < kModSources; ++s) for (int d = 0; d < kModDests; ++d) p.mod[(size_t) s][(size_t) d] = d == kDestPitch ? 7.0f : d == kDestFilter ? 30.0f : 0.7f;
        const std::vector<Note> chord { { 0.0, 1.0, 24 }, { 0.0, 1.0, 36 }, { 0.1, 1.0, 43 }, { 0.2, 1.0, 96 }, { 0.5, 0.5, 108 } };
        for (double rate : { 44100.0, 48000.0, 96000.0 })
            for (int block : { 16, 512, 2048 })
            {
                auto b = render (p, chord, 1.6, rate, block);
                CHECK (allFinite (b) && peak (b, rate, 0, 1.6) <= 1.0f, "%.0f Hz, %d-sample blocks: finite and at 0 dB or under", rate, block);
            }
        auto n = Engine::renderNote (p, 48000.0, 120.0, 36, 0.5);
        CHECK (n.size() == 24000 && std::any_of (n.begin(), n.end(), [] (float x) { return std::abs (x) > 0.01f; }), "renderNote renders the note offline");
    }

    std::printf ("\n%d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
