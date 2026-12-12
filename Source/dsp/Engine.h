#pragma once
// TOXN - the whole sound engine: MIDI -> voices (808, OSC A, OSC B, SUB) and SAMPLE -> DRIVE -> FILTER -> SQUASH -> master -> output.
// The mod matrix (LFO, MOD ENV, VELOCITY, WHEEL) is worked out per sample alongside the voices.
#include <atomic>
#include <memory>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include "Modules.h"
#include "Wavetable.h"

namespace toxn
{
/** Your own sound for the SAMPLE layer: mono, at the file's own sample rate. */
struct SampleData
{
    std::vector<float> samples;
    double sampleRate = 44100.0;
    juce::String name;            // the file's name, for the screen
    juce::String path;            // where it was loaded from (presets keep this)
};

/** One cycle of the 808's oscillator (with BODY), as the engine plays it once the pitch drop has settled. For the screen. */
void oscCycle (int wave, float shape, float body, float* out, int n);
/** One cycle of OSC A or B's classic shape (type 1..4), for the screen. */
void classicCycle (int type, float shape, float* out, int n);

class Engine
{
public:
    static constexpr int kMaxVoices = 8;
    static constexpr int kMaxUni = 7;

    void prepare (double sampleRate, int maxBlock);
    void reset();
    void process (juce::AudioBuffer<float>& buffer, const juce::MidiBuffer& midi, const EngineParams& p, const Transport& t);

    /** Swaps in your SAMPLE (message thread). The audio thread picks it up at the start of its next block. */
    void setSample (std::shared_ptr<const SampleData> sd);
    std::shared_ptr<const SampleData> getSample() const;

    /** Swaps in your own WAVETABLE, played by OSC A and B on YOURS (message thread). Picked up at the start of the next block. */
    void setUserWavetable (std::shared_ptr<const Wavetable> wt);
    std::shared_ptr<const Wavetable> getUserWavetable() const;

    /** Renders one note offline through the whole chain and returns it (mono, the left and right averaged). Message thread.
        Used by RANDOM to listen to what it rolled. */
    static std::vector<float> renderNote (const EngineParams& p, double sampleRate, double bpm, int note, double seconds,
                                          std::shared_ptr<const SampleData> sample = nullptr,
                                          std::shared_ptr<const Wavetable> userTable = nullptr);

    // ---- read by the screen
    static constexpr int scopeSize = 16384;
    std::array<std::atomic<float>, scopeSize> scopePost {}, scopePre {};
    std::atomic<int> scopePos { 0 };
    std::atomic<int> hitCount { 0 }, hitPos { 0 };   // a new note (not a slide) started at this scope position
    std::atomic<float> outPeakCh[2] {};
    std::atomic<float> lfoValue { 0.0f }, lfoPhase { 0.0f };   // the LFO right now (0..1) and where in its cycle
    std::atomic<float> coreLevelNow { 0.0f }, oscLevelNow[2] {}, subLevelNow { 0.0f };   // each source's peak since the screen last looked
    std::atomic<float> driveLevel { 0.0f }, filtLevel { 0.0f }, squashGr[3] {};
    std::atomic<float> modEnvNow { 0.0f };      // the MOD ENV right now, 0..1
    std::atomic<float> velNow { 0.0f };         // velocity of the last hit, 0..1
    std::atomic<float> wheelNow { 0.0f };       // the mod wheel, 0..1
    std::atomic<float> posNow[2] {};            // OSC A and B's table position (or shape) with modulation, 0..1
    std::atomic<float> cutoffNow { 1200.0f };   // the FILTER cutoff right now, Hz
    std::atomic<float> drivePushNow { 0.0f };   // DRIVE with its modulation, 0..1
    std::atomic<float> pitchNow { 0.0f };       // the bass's pitch right now, as a MIDI note number (no drop)
    std::atomic<float> pitchDropNow { 0.0f };   // the same with the pitch drop, as heard
    std::atomic<float> envNow { 0.0f };
    std::atomic<float> duckLevelNow { 1.0f };   // DUCK's gain right now, 0..1 (1 is no dip)
    std::atomic<int> notesDown { 0 };
    std::atomic<float> bpm { 120.0f };
    std::atomic<bool> hostSync { false };
    std::atomic<float> sampleLevel { 0.0f };     // the SAMPLE's peak since the screen last looked
    std::atomic<float> samplePlayhead { -1.0f }; // 0..1 through your sample, newest voice, -1 when silent
    std::atomic<bool> soundingNow { false };     // any voice or sample still playing at the end of the last block

    double getSampleRate() const { return sr; }

private:
    struct OscState
    {
        double ph[kMaxUni] {}, ph2[kMaxUni] {}, mph[kMaxUni] {};
    };
    struct Voice
    {
        bool active = false, released = false;
        int note = 36;
        float vel = 1.0f;
        float noteNow = 36.0f, noteTarget = 36.0f;   // glide
        float glideFrom = 36.0f, glideT = 1.0f;      // LINEAR and SWOOP glides: where the slide started, and how far along (0..1)
        double phase = 0.0, phase2 = 0.0, modPhase = 0.0, subPhase = 0.0;
        double t = 0.0;                              // seconds since the note started
        float env = 0.0f, attackFrom = 0.0f;
        int stage = 0;                               // 0 attack, 1 decay/hold, 2 release
        juce::uint32 age = 0;
        double clickPhase = 0.0;
        OscState osc[2];
        // this sample's parts
        float core = 0.0f, sub = 0.0f, oscMid = 0.0f, oscSide = 0.0f;
        float coreAbs = 0.0f, oscAbs[2] {}, subAbs = 0.0f;
    };
    struct Mods { float pitch = 0, pos = 0, detune = 0; };

    void noteOn (int note, float vel, const EngineParams& p);
    void noteOff (int note, const EngineParams& p);
    void startVoice (Voice& v, int note, float vel, bool legato, const EngineParams& p);
    void renderVoice (Voice& v, const EngineParams& p, float bendSt, const Mods& m);

    double sr = 44100.0;
    int maxBlock = 512;
    std::array<Voice, kMaxVoices> voices;
    std::vector<int> held;            // MONO: notes held, oldest first
    juce::uint32 ageCounter = 0;
    bool lastStartWasHit = false;
    float tlDecay = 0.999f, tlRelease = 0.99f, tlGlide = 0.0f;   // per-block envelope and glide coefficients
    double duckT = 1.0e9;             // DUCK: seconds since the last hit
    float duckNow = 1.0f;
    float bend = 0.0f, bendSm = 0.0f;
    float wheel = 0.0f, wheelSm = 0.0f;   // MOD WHEEL (CC 1), 0..1
    float lastNotePlayed = -1.0f;         // GLIDE ALWAYS: where the next note slides from
    float glideStep = 1.0f;               // LINEAR and SWOOP glides: progress per sample
    FastRandom rng;
    FastRandom uniRng { 0x9e3779b9u }, lfoRng { 0x6a09e667u };
    const Wavetable* tableNow[2] { nullptr, nullptr };   // OSC A and B's wavetables this block
    float uniOff[2][kMaxUni] {}, uniPan[2][kMaxUni] {};   // per block: each copy's detune (in units of the spread) and pan
    float uniGain[2] { 1.0f, 1.0f };

    HighPass4 oscCut;                 // OSC LOW CUT, on the oscillators' middle
    HighPass4 oscCutSide;
    Splitter drvSplit;                // DRIVE LOW KEEP
    std::unique_ptr<juce::dsp::Oversampling<float>> os;
    GritStage drive;
    Smoother driveSm, driveMixSm;
    bool driveWasOn = false;
    Svf filt;                         // FILTER: ch 0 the middle, ch 1 the unison's left-right part
    Smoother cutSm;                   // FILTER cutoff, as log2 Hz
    bool filtWasOn = false;
    Squash squash;
    Smoother lfoSm;
    long long lfoCycle = -1; float lfoHold = 0.0f;   // RANDOM: one new value per cycle
    double internalPpq = 0.0, lastNoteQ = 0.0;
    double menvT = 1.0e9;             // seconds since the last hit, for the MOD ENV
    float menvVel = 0.0f;             // velocity of the last hit
    HighPass4 sideSplit, sideSplit2;  // the unison's left-right part, cut below SUB MONO
    HighPass4 widthSplit, widthSplit2; // WIDTH's delayed copy, cut below SUB MONO the same way
    Splitter monoSplit;
    DelayLine widthDelay;
    double widthLfo = 0.0;
    Smoother widthSm, outSm;
    OnePoleHP dcBlock;
    bool firstBlock = true;

    // SAMPLE voices: started by each hit, separate from the bass's voices so a one-shot can outlast its note
    struct SmpVoice
    {
        bool active = false, releasing = false, choking = false;
        int note = 36;
        double pos = 0.0, rate = 1.0, startPos = 0.0;
        float gain = 1.0f, fade = 1.0f;
        juce::uint32 age = 0;
    };
    static constexpr int kSmpVoices = 6;
    std::array<SmpVoice, kSmpVoices> smpVoices;
    juce::uint32 smpAge = 0;
    float smpHpHz = -1.0f;
    Svf smpHp;
    void startSample (int note, float vel, const EngineParams& p);
    void releaseSample (int note, bool all);
    float renderSample (const SampleData& s, const EngineParams& p, float bendRatio);
    mutable juce::SpinLock sampleLock;
    std::shared_ptr<const SampleData> pendingSample, sampleNow;
    mutable juce::SpinLock tableLock;
    std::shared_ptr<const Wavetable> pendingTable, userTableNow;

    // block buffers
    std::vector<float> chain, side, pre, low, subBuf, cleanBuf, pitchArr, modFilt, modDrive, modLevel;

    // offline render tap (left and right averaged, after the master)
    std::vector<float>* capture = nullptr;
};
} // namespace toxn
