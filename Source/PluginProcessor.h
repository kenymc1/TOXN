#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "dsp/Engine.h"
#include "ParamDefs.h"
#include "TakeRecorder.h"

juce::ValueTree wavetableTree (const toxn::Wavetable&);
std::shared_ptr<const toxn::Wavetable> wavetableFromTree (const juce::ValueTree&);

class ToxnAudioProcessor final : public juce::AudioProcessor,
                                 private juce::AudioProcessorParameter::Listener
{
public:
    ToxnAudioProcessor();
    ~ToxnAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 3.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;
    toxn::Engine& getEngine() { return engine; }

    float getPlain (const std::string& id) const { return paramMap.at (id)->load(); }
    /** Sets a parameter as one complete move (the host sees it, undo records it). */
    void setParamPlain (const juce::String& id, float plain);
    /** Marks the start and end of a drag that changes several parameters, so undo takes it as one step. */
    void beginBulkEdit();
    void endBulkEdit();

    // ---- presets
    struct PresetInfo { juce::String name, category, tag; int factoryIndex = -1; juce::File file; };
    const std::vector<PresetInfo>& getPresets() const { return presets; }
    void refreshUserPresets();
    void loadPreset (int index);
    void stepPreset (int delta);
    /** Saves the current settings as your own preset. Returns an empty string, or what went wrong. */
    juce::String saveUserPreset (const juce::String& name);
    /** VARY: a random factory preset with its tone knobs nudged. */
    void rollPreset();
    /** RANDOM: a fresh patch built from scratch inside ranges that stay musical. kind 0 is a bass (808 and oscillators),
        1 an 808. Several tries are rendered off-screen and anything near silent or just noise is thrown away. Undo takes it back. */
    void randomPatch (int kind);
    juce::String getPresetName() const { return apvts.state.getProperty ("presetName", "Init").toString(); }
    juce::String getPresetTag() const;
    int getPresetIndex() const;
    static juce::File presetFolder();

    // ---- snapshots A to D
    int getActiveSnapshot() const { return juce::jlimit (0, 3, (int) apvts.state.getProperty ("snapshot", 0)); }
    bool snapshotHasData (int i) const;
    void selectSnapshot (int i);
    void copySnapshotTo (int i);

    // ---- undo and redo
    bool canUndo() const { return ! undoStack.empty(); }
    bool canRedo() const { return ! redoStack.empty(); }
    void undo();
    void redo();

    // ---- look: colour theme and analyser style, saved with the session but never automated
    int getTheme() const { return juce::jlimit (0, 2, (int) apvts.state.getProperty ("uiTheme", 0)); }
    void setTheme (int t) { apvts.state.setProperty ("uiTheme", juce::jlimit (0, 2, t), nullptr); }
    int getAnalyzer() const { return juce::jlimit (0, 3, (int) apvts.state.getProperty ("uiAnalyzer", 0)); }
    void setAnalyzer (int a) { apvts.state.setProperty ("uiAnalyzer", juce::jlimit (0, 3, a), nullptr); }
    bool getShowKeys() const { return (bool) apvts.state.getProperty ("uiKeys", false); }
    void setShowKeys (bool b) { apvts.state.setProperty ("uiKeys", b, nullptr); }
    /** The on-screen keyboard's notes. Clicks on it are mixed into the MIDI TOXN plays, and incoming notes light it up. */
    juce::MidiKeyboardState keyboardState;
    int getSelectedModule() const { return juce::jlimit (0, (int) toxn::kNumModules - 1, (int) apvts.state.getProperty ("uiModule", (int) toxn::kCore)); }
    void setSelectedModule (int m) { apvts.state.setProperty ("uiModule", m, nullptr); }
    /** SIMPLE or FULL. A new TOXN opens in SIMPLE; a set saved before 0.5 (no view stored) opens in FULL. */
    bool isSimpleView() const { return apvts.state.getProperty ("uiView", "full").toString() == "simple"; }
    void setSimpleView (bool simple) { apvts.state.setProperty ("uiView", simple ? "simple" : "full", nullptr); }

    toxn::EngineParams readParams() const;
    /** The engine settings for any set of plain values, looked up by parameter id. The SIMPLE knobs are applied on top. */
    static toxn::EngineParams paramsFrom (const std::function<float (const std::string&)>& value);
    /** SIMPLE's macro knobs (0..1 each; LENGTH and TONE are centred at 0.5) pushing the settings they move. At 0 (or the middle)
        each one leaves the sound as set. LENGTH is only kept for sets saved before 0.6, which load with it folded away. */
    static void applySimple (toxn::EngineParams& e, float sub, float punch, float length, float drive, float tone);

    // ---- SAMPLE: your own sound as a layer
    /** Loads an audio file (WAV, AIFF, FLAC, OGG or MP3) as the SAMPLE. Returns an empty string, or what went wrong. */
    juce::String loadSampleFile (const juce::File& f);
    /** Tunes the loaded sample from its pitch (when AUTO TUNE is on). */
    /** Finds the loaded WAV's note (kept for the screen). With apply, and AUTO TUNE on, tunes it so the key you play is the note you hear. */
    void autoTuneSample (bool apply);
    void clearSample();
    std::shared_ptr<const toxn::SampleData> getSample() const { return engine.getSample(); }
    static constexpr double maxSampleSeconds = 10.0;

    // ---- the 808 picker: TOXN's own 808s, then your WAVs from the 808s folder
    struct Sound808 { juce::String name, kind; int model = -1; juce::File file; };
    /** Every 808 the picker shows: the built-in ones first, then YOURS (WAV, AIFF or FLAC files in folder808()). */
    std::vector<Sound808> list808() const;
    /** Where your own 808 one-shots go: Documents/McEastlandAudio/TOXN/808s. Made the first time it is asked for. */
    static juce::File folder808();
    /** Plays an 808 from list808(): a built-in one sets the 808 voice, a WAV of yours replaces it (tuned, through DRIVE and TONE).
        Returns an empty string, or what went wrong. */
    juce::String pick808 (const Sound808& s);
    juce::String current808() const { return apvts.state.getProperty ("sound808", "").toString(); }
    /** The pitch found in your loaded sound, as a MIDI note (36 is C1), or -1 when none was found. */
    float getSamplePitch() const { return (float) (double) apvts.state.getProperty ("smpPitch", -1.0); }
    /** AUTO TUNE on: finds the sample's pitch now and tunes it. Off: it plays at its own pitch from C1. */
    void setAutoTune (bool on);
    /** Finds the pitch of a bass one-shot (25 to 250 Hz), skipping its attack. A MIDI note number with cents, or -1. */
    static float detectPitch (const float* x, int n, double sampleRate);

    // ---- WAVETABLE: your own WAV as a table for OSC A and B (one YOURS slot, shared)
    /** Loads a WAV as YOURS and switches that oscillator (0 A, 1 B) to it. Returns an empty string, or what went wrong. */
    juce::String loadWavetableFile (const juce::File& f, int osc = 0);
    std::shared_ptr<const toxn::Wavetable> getUserWavetable() const { return engine.getUserWavetable(); }
    /** The table an oscillator plays now (a factory one, or yours), for the screen. */
    std::shared_ptr<const toxn::Wavetable> currentWavetable (int osc) const;

    // ---- MACROS: four knobs, each turning up to eight knobs you assign to it
    struct MacroTarget { std::string id; float depth = 0.0f; int slot = -1; };
    std::vector<MacroTarget> macroTargets (int macro) const;
    /** Which macro drives this knob, or -1. */
    int macroOf (const std::string& id) const;
    /** Assigns a knob to a macro (moving it off any other). Returns false when that macro is full or the knob can't be assigned. */
    bool assignMacro (int macro, const std::string& id, float depth = 0.5f);
    void unassignMacro (const std::string& id);
    /** depth is how far the macro at 100% moves the knob, as a share of the knob's full travel (-1..1). */
    void setMacroDepth (int macro, int slot, float depth);
    /** Goes up each time an assignment changes, so the screen can redraw. */
    int macroSerial() const { return macroChanges.load(); }
    juce::ValueTree macroTree() const;
    void loadMacroTree (const juce::ValueTree&);
    /** The assignments every factory preset (and a new TOXN) starts with. */
    void resetMacros();
    static bool canAssignToMacro (const std::string& id);

    // ---- DRAG OUT: what you last played, as a WAV
    toxn::TakeRecorder& getTakes() { return takes; }
    /** Writes the last take as a 24-bit WAV into the bounce folder and returns it (or an invalid File and the reason). */
    juce::File writeTake (juce::String& error);
    static juce::File bounceFolder();

    // ---- MIDI learn: right-click a control, then move a knob, fader or button on your controller
    /** The next CC that arrives drives this parameter. */
    void startMidiLearn (const std::string& id) { learnParam.store (toxn::paramIndex (id)); }
    void cancelMidiLearn() { learnParam.store (-1); }
    void forgetMidi (const std::string& id);
    /** "CC 21, channel 1", or empty when nothing drives it. */
    juce::String midiLabel (const std::string& id) const;
    /** The parameter waiting for a CC, or empty. */
    std::string learningParam() const;
    /** Goes up by one each time a CC is learned, so the screen can say so. */
    int learnCount() const { return learnSerial.load(); }
    std::string lastLearned() const;
    juce::ValueTree midiMapTree() const;
    void loadMidiMap (const juce::ValueTree&);

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    using Values = std::vector<float>;   // every parameter's plain value, in paramDefs() order
    Values captureValues() const;
    void applyValues (const Values& v, bool keepLevels);
    void applyPresetValues (const std::vector<std::pair<std::string, float>>& v);
    void pushUndo (Values before, juce::String beforeName = {});
    juce::ValueTree snapshotTree (int i, bool create);

    void parameterValueChanged (int, float) override {}
    void parameterGestureChanged (int index, bool starting) override;

    toxn::Engine engine;
    toxn::TakeRecorder takes;
    juce::AudioFormatManager formats;
    std::shared_ptr<const toxn::SampleData> sampleKeep[2];   // so a replaced sample is never freed on the audio thread
    void setSampleData (std::shared_ptr<const toxn::SampleData> sd);
    std::shared_ptr<const toxn::Wavetable> tableKeep[2];        // so a replaced wavetable is never freed on the audio thread
    void setUserWavetable (std::shared_ptr<const toxn::Wavetable> wt);
    struct MacroSlot { std::atomic<int> param { -1 }; std::atomic<float> depth { 0.0f }; };
    std::array<std::array<MacroSlot, toxn::kMacroSlots>, toxn::kNumMacros> macros;
    std::atomic<int> macroChanges { 0 };
    int randomCount = 0;
    std::unordered_map<std::string, std::atomic<float>*> paramMap;
    std::atomic<float>* p (const std::string& id) const { return paramMap.at (id); }

    std::vector<PresetInfo> presets;
    struct UndoEntry { Values values; juce::String name; };
    std::vector<UndoEntry> undoStack, redoStack;
    Values gestureStart;
    int gestureDepth = 0;
    bool applyingBulk = false;
    juce::Random random;

    void handleMidiLearn (const juce::MidiBuffer&);
    std::vector<juce::RangedAudioParameter*> rangedParams;   // in paramDefs() order
    static constexpr int numCcSlots = 16 * 128;               // channel x controller, holding a parameter index or -1
    std::array<std::atomic<int>, numCcSlots> ccMap;
    std::atomic<int> learnParam { -1 }, lastLearnedParam { -1 }, learnSerial { 0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ToxnAudioProcessor)
};
