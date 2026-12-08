#pragma once
#include "Widgets.h"

class ToxnAudioProcessor;

namespace toxn::ui
{
/** A panel that lays out and paints in board coordinates, so its numbers match the mock-up.
    shiftY moves the whole panel down the board: a panel drawn for the old 700-high board keeps its numbers
    and sits shiftY lower in the 855-high one. */
class BoardPanel : public juce::Component
{
public:
    void paint (juce::Graphics& g) override;
    /** Places a child at board coordinates. */
    void put (juce::Component& c, float x, float y, float w, float h);
    /** Places a knob whose dial (radius r) has its title starting at y. */
    void putKnob (class Knob& k, float cx, float titleY, float r, float width = 0.0f);
    float shiftY = 0.0f;
protected:
    virtual void paintBoard (juce::Graphics&) = 0;
    /** The panel's own rectangle in the (unshifted) coordinates it paints in. */
    juce::Rectangle<float> box() const { return getBounds().toFloat().translated (0.0f, -shiftY); }
};

/** Wraps text into a column starting at (x, y). */
void para (juce::Graphics&, const juce::String& t, float x, float y, float w, float size, juce::Colour c, W weight = W::medium, float leading = 1.25f);

//==============================================================================
/** FULL view: the eight tiles 808 > OSC A > OSC B > SUB > SAMPLE > DRIVE > FILTER > MOD. Click one to open it below. */
class ChainTiles final : public BoardPanel, public juce::TooltipClient
{
public:
    ChainTiles (ToxnAudioProcessor&, std::function<void (int)> onSelect);
    void update();
    void setSelected (int m) { selected = m; repaint(); }
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
    juce::String getTooltip() override;
private:
    void paintBoard (juce::Graphics&) override;
    juce::Rectangle<float> tile (int i) const;
    int hit (juce::Point<float> boardPos) const;
    juce::String subtitle (int m) const;
    bool isOn (int m) const;
    bool isLit (int m) const;   // the selected tile, and both oscillators while OSCS is open

    ToxnAudioProcessor& proc;
    std::function<void (int)> onSelect;
    int selected = 0, hover = -1;
    std::array<std::unique_ptr<PowerButton>, kNumModules> power;
    std::array<std::array<float, 48>, kNumModules> history {};
    int histPos = 0;
    std::array<float, kNumModules> level {};
};

//==============================================================================
/** The editor under the tiles for the module picked above. */
class ModuleEditor : public BoardPanel
{
public:
    ModuleEditor (ToxnAudioProcessor& p, int m) : proc (p), module (m) {}
    virtual void update() {}
    /** Called 30 times a second: repaints the graphs when any setting or the live sound they draw has moved, then runs update(). */
    void tick();
protected:
    /** The live values this editor's graphs draw, so they move with the sound. */
    virtual float liveSignature() const { return 0.0f; }
    void paintBoard (juce::Graphics&) override;
    virtual void paintBody (juce::Graphics&) {}
    /** Paints a sub card with a numbered badge and a title. */
    void card (juce::Graphics&, juce::Rectangle<float> r, const juce::String& badge, const juce::String& title, bool on = true);
    virtual bool moduleOn() const;
    virtual juce::String heading() const;
    ToxnAudioProcessor& proc;
    const int module;
    juce::String blurb;
private:
    double lastSig = -1.0;
};

/** The editor for a module. OSC A and OSC B share one: OSCS, with both side by side. */
std::unique_ptr<ModuleEditor> makeModuleEditor (ToxnAudioProcessor&, int module);

//==============================================================================
/** MACROS: four knobs, each turning up to eight others at once. Right-click any knob to put it on one. */
class MacroPanel final : public BoardPanel
{
public:
    explicit MacroPanel (ToxnAudioProcessor&);
    void update();
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
private:
    void paintBoard (juce::Graphics&) override;
    static float cardW4();
    static float cardX4 (int k);
    static float rowY (int r);
    juce::Rectangle<float> depthBar (int k, int r) const;
    juce::Rectangle<float> removeBox (int k, int r) const;
    ToxnAudioProcessor& proc;
    juce::OwnedArray<Knob> knobs;
    struct Row { std::string id; float depth = 0.0f; int slot = -1; };
    std::array<std::vector<Row>, 4> rows;
    std::array<float, 4> shownVal {};
    int seenSerial = -1;
    int dragMacro = -1, dragRow = -1;
    float dragStart = 0.0f;
};

//==============================================================================
/** MASTER: SQUASH with its style, SUB MONO, WIDTH, CLIP and the output meters. Laid out from its own top left,
    so the tall one (SIMPLE) and the short one (FULL) share it. */
class MasterPanel final : public juce::Component
{
public:
    MasterPanel (ToxnAudioProcessor&, bool tall);
    void update();
    void resized() override;
    void paint (juce::Graphics&) override;
private:
    ToxnAudioProcessor& proc;
    const bool tall;
    Knob squash, mono, width, clip;
    ChoiceChips style;
    std::array<float, 2> lvl {}, pk {};
    std::array<int, 2> hold {};
    float shownSquash = -1.0f;
};

/** 808 CORE (FULL view): the 808's wave and the controls you reach for most. */
class CorePanel final : public BoardPanel
{
public:
    explicit CorePanel (ToxnAudioProcessor&);
    void resized() override;
private:
    void paintBoard (juce::Graphics&) override;
    ToxnAudioProcessor& proc;
    ChoiceChips wave;
    Knob decay, drop, time, click, level, body;
};
} // namespace toxn::ui
