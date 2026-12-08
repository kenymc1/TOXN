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

/** SIMPLE: the SOUND row. What plays (808, OSC A, OSC B, SUB, SAMPLE), each with its pick, level and power. */
class SoundRow final : public juce::Component, public juce::FileDragAndDropTarget
{
public:
    explicit SoundRow (ToxnAudioProcessor&);
    void update();
    void resized() override;
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int x, int y) override;
private:
    juce::Rectangle<float> cardRect (int i) const;
    juce::Rectangle<float> pickRect (int i) const;
    juce::String pickText (int i) const;
    void openMenu (int i);
    void chooseSample();
    ToxnAudioProcessor& proc;
    juce::OwnedArray<PowerButton> power;
    juce::OwnedArray<Knob> levels;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::String shown;
};

/** SIMPLE: the five big knobs, each with what it drives. */
class SimpleKnobs final : public juce::Component
{
public:
    explicit SimpleKnobs (ToxnAudioProcessor&);
    void update();
    void resized() override;
    void paint (juce::Graphics&) override;
private:
    ToxnAudioProcessor& proc;
    juce::OwnedArray<Knob> knobs;
    std::array<float, 5> shown { -1, -1, -1, -1, -1 };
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
