#pragma once
#include "Widgets.h"

class ToxnAudioProcessor;

namespace toxn::ui
{
/** The bar under the display: SIMPLE and FULL, and the SOUNDS chips that open each factory bank. */
class ViewBar final : public juce::Component
{
public:
    ViewBar (ToxnAudioProcessor&, std::function<void (bool simple)> onView);
    void update();
    void resized() override;
    void paint (juce::Graphics&) override;
private:
    ToxnAudioProcessor& proc;
    std::function<void (bool)> onView;
    juce::TextButton simpleButton { "SIMPLE" }, fullButton { "FULL" };
    juce::OwnedArray<juce::TextButton> chips;
    juce::String shownCategory;
    bool shownSimple = false;
};

/** SIMPLE: the 808 SOUND row. The 808 picker (TOXN's own 808s and your WAVs, tuned), then the synth, the sub and your own layer. */
class Sound808Row final : public juce::Component, public juce::FileDragAndDropTarget
{
public:
    explicit Sound808Row (ToxnAudioProcessor&);
    void update();
    void resized() override;
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int x, int y) override;
    void step808 (int delta);
private:
    // the tiles, left to right: 808, SYNTH, SUB, YOUR OWN
    juce::Rectangle<float> tile (int i) const;
    juce::Rectangle<float> nameBox() const;
    juce::Rectangle<float> waveBox() const;
    juce::Rectangle<float> subPick() const;
    juce::Rectangle<float> ownBox() const;
    bool sampleIs808() const;
    juce::String filterKind() const;
    void open808Menu();
    void openSubMenu();
    void openOwnMenu();
    void chooseFile (bool as808);
    ToxnAudioProcessor& proc;
    PowerButton power808, powerA, powerB, powerSub, powerOwn;
    Knob levelA, levelB, levelSub, levelOwn;
    juce::TextButton prev { "<" }, next { ">" };
    juce::OwnedArray<juce::TextButton> kinds;
    juce::TextButton tuneOn { "AUTO TUNE" }, tuneOff { "OFF" };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::String kindPick;   // the LONG / PUNCHY / DIRTY / YOURS filter for < and >, or empty for all
    juce::String shown;
    std::vector<float> peaks;  // your WAV's outline for the wave box
    const void* peaksOf = nullptr;
};

/** SIMPLE: SHAPE, the eight big knobs in the order your S49's eight knobs reach them. One job each. */
class ShapeKnobs final : public juce::Component
{
public:
    explicit ShapeKnobs (ToxnAudioProcessor&);
    void update();
    void resized() override;
    void paint (juce::Graphics&) override;
    /** Which knob MIDI LEARN is waiting on (0 to 7), or -1. */
    std::function<int()> learning;
private:
    ToxnAudioProcessor& proc;
    juce::OwnedArray<Knob> knobs;
    ChoiceChips noteMode, relSync, glideMode;
    ChoiceBox flavour;
    ParamToggle duck;
    std::array<float, 8> shown {};
    int shownLearn = -2;
    float shownDuck = -1.0f;
};

/** SIMPLE: OUTPUT, what used to be MASTER made small, the out meter, and MIDI LEARN for the eight knobs. */
class OutputStrip final : public juce::Component
{
public:
    explicit OutputStrip (ToxnAudioProcessor&);
    void update();
    void resized() override;
    void paint (juce::Graphics&) override;
    int learningStep() const { return learnStep; }
private:
    void startLearning();
    void stopLearning();
    ToxnAudioProcessor& proc;
    Knob width, mono, clip, volume;
    juce::TextButton learn { "MIDI LEARN" };
    int learnStep = -1, learnSeen = 0;
    std::array<float, 2> lvl {}, pk {};
    std::array<int, 2> hold {};
    float peakDb = -60.0f;
};

/** PLAY: the eight knobs a controller lands on (the first eight parameters), with MIDI LEARN for all eight. */
class PlayRow final : public juce::Component
{
public:
    explicit PlayRow (ToxnAudioProcessor&);
    void update();
    void resized() override;
    void paint (juce::Graphics&) override;
private:
    void startLearning();
    ToxnAudioProcessor& proc;
    juce::OwnedArray<Knob> knobs;
    juce::TextButton learn { "MIDI LEARN" };
    int learnStep = -1, learnSeen = 0;
};

/** NOTE: what you are playing, how in tune it is, and the root your clip keeps coming back to. */
class NotePanel final : public juce::Component, public juce::SettableTooltipClient, private juce::MidiKeyboardState::Listener
{
public:
    explicit NotePanel (ToxnAudioProcessor&);
    ~NotePanel() override;
    void update();
    void paint (juce::Graphics&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
private:
    void handleNoteOn (juce::MidiKeyboardState*, int, int note, float) override;
    void handleNoteOff (juce::MidiKeyboardState*, int, int, float) override {}
    ToxnAudioProcessor& proc;
    std::array<std::atomic<int>, 12> counts {};
    float note = -1.0f;
    juce::String shownText;
};

/** FULL: the MOD strip beside 808 CORE. The LFO's rate and wave, and three routings you reach for most. */
class ModStrip final : public juce::Component
{
public:
    ModStrip (ToxnAudioProcessor&, std::function<void()> openMatrix);
    void update();
    void resized() override;
    void paint (juce::Graphics&) override;
private:
    ToxnAudioProcessor& proc;
    ChoiceChips rate, wave;
    Knob lfoDepth, envCut, wheelDrive;
    juce::TextButton matrix { "MATRIX" };
    float phase = 0.0f;
};
} // namespace toxn::ui
