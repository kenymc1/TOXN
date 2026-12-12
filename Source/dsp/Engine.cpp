#include "Engine.h"

namespace toxn
{
namespace
{
constexpr int kChunk = 256;
inline float noteHz (float note) noexcept { return 440.0f * std::pow (2.0f, (note - 69.0f) / 12.0f); }
inline float decayCoeff (float ms, double sr) noexcept   // falls by 60 dB over ms
{
    return (float) std::exp (std::log (0.001) / std::max (1.0, 0.001 * (double) ms * sr));
}
inline float softClip (float x) noexcept
{
    const float a = std::abs (x);
    if (a < 0.7f) return x;
    return (x < 0.0f ? -1.0f : 1.0f) * (0.7f + 0.29f * std::tanh ((a - 0.7f) / 0.29f));
}
/** One sample of a classic oscillator (the 808's, or OSC A and B's classic shapes), advancing its phases.
    wave: 0 sine, 1 triangle, 2 square, 3 saw, 4 FM. */
inline float oscWave (int wave, double& ph, double& ph2, double& mph, double dt, float sh, float dropEnv) noexcept
{
    float osc = 0.0f;
    switch (wave)
    {
        case 1: // triangle
        {
            const float tri = 1.0f - 4.0f * std::abs ((float) ph - 0.5f);
            const float g = 1.0f + sh * 5.0f;
            osc = std::tanh (tri * g) / std::tanh (g);
            break;
        }
        case 2: // square with pulse width
        {
            const double pw = 0.5 - sh * 0.42;
            float y = ph < pw ? 1.0f : -1.0f;
            const double ddt = std::clamp (dt, 1.0e-6, 0.45);
            y += BlepSaw::blep (ph, ddt);
            double t2 = ph + (1.0 - pw); if (t2 >= 1.0) t2 -= 1.0;
            y -= BlepSaw::blep (t2, ddt);
            osc = y * 0.7f;
            break;
        }
        case 3: // saw, with a detuned second saw
        {
            const double ddt = std::clamp (dt, 1.0e-6, 0.45);
            const float s1 = (float) (2.0 * ph - 1.0) - BlepSaw::blep (ph, ddt);
            float s2 = 0.0f;
            if (sh > 0.001f)
            {
                const double dt2 = ddt * std::pow (2.0, (0.04 + sh * 0.3) / 12.0);
                s2 = (float) (2.0 * ph2 - 1.0) - BlepSaw::blep (ph2, dt2);
                ph2 += dt2; if (ph2 >= 1.0) ph2 -= 1.0;
            }
            osc = (s1 + sh * s2) / (1.0f + sh) * 0.75f;
            break;
        }
        case 4: // FM: the depth falls with the pitch drop
        {
            const float index = sh * 7.0f * (0.25f + 0.75f * dropEnv) + 0.3f;
            const float m = std::sin (kTwoPi * (float) mph);
            mph += dt; if (mph >= 1.0) mph -= 1.0;
            osc = std::sin (kTwoPi * (float) ph + index * m);
            break;
        }
        default: // sine
        {
            const float s = std::sin (kTwoPi * (float) ph);
            if (sh > 0.001f) { const float g = 1.0f + sh * 5.0f; osc = std::tanh (s * g) / std::tanh (g); }
            else osc = s;
            break;
        }
    }
    ph += dt; if (ph >= 1.0) ph -= 1.0;
    return osc;
}
/** OSC A and B's classic types (1 saw, 2 square, 3 triangle, 4 sine) as oscWave's waves. */
inline int classicWave (int type) noexcept { static const int k[] = { 3, 3, 2, 1, 0 }; return k[std::clamp (type, 0, 4)]; }
/** BODY: warm harmonics locked to the oscillator's phase ph (0..1) at step dt: a tube-like 2nd, a 3rd and a soft 4th.
    Each harmonic fades out before it would fold over the top of the spectrum. */
inline float bodyHarmonics (double ph, double dt, float amt) noexcept
{
    if (amt <= 0.0f) return 0.0f;
    const float x = kTwoPi * (float) ph;
    auto fade = [dt] (double n) { const double f = n * dt; return f < 0.3 ? 1.0f : f > 0.45 ? 0.0f : (float) ((0.45 - f) / 0.15); };
    return amt * (-0.55f * std::cos (2.0f * x) * fade (2.0) - 0.24f * std::sin (3.0f * x) * fade (3.0) - 0.1f * std::cos (4.0f * x) * fade (4.0));
}
} // namespace

void oscCycle (int wave, float shape, float body, float* out, int n)
{
    double ph = 0.0, ph2 = 0.0, mph = 0.0;
    const double dt = 1.0 / std::max (2, n);
    for (int pass = 0; pass < 2; ++pass)   // once round to settle the FM and second-saw phases
        for (int i = 0; i < n; ++i)
        {
            const double ph0 = ph;
            const float y = oscWave (wave, ph, ph2, mph, dt, shape, 0.0f) + bodyHarmonics (ph0, dt, body);
            if (pass == 1) out[i] = y;
        }
}

void classicCycle (int type, float shape, float* out, int n)
{
    oscCycle (classicWave (type), shape, 0.0f, out, n);
}

void Engine::prepare (double sampleRate, int maxBlockSize)
{
    sr = sampleRate;
    maxBlock = std::max (32, maxBlockSize);
    oscCut.prepare (sr); oscCutSide.prepare (sr);
    drvSplit.prepare (sr);
    os = std::make_unique<juce::dsp::Oversampling<float>> (1, 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, false, false);
    os->initProcessing ((size_t) kChunk);
    drive.prepare (sr * 2.0);
    driveSm.prepare (sr * 2.0, 20.0f); driveMixSm.prepare (sr * 2.0, 20.0f);
    squash.prepare (sr);
    lfoSm.prepare (sr, 1.5f);
    cutSm.prepare (sr, 15.0f);
    sideSplit.prepare (sr); sideSplit2.prepare (sr); widthSplit.prepare (sr); widthSplit2.prepare (sr);
    monoSplit.prepare (sr);
    widthDelay.prepare ((int) (sr * 0.03));
    widthSm.prepare (sr, 30.0f); outSm.prepare (sr, 20.0f);
    dcBlock.setCutoff (sr, 8.0);
    for (auto* b : { &chain, &side, &pre, &low, &subBuf, &cleanBuf, &pitchArr, &modFilt, &modDrive, &modLevel }) b->assign (kChunk, 0.0f);
    smpHpHz = -1.0f;
    factoryWavetables();   // built once, here, never on the audio thread
    reset();
}

void Engine::reset()
{
    for (auto& v : voices) v = Voice();
    held.clear();
    bend = bendSm = 0.0f;
    wheel = wheelSm = 0.0f;
    lastNotePlayed = -1.0f;
    oscCut.reset(); oscCutSide.reset(); drvSplit.reset();
    if (os) os->reset();
    drive.reset(); squash.reset();
    filt.reset();
    filtWasOn = driveWasOn = false;
    menvT = 1.0e9; menvVel = 0.0f;
    monoSplit.reset(); widthDelay.reset(); dcBlock.reset();
    sideSplit.reset(); sideSplit2.reset(); widthSplit.reset(); widthSplit2.reset();
    lfoCycle = -1; lfoHold = 0.0f;
    for (auto& sv : smpVoices) sv = SmpVoice();
    smpHp.reset();
    internalPpq = 0.0;
    firstBlock = true;
    notesDown = 0;
}

void Engine::setSample (std::shared_ptr<const SampleData> sd)
{
    const juce::SpinLock::ScopedLockType l (sampleLock);
    pendingSample = std::move (sd);
}

std::shared_ptr<const SampleData> Engine::getSample() const
{
    const juce::SpinLock::ScopedLockType l (sampleLock);
    return pendingSample;
}

void Engine::setUserWavetable (std::shared_ptr<const Wavetable> wt)
{
    const juce::SpinLock::ScopedLockType l (tableLock);
    pendingTable = std::move (wt);
}

std::shared_ptr<const Wavetable> Engine::getUserWavetable() const
{
    const juce::SpinLock::ScopedLockType l (tableLock);
    return pendingTable;
}

//============================================================================== SAMPLE
void Engine::startSample (int note, float vel, const EngineParams& p)
{
    if (sampleNow == nullptr || sampleNow->samples.size() < 64) return;
    // MONO: a new hit chokes the last one. POLY: the same key pressed again chokes its own last hit.
    for (auto& sv : smpVoices)
        if (sv.active && ! sv.choking && (! p.poly || sv.note == note)) sv.choking = true;
    SmpVoice* pick = nullptr;
    for (auto& sv : smpVoices) if (! sv.active) { pick = &sv; break; }
    if (pick == nullptr)
    {
        pick = &smpVoices[0];
        for (auto& sv : smpVoices) if (sv.age < pick->age) pick = &sv;
    }
    auto& sv = *pick;
    const float semis = (p.smpFollow ? (float) (note - p.smpRoot) + p.tuneSt : 0.0f) + p.smpTune;
    sv = SmpVoice();
    sv.active = true;
    sv.note = note;
    sv.rate = sampleNow->sampleRate / sr * std::pow (2.0, (double) semis / 12.0);
    sv.startPos = sv.pos = std::floor (clamp01 (p.smpStart) * (double) (sampleNow->samples.size() - 1));
    sv.gain = dbToGain (p.smpLevelDb) * (0.45f + 0.55f * vel);
    sv.age = ++smpAge;
}

void Engine::releaseSample (int note, bool all)
{
    for (auto& sv : smpVoices)
        if (sv.active && (all || sv.note == note)) sv.releasing = true;
}

float Engine::renderSample (const SampleData& s, const EngineParams& p, float bendRatio)
{
    const auto& d = s.samples;
    const double len = (double) d.size();
    const float chokeStep = 1.0f / (float) std::max (1.0, sr * 0.005);   // 5 ms
    const double edge = sr * 0.002;                                      // 2 ms in and out, so cuts never click
    float out = 0.0f;
    for (auto& sv : smpVoices)
    {
        if (! sv.active) continue;
        if (sv.pos >= len - 2.0) { sv.active = false; continue; }
        const int i = (int) sv.pos;
        const float f = (float) (sv.pos - (double) i);
        // 4-point cubic, so pitched-down samples stay smooth
        const float y0 = d[(size_t) std::max (0, i - 1)], y1 = d[(size_t) i], y2 = d[(size_t) (i + 1)], y3 = d[(size_t) std::min ((int) len - 1, i + 2)];
        const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        float y = ((c3 * f + c2) * f + c1) * f + y1;
        const double played = (sv.pos - sv.startPos) / std::max (1.0e-6, sv.rate);
        const double left = (len - 2.0 - sv.pos) / std::max (1.0e-6, sv.rate);
        y *= (float) std::min ({ 1.0, sv.startPos > 0.0 ? played / edge : 1.0, left / edge });   // a file's own attack is kept whole
        if (sv.choking) { sv.fade -= chokeStep; if (sv.fade <= 0.0f) { sv.active = false; continue; } }
        else if (sv.releasing && p.smpHold) { sv.fade *= tlRelease; if (sv.fade < 1.0e-4f) { sv.active = false; continue; } }
        out += y * sv.gain * sv.fade;
        sv.pos += sv.rate * (double) bendRatio;
    }
    if (p.smpLowCut > 0.5f)
    {
        if (std::abs (p.smpLowCut - smpHpHz) > 0.01f) { smpHpHz = p.smpLowCut; smpHp.set (sr, smpHpHz, 0.7071); }
        out = smpHp.process (out, 0).hp;
    }
    return out;
}

//============================================================================== voices
void Engine::startVoice (Voice& v, int note, float vel, bool legato, const EngineParams& p)
{
    const bool wasSounding = v.active;
    v.active = true;
    v.released = false;
    v.note = note;
    v.noteTarget = (float) note;
    v.glideFrom = v.noteNow; v.glideT = 0.0f;
    const float slideFrom = lastNotePlayed;
    lastNotePlayed = (float) note;
    if (legato)
    {
        if (p.glideMs < 0.5f) v.noteNow = (float) note;
        return;   // a slide: no new hit, no new pitch drop
    }
    v.vel = vel;
    v.noteNow = (float) note;
    if (p.glideAlways && p.glideMs >= 0.5f && slideFrom >= 0.0f)   // GLIDE ALWAYS: a new hit, sliding in from the last note
    {
        v.noteNow = slideFrom;
        v.glideFrom = slideFrom; v.glideT = 0.0f;
    }
    v.t = 0.0;
    v.stage = 0;
    v.attackFrom = wasSounding ? v.env : 0.0f;
    if (! wasSounding || v.env < 0.05f)
    {
        v.phase = v.phase2 = v.subPhase = v.modPhase = 0.0; v.env = 0.0f; v.attackFrom = 0.0f;
        for (auto& o : v.osc)
            for (int k = 0; k < kMaxUni; ++k)   // the oscillators' copies start at scattered phases, so unison never flams
            {
                o.ph[k] = k == 0 ? 0.0 : 0.5 + 0.5 * uniRng.nextBipolar();
                o.ph2[k] = o.mph[k] = 0.5 + 0.5 * uniRng.nextBipolar();
            }
    }
    v.clickPhase = 0.0;
    v.age = ++ageCounter;
}

void Engine::noteOn (int note, float vel, const EngineParams& p)
{
    if (! p.poly)
    {
        auto& v = voices[0];
        const bool legato = ! held.empty() && v.active && ! v.released;
        held.erase (std::remove (held.begin(), held.end(), note), held.end());
        held.push_back (note);
        lastStartWasHit = ! legato;
        startVoice (v, note, vel, legato, p);
        for (int i = 1; i < kMaxVoices; ++i) if (voices[(size_t) i].active) { voices[(size_t) i].stage = 2; voices[(size_t) i].released = true; }
        return;
    }
    lastStartWasHit = true;
    Voice* pick = nullptr;
    for (auto& v : voices) if (v.active && v.note == note) { pick = &v; break; }
    if (pick == nullptr) for (auto& v : voices) if (! v.active) { pick = &v; break; }
    if (pick == nullptr)
    {
        pick = &voices[0];
        for (auto& v : voices) if (v.age < pick->age) pick = &v;
    }
    startVoice (*pick, note, vel, false, p);
}

void Engine::noteOff (int note, const EngineParams& p)
{
    if (! p.poly)
    {
        held.erase (std::remove (held.begin(), held.end(), note), held.end());
        auto& v = voices[0];
        if (v.active && ! v.released && v.note == note)
        {
            if (! held.empty())
            {
                v.note = held.back(); v.noteTarget = (float) v.note; lastNotePlayed = v.noteTarget;
                v.glideFrom = v.noteNow; v.glideT = 0.0f;
                if (p.glideMs < 0.5f) v.noteNow = v.noteTarget;
            }
            else if (! p.oneShot) { v.stage = 2; v.released = true; }
        }
        return;
    }
    if (p.oneShot) return;   // ONE-SHOT: the hit plays out whatever the note length
    for (auto& v : voices)
        if (v.active && ! v.released && v.note == note) { v.stage = 2; v.released = true; }
}

void Engine::renderVoice (Voice& v, const EngineParams& p, float bendSt, const Mods& m)
{
    v.core = v.sub = v.oscMid = v.oscSide = 0.0f;
    v.coreAbs = v.subAbs = v.oscAbs[0] = v.oscAbs[1] = 0.0f;
    if (std::abs (v.noteNow - v.noteTarget) > 0.0f)
    {
        if (p.glideCurve == 0)   // SMOOTH: rushes away, eases in
        {
            v.noteNow = v.noteTarget + tlGlide * (v.noteNow - v.noteTarget);
            if (std::abs (v.noteNow - v.noteTarget) < 0.001f) v.noteNow = v.noteTarget;
        }
        else                     // LINEAR, or SWOOP: hangs on the old note, then dives
        {
            v.glideT = std::min (1.0f, v.glideT + glideStep);
            const float g = p.glideCurve == 2 ? v.glideT * v.glideT * v.glideT : v.glideT;
            v.noteNow = v.glideT >= 1.0f ? v.noteTarget : v.glideFrom + (v.noteTarget - v.glideFrom) * g;
        }
    }
    const float tau = std::max (0.0005f, p.dropMs * 0.001f / 3.0f);
    const float dropEnv = std::exp (-(float) v.t / tau);
    const float semis = v.noteNow + p.tuneSt + bendSt + m.pitch + p.dropSt * dropEnv;
    const double dt = noteHz (semis) / sr;

    // amp envelope, shared by the 808, the oscillators and the sub
    switch (v.stage)
    {
        case 0:
        {
            const float atk = std::max (0.0002f, p.attackMs * 0.001f);
            const float k = std::min (1.0f, (float) v.t / atk);
            v.env = v.attackFrom + (1.0f - v.attackFrom) * k;
            if (k >= 1.0f) v.stage = 1;
            break;
        }
        case 1:
        {
            // DECAY falls towards SUSTAIN: at 0% it rings out like a classic 808, at 100% it holds
            const float sus = clamp01 (p.sustain);
            v.env = sus + (v.env - sus) * tlDecay;
            // ONE-SHOT: once the decay has played out, it lets go by itself
            if (p.oneShot && v.t >= (double) (std::max (0.0002f, p.attackMs * 0.001f) + p.decayMs * 0.001f))
            { v.stage = 2; v.released = true; }
            break;
        }
        default:
            v.env *= tlRelease;
            break;
    }
    if (v.env < 1.0e-4f && v.stage != 0) { v.active = false; v.env = 0.0f; return; }
    const float velK = 0.45f + 0.55f * v.vel;

    // ---- 808
    if (p.coreOn && p.coreLevel > 0.0005f)
    {
        const double ph0 = v.phase;
        float osc = oscWave (p.wave, v.phase, v.phase2, v.modPhase, dt, p.shape, dropEnv);
        osc += bodyHarmonics (ph0, dt, p.body);
        float click = 0.0f;
        if (p.click > 0.001f && v.t < 0.03)
        {
            const float tt = (float) v.t;
            click = (rng.nextBipolar() * std::exp (-tt / 0.0006f) * 0.6f
                     + std::sin (kTwoPi * (float) v.clickPhase) * std::exp (-tt / 0.0035f)) * p.click * 0.7f;
            v.clickPhase += 1200.0 / sr;
        }
        v.core = (osc * 0.8f * v.env + click * std::min (1.0f, v.env * 4.0f + 0.2f)) * p.coreLevel * velK;
        v.coreAbs = std::abs (v.core);
    }
    else { v.phase += dt; if (v.phase >= 1.0) v.phase -= 1.0; }

    // ---- SUB: a clean wave under it all, locked to the 808's pitch (so it drops with it)
    if (p.subOn && p.subLevel > 0.0005f)
    {
        static const double octMul[] = { 1.0, 0.5, 0.25 };
        const float x = kTwoPi * (float) v.subPhase;
        float w = std::sin (x);
        if (p.subWave == 1) w = 1.0f - 4.0f * std::abs ((float) v.subPhase - 0.5f);
        else if (p.subWave == 2) w = std::tanh (3.0f * w) / std::tanh (3.0f);
        v.subPhase += dt * octMul[std::clamp (p.subOct, 0, 2)]; if (v.subPhase >= 1.0) v.subPhase -= 1.0;
        v.sub = w * p.subLevel * 0.8f * v.env * velK;
        v.subAbs = std::abs (v.sub);
    }

    // ---- OSC A and OSC B, with unison spread left and right
    const float spread = clamp01 (p.oscDetune + m.detune);
    for (int o = 0; o < 2; ++o)
    {
        const auto& op = p.osc[(size_t) o];
        if (! op.on || op.level <= 0.0005f) continue;
        auto& st = v.osc[o];
        const float pairSt = (o == 0 ? -1.0f : 1.0f) * spread * 0.15f;   // DETUNE pulls A down and B up, up to 15 cents each
        const double oscDt = dt * std::exp2 ((double) (op.pitchSt + pairSt) / 12.0);
        const float cents = op.detune * 50.0f * (1.0f + spread);
        const int n = std::clamp (op.uni, 1, kMaxUni);
        const float live = clamp01 ((op.type == 0 ? op.pos : op.shape) + m.pos);
        float mid = 0.0f, sd = 0.0f;
        for (int k = 0; k < n; ++k)
        {
            const double dtk = n == 1 ? oscDt : oscDt * std::exp2 ((double) (uniOff[o][k] * cents) / 1200.0);
            float y;
            if (op.type == 0 && tableNow[o] != nullptr)
            {
                y = tableNow[o]->read (st.ph[k], live, dtk, 0.0f);
                st.ph[k] += dtk; if (st.ph[k] >= 1.0) st.ph[k] -= 1.0;
            }
            else y = oscWave (classicWave (op.type), st.ph[k], st.ph2[k], st.mph[k], dtk, live, 0.0f);
            mid += y; sd += y * uniPan[o][k];
        }
        const float g = uniGain[o] * op.level * 0.6f * v.env * velK;
        v.oscMid += mid * g;
        v.oscSide += sd * g;
        v.oscAbs[o] = std::abs (mid * g);
    }
    v.t += 1.0 / sr;
}

//============================================================================== the block
void Engine::process (juce::AudioBuffer<float>& buffer, const juce::MidiBuffer& midi, const EngineParams& p, const Transport& t)
{
    const int n = buffer.getNumSamples();
    const int numCh = std::min (2, buffer.getNumChannels());
    if (numCh == 0 || n == 0) return;
    float* L = buffer.getWritePointer (0);
    float* R = numCh > 1 ? buffer.getWritePointer (1) : nullptr;

    {   // your own wavetable waiting?
        const juce::SpinLock::ScopedTryLockType l (tableLock);
        if (l.isLocked() && pendingTable != userTableNow) userTableNow = pendingTable;
    }
    {   // a new sample waiting? (the old one stops at once, so no voice reads freed memory)
        const juce::SpinLock::ScopedTryLockType l (sampleLock);
        if (l.isLocked() && pendingSample != sampleNow)
        {
            sampleNow = pendingSample;
            for (auto& sv : smpVoices) sv.active = false;
        }
    }
    const auto& fac = factoryWavetables();
    for (int o = 0; o < 2; ++o)
    {
        const int tb = p.osc[(size_t) o].table;
        tableNow[o] = tb >= kUserTable ? (userTableNow != nullptr ? userTableNow.get() : fac[0].get())
                                       : fac[(size_t) std::clamp (tb, 0, kNumFactoryTables - 1)].get();
        // unison layout: copies spread evenly across the detune, and across the speakers
        const int u = std::clamp (p.osc[(size_t) o].uni, 1, kMaxUni);
        for (int k = 0; k < kMaxUni; ++k)
        {
            const float off = u == 1 ? 0.0f : 2.0f * (float) k / (float) (u - 1) - 1.0f;
            uniOff[o][k] = off;
            uniPan[o][k] = (k & 1) ? -off : off;   // neighbours in pitch go to opposite sides
        }
        uniGain[o] = 1.0f / std::sqrt ((float) u);
    }

    // ---- tempo and song position
    const double tempo = std::clamp (t.bpm > 1.0 ? t.bpm : 120.0, 30.0, 300.0);
    const double qPerSample = tempo / (60.0 * sr);
    const bool synced = t.hasHost && t.playing;
    const double ppq0 = synced ? t.ppq : internalPpq;
    internalPpq = ppq0 + n * qPerSample;
    bpm = (float) tempo; hostSync = synced;

    // ---- block settings
    tlDecay = decayCoeff (p.decayMs, sr);
    tlRelease = decayCoeff (p.releaseMs, sr);
    tlGlide = timeToCoeff (std::max (0.5f, p.glideMs / 3.0f), sr);
    glideStep = 1.0f / (float) std::max (1.0, (double) p.glideMs * 0.001 * sr);
    driveSm.setTarget (p.drvAmt); driveMixSm.setTarget (p.drvMix);
    widthSm.setTarget (p.width); outSm.setTarget (dbToGain (p.outDb));
    if (firstBlock)
    {
        driveSm.reset (p.drvAmt); driveMixSm.reset (p.drvMix);
        widthSm.reset (p.width); outSm.reset (dbToGain (p.outDb));
        cutSm.reset (std::log2 (std::max (20.0f, p.filtHz)));
        firstBlock = false;
    }
    const double rateQ = lfoRateQuarters (p.lfoRate);
    const bool driveOn = p.drvOn;
    if (driveOn && ! driveWasOn) { os->reset(); drive.reset(); drvSplit.reset(); }
    driveWasOn = driveOn;
    const bool useDrvLow = driveOn && p.drvLow > 0.5f;
    if (useDrvLow) drvSplit.setFreq (p.drvLow);
    const int driveType = driveStageType (p.drvType);
    const float sideDriveBase = p.drvAmt;
    const bool useOscCut = p.oscLowCut > 0.5f;
    if (useOscCut) { oscCut.setFreq (p.oscLowCut); oscCutSide.setFreq (p.oscLowCut); }
    const bool filtActive = p.filtOn;
    if (filtActive && ! filtWasOn) { filt.reset(); cutSm.reset (std::log2 (std::max (20.0f, p.filtHz))); }
    filtWasOn = filtActive;
    cutSm.setTarget (std::log2 (std::max (20.0f, p.filtHz)));
    const float filtQ = 0.5f + p.filtReso * p.filtReso * 11.5f;
    const float filtD = p.filtDrive;
    const float filtG = 1.0f + 7.0f * filtD;
    const float envAtk = std::max (0.0f, p.envAttackMs) * 0.001f;
    const float envDec = std::max (0.01f, p.envDecayMs * 0.001f);
    const bool squashOn = p.squashAmt > 0.001f;
    {
        static const float sTime[] = { 0.6f, 0.4f, 0.2f };
        squash.setTime (sTime[std::clamp (p.squashStyle, 0, 2)]);
    }
    static const float sUp[] = { 0.3f, 0.55f, 0.85f }, sScale[] = { 0.7f, 1.0f, 1.0f };
    const float sqAmt = clamp01 (p.squashAmt * sScale[std::clamp (p.squashStyle, 0, 2)]);
    const float sqUp = sUp[std::clamp (p.squashStyle, 0, 2)];
    const float unity[3] = { 1.0f, 1.0f, 1.0f };
    monoSplit.setFreq (std::max (20.0f, p.monoBelow));
    sideSplit.setFreq (std::max (120.0f, p.monoBelow)); sideSplit2.setFreq (std::max (120.0f, p.monoBelow));
    widthSplit.setFreq (std::max (20.0f, p.monoBelow)); widthSplit2.setFreq (std::max (20.0f, p.monoBelow));

    // the mod matrix: the WHEEL row counts only while the wheel is up, so a preset with the wheel down sounds just as it did
    bool anyMod[kModSources] {};
    for (int s = 0; s < kModSources; ++s)
        for (int d = 0; d < kModDests; ++d) anyMod[s] = anyMod[s] || std::abs (p.mod[(size_t) s][(size_t) d]) > 1.0e-4f;

    const bool useSample = p.smpOn && sampleNow != nullptr && sampleNow->samples.size() >= 64;
    const bool sampleInChain = p.smpRoute == 1;
    float smpAcc = 0.0f, coreAcc = 0.0f, oscAcc[2] {}, subAcc = 0.0f, driveAcc = 0.0f, filtAcc = 0.0f;

    auto midiIt = midi.cbegin();
    const auto midiEnd = midi.cend();
    float pkL = 0.0f, pkR = 0.0f;
    float lastEnv = 0.0f, lastCut = p.filtHz, lastLfo = 0.0f, lastLfoPh = 0.0f, lastDrive = p.drvAmt;
    float lastPos[2] { p.osc[0].type == 0 ? p.osc[0].pos : p.osc[0].shape, p.osc[1].type == 0 ? p.osc[1].pos : p.osc[1].shape };
    float lastPitch = pitchNow.load (std::memory_order_relaxed), lastPitchDrop = pitchDropNow.load (std::memory_order_relaxed);

    for (int start = 0; start < n; start += kChunk)
    {
        const int len = std::min (kChunk, n - start);

        // ---- voices, the LFO and the mod matrix
        for (int i = 0; i < len; ++i)
        {
            const int idx = start + i;
            const double q = ppq0 + idx * qPerSample;
            for (; midiIt != midiEnd && (*midiIt).samplePosition <= idx; ++midiIt)
            {
                const auto msg = (*midiIt).getMessage();
                if (msg.isNoteOn())
                {
                    noteOn (msg.getNoteNumber(), msg.getFloatVelocity(), p);
                    if (lastStartWasHit)
                    {
                        menvT = 0.0; menvVel = msg.getFloatVelocity(); lastNoteQ = q;
                        duckT = 0.0;
                        if (useSample) startSample (msg.getNoteNumber(), msg.getFloatVelocity(), p);
                        if (capture == nullptr)
                        {
                            hitPos = (scopePos.load (std::memory_order_relaxed) + i) & (scopeSize - 1);
                            ++hitCount;
                        }
                    }
                }
                else if (msg.isNoteOff())
                {
                    noteOff (msg.getNoteNumber(), p);
                    // HOLD: in MONO the sample lets go when the last held key does, in POLY with its own key (not in ONE-SHOT)
                    if (p.oneShot) {}
                    else if (p.poly) releaseSample (msg.getNoteNumber(), false);
                    else if (held.empty()) releaseSample (0, true);
                }
                else if (msg.isPitchWheel()) bend = (float) (msg.getPitchWheelValue() - 8192) / 8192.0f;
                else if (msg.isController() && msg.getControllerNumber() == 1) wheel = (float) msg.getControllerValue() / 127.0f;
                else if (msg.isAllNotesOff() || msg.isAllSoundOff())
                {
                    held.clear();
                    for (auto& v : voices) if (v.active) { v.stage = 2; v.released = true; }
                    for (auto& sv : smpVoices) if (sv.active) sv.choking = true;
                }
            }
            bendSm += (bend - bendSm) * 0.002f;
            wheelSm += (wheel - wheelSm) * 0.002f;

            // LFO, in time with the track (or from each new note)
            const double lq = (p.lfoEachNote ? q - lastNoteQ : q) / rateQ;
            const double lph = wrap01 (lq);
            float lu;
            if (p.lfoWave == 4)   // RANDOM: one new value each cycle
            {
                const auto cyc = (long long) std::floor (lq);
                if (cyc != lfoCycle) { lfoCycle = cyc; lfoHold = 0.5f + 0.5f * lfoRng.nextBipolar(); }
                lu = lfoHold;
            }
            else lu = lfoShape (p.lfoWave, lph);
            lfoSm.setTarget (lu);
            lu = lfoSm.next();
            lastLfo = lu; lastLfoPh = (float) lph;

            const float envV = menvT < (double) envAtk ? (float) (menvT / envAtk)
                                                      : std::exp (-4.6f * (float) (menvT - envAtk) / envDec);
            menvT += 1.0 / sr;
            lastEnv = envV;

            // sources: the LFO swings both ways (except for LEVEL, where it only dips or lifts), the rest go up from 0
            const float src[kModSources] = { 2.0f * lu - 1.0f, envV, menvVel, wheelSm };
            float md[kModDests] {};
            for (int s = 0; s < kModSources; ++s)
                if (anyMod[s])
                    for (int d = 0; d < kModDests; ++d)
                        md[d] += p.mod[(size_t) s][(size_t) d] * (d == kDestLevel && s == kSrcLfo ? lu : src[s]);
            Mods m;
            m.pitch = md[kDestPitch]; m.pos = md[kDestPos]; m.detune = md[kDestDetune];
            modFilt[(size_t) i] = md[kDestFilter];
            modDrive[(size_t) i] = md[kDestDrive];
            modLevel[(size_t) i] = std::max (0.0f, 1.0f + md[kDestLevel]);

            const float bendSt = bendSm * (float) p.bendRange;
            float coreSum = 0.0f, subSum = 0.0f, oMid = 0.0f, oSide = 0.0f;
            const Voice* newest = nullptr;
            for (auto& v : voices)
                if (v.active)
                {
                    renderVoice (v, p, bendSt, m);
                    coreSum += v.core; subSum += v.sub; oMid += v.oscMid; oSide += v.oscSide;
                    coreAcc = std::max (coreAcc, v.coreAbs); subAcc = std::max (subAcc, v.subAbs);
                    oscAcc[0] = std::max (oscAcc[0], v.oscAbs[0]); oscAcc[1] = std::max (oscAcc[1], v.oscAbs[1]);
                    if (v.active && (newest == nullptr || v.age > newest->age)) newest = &v;
                }
            if (newest != nullptr)
            {
                lastPitch = newest->noteNow + p.tuneSt + bendSt + m.pitch;
                lastPitchDrop = lastPitch + p.dropSt * std::exp (-(float) newest->t / std::max (0.0005f, p.dropMs * 0.001f / 3.0f));
            }
            if (i == 0 && start == 0)
                for (int o = 0; o < 2; ++o)
                    lastPos[o] = clamp01 ((p.osc[(size_t) o].type == 0 ? p.osc[(size_t) o].pos : p.osc[(size_t) o].shape) + m.pos);
            pitchArr[(size_t) i] = lastPitchDrop;
            if (useOscCut) { oMid = oscCut.process (oMid); oSide = oscCutSide.process (oSide); }
            float smp = 0.0f;
            if (useSample)
            {
                smp = renderSample (*sampleNow, p, std::exp2 (bendSt / 12.0f));
                smpAcc = std::max (smpAcc, std::abs (smp));
            }
            chain[(size_t) i] = coreSum + oMid + (sampleInChain ? smp : 0.0f);
            pre[(size_t) i] = coreSum + oMid + subSum;
            side[(size_t) i] = oSide;
            subBuf[(size_t) i] = subSum;
            cleanBuf[(size_t) i] = sampleInChain ? 0.0f : smp;
        }

        // ---- DRIVE, oversampled 2x (LOW KEEP keeps the lows clean)
        if (driveOn)
        {
            for (int i = 0; i < len; ++i)
            {
                if (useDrvLow) { float lo, hi; drvSplit.process (chain[(size_t) i], lo, hi); low[(size_t) i] = lo; chain[(size_t) i] = hi; }
                else low[(size_t) i] = 0.0f;
            }
            float* chans[1] = { chain.data() };
            juce::dsp::AudioBlock<float> block (chans, 1, (size_t) len);
            auto up = os->processSamplesUp (block);
            float* u = up.getChannelPointer (0);
            const int upN = (int) up.getNumSamples();
            for (int j = 0; j < upN; ++j)
            {
                const float d = clampf (driveSm.next() + modDrive[(size_t) std::min (len - 1, j / 2)], 0.0f, 2.0f);
                const float mix = driveMixSm.next();
                const float x = u[j];
                const float y = drive.process (driveType, x, d, p.drvTone, 0.0f);
                u[j] = x + (y - x) * mix;
                driveAcc = std::max (driveAcc, std::abs (y - x) * mix);
                if (j == upN - 1) lastDrive = d;
            }
            os->processSamplesDown (block);
            for (int i = 0; i < len; ++i)
            {
                chain[(size_t) i] += low[(size_t) i];
                // the unison's left-right part is roughed up to match
                const float sdG = 1.0f + 3.0f * clamp01 (sideDriveBase + modDrive[(size_t) i]);
                side[(size_t) i] += (std::tanh (side[(size_t) i] * sdG) / std::sqrt (sdG) - side[(size_t) i]) * p.drvMix;
            }
        }
        else lastDrive = clamp01 (p.drvAmt + modDrive[(size_t) (len - 1)]);

        // ---- FILTER: drive into a resonant low-pass, band-pass, high-pass or notch, with key follow and the matrix on the cutoff
        if (filtActive)
        {
            const float nyq = (float) (sr * 0.45);
            for (int i = 0; i < len; ++i)
            {
                const float st = p.filtKey * (pitchArr[(size_t) i] - 36.0f) + modFilt[(size_t) i];
                const float hz = clampf (std::exp2 (cutSm.next() + st / 12.0f), 20.0f, nyq);
                filt.set (sr, hz, filtQ);
                auto run = [&] (float x, int ch)
                {
                    const float in = filtD > 0.001f ? std::tanh (x * filtG) / filtG * (1.0f + filtD) : x;
                    const auto o = filt.process (in, ch);
                    return p.filtType == 1 ? o.bp * std::sqrt (filt.k)   // band-pass: the peak rises gently with resonance
                         : p.filtType == 2 ? o.hp
                         : p.filtType == 3 ? o.lp + o.hp                 // notch
                         : o.lp;
                };
                const float x = chain[(size_t) i];
                const float y = run (x, 0);
                chain[(size_t) i] = y;
                side[(size_t) i] = run (side[(size_t) i], 1);
                filtAcc = std::max (filtAcc, std::abs (y - x));
                if (i == len - 1) lastCut = hz;
            }
        }
        else
        {
            cutSm.value = cutSm.target;
            lastCut = std::exp2 (cutSm.target + (p.filtKey * (pitchArr[(size_t) (len - 1)] - 36.0f) + modFilt[(size_t) (len - 1)]) / 12.0f);
        }

        // ---- SUB back in, SQUASH, LEVEL, the clean sample, then the master
        for (int i = 0; i < len; ++i)
        {
            float y = chain[(size_t) i] + subBuf[(size_t) i];
            if (squashOn) y = squash.process (y, sqAmt, sqUp, unity);
            float lv = modLevel[(size_t) i];
            if (p.duckOn)
            {
                // DUCK: down in 3 ms, then swells back over DUCK TIME (an eased curve, so it never pumps hard at the end)
                const double dt = duckT;
                duckT += 1.0 / sr;
                const double down = 0.003, back = std::max (0.01, (double) p.duckMs * 0.001);
                float k = dt < down ? (float) (dt / down) : (dt < down + back ? 1.0f - (float) ((dt - down) / back) : 0.0f);
                if (dt >= down) k = k * k * (3.0f - 2.0f * k);
                lv *= 1.0f - clamp01 (p.duckDepth) * k;
                duckNow = 1.0f - clamp01 (p.duckDepth) * k;
            }
            else duckNow = 1.0f;
            y *= lv;
            float sd = side[(size_t) i] * lv;
            y += cleanBuf[(size_t) i];   // SAMPLE on CLEAN: beside the chain, into the master
            if (! std::isfinite (y) || ! std::isfinite (sd)) { y = 0.0f; sd = 0.0f; reset(); }

            y = dcBlock.process (y, 0);
            float lo, hi;
            monoSplit.process (y, lo, hi);
            if (p.monoBelow < 1.0f) { lo = 0.0f; hi = y; }
            widthDelay.write (hi, 0.0f);
            widthDelay.advance();
            widthLfo += 0.31 / sr; if (widthLfo >= 1.0) widthLfo -= 1.0;
            const float dly = (float) ((0.006 + 0.0018 * std::sin (6.2831853 * widthLfo)) * sr);
            float s = widthSm.next() * 0.7f * widthDelay.read (0, dly);
            if (p.monoBelow >= 1.0f) s = widthSplit2.process (widthSplit.process (s));   // nothing under SUB MONO leaks to the sides
            s += sideSplit2.process (sideSplit.process (sd));   // the unison's spread, cut below SUB MONO (48 dB/oct)
            const float g = outSm.next();
            float l = (y + s) * g, r = (y - s) * g;
            if (p.clip == 1) { l = softClip (l); r = softClip (r); }
            else if (p.clip == 2) { l = clampf (l, -0.99f, 0.99f); r = clampf (r, -0.99f, 0.99f); }
            const int idx = start + i;
            if (R != nullptr) { L[idx] = l; R[idx] = r; }
            else L[idx] = 0.5f * (l + r);
            pkL = std::max (pkL, std::abs (l)); pkR = std::max (pkR, std::abs (r));
            if (capture != nullptr) { capture->push_back (0.5f * (l + r)); continue; }

            const int sp = scopePos.load (std::memory_order_relaxed);
            scopePost[(size_t) sp].store (0.5f * (l + r), std::memory_order_relaxed);
            scopePre[(size_t) sp].store (pre[(size_t) i], std::memory_order_relaxed);
            scopePos.store ((sp + 1) & (scopeSize - 1), std::memory_order_release);
        }
    }

    // ---- for the screen
    outPeakCh[0] = std::max (outPeakCh[0].load(), pkL);
    outPeakCh[1] = std::max (outPeakCh[1].load(), pkR);
    coreLevelNow = std::max (coreLevelNow.load(), std::min (1.0f, coreAcc));
    subLevelNow = std::max (subLevelNow.load(), std::min (1.0f, subAcc));
    for (int o = 0; o < 2; ++o) { oscLevelNow[o] = std::max (oscLevelNow[o].load(), std::min (1.0f, oscAcc[o])); posNow[o] = lastPos[o]; }
    driveLevel = std::max (driveLevel.load(), std::min (1.0f, driveAcc));
    filtLevel = std::max (filtLevel.load(), std::min (1.0f, filtAcc));
    modEnvNow = lastEnv; velNow = menvVel; cutoffNow = lastCut; drivePushNow = lastDrive;
    lfoValue = lastLfo; lfoPhase = lastLfoPh;
    wheelNow = wheelSm;
    for (int b = 0; b < 3; ++b) squashGr[b] = squashOn ? squash.grDb[b] : 0.0f;
    pitchNow = lastPitch; pitchDropNow = lastPitchDrop;
    float e = 0.0f; int down = 0;
    for (auto& v : voices)
        if (v.active)
        {
            e = std::max (e, v.env);
            if (! v.released) ++down;
        }
    envNow = e; notesDown = down;
    duckLevelNow = duckNow;
    float smpPlay = -1.0f; bool smpActive = false;
    juce::uint32 newestAge = 0;
    for (auto& sv : smpVoices)
        if (sv.active)
        {
            smpActive = true;
            if (sv.age >= newestAge && sampleNow != nullptr && ! sampleNow->samples.empty())
            { newestAge = sv.age; smpPlay = (float) (sv.pos / (double) sampleNow->samples.size()); }
        }
    sampleLevel = std::max (sampleLevel.load(), std::min (1.0f, smpAcc));
    samplePlayhead = smpPlay;
    soundingNow = smpActive || e > 0.0f;
}

//==============================================================================
std::vector<float> Engine::renderNote (const EngineParams& p, double sampleRate, double tempo, int note, double seconds,
                                       std::shared_ptr<const SampleData> sample, std::shared_ptr<const Wavetable> userTable)
{
    auto e = std::make_unique<Engine>();
    constexpr int block = 512;
    e->prepare (sampleRate, block);
    e->setSample (sample);
    e->setUserWavetable (userTable);
    EngineParams q = p;
    q.poly = false;
    tempo = std::clamp (tempo > 1.0 ? tempo : 120.0, 30.0, 300.0);
    const int total = (int) (std::clamp (seconds, 0.05, 20.0) * sampleRate);
    const int offAt = (int) (total * 0.75);
    std::vector<float> out;
    out.reserve ((size_t) total + block);
    e->capture = &out;
    juce::AudioBuffer<float> buf (2, block);
    Transport tr; tr.bpm = tempo;
    int done = 0;
    while ((int) out.size() < total)
    {
        juce::MidiBuffer midi;
        if (done == 0) midi.addEvent (juce::MidiMessage::noteOn (1, note, 1.0f), 0);
        if (offAt >= done && offAt < done + block) midi.addEvent (juce::MidiMessage::noteOff (1, note), offAt - done);
        buf.clear();
        e->process (buf, midi, q, tr);
        done += block;
    }
    out.resize ((size_t) total);
    return out;
}
} // namespace toxn
