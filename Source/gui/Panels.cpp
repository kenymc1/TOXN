#include "Panels.h"
#include "PluginProcessor.h"
#include "dsp/Modules.h"

namespace toxn::ui
{
namespace
{
juce::Colour rgb (int r, int g, int b, float a = 1.0f) { return juce::Colour ((juce::uint8) r, (juce::uint8) g, (juce::uint8) b, a); }
const juce::Colour editorFill = rgb (22, 22, 27), cardFill = rgb (27, 27, 33), cardEdge = rgb (44, 44, 54);

/** What a DRIVE type does to a wave going from -1 to 1, for the little curve (types as in driveTypes()). */
float transfer (int type, float u, float drive)
{
    const float x = u * (1.0f + drive * 5.0f);
    switch (type)
    {
        case 0: return std::tanh (x);
        case 1: return juce::jlimit (-1.0f, 1.0f, x);
        case 2: return std::sin (x * 1.4f);
        case 3: { const float q = 2.0f + (1.0f - drive) * 10.0f; return std::round (juce::jlimit (-1.0f, 1.0f, u) * q) / q; }
        case 4: return x > 0.0f ? std::tanh (x) : std::tanh (x * 0.35f) * 0.6f;
        case 5: return (x > 0.0f ? 1.0f : -1.0f) * (1.0f - std::exp (-std::abs (x) * 2.5f));
        case 6: { const float v = x * 0.8f; return v / std::sqrt (1.0f + v * v); }
        default: return u;
    }
}

} // namespace

void para (juce::Graphics& g, const juce::String& t, float x, float y, float w, float size, juce::Colour c, W weight, float leading)
{
    const auto f = LnF::inter (weight, size);
    juce::GlyphArrangement ga;
    ga.addJustifiedText (f, t, x, y + f.getAscent(), w, juce::Justification::left, size * (leading - 1.0f) + 1.0f);
    g.setColour (c);
    ga.draw (g);
}

//==============================================================================
void BoardPanel::paint (juce::Graphics& g)
{
    g.addTransform (juce::AffineTransform::translation ((float) -getX(), (float) -getY() + shiftY));
    paintBoard (g);
}

void BoardPanel::put (juce::Component& c, float x, float y, float w, float h)
{
    if (c.getParentComponent() != this) addAndMakeVisible (c);
    c.setBounds (juce::Rectangle<float> (x - (float) getX(), y + shiftY - (float) getY(), w, h).toNearestInt());
}

void BoardPanel::putKnob (Knob& k, float cx, float titleY, float r, float width)
{
    const float d = 2.0f * r + 2.0f;
    const float w = std::max (width, d);
    const float th = k.showTitle ? (float) k.titleH : 0.0f, vh = k.showValue ? (float) k.valueH : 0.0f;
    put (k, cx - w * 0.5f, titleY, w, th + d + vh);
}

//==============================================================================
ChainTiles::ChainTiles (ToxnAudioProcessor& p, std::function<void (int)> cb) : proc (p), onSelect (std::move (cb))
{
    for (int m = 0; m < kNumModules; ++m)
        if (*moduleOnId (m) != 0) power[(size_t) m] = std::make_unique<PowerButton> (p.apvts, moduleOnId (m));
    selected = p.getSelectedModule();
}

juce::Rectangle<float> ChainTiles::tile (int i) const
{
    const float gap = 10.0f, tw = (968.0f - (float) (kNumModules - 1) * gap) / (float) kNumModules;
    return { 16.0f + (float) displaySlot (i) * (tw + gap), 240.0f, tw, 58.0f };
}

int ChainTiles::hit (juce::Point<float> pos) const
{
    pos.y -= shiftY;
    for (int i = 0; i < kNumModules; ++i) if (tile (i).contains (pos)) return i;
    return -1;
}

bool ChainTiles::isOn (int m) const
{
    const char* id = moduleOnId (m);
    if (*id != 0) return proc.getPlain (id) > 0.5f;
    // MOD is on when anything is routed
    for (int s = 0; s < kModSources; ++s)
        for (int d = 0; d < kModDests; ++d)
            if (std::abs (proc.getPlain (modId (s, d))) > 0.01f) return true;
    return false;
}

bool ChainTiles::isLit (int m) const
{
    const bool oscs = selected == kOscA || selected == kOscB;
    return m == selected || (oscs && (m == kOscA || m == kOscB));
}

void ChainTiles::mouseUp (const juce::MouseEvent& e)
{
    const int h = hit (e.position + getPosition().toFloat());
    if (h >= 0 && e.mouseWasClicked() && onSelect) onSelect (h);
}

void ChainTiles::mouseMove (const juce::MouseEvent& e)
{
    const int h = hit (e.position + getPosition().toFloat());
    setMouseCursor (h >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    if (h != hover) { hover = h; repaint(); }
}

juce::String ChainTiles::getTooltip()
{
    static const char* tips[] = {
        "808: the classic 808 voice, with its pitch drop and click. Click to open it, use the power button to switch it on or off.",
        "OSC A: a synth oscillator, wavetable or classic shape, that plays with the 808. Click to open both oscillators.",
        "OSC B: the second oscillator. Detune it against A for reese and synth basses. Click to open both oscillators.",
        "SUB: a clean sine (or triangle) under everything, kept out of the drive and the filter.",
        "SAMPLE: your own sound, played with each note beside the 808, clean or through the drive. Click to open it and load a file.",
        "DRIVE: one distortion for the whole bass, from warm tube to broken fuzz. LOW KEEP keeps the sub clean under it.",
        "FILTER: a resonant drive filter: low-pass, band-pass, high-pass or notch.",
        "MOD: an LFO in time with your track, an envelope, velocity and your mod wheel, routed in one matrix." };
    return hover >= 0 ? tips[hover] : juce::String ("The sound, left to right. Click a tile to open it below.");
}

namespace
{
juce::String hzText (float hz) { return hz >= 1000.0f ? juce::String (hz / 1000.0f, 1) + " kHz" : juce::String (juce::roundToInt (hz)) + " Hz"; }
juce::String titleCase (const juce::String& s) { return s.substring (0, 1).toUpperCase() + s.substring (1).toLowerCase(); }
}

juce::String ChainTiles::subtitle (int m) const
{
    switch (m)
    {
        case kCore:
        {
            static const char* w[] = { "Sine", "Triangle", "Square", "Saw", "FM" };
            return w[juce::jlimit (0, 4, (int) proc.getPlain ("osc_wave"))];
        }
        case kOscA: case kOscB:
        {
            const int o = m == kOscA ? 0 : 1;
            const int type = (int) proc.getPlain (oscId (o, "type"));
            juce::String s;
            if (type == 0)
            {
                const int tb = (int) proc.getPlain (oscId (o, "table"));
                auto u = proc.getEngine().getUserWavetable();
                s = "Table: " + (tb == kUserTable && u != nullptr ? u->name : juce::String (def (oscId (o, "table")).choices[(size_t) tb]));
            }
            else s = def (oscId (o, "type")).choices[(size_t) type];
            const int oct = (int) proc.getPlain (oscId (o, "oct")), semi = (int) proc.getPlain (oscId (o, "semi"));
            const float fine = proc.getPlain (oscId (o, "fine"));
            if (oct != 0) s << "  " << (oct > 0 ? "+" : "") << oct << " oct";
            if (semi != 0) s << "  " << (semi > 0 ? "+" : "") << semi << " st";
            if (std::abs (fine) >= 0.5f) s << "  " << (fine > 0 ? "+" : "") << juce::roundToInt (fine) << " ct";
            const int uni = (int) proc.getPlain (oscId (o, "uni"));
            if (uni > 1) s << "  x" << uni;
            return s;
        }
        case kSub:
        {
            static const char* w[] = { "Sine", "Triangle", "Round Sq" };
            static const char* o[] = { "", " -1 oct", " -2 oct" };
            return juce::String (w[juce::jlimit (0, 2, (int) proc.getPlain ("sub_wave"))]) + o[juce::jlimit (0, 2, (int) proc.getPlain ("sub_oct"))];
        }
        case kSample:
        {
            auto sd = proc.getSample();
            if (sd == nullptr || sd->samples.empty()) return "No sound loaded";
            return sd->name;
        }
        case kDrive:
            return juce::String (driveTypes()[(size_t) juce::jlimit (0, (int) driveTypes().size() - 1, (int) proc.getPlain ("drv_type"))])
                   + " " + juce::String (juce::roundToInt (proc.getPlain ("drv_amt"))) + "%";
        case kFilter:
        {
            static const char* ft[] = { "Low-pass ", "Band-pass ", "High-pass ", "Notch " };
            return juce::String (ft[juce::jlimit (0, 3, (int) proc.getPlain ("filt_type"))]) + hzText (proc.getPlain ("filt_cutoff"));
        }
        case kMod:
        {
            static const char* dn[] = { "pitch", "position", "cutoff", "drive", "detune", "level" };
            int best = -1; float bestAmt = 0.0f;
            for (int d = 0; d < kModDests; ++d)
            {
                const auto* df = findDef (modId (kSrcLfo, d));
                const float a = df != nullptr ? std::abs (proc.getPlain (modId (kSrcLfo, d))) / df->max : 0.0f;
                if (a > bestAmt + 1.0e-4f) { bestAmt = a; best = d; }
            }
            if (best < 0) return isOn (kMod) ? juce::String ("Env, vel, wheel") : juce::String ("Nothing routed");
            return "LFO " + juce::String (lfoRates()[(size_t) juce::jlimit (0, 5, (int) proc.getPlain ("lfo_rate"))]) + " > " + dn[best];
        }
        default: return {};
    }
}

void ChainTiles::update()
{
    auto& e = proc.getEngine();
    const float env = e.envNow.load();
    std::array<float, kNumModules> now {};
    now[kCore] = e.coreLevelNow.exchange (0.0f);
    now[kOscA] = e.oscLevelNow[0].exchange (0.0f);
    now[kOscB] = e.oscLevelNow[1].exchange (0.0f);
    now[kSub] = e.subLevelNow.exchange (0.0f);
    now[kSample] = e.sampleLevel.exchange (0.0f);
    now[kDrive] = e.driveLevel.exchange (0.0f);
    now[kFilter] = e.filtLevel.exchange (0.0f);
    now[kMod] = env > 0.01f ? e.lfoValue.load() : 0.0f;
    for (int m = 0; m < kNumModules; ++m)
    {
        const float v = isOn (m) ? juce::jlimit (0.0f, 1.0f, now[(size_t) m]) : 0.0f;
        auto& l = level[(size_t) m];
        l = v > l ? v : std::max (v, l - 0.04f);
        history[(size_t) m][(size_t) histPos] = l;
    }
    histPos = (histPos + 1) % 48;
    repaint();
}

void ChainTiles::resized()
{
    for (int m = 0; m < kNumModules; ++m)
        if (power[(size_t) m] != nullptr)
        {
            const auto t = tile (m);
            put (*power[(size_t) m], t.getRight() - 25.0f, t.getY() + 5.0f, 20.0f, 20.0f);
        }
}

void ChainTiles::paintBoard (juce::Graphics& g)
{
    const auto& t = themeOf (*this);
    for (int i = 0; i < kNumModules; ++i)
    {
        const auto r = tile (i);
        const bool on = isOn (i), sel = isLit (i);
        if (sel)
        {
            drawGlow (g, r, t.acc, 6.0f, 8.0f, 1.2f);
            drawPanel (g, r, col::panel.interpolatedWith (t.deep, 0.55f), t.acc, 6.0f);
            g.setColour (t.acc); g.drawRoundedRectangle (r.reduced (0.8f), 6.0f, 1.6f);
        }
        else drawPanel (g, r, i == hover ? col::panel2 : col::panel, col::edge, 6.0f);

        // the module's recent activity, as a small line on the right
        juce::Path p;
        const float x0 = r.getX() + r.getWidth() * 0.45f, x1 = r.getRight() - 8.0f;
        for (int k = 0; k < 48; ++k)
        {
            const float v = history[(size_t) i][(size_t) ((histPos + k) % 48)];
            const float x = x0 + (x1 - x0) * (float) k / 47.0f, y = r.getBottom() - 12.0f - 18.0f * v;
            if (k == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        g.setColour (t.acc.withAlpha (on ? (sel ? 0.65f : 0.35f) : 0.12f));
        g.strokePath (p, juce::PathStrokeType (1.1f));

        text (g, r.getX() + 10.0f, r.getY() + 8.0f, moduleTitle (i), on && sel ? t.acc : (on ? col::text : rgb (120, 120, 132)), 12.0f, W::extraBold, -1, 0.4f);
        g.setColour (on ? col::label : rgb (100, 100, 112));
        g.setFont (LnF::inter (W::medium, 8.0f));
        g.drawText (subtitle (i), juce::Rectangle<float> (r.getX() + 10.0f, r.getY() + 25.0f, r.getWidth() - 16.0f, 12.0f),
                    juce::Justification::centredLeft, true);   // long names end in "..." inside the tile
        if (power[(size_t) i] == nullptr && on)
        {
            g.setColour (t.acc);
            g.fillEllipse (r.getRight() - 18.0f, r.getY() + 11.0f, 6.0f, 6.0f);
        }
        if (on)
        {
            const float lv = std::max (0.06f, level[(size_t) i]);
            g.setColour (sel ? t.acc : t.dim (0.4f));
            g.fillRoundedRectangle (r.getX() + 10.0f, r.getBottom() - 9.0f, (r.getWidth() - 20.0f) * lv, 3.0f, 1.0f);
        }
        if (displaySlot (i) < kNumModules - 1)
        {
            juce::Path a;
            const float ax = r.getRight() + 5.0f, ay = r.getCentreY();
            a.addTriangle (ax - 2.6f, ay - 3.2f, ax - 2.6f, ay + 3.2f, ax + 3.0f, ay);
            g.setColour (rgb (110, 110, 122)); g.fillPath (a);
        }
    }
}

//==============================================================================
bool ModuleEditor::moduleOn() const
{
    const char* id = moduleOnId (module);
    return *id == 0 ? true : proc.getPlain (id) > 0.5f;
}

juce::String ModuleEditor::heading() const { return moduleTitle (module); }

void ModuleEditor::paintBoard (juce::Graphics& g)
{
    const auto& t = themeOf (*this);
    drawPanel (g, box(), editorFill, col::edge, 6.0f);
    const bool on = moduleOn();
    text (g, 30.0f, 314.0f, heading(), on ? t.acc : col::muted, 20.0f, W::displayBlack, -1, 0.5f);
    if (! on) text (g, 140.0f, 322.0f, "OFF", col::muted, 7.5f, W::bold, 1, 1.2f);
    para (g, blurb, 30.0f, 342.0f, 112.0f, 8.8f, col::label);
    paintBody (g);
}

void ModuleEditor::tick()
{
    double sig = (double) liveSignature() * 7919.0;
    int i = 0;
    for (auto* prm : proc.getParameters())
        sig += (double) prm->getValue() * (double) (1 + (++i % 97)) * 1.000003;
    if (std::abs (sig - lastSig) > 1.0e-6) { lastSig = sig; repaint(); }
    update();
}

void ModuleEditor::card (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& badge, const juce::String& title, bool on)
{
    const auto& t = themeOf (*this);
    drawPanel (g, r, cardFill, cardEdge, 6.0f);
    const juce::Rectangle<float> b (r.getX() + 8.0f, r.getY() + 8.0f, 18.0f, 18.0f);
    g.setColour (on ? t.deep.interpolatedWith (t.acc, 0.25f) : rgb (40, 40, 48));
    g.fillRoundedRectangle (b, 4.0f);
    text (g, b.getCentreX(), b.getY() + 2.5f, badge, on ? t.hi : col::muted, 9.5f, W::extraBold, 0);
    text (g, r.getX() + 32.0f, r.getY() + 9.0f, title, on ? col::text : col::muted, 12.0f, W::extraBold, -1, 0.3f);
}

namespace
{
constexpr float cardY = 314.0f, cardH = 196.0f;
float cardW() { return (690.0f - 152.0f - 2.0f * 10.0f) / 3.0f; }
float cardX (int i) { return 152.0f + (float) i * (cardW() + 10.0f); }
juce::Rectangle<float> cardRect (int i) { return { cardX (i), cardY, cardW(), cardH }; }
float smallX (int i, int j) { return cardX (i) + 26.0f + (float) j * (cardW() - 52.0f) * 0.5f; }

struct BigKnob : Knob
{
    BigKnob (APVTS& s, const std::string& pid, juce::String t = {}) : Knob (s, pid, t) { titleSize = 8.0f; valueSize = 11.0f; brightValue = true; titleH = 14; valueH = 18; }
};
struct SmallKnob : Knob
{
    SmallKnob (APVTS& s, const std::string& pid, juce::String t = {}) : Knob (s, pid, t)
    { titleSize = 7.0f; valueSize = 8.0f; titleColour = col::muted; noGlow(); titleH = 12; valueH = 14; }
};

/** A labelled card's small graph box. */
juce::Rectangle<float> graphBox (int i) { return { cardX (i) + cardW() - 70.0f, 380.0f, 58.0f, 56.0f }; }
void graphFrame (juce::Graphics& g, juce::Rectangle<float> r)
{
    drawPanel (g, r, col::well, rgb (36, 36, 44), 3.0f);
    g.setColour (rgb (32, 32, 40));
    g.fillRect (r.getX(), r.getCentreY(), r.getWidth(), 1.0f);
    g.fillRect (r.getCentreX(), r.getY(), 1.0f, r.getHeight());
}
} // namespace

//============================================================================== 808
class CoreEditor final : public ModuleEditor
{
public:
    explicit CoreEditor (ToxnAudioProcessor& p)
        : ModuleEditor (p, kCore), wave (p.apvts, "osc_wave"), lengthMode (p.apvts, "note_mode", { "HOLD", "ONE-SHOT" }),
          shape (p.apvts, "osc_shape"), decay (p.apvts, "amp_decay"), drop (p.apvts, "drop_amt"),
          tune (p.apvts, "osc_tune"), fine (p.apvts, "osc_fine"), attack (p.apvts, "amp_attack"), release (p.apvts, "amp_release"),
          sustain (p.apvts, "amp_sustain", "SUSTAIN"),
          time (p.apvts, "drop_time", "TIME"), click (p.apvts, "click"), sub (p.apvts, "core_level", "LEVEL"), body (p.apvts, "body", "BODY"),
          glideMode (p.apvts, "glide_mode", { "OVERLAP", "ALWAYS" }), glideCurve (p.apvts, "glide_curve")
    {
        blurb = "The 808 voice: its tone, how long it rings and how hard it punches. DECAY and RELEASE shape the oscillators too.";
        for (auto* c : { &lengthMode, &glideMode }) { c->setFontSize (7.5f); c->gap = 3; }
        glideMode.setFontSize (6.8f);
        glideCurve.setTooltip (def ("glide_curve").tip);
        for (auto* b : glideMode.buttons) b->setTooltip (def ("glide_mode").tip);
    }
    void resized() override
    {
        put (wave, cardX (0) + 8.0f, 348.0f, cardW() - 16.0f, 18.0f);
        put (lengthMode, cardX (1) + 8.0f, 348.0f, cardW() - 16.0f, 18.0f);
        putKnob (shape, cardX (0) + 44.0f, 371.0f, 23.0f, 70.0f);
        putKnob (decay, cardX (1) + 44.0f, 371.0f, 23.0f, 70.0f);
        putKnob (drop, cardX (2) + 44.0f, 371.0f, 23.0f, 70.0f);
        putKnob (tune, smallX (0, 0), 457.0f, 10.0f, 50.0f);
        putKnob (fine, smallX (0, 1), 457.0f, 10.0f, 50.0f);
        putKnob (body, smallX (0, 2), 457.0f, 10.0f, 50.0f);
        put (glideMode, 30.0f, 452.0f, 110.0f, 16.0f);
        put (glideCurve, 30.0f, 474.0f, 110.0f, 16.0f);
        putKnob (attack, smallX (1, 0), 457.0f, 10.0f, 50.0f);
        putKnob (release, smallX (1, 1), 457.0f, 10.0f, 50.0f);
        putKnob (sustain, smallX (1, 2), 457.0f, 10.0f, 50.0f);
        putKnob (time, smallX (2, 0), 457.0f, 10.0f, 50.0f);
        putKnob (click, smallX (2, 1), 457.0f, 10.0f, 50.0f);
        putKnob (sub, smallX (2, 2), 457.0f, 10.0f, 50.0f);
    }
private:
    void paintBody (juce::Graphics& g) override
    {
        card (g, cardRect (0), "1", "TONE");
        card (g, cardRect (1), "2", "LENGTH");
        card (g, cardRect (2), "3", "PUNCH");
        const auto& t = themeOf (*this);
        text (g, 30.0f, 441.0f, "GLIDE", col::muted, 7.5f, W::bold, -1, 0.8f);
        // the wave, drawn: the engine's own oscillator with BODY, at its SHAPE
        {
            const auto r = graphBox (0); graphFrame (g, r);
            const int w = (int) proc.getPlain ("osc_wave");
            const float sh = juce::jlimit (0.0f, 1.0f, proc.getPlain ("osc_shape") / 100.0f);
            std::array<float, 96> cyc {};
            oscCycle (w, sh, proc.getPlain ("body") / 100.0f, cyc.data(), (int) cyc.size());
            float pk = 1.0f;
            for (float v : cyc) pk = std::max (pk, std::abs (v));
            juce::Path p;
            for (int i = 0; i < (int) cyc.size(); ++i)
            {
                const float ph = (float) i / (float) (cyc.size() - 1);
                const float v = cyc[(size_t) i] / pk;
                const float x = r.getX() + 3.0f + (r.getWidth() - 6.0f) * ph, y = r.getCentreY() - v * (r.getHeight() - 10.0f) * 0.5f;
                if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
            }
            strokeGlow (g, p, t.hi, 1.1f, 0.7f);
        }
        // the envelope, drawn: ATTACK, then DECAY (or HOLD), then RELEASE
        {
            const auto r = graphBox (1); graphFrame (g, r);
            const float sus = proc.getPlain ("amp_sustain") / 100.0f;
            const bool one = proc.getPlain ("note_mode") > 0.5f;
            const float dec = proc.getPlain ("amp_decay") / 1000.0f;
            const float atk = proc.getPlain ("amp_attack") / 1000.0f, rel = proc.getPlain ("amp_release") / 1000.0f;
            const float off = one ? atk + dec : 2.2f;   // where the note lets go (ONE-SHOT: after its decay)
            juce::Path p;
            for (int i = 0; i <= 56; ++i)
            {
                const float tt = 3.0f * (float) i / 56.0f;
                const float a = atk > 0.0005f ? std::min (1.0f, tt / atk) : 1.0f;
                auto held = [&] (float x) { return sus + (1.0f - sus) * std::exp (-x * 6.9f / std::max (0.05f, dec)); };
                const float v = a * (tt < off ? held (tt) : held (off) * std::exp (-(tt - off) * 6.9f / std::max (0.005f, rel)));
                const float x = r.getX() + 3.0f + (r.getWidth() - 6.0f) * (float) i / 56.0f, y = r.getBottom() - 4.0f - v * (r.getHeight() - 8.0f);
                if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
            }
            strokeGlow (g, p, t.hi, 1.1f, 0.7f);
        }
        // the pitch drop, drawn
        {
            const auto r = graphBox (2); graphFrame (g, r);
            const float tau = std::max (0.0005f, proc.getPlain ("drop_time") * 0.001f / 3.0f);
            const float amt = proc.getPlain ("drop_amt") / 48.0f;
            juce::Path p;
            for (int i = 0; i <= 56; ++i)
            {
                const float u = (float) i / 56.0f;
                const float tt = 0.6f * u * u;   // a square-root time axis, so short and long drops both show
                const float v = amt * std::exp (-tt / tau);
                const float x = r.getX() + 3.0f + (r.getWidth() - 6.0f) * (float) i / 56.0f, y = r.getBottom() - 6.0f - v * (r.getHeight() - 12.0f);
                if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
            }
            strokeGlow (g, p, t.hi, 1.1f, 0.7f);
        }
    }
    ChoiceBox wave;
    ChoiceChips lengthMode;
    BigKnob shape, decay, drop;
    SmallKnob tune, fine, attack, release, sustain, time, click, sub, body;
    ChoiceChips glideMode;
    ChoiceBox glideCurve;
};
//============================================================================== FILTER
class FilterEditor final : public ModuleEditor
{
public:
    explicit FilterEditor (ToxnAudioProcessor& p)
        : ModuleEditor (p, kFilter), type (p.apvts, "filt_type", { "LOW-PASS", "BAND-PASS", "HIGH-PASS", "NOTCH" }, true),
          cutoff (p.apvts, "filt_cutoff", "CUTOFF"), reso (p.apvts, "filt_reso", "RESO"), key (p.apvts, "filt_key", "KEY FOLLOW"),
          drive (p.apvts, "filt_drive", "DRIVE")
    {
        blurb = "A resonant filter on everything but the SUB.";
        type.gap = 4; type.setFontSize (8.0f);
        cutoff.format = [] (float v) { return v >= 1000.0f ? juce::String (v / 1000.0f, 1) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz"; };
    }
    void resized() override
    {
        put (type, 30.0f, 398.0f, 110.0f, 74.0f);
        putKnob (cutoff, cardX (0) + 44.0f, 371.0f, 23.0f, 70.0f);
        putKnob (reso, cardX (1) + 44.0f, 371.0f, 23.0f, 70.0f);
        putKnob (key, cardX (2) + 44.0f, 371.0f, 23.0f, 70.0f);
        putKnob (drive, smallX (1, 0), 457.0f, 10.0f, 50.0f);
    }
    void update() override
    {
        const float hz = proc.getEngine().cutoffNow.load();
        if (std::abs (hz - shownHz) > 0.5f) { shownHz = hz; repaint(); }
    }
private:
    /** The filter's response in dB at f, as the engine runs it. */
    static float responseDb (float f, float fc, float q, int type)
    {
        const float w = f / fc;
        const float den = std::sqrt ((1.0f - w * w) * (1.0f - w * w) + (w / q) * (w / q));
        const float mag = type == 1 ? (w / q) / den * std::sqrt (q)
                        : type == 2 ? w * w / den
                        : type == 3 ? std::abs (1.0f - w * w) / den
                        : 1.0f / den;
        return juce::Decibels::gainToDecibels (mag, -60.0f);
    }
    void paintBody (juce::Graphics& g) override
    {
        const auto& t = themeOf (*this);
        const bool on = moduleOn();
        const int ftype = juce::jlimit (0, 3, (int) proc.getPlain ("filt_type"));
        const float r01 = proc.getPlain ("filt_reso") / 100.0f;
        const float q = 0.5f + r01 * r01 * 11.5f;
        text (g, 30.0f, 386.0f, "TYPE", col::muted, 7.5f, W::bold, -1, 0.8f);
        para (g, "LOW-PASS darkens. BAND-PASS honks. HIGH-PASS thins. NOTCH carves a hole.", 30.0f, 478.0f, 112.0f, 7.3f, col::label);
        card (g, cardRect (0), "1", "CUTOFF", on);
        card (g, cardRect (1), "2", "RESONANCE", on);
        card (g, cardRect (2), "3", "KEY + MOD", on);

        // response: the knob's setting faint, the live cutoff bright
        {
            const auto r = graphBox (0); graphFrame (g, r);
            auto curve = [&] (float fc)
            {
                juce::Path p;
                for (int i = 0; i <= 60; ++i)
                {
                    const float f = 30.0f * std::pow (600.0f, (float) i / 60.0f);
                    const float db = juce::jlimit (-36.0f, 18.0f, responseDb (f, fc, q, ftype));
                    const float x = r.getX() + 3.0f + (r.getWidth() - 6.0f) * (float) i / 60.0f;
                    const float y = r.getY() + 4.0f + (r.getHeight() - 8.0f) * (18.0f - db) / 54.0f;
                    if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
                }
                return p;
            };
            const float set = proc.getPlain ("filt_cutoff");
            g.setColour (col::muted.withAlpha (0.6f));
            g.strokePath (curve (set), juce::PathStrokeType (0.8f));
            const float live = on && proc.getEngine().envNow.load() > 0.001f ? shownHz : set;
            strokeGlow (g, curve (live), on ? t.hi : col::muted, 1.1f, on ? 0.8f : 0.0f);
        }
        // resonance: the peak at the cutoff, close up (RESO makes it ring), with DRIVE's curve faint behind it
        {
            const auto r = graphBox (1); graphFrame (g, r);
            const float d = proc.getPlain ("filt_drive") / 100.0f, gn = 1.0f + 7.0f * d;
            if (d > 0.001f)
            {
                juce::Path dp;
                for (int i = 0; i <= 40; ++i)
                {
                    const float u = -1.0f + 2.0f * (float) i / 40.0f;
                    const float y = std::tanh (u * gn) / gn * (1.0f + d);
                    const float px = r.getX() + 3.0f + (r.getWidth() - 6.0f) * (u + 1.0f) * 0.5f;
                    const float py = r.getCentreY() - juce::jlimit (-1.0f, 1.0f, y) * (r.getHeight() - 8.0f) * 0.5f;
                    if (i == 0) dp.startNewSubPath (px, py); else dp.lineTo (px, py);
                }
                g.setColour ((on ? t.acc : col::muted).withAlpha (0.35f));
                g.strokePath (dp, juce::PathStrokeType (0.8f));
            }
            juce::Path p;
            for (int i = 0; i <= 60; ++i)
            {
                const float f = 1000.0f * std::pow (2.0f, -2.5f + 5.0f * (float) i / 60.0f);   // 2.5 octaves either side
                const float db = juce::jlimit (-30.0f, 24.0f, responseDb (f, 1000.0f, q, ftype));
                const float x = r.getX() + 3.0f + (r.getWidth() - 6.0f) * (float) i / 60.0f;
                const float y = r.getY() + 4.0f + (r.getHeight() - 8.0f) * (24.0f - db) / 54.0f;
                if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
            }
            strokeGlow (g, p, on ? t.hi : col::muted, 1.1f, on ? 0.8f : 0.0f);
        }
        // where the cutoff is right now, on a 30 Hz to 18 kHz scale
        {
            const auto r = graphBox (2); graphFrame (g, r);
            const float lv = std::log (juce::jlimit (30.0f, 18000.0f, shownHz) / 30.0f) / std::log (600.0f);
            segMeter (g, { r.getX() + 22.0f, r.getY() + 6.0f, 14.0f, r.getHeight() - 12.0f }, on ? lv : 0.0f, 12, t.lo, t.acc, t.hi);
        }
        para (g, "Rings at the cutoff. DRIVE pushes the sound in harder.", cardX (1) + 8.0f, 349.0f, cardW() - 16.0f, 7.8f, col::label);
        para (g, "Cutoff follows the note, so it sounds the same up and down the keys.", cardX (2) + 8.0f, 349.0f, cardW() - 16.0f, 7.8f, col::label);
        para (g, "In MOD, send the LFO, ENV or VELOCITY to FILTER for wobbles and plucks.", cardX (2) + 10.0f, 460.0f, cardW() - 20.0f, 7.3f, col::muted);
    }
    ChoiceChips type;
    BigKnob cutoff, reso, key;
    SmallKnob drive;
    float shownHz = 1200.0f;
};

//============================================================================== MOD
namespace
{
/** One cell of the mod matrix: drag up or down to send a source to a destination. Double-click resets it. */
class ModCell final : public juce::Slider
{
public:
    ModCell (APVTS& s, const std::string& pid) : def (findDef (pid))
    {
        setSliderStyle (juce::Slider::RotaryVerticalDrag);
        setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        setMouseDragSensitivity (160);
        setVelocityBasedMode (false);
        setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
        attach = std::make_unique<APVTS::SliderAttachment> (s, pid, *this);
        setDoubleClickReturnValue (true, def->def);
        setTooltip (juce::String (def->tip) + " Drag up or down, double-click to reset.");
        onValueChange = [this] { repaint(); };
    }
    void paint (juce::Graphics& g) override
    {
        const auto& t = themeOf (*this);
        const auto r = getLocalBounds().toFloat().reduced (0.5f);
        const float v = (float) getValue();
        const bool bipolar = def->min < 0.0f;
        const float amt = bipolar ? v / def->max : v / def->max;   // -1..1 or 0..1
        const bool live = std::abs (v) > (def->unit == "st" ? 0.05f : 0.5f);
        drawPanel (g, r, live ? col::well.interpolatedWith (t.deep, 0.5f) : col::well, live ? t.acc.withAlpha (0.55f) : rgb (40, 40, 50), 3.0f);
        const auto in = r.reduced (2.5f);
        g.setColour (t.acc.withAlpha (0.55f));
        if (bipolar)
        {
            const float cy = in.getCentreY(), h = in.getHeight() * 0.5f * std::abs (amt);
            g.fillRoundedRectangle (in.getX(), amt >= 0.0f ? cy - h : cy, in.getWidth(), std::max (0.0f, h), 1.5f);
            g.setColour (rgb (60, 60, 72)); g.fillRect (in.getX(), cy, in.getWidth(), 0.8f);
        }
        else
        {
            const float h = in.getHeight() * amt;
            g.fillRoundedRectangle (in.getX(), in.getBottom() - h, in.getWidth(), h, 1.5f);
        }
        juce::String s;
        if (! live) s = "-";
        else if (def->unit == "st") s = (v > 0.0f ? "+" : "") + juce::String (v, std::abs (v) < 10.0f && std::abs (v - std::round (v)) > 0.05f ? 1 : 0);
        else s = (bipolar && v > 0.0f ? "+" : "") + juce::String (juce::roundToInt (v));
        text (g, r.getCentreX(), r.getCentreY() - 5.0f, s, live ? juce::Colours::white : rgb (90, 90, 104), 8.0f, W::bold, 0);
    }
private:
    const ParamDef* def;
    std::unique_ptr<APVTS::SliderAttachment> attach;
};
} // namespace
//============================================================================== SAMPLE
class SampleEditor final : public ModuleEditor, public juce::FileDragAndDropTarget, public juce::TooltipClient
{
public:
    explicit SampleEditor (ToxnAudioProcessor& p)
        : ModuleEditor (p, kSample),
          route (p.apvts, "smp_route", { "CLEAN", "DRIVE" }), keys (p.apvts, "smp_keys", { "FOLLOW", "FIXED" }),
          mode (p.apvts, "smp_mode", { "ONE-SHOT", "HOLD" }),
          level (p.apvts, "smp_level", "LEVEL"), root (p.apvts, "smp_root", "ROOT"), tune (p.apvts, "smp_tune", "TUNE"),
          start (p.apvts, "smp_start", "START"), lowCut (p.apvts, "smp_lowcut", "LOW CUT")
    {
        blurb = "Your own sound, played with each note beside the 808. Load a file or drop one here.";
        load.setButtonText ("LOAD");
        load.setToggleState (true, juce::dontSendNotification);
        load.setClickingTogglesState (false);
        styleChip (load, 11.0f);
        load.getProperties().set ("glow", true);
        load.setTooltip ("Pick a WAV, AIFF, FLAC, OGG or MP3 to play with your notes. Up to 10 seconds, mixed to mono. You can also drop a file on this panel.");
        load.onClick = [this] { choose(); };
        clear.setButtonText ("CLEAR");
        styleChip (clear, 9.0f);
        clear.setTooltip ("Takes your sound out and switches SAMPLE off.");
        clear.onClick = [this] { proc.clearSample(); message = {}; repaint(); };
        for (auto* c : { &route, &keys, &mode }) { c->setFontSize (7.5f); c->gap = 3; }
    }
    void resized() override
    {
        put (load, 164.0f, 328.0f, 92.0f, 28.0f);
        put (clear, 264.0f, 328.0f, 64.0f, 28.0f);
        put (route, 212.0f, 446.0f, 124.0f, 17.0f);
        put (keys, 212.0f, 468.0f, 124.0f, 17.0f);
        put (mode, 212.0f, 490.0f, 124.0f, 17.0f);
        const float x0 = 380.0f, step = 74.0f;
        putKnob (level, x0, 445.0f, 11.0f, 56.0f);
        putKnob (root, x0 + step, 445.0f, 11.0f, 56.0f);
        putKnob (tune, x0 + step * 2.0f, 445.0f, 11.0f, 56.0f);
        putKnob (start, x0 + step * 3.0f, 445.0f, 11.0f, 56.0f);
        putKnob (lowCut, x0 + step * 4.0f, 445.0f, 11.0f, 56.0f);
    }
    juce::String getTooltip() override
    {
        return "Your sound. Drop an audio file here to load it. The light line is where START begins it, the white line is where it's playing.";
    }
    bool isInterestedInFileDrag (const juce::StringArray& files) override
    {
        for (auto& f : files) if (readable (juce::File (f))) return true;
        return false;
    }
    void fileDragEnter (const juce::StringArray&, int, int) override { dropping = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { dropping = false; repaint(); }
    void filesDropped (const juce::StringArray& files, int, int) override
    {
        dropping = false;
        for (auto& f : files) if (readable (juce::File (f))) { loadFile (juce::File (f)); break; }
        repaint();
    }
    void update() override
    {
        auto sd = proc.getSample();
        if (sd.get() != shown)
        {
            shown = sd.get();
            peaks.clear();
            name = {}; seconds = 0.0f;
            if (sd != nullptr && ! sd->samples.empty())
            {
                const int cols = 500;
                peaks.resize (cols);
                const size_t n = sd->samples.size();
                for (int c = 0; c < cols; ++c)
                {
                    const size_t a = n * (size_t) c / cols, b = std::max (a + 1, n * (size_t) (c + 1) / cols);
                    float mn = 0.0f, mx = 0.0f;
                    for (size_t i = a; i < b && i < n; ++i) { mn = std::min (mn, sd->samples[i]); mx = std::max (mx, sd->samples[i]); }
                    peaks[(size_t) c] = { mn, mx };
                }
                name = sd->name;
                seconds = (float) ((double) n / sd->sampleRate);
            }
        }
        playhead = proc.getEngine().samplePlayhead.load();
        repaint();
    }
private:
    static bool readable (const juce::File& f)
    {
        return f.existsAsFile() && f.hasFileExtension ("wav;aif;aiff;flac;ogg;mp3");
    }
    void loadFile (const juce::File& f)
    {
        message = proc.loadSampleFile (f);
        if (message.isEmpty()) lastFolder = f.getParentDirectory();
        update();
    }
    void choose()
    {
        auto dir = lastFolder;
        if (! dir.isDirectory())
            if (auto sd = proc.getSample(); sd != nullptr && sd->path.isNotEmpty()) dir = juce::File (sd->path).getParentDirectory();
        if (! dir.isDirectory()) dir = juce::File::getSpecialLocation (juce::File::userMusicDirectory);
        chooser = std::make_unique<juce::FileChooser> ("Load a sound into TOXN", dir, "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
        juce::Component::SafePointer<SampleEditor> safe (this);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [safe] (const juce::FileChooser& fc)
                              {
                                  if (safe == nullptr) return;
                                  const auto f = fc.getResult();
                                  if (f.existsAsFile()) safe->loadFile (f);
                              });
    }
    void paintBody (juce::Graphics& g) override
    {
        const auto& t = themeOf (*this);
        const bool on = moduleOn();
        drawPanel (g, { 152.0f, cardY, 538.0f, cardH }, cardFill, cardEdge, 6.0f);

        // what's loaded, or why it didn't load
        if (message.isNotEmpty())
        {
            g.setColour (rgb (255, 120, 110));
            g.setFont (LnF::inter (W::bold, 8.0f));
            g.drawFittedText (message, juce::Rectangle<int> (340, 326, 338, 32), juce::Justification::centredRight, 2);
        }
        else if (peaks.empty())
            text (g, 678.0f, 337.0f, "NO SOUND LOADED", col::muted, 8.0f, W::bold, 1, 0.6f);
        else
        {
            g.setColour (on ? t.hi : col::label);
            g.setFont (LnF::inter (W::bold, 9.0f));
            g.drawText (name.toUpperCase(), juce::Rectangle<float> (340.0f, 327.0f, 338.0f, 14.0f), juce::Justification::centredRight, true);
            text (g, 678.0f, 344.0f, juce::String (seconds, 2) + " s  /  mono  /  saved with your song", col::muted, 7.5f, W::medium, 1);
        }

        // the waveform
        const juce::Rectangle<float> r (164.0f, 366.0f, 514.0f, 70.0f);
        drawPanel (g, r, col::well, dropping ? t.acc : rgb (36, 36, 44), 4.0f);
        g.setColour (rgb (32, 32, 40)); g.fillRect (r.getX(), r.getCentreY(), r.getWidth(), 1.0f);
        if (peaks.empty())
        {
            text (g, r.getCentreX(), r.getCentreY() - 13.0f, dropping ? "DROP IT" : "DROP A SOUND HERE", dropping ? t.acc : col::label, 9.0f, W::bold, 0, 1.6f);
            text (g, r.getCentreX(), r.getCentreY() + 3.0f, "a one-shot, a texture, a vocal: it plays with every note", col::muted, 8.0f, W::medium, 0);
        }
        else
        {
            const float x0 = r.getX() + 4.0f, w = r.getWidth() - 8.0f;
            const float dx = w / (float) peaks.size(), half = (r.getHeight() - 10.0f) * 0.5f;
            juce::Path band;
            band.startNewSubPath (x0, r.getCentreY() - peaks[0].second * half);
            for (size_t i = 1; i < peaks.size(); ++i) band.lineTo (x0 + dx * (float) i, r.getCentreY() - juce::jlimit (-1.0f, 1.0f, peaks[i].second) * half);
            for (size_t i = peaks.size(); i-- > 0;) band.lineTo (x0 + dx * (float) i, r.getCentreY() - juce::jlimit (-1.0f, 1.0f, peaks[i].first) * half);
            band.closeSubPath();
            g.setColour ((on ? t.acc : col::muted).withAlpha (0.35f)); g.fillPath (band);
            g.setColour (on ? t.hi : col::label); g.strokePath (band, juce::PathStrokeType (0.8f));
            // START: the part before it is skipped
            const float st = juce::jlimit (0.0f, 0.9f, proc.getPlain ("smp_start") / 100.0f);
            if (st > 0.0f)
            {
                g.setColour (col::well.withAlpha (0.7f));
                g.fillRect (x0, r.getY() + 1.0f, w * st, r.getHeight() - 2.0f);
                g.setColour (t.acc.withAlpha (0.8f));
                g.fillRect (x0 + w * st, r.getY() + 2.0f, 1.0f, r.getHeight() - 4.0f);
            }
            if (playhead >= 0.0f && on)
            {
                const float x = x0 + w * juce::jlimit (0.0f, 1.0f, playhead);
                g.setColour (juce::Colours::white); g.fillRect (x, r.getY() + 2.0f, 1.0f, r.getHeight() - 4.0f);
            }
            if (dropping) text (g, r.getCentreX(), r.getCentreY() - 6.0f, "DROP TO SWAP IT", t.acc, 9.0f, W::bold, 0, 1.6f);
        }

        text (g, 164.0f, 449.0f, "GOES TO", col::muted, 7.0f, W::bold, -1, 0.6f);
        text (g, 164.0f, 471.0f, "PITCH", col::muted, 7.0f, W::bold, -1, 0.6f);
        text (g, 164.0f, 493.0f, "PLAYS", col::muted, 7.0f, W::bold, -1, 0.6f);
    }
    juce::TextButton load, clear;
    ChoiceChips route, keys, mode;
    SmallKnob level, root, tune, start, lowCut;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::File lastFolder;
    const SampleData* shown = nullptr;
    std::vector<std::pair<float, float>> peaks;
    juce::String name, message;
    float seconds = 0.0f, playhead = -1.0f;
    bool dropping = false;
};

//============================================================================== OSCS
/** OSC A and OSC B side by side. Both tiles open it. */
class OscsEditor final : public ModuleEditor, public juce::FileDragAndDropTarget
{
public:
    explicit OscsEditor (ToxnAudioProcessor& p)
        : ModuleEditor (p, kOscA), lowCut (p.apvts, "osc_lowcut", "LOW CUT"), spread (p.apvts, "osc_detune", "DETUNE")
    {
        blurb = "Two synth oscillators that play with the 808. Detune B against A for reese and synth basses.";
        for (auto* k : { &lowCut, &spread }) { k->titleSize = 7.0f; k->valueSize = 8.0f; k->titleColour = col::muted; k->noGlow(); }
        lowCut.format = [] (float v) { return v < 0.5f ? juce::String ("OFF") : juce::String (juce::roundToInt (v)) + " Hz"; };
        for (int o = 0; o < 2; ++o)
        {
            auto& s = side[(size_t) o];
            s.power = std::make_unique<PowerButton> (p.apvts, oscId (o, "on"));
            s.type = std::make_unique<ChoiceChips> (p.apvts, oscId (o, "type"), juce::StringArray { "TABLE", "SAW", "SQR", "TRI", "SINE" });
            s.type->setFontSize (7.5f); s.type->gap = 3;
            s.table = std::make_unique<ChoiceBox> (p.apvts, oscId (o, "table"));
            s.table->setTooltip (def (oscId (o, "table")).tip);
            s.table->format = [this, o] (int i)
            {
                if (i == kUserTable)
                    if (auto u = proc.getEngine().getUserWavetable()) return "YOURS: " + u->name.toUpperCase();
                return juce::String (def (oscId (o, "table")).choices[(size_t) i]).toUpperCase();
            };
            s.load = std::make_unique<juce::TextButton> ("LOAD");
            styleChip (*s.load, 7.0f);
            s.load->setTooltip ("Load your own WAV as a wavetable. A file of 2048-sample waves plays as a full table; a single cycle works too. "
                                "You can also drop a WAV on this panel. Both oscillators share one table of your own.");
            s.load->onClick = [this, o] { choose (o); };
            s.pos = std::make_unique<BigKnob> (p.apvts, oscId (o, "pos"), "POSITION");
            s.shape = std::make_unique<BigKnob> (p.apvts, oscId (o, "shape"), "SHAPE");
            static const char* sm[] = { "oct", "semi", "fine", "uni", "detune", "level" };
            static const char* st[] = { "OCT", "SEMI", "FINE", "UNISON", "DETUNE", "LEVEL" };
            for (int j = 0; j < 6; ++j) s.small[(size_t) j] = std::make_unique<SmallKnob> (p.apvts, oscId (o, sm[j]), st[j]);
            s.small[3]->format = [] (float v) { return juce::String (juce::roundToInt (v)); };
        }
    }
    void resized() override
    {
        putKnob (spread, 50.0f, 418.0f, 9.0f, 44.0f);
        putKnob (lowCut, 104.0f, 418.0f, 9.0f, 44.0f);
        for (int o = 0; o < 2; ++o)
        {
            auto& s = side[(size_t) o];
            const auto c = oscCard (o);
            put (*s.power, c.getRight() - 26.0f, c.getY() + 5.0f, 20.0f, 20.0f);
            put (*s.type, c.getX() + 8.0f, 342.0f, c.getWidth() - 16.0f, 17.0f);
            put (*s.table, c.getX() + 8.0f, 364.0f, c.getWidth() - 60.0f, 17.0f);
            put (*s.load, c.getRight() - 48.0f, 364.0f, 40.0f, 17.0f);
            putKnob (*s.pos, c.getX() + 42.0f, 388.0f, 18.0f, 64.0f);
            putKnob (*s.shape, c.getX() + 42.0f, 388.0f, 18.0f, 64.0f);
            const float step = (c.getWidth() - 20.0f) / 6.0f;
            for (int j = 0; j < 6; ++j) putKnob (*s.small[(size_t) j], c.getX() + 10.0f + step * ((float) j + 0.5f), 456.0f, 9.0f, step);
        }
        shown = { -1, -1 };
        update();
    }
    void update() override
    {
        for (int o = 0; o < 2; ++o)
        {
            const bool table = (int) proc.getPlain (oscId (o, "type")) == 0;
            if ((int) table != shown[(size_t) o])
            {
                shown[(size_t) o] = (int) table;
                auto& s = side[(size_t) o];
                s.table->setVisible (table); s.load->setVisible (table);
                s.pos->setVisible (table); s.shape->setVisible (! table);
                repaint();
            }
        }
    }
    bool isInterestedInFileDrag (const juce::StringArray& files) override { return files.size() == 1 && readable (juce::File (files[0])); }
    void filesDropped (const juce::StringArray& files, int x, int) override
    {
        if (files.isEmpty()) return;
        const float bx = (float) (x + getX());
        loadFile (juce::File (files[0]), bx < oscCard (1).getX() ? 0 : 1);
    }
private:
    static juce::Rectangle<float> oscCard (int o)
    {
        const float w = (690.0f - 152.0f - 8.0f) * 0.5f;
        return { 152.0f + (float) o * (w + 8.0f), cardY, w, cardH };
    }
    static bool readable (const juce::File& f) { return f.existsAsFile() && f.hasFileExtension ("wav;aif;aiff;flac;ogg"); }
    void loadFile (const juce::File& f, int o)
    {
        message = proc.loadWavetableFile (f, o);
        if (message.isEmpty()) lastFolder = f.getParentDirectory();
        shown = { -1, -1 };
        update();
        for (auto& s : side) s.table->repaint();
        repaint();
    }
    void choose (int o)
    {
        auto dir = lastFolder;
        if (! dir.isDirectory())
            if (auto u = proc.getEngine().getUserWavetable(); u != nullptr && u->path.isNotEmpty()) dir = juce::File (u->path).getParentDirectory();
        if (! dir.isDirectory()) dir = juce::File::getSpecialLocation (juce::File::userMusicDirectory);
        chooser = std::make_unique<juce::FileChooser> ("Load a wavetable into TOXN", dir, "*.wav;*.aif;*.aiff;*.flac;*.ogg");
        juce::Component::SafePointer<OscsEditor> safe (this);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [safe, o] (const juce::FileChooser& fc)
                              {
                                  if (safe == nullptr) return;
                                  const auto f = fc.getResult();
                                  if (f.existsAsFile()) safe->loadFile (f, o);
                              });
    }
    bool moduleOn() const override { return proc.getPlain ("oa_on") > 0.5f || proc.getPlain ("ob_on") > 0.5f; }
    juce::String heading() const override { return "OSCS"; }
    float liveSignature() const override
    {
        const auto& e = proc.getEngine();
        return std::round (e.posNow[0].load() * 200.0f) + 1000.0f * std::round (e.posNow[1].load() * 200.0f);
    }
    void paintBody (juce::Graphics& g) override
    {
        const auto& t = themeOf (*this);
        auto& e = proc.getEngine();
        const bool playing = e.envNow.load() > 0.001f;
        if (message.isNotEmpty()) para (g, message, 30.0f, 470.0f, 112.0f, 6.8f, col::muted);
        else para (g, "LOW CUT keeps the low end to the 808 and SUB. DETUNE spreads A and B apart.", 30.0f, 470.0f, 112.0f, 6.8f, col::muted);
        for (int o = 0; o < 2; ++o)
        {
            const auto c = oscCard (o);
            const bool on = proc.getPlain (oscId (o, "on")) > 0.5f;
            card (g, c, o == 0 ? "A" : "B", o == 0 ? "OSC A" : "OSC B", on);
            const int type = (int) proc.getPlain (oscId (o, "type"));
            const juce::Rectangle<float> r (c.getX() + 86.0f, 388.0f, c.getWidth() - 94.0f, 60.0f);
            graphFrame (g, r);
            std::array<float, 128> cyc {};
            if (type == 0)
            {
                auto tab = proc.currentWavetable (o);
                const float pos = playing && on ? e.posNow[(size_t) o].load() : proc.getPlain (oscId (o, "pos")) / 100.0f;
                if (tab != nullptr && tab->numFrames > 0)
                {
                    // the table: a few of its waves faint behind, the one playing now lit
                    const int rows = std::min (6, tab->numFrames);
                    std::array<float, 64> w {};
                    for (int k = rows - 1; k >= 0; --k)
                    {
                        const float fp = rows > 1 ? (float) k / (float) (rows - 1) : 0.0f;
                        tab->drawWave (fp, 0.0f, w.data(), (int) w.size());
                        juce::Path p;
                        for (int i = 0; i < (int) w.size(); ++i)
                        {
                            const float x = r.getX() + 4.0f + (float) k * 2.0f + (r.getWidth() - 8.0f - (float) (rows - 1) * 2.0f) * (float) i / (float) (w.size() - 1);
                            const float y = r.getCentreY() + 6.0f - (float) k * 2.4f - juce::jlimit (-1.0f, 1.0f, w[(size_t) i]) * (r.getHeight() * 0.32f);
                            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
                        }
                        g.setColour ((on ? t.acc : col::muted).withAlpha (0.22f));
                        g.strokePath (p, juce::PathStrokeType (0.7f));
                    }
                    tab->drawWave (pos, 0.0f, cyc.data(), (int) cyc.size());
                }
            }
            else
            {
                const float sh = playing && on ? e.posNow[(size_t) o].load() : proc.getPlain (oscId (o, "shape")) / 100.0f;
                classicCycle (type, sh, cyc.data(), (int) cyc.size());
                para (g, type == 1 ? "A saw. SHAPE adds a second saw a fifth up."
                         : type == 2 ? "A square. SHAPE narrows it into a thin pulse."
                         : type == 3 ? "A triangle. SHAPE folds it brighter."
                                     : "A sine. SHAPE bends it rounder and warmer.",
                      c.getX() + 8.0f, 366.0f, c.getWidth() - 16.0f, 7.5f, col::label);
            }
            float pk = 1.0e-6f;
            for (float v : cyc) pk = std::max (pk, std::abs (v));
            juce::Path p;
            for (int i = 0; i < (int) cyc.size(); ++i)
            {
                const float x = r.getX() + 3.0f + (r.getWidth() - 6.0f) * (float) i / (float) (cyc.size() - 1);
                const float y = r.getCentreY() - cyc[(size_t) i] / pk * (r.getHeight() - 12.0f) * 0.5f;
                if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
            }
            strokeGlow (g, p, on ? t.hi : col::muted, 1.1f, on ? 0.7f : 0.0f);
        }
    }
    struct Side
    {
        std::unique_ptr<PowerButton> power;
        std::unique_ptr<ChoiceChips> type;
        std::unique_ptr<ChoiceBox> table;
        std::unique_ptr<juce::TextButton> load;
        std::unique_ptr<Knob> pos, shape;
        std::array<std::unique_ptr<Knob>, 6> small;
    };
    std::array<Side, 2> side;
    SmallKnob lowCut, spread;
    std::array<int, 2> shown { -1, -1 };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::File lastFolder;
    juce::String message;
};

//============================================================================== SUB
class SubEditor final : public ModuleEditor
{
public:
    explicit SubEditor (ToxnAudioProcessor& p)
        : ModuleEditor (p, kSub), wave (p.apvts, "sub_wave", { "SINE", "TRIANGLE", "ROUND SQ" }), oct (p.apvts, "sub_oct", { "SAME", "-1 OCT", "-2 OCT" }),
          level (p.apvts, "sub_level", "LEVEL"), mono (p.apvts, "mono_below", "SUB MONO")
    {
        blurb = "A clean sub under everything. It follows the 808's pitch drop and never goes through the drive or the filter.";
        for (auto* c : { &wave, &oct }) { c->setFontSize (8.0f); c->gap = 4; }
    }
    void resized() override
    {
        put (wave, cardX (0) + 8.0f, 348.0f, cardW() - 16.0f, 18.0f);
        put (oct, cardX (1) + 8.0f, 348.0f, cardW() - 16.0f, 18.0f);
        putKnob (level, cardX (2) + 44.0f, 371.0f, 23.0f, 70.0f);
        putKnob (mono, cardX (2) + cardW() * 0.5f, 457.0f, 10.0f, 50.0f);
    }
private:
    void paintBody (juce::Graphics& g) override
    {
        const auto& t = themeOf (*this);
        const bool on = moduleOn();
        card (g, cardRect (0), "1", "WAVE", on);
        card (g, cardRect (1), "2", "OCTAVE", on);
        card (g, cardRect (2), "3", "LEVEL", on);
        para (g, "SINE is the cleanest. TRIANGLE and ROUND SQ add a little edge for small speakers.", cardX (0) + 10.0f, 452.0f, cardW() - 20.0f, 7.5f, col::muted);
        para (g, "-1 OCT sits under the 808. SAME doubles it for a solid, simple sub.", cardX (1) + 10.0f, 452.0f, cardW() - 20.0f, 7.5f, col::muted);
        // the wave
        {
            const juce::Rectangle<float> r (cardX (0) + 12.0f, 376.0f, cardW() - 24.0f, 64.0f);
            graphFrame (g, r);
            const int w = (int) proc.getPlain ("sub_wave");
            juce::Path p;
            for (int i = 0; i <= 96; ++i)
            {
                const float ph = (float) i / 96.0f;
                const float s = std::sin (juce::MathConstants<float>::twoPi * ph);
                const float v = w == 0 ? s : w == 1 ? (2.0f / juce::MathConstants<float>::pi) * std::asin (s) : std::tanh (s * 3.0f) / std::tanh (3.0f);
                const float x = r.getX() + 3.0f + (r.getWidth() - 6.0f) * ph, y = r.getCentreY() - v * (r.getHeight() - 12.0f) * 0.5f;
                if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
            }
            strokeGlow (g, p, on ? t.hi : col::muted, 1.1f, on ? 0.7f : 0.0f);
        }
        // the octave: the note and the sub under it
        {
            const juce::Rectangle<float> r (cardX (1) + 12.0f, 376.0f, cardW() - 24.0f, 64.0f);
            graphFrame (g, r);
            const int oc = (int) proc.getPlain ("sub_oct");
            for (int k = 0; k < 2; ++k)
            {
                const float cycles = k == 0 ? 4.0f : 4.0f / (float) (1 << oc);
                juce::Path p;
                for (int i = 0; i <= 120; ++i)
                {
                    const float ph = (float) i / 120.0f;
                    const float x = r.getX() + 3.0f + (r.getWidth() - 6.0f) * ph;
                    const float y = r.getCentreY() - std::sin (juce::MathConstants<float>::twoPi * ph * cycles) * (r.getHeight() - 14.0f) * (k == 0 ? 0.22f : 0.45f);
                    if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
                }
                if (k == 0) { g.setColour (col::muted.withAlpha (0.6f)); g.strokePath (p, juce::PathStrokeType (0.8f)); }
                else strokeGlow (g, p, on ? t.hi : col::muted, 1.1f, on ? 0.7f : 0.0f);
            }
            text (g, r.getRight() - 4.0f, r.getY() + 3.0f, "NOTE", col::muted, 6.0f, W::bold, 1, 0.5f);
        }
    }
    ChoiceChips wave, oct;
    BigKnob level;
    SmallKnob mono;
};

//============================================================================== DRIVE
class DriveEditor final : public ModuleEditor
{
public:
    explicit DriveEditor (ToxnAudioProcessor& p)
        : ModuleEditor (p, kDrive), type (p.apvts, "drv_type", { "TUBE", "HARD CLIP", "FOLD", "BITCRUSH", "GRIT", "FUZZ", "TAPE" }, true),
          amt (p.apvts, "drv_amt", "DRIVE"), tone (p.apvts, "drv_tone", "TONE"), mix (p.apvts, "drv_mix", "MIX"),
          low (p.apvts, "drv_low", "LOW KEEP"), body (p.apvts, "body", "BODY")
    {
        blurb = "One distortion for the whole bass.";
        type.gap = 2; type.setFontSize (7.2f);
        low.format = [] (float v) { return v < 0.5f ? juce::String ("OFF") : juce::String (juce::roundToInt (v)) + " Hz"; };
    }
    void resized() override
    {
        put (type, 30.0f, 390.0f, 110.0f, 124.0f);
        putKnob (amt, cardX (0) + 44.0f, 371.0f, 23.0f, 70.0f);
        putKnob (tone, cardX (1) + 44.0f, 371.0f, 23.0f, 70.0f);
        putKnob (low, cardX (2) + 44.0f, 371.0f, 23.0f, 70.0f);
        putKnob (mix, smallX (0, 0), 457.0f, 10.0f, 50.0f);
        putKnob (body, smallX (1, 0), 457.0f, 10.0f, 50.0f);
    }
private:
    float liveSignature() const override { return std::round (proc.getEngine().drivePushNow.load() * 200.0f); }
    void paintBody (juce::Graphics& g) override
    {
        const auto& t = themeOf (*this);
        const bool on = moduleOn();
        text (g, 30.0f, 380.0f, "TYPE", col::muted, 7.5f, W::bold, -1, 0.8f);
        card (g, cardRect (0), "1", "DRIVE", on);
        card (g, cardRect (1), "2", "TONE", on);
        card (g, cardRect (2), "3", "LOW KEEP", on);
        para (g, "MIX blends in the clean sound.", cardX (0) + 60.0f, 462.0f, cardW() - 70.0f, 7.3f, col::muted);
        para (g, "BODY adds the 808's own warmth.", cardX (1) + 60.0f, 462.0f, cardW() - 70.0f, 7.3f, col::muted);
        para (g, "The sub and the 808's lows stay clean below this.", cardX (2) + 10.0f, 462.0f, cardW() - 20.0f, 7.3f, col::muted);
        // the curve: how a wave going in comes out, at the drive right now
        {
            const auto r = graphBox (0); graphFrame (g, r);
            const int ty = (int) proc.getPlain ("drv_type");
            const float d = on && proc.getEngine().envNow.load() > 0.001f ? proc.getEngine().drivePushNow.load() : proc.getPlain ("drv_amt") / 100.0f;
            juce::Path p;
            for (int i = 0; i <= 60; ++i)
            {
                const float u = -1.0f + 2.0f * (float) i / 60.0f;
                const float x = r.getX() + 3.0f + (r.getWidth() - 6.0f) * (u + 1.0f) * 0.5f;
                const float y = r.getCentreY() - juce::jlimit (-1.0f, 1.0f, transfer (ty, u, d)) * (r.getHeight() - 8.0f) * 0.5f;
                if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
            }
            strokeGlow (g, p, on ? t.hi : col::muted, 1.1f, on ? 0.8f : 0.0f);
        }
        // tone: a tilt, darker to brighter
        {
            const auto r = graphBox (1); graphFrame (g, r);
            const float k = proc.getPlain ("drv_tone") / 100.0f;
            g.setColour (on ? t.hi : col::muted);
            g.drawLine (r.getX() + 4.0f, r.getCentreY() + k * 18.0f, r.getRight() - 4.0f, r.getCentreY() - k * 18.0f, 1.4f);
        }
        // low keep: what stays clean
        {
            const auto r = graphBox (2); graphFrame (g, r);
            const float hz = proc.getPlain ("drv_low");
            const float x = r.getX() + 3.0f + (r.getWidth() - 6.0f) * juce::jlimit (0.0f, 1.0f, hz / 300.0f);
            g.setColour ((on ? t.acc : col::muted).withAlpha (0.35f));
            g.fillRect (r.getX() + 3.0f, r.getY() + 3.0f, x - r.getX() - 3.0f, r.getHeight() - 6.0f);
            text (g, r.getCentreX(), r.getBottom() - 12.0f, hz < 0.5f ? "ALL DRIVEN" : "CLEAN BELOW", col::muted, 5.8f, W::bold, 0, 0.4f);
        }
    }
    ChoiceChips type;
    BigKnob amt, tone, low;
    SmallKnob mix, body;
};

//============================================================================== MOD
class ModEditor final : public ModuleEditor
{
public:
    explicit ModEditor (ToxnAudioProcessor& p)
        : ModuleEditor (p, kMod), start (p.apvts, "lfo_retrig", { "SONG", "EACH NOTE" }, true),
          rate (p.apvts, "lfo_rate"), wave (p.apvts, "lfo_wave"),
          atk (p.apvts, "menv_attack", "ENV ATK"), dec (p.apvts, "menv_decay", "ENV DEC")
    {
        blurb = "One LFO in time with your track, an envelope on each hit, velocity and your mod wheel. Route them in the matrix.";
        start.gap = 4; start.setFontSize (8.0f);
        for (int s = 0; s < kModSources; ++s)
            for (int d = 0; d < kModDests; ++d)
                cells[(size_t) s][(size_t) d] = std::make_unique<ModCell> (p.apvts, modId (s, d));
        auto ms = [] (float v) { return v >= 1000.0f ? juce::String (v / 1000.0f, 1) + " s" : juce::String (juce::roundToInt (v)) + " ms"; };
        atk.format = ms; dec.format = ms;
    }
    void resized() override
    {
        put (start, 30.0f, 452.0f, 110.0f, 40.0f);
        put (rate, 164.0f, 348.0f, 86.0f, 18.0f);
        put (wave, 254.0f, 348.0f, 86.0f, 18.0f);
        for (int s = 0; s < kModSources; ++s)
            for (int d = 0; d < kModDests; ++d)
                put (*cells[(size_t) s][(size_t) d], cellX (d), rowY (s), cellW() - 3.0f, cellH);
        putKnob (atk, 200.0f, 452.0f, 9.0f, 44.0f);
        putKnob (dec, 250.0f, 452.0f, 9.0f, 44.0f);
    }
    void update() override
    {
        auto& e = proc.getEngine();
        const float now[kModSources] = { e.lfoValue.load(), e.modEnvNow.load(), e.velNow.load(), e.wheelNow.load() };
        bool changed = false;
        for (int s = 0; s < kModSources; ++s)
            if (std::abs (now[s] - srcNow[(size_t) s]) > 0.01f) { srcNow[(size_t) s] = now[s]; changed = true; }
        const float ph = e.lfoPhase.load();
        if (std::abs (ph - phase) > 0.005f) { phase = ph; changed = true; }
        if (changed) repaint();
    }
private:
    static constexpr float matX = 352.0f, matW = 338.0f, labelW = 60.0f;
    static float cellW() { return (matW - 20.0f - labelW) / (float) kModDests; }
    static float cellX (int d) { return matX + 10.0f + labelW + (float) d * cellW(); }
    static constexpr float cellH = 22.0f;
    static float rowY (int s) { return 362.0f + (float) s * 27.0f; }
    bool moduleOn() const override { return true; }
    void paintBody (juce::Graphics& g) override
    {
        const auto& t = themeOf (*this);
        text (g, 30.0f, 440.0f, "LFO START", col::muted, 7.5f, W::bold, -1, 0.8f);
        const juce::Rectangle<float> c1 (152.0f, cardY, 192.0f, cardH), c2 (matX, cardY, matW, cardH);
        card (g, c1, "1", "LFO + ENV");
        card (g, c2, "2", "MATRIX");
        // the LFO's shape, with where it is now
        {
            const juce::Rectangle<float> r (164.0f, 374.0f, 170.0f, 58.0f);
            graphFrame (g, r);
            const int w = (int) proc.getPlain ("lfo_wave");
            juce::Path p;
            for (int i = 0; i <= 120; ++i)
            {
                const float x01 = (float) i / 120.0f;
                const float v = w == 4 ? (float) ((int) (x01 * 4.0f) * 37 % 11) / 10.0f : lfoShape (w, std::fmod (x01 * 2.0f, 1.0f));
                const float x = r.getX() + 3.0f + (r.getWidth() - 6.0f) * x01, y = r.getBottom() - 4.0f - v * (r.getHeight() - 8.0f);
                if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
            }
            strokeGlow (g, p, t.hi, 1.1f, 0.7f);
            const float px = r.getX() + 3.0f + (r.getWidth() - 6.0f) * 0.5f * juce::jlimit (0.0f, 1.0f, phase);
            g.setColour (juce::Colours::white.withAlpha (0.7f)); g.fillRect (px, r.getY() + 2.0f, 1.0f, r.getHeight() - 4.0f);
            text (g, r.getRight() - 4.0f, r.getY() + 3.0f, "2 CYCLES", col::muted, 5.8f, W::bold, 1, 0.4f);
        }
        // the MOD ENV's shape
        {
            const juce::Rectangle<float> r (282.0f, 452.0f, 52.0f, 34.0f);
            graphFrame (g, r);
            const float a = proc.getPlain ("menv_attack"), d = proc.getPlain ("menv_decay");
            const float total = a + d * 1.2f + 1.0f;
            juce::Path p;
            p.startNewSubPath (r.getX() + 3.0f, r.getBottom() - 3.0f);
            for (int i = 0; i <= 40; ++i)
            {
                const float tm = total * (float) i / 40.0f;
                const float v = tm < a ? tm / std::max (1.0f, a) : std::exp (-4.6f * (tm - a) / std::max (10.0f, d));
                p.lineTo (r.getX() + 3.0f + (r.getWidth() - 6.0f) * (float) i / 40.0f, r.getBottom() - 3.0f - v * (r.getHeight() - 6.0f));
            }
            strokeGlow (g, p, t.hi, 1.0f, 0.7f);
        }
        static const char* head[] = { "PITCH", "POSITION", "FILTER", "DRIVE", "DETUNE", "LEVEL" };
        for (int d = 0; d < kModDests; ++d)
            text (g, cellX (d) + (cellW() - 3.0f) * 0.5f, 349.0f, head[d], col::muted, 6.0f, W::bold, 0, 0.2f);
        static const char* src[] = { "LFO", "ENV", "VELOCITY", "WHEEL" };
        for (int s = 0; s < kModSources; ++s)
        {
            const float y = rowY (s);
            text (g, matX + 10.0f, y + 2.0f, src[s], col::text, 7.5f, W::extraBold, -1, 0.4f);
            const juce::Rectangle<float> bar (matX + 10.0f, y + 15.0f, labelW - 14.0f, 3.0f);
            g.setColour (rgb (36, 36, 44)); g.fillRoundedRectangle (bar, 1.5f);
            g.setColour (t.acc); g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * juce::jlimit (0.0f, 1.0f, srcNow[(size_t) s])), 1.5f);
        }
        para (g, "Drag a cell up or down to send a source there, double-click to clear it. POSITION moves the oscillators' tables "
                 "(or SHAPE), LEVEL makes gaps and pumps.", matX + 10.0f, 472.0f, matW - 20.0f, 6.8f, col::muted);
    }
    ChoiceChips start;
    ChoiceBox rate, wave;
    std::array<std::array<std::unique_ptr<ModCell>, kModDests>, kModSources> cells;
    SmallKnob atk, dec;
    std::array<float, kModSources> srcNow {};
    float phase = 0.0f;
};

std::unique_ptr<ModuleEditor> makeModuleEditor (ToxnAudioProcessor& p, int m)
{
    switch (m)
    {
        case kOscA: case kOscB: return std::make_unique<OscsEditor> (p);
        case kSub:    return std::make_unique<SubEditor> (p);
        case kSample: return std::make_unique<SampleEditor> (p);
        case kDrive:  return std::make_unique<DriveEditor> (p);
        case kFilter: return std::make_unique<FilterEditor> (p);
        case kMod:    return std::make_unique<ModEditor> (p);
        default:      return std::make_unique<CoreEditor> (p);
    }
}

//============================================================================== MACROS
MacroPanel::MacroPanel (ToxnAudioProcessor& p) : proc (p)
{
    for (int k = 0; k < kNumMacros; ++k)
    {
        auto* kn = knobs.add (new Knob (p.apvts, "macro" + std::to_string (k + 1), "MACRO " + juce::String (k + 1)));
        kn->titleSize = 8.0f; kn->valueSize = 10.0f; kn->brightValue = true; kn->titleH = 14; kn->valueH = 16;
    }
    update();
}

float MacroPanel::cardW4() { return (690.0f - 152.0f - 3.0f * 8.0f) / 4.0f; }
float MacroPanel::cardX4 (int k) { return 152.0f + (float) k * (cardW4() + 8.0f); }
float MacroPanel::rowY (int r) { return 414.0f + (float) r * 11.5f; }
juce::Rectangle<float> MacroPanel::depthBar (int k, int r) const { return { cardX4 (k) + cardW4() - 54.0f, rowY (r) + 2.5f, 36.0f, 5.0f }; }
juce::Rectangle<float> MacroPanel::removeBox (int k, int r) const { return { cardX4 (k) + cardW4() - 15.0f, rowY (r), 10.0f, 10.0f }; }

void MacroPanel::resized()
{
    for (int k = 0; k < knobs.size(); ++k)
        putKnob (*knobs[k], cardX4 (k) + cardW4() * 0.5f, 340.0f, 20.0f, 70.0f);
}

void MacroPanel::update()
{
    bool changed = false;
    if (proc.macroSerial() != seenSerial)
    {
        seenSerial = proc.macroSerial();
        for (int k = 0; k < kNumMacros; ++k)
        {
            rows[(size_t) k].clear();
            for (const auto& t : proc.macroTargets (k)) rows[(size_t) k].push_back ({ t.id, t.depth, t.slot });
        }
        changed = true;
    }
    for (int k = 0; k < kNumMacros; ++k)
    {
        const float v = proc.getPlain ("macro" + std::to_string (k + 1));
        if (std::abs (v - shownVal[(size_t) k]) > 0.05f) { shownVal[(size_t) k] = v; changed = true; }
    }
    if (changed) repaint();
}

void MacroPanel::paintBoard (juce::Graphics& g)
{
    const auto& t = themeOf (*this);
    drawPanel (g, box(), rgb (22, 22, 27), col::edge, 6.0f);
    text (g, 30.0f, 314.0f, "MACROS", t.acc, 20.0f, W::displayBlack, -1, 0.5f);
    para (g, "One knob, many moves. Right-click any knob and pick Assign to Macro, then set how far it goes here. "
             "MIDI learn a macro to play it from your controller.", 30.0f, 342.0f, 112.0f, 8.8f, col::label);
    for (int k = 0; k < kNumMacros; ++k)
    {
        const juce::Rectangle<float> r (cardX4 (k), cardY, cardW4(), cardH);
        drawPanel (g, r, rgb (27, 27, 33), rgb (44, 44, 54), 6.0f);
        const auto& list = rows[(size_t) k];
        const float amt = shownVal[(size_t) k] / 100.0f;
        text (g, r.getX() + 8.0f, 402.0f, list.empty() ? "NOTHING ON IT" : juce::String ((int) list.size()) + " OF " + juce::String (kMacroSlots),
              col::muted, 6.3f, W::bold, -1, 0.6f);
        if (list.empty())
            para (g, "Right-click a knob anywhere and pick Assign to Macro " + juce::String (k + 1) + ".", r.getX() + 8.0f, 418.0f, r.getWidth() - 16.0f, 7.2f, col::muted);
        for (int i = 0; i < (int) list.size(); ++i)
        {
            const auto& row = list[(size_t) i];
            const float y = rowY (i);
            const auto* d = findDef (row.id);
            juce::String nm = d != nullptr ? juce::String (d->name).toUpperCase() : juce::String (row.id);
            if (nm.length() > 13) nm = nm.substring (0, 12) + ".";
            text (g, r.getX() + 8.0f, y, nm, col::text, 6.6f, W::bold, -1, 0.2f);
            const auto bar = depthBar (k, i);
            g.setColour (rgb (36, 36, 44)); g.fillRoundedRectangle (bar, 2.0f);
            const float mid = bar.getCentreX(), half = bar.getWidth() * 0.5f;
            const float x0 = std::min (mid, mid + half * row.depth), w = std::abs (half * row.depth);
            g.setColour (t.acc.withAlpha (0.55f)); g.fillRoundedRectangle (x0, bar.getY(), std::max (1.0f, w), bar.getHeight(), 2.0f);
            g.setColour (t.hi); g.fillRoundedRectangle (std::min (mid, mid + half * row.depth * amt), bar.getY(), std::max (1.0f, w * amt), bar.getHeight(), 2.0f);
            g.setColour (col::muted.withAlpha (0.6f)); g.fillRect (mid - 0.5f, bar.getY() - 1.0f, 1.0f, bar.getHeight() + 2.0f);
            const auto xb = removeBox (k, i);
            g.setColour (col::muted);
            g.drawLine (xb.getX() + 2.5f, xb.getY() + 2.5f, xb.getRight() - 2.5f, xb.getBottom() - 2.5f, 1.0f);
            g.drawLine (xb.getRight() - 2.5f, xb.getY() + 2.5f, xb.getX() + 2.5f, xb.getBottom() - 2.5f, 1.0f);
        }
    }
}

void MacroPanel::mouseDown (const juce::MouseEvent& e)
{
    const auto pos = e.position + getPosition().toFloat();
    dragMacro = dragRow = -1;
    for (int k = 0; k < kNumMacros; ++k)
        for (int i = 0; i < (int) rows[(size_t) k].size(); ++i)
        {
            if (removeBox (k, i).expanded (2.0f).contains (pos)) { proc.unassignMacro (rows[(size_t) k][(size_t) i].id); update(); return; }
            if (depthBar (k, i).expanded (3.0f, 4.0f).contains (pos))
            {
                dragMacro = k; dragRow = i; dragStart = rows[(size_t) k][(size_t) i].depth;
                return;
            }
        }
}

void MacroPanel::mouseDrag (const juce::MouseEvent& e)
{
    if (dragMacro < 0) return;
    auto& row = rows[(size_t) dragMacro][(size_t) dragRow];
    const float d = juce::jlimit (-1.0f, 1.0f, dragStart + (float) e.getDistanceFromDragStartX() / 60.0f - (float) e.getDistanceFromDragStartY() / 120.0f);
    row.depth = d;
    proc.setMacroDepth (dragMacro, row.slot, d);
    repaint();
}

void MacroPanel::mouseUp (const juce::MouseEvent&) { dragMacro = dragRow = -1; }

void MacroPanel::mouseDoubleClick (const juce::MouseEvent& e)
{
    const auto pos = e.position + getPosition().toFloat();
    for (int k = 0; k < kNumMacros; ++k)
        for (int i = 0; i < (int) rows[(size_t) k].size(); ++i)
            if (depthBar (k, i).expanded (3.0f, 4.0f).contains (pos))
            {
                auto& row = rows[(size_t) k][(size_t) i];
                row.depth = 0.5f;
                proc.setMacroDepth (k, row.slot, 0.5f);
                repaint();
                return;
            }
}


//============================================================================== MASTER
MasterPanel::MasterPanel (ToxnAudioProcessor& p, bool isTall)
    : proc (p), tall (isTall), squash (p.apvts, "squash_amt", "SQUASH"), mono (p.apvts, "mono_below", "SUB MONO"),
      width (p.apvts, "width", "WIDTH"), clip (p.apvts, "clip", "CLIP"),
      style (p.apvts, "squash_style", { "LIGHT", "MEDIUM", "HEAVY" })
{
    squash.titleSize = 8.0f; squash.valueSize = 11.0f; squash.brightValue = true; squash.titleH = 14; squash.valueH = 18;
    for (auto* k : { &mono, &width, &clip }) { k->titleSize = 7.0f; k->valueSize = 8.0f; k->titleColour = col::muted; k->noGlow(); }
    style.gap = 3; style.setFontSize (7.0f);
    for (auto* c : { (juce::Component*) &squash, (juce::Component*) &mono, (juce::Component*) &width, (juce::Component*) &clip, (juce::Component*) &style })
        addAndMakeVisible (c);
}

void MasterPanel::update()
{
    auto& e = proc.getEngine();
    for (int c = 0; c < 2; ++c)
    {
        const float v = juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (e.outPeakCh[(size_t) c].exchange (0.0f), -60.0f) + 48.0f) / 48.0f);
        auto& l = lvl[(size_t) c];
        l = v > l ? v : std::max (v, l - 0.025f);
        if (v >= pk[(size_t) c]) { pk[(size_t) c] = v; hold[(size_t) c] = 40; }
        else if (hold[(size_t) c] > 0) --hold[(size_t) c];
        else pk[(size_t) c] = std::max (l, pk[(size_t) c] - 0.015f);
    }
    repaint();
}

namespace
{
void placeKnob (Knob& k, float cx, float y, float r, float w)
{
    const float d = 2.0f * r + 2.0f, ww = std::max (w, d);
    const float th = k.showTitle ? (float) k.titleH : 0.0f, vh = k.showValue ? (float) k.valueH : 0.0f;
    k.setBounds (juce::Rectangle<float> (cx - ww * 0.5f, y, ww, th + d + vh).toNearestInt());
}
} // namespace

void MasterPanel::resized()
{
    const float cx = (float) getWidth() * 0.5f;
    if (tall)
    {
        placeKnob (squash, cx, 28.0f, 38.0f, 100.0f);
        style.setBounds (juce::roundToInt (cx - 92.0f), 166, 184, 18);
        placeKnob (mono, 38.0f, 244.0f, 10.0f, 60.0f);
        placeKnob (width, 104.0f, 244.0f, 10.0f, 60.0f);
        placeKnob (clip, 170.0f, 244.0f, 10.0f, 60.0f);
    }
    else
    {
        placeKnob (squash, cx, 26.0f, 24.0f, 80.0f);
        style.vertical = true;
        style.setBounds (14, 34, 58, 64);
        placeKnob (mono, 38.0f, 156.0f, 10.0f, 60.0f);
        placeKnob (width, 104.0f, 156.0f, 10.0f, 60.0f);
        placeKnob (clip, 170.0f, 156.0f, 10.0f, 60.0f);
    }
}

void MasterPanel::paint (juce::Graphics& g)
{
    const auto& t = themeOf (*this);
    const auto b = getLocalBounds().toFloat();
    drawPanel (g, b, col::panel.interpolatedWith (t.deep, 0.35f), col::edge.interpolatedWith (t.acc, 0.35f), 6.0f);
    text (g, 14.0f, 12.0f, "MASTER", col::text, 9.5f, W::extraBold, -1, 2.4f);
    text (g, b.getRight() - 14.0f, 13.0f, "after the chain", col::muted, 7.5f, W::medium, 1);
    const float cx = b.getCentreX();
    text (g, cx, tall ? 142.0f : 122.0f, "thick and even, the quiet parts come up", col::muted, 7.5f, W::medium, 0);

    // what SQUASH is doing to the lows, mids and highs, in a column on the right
    {
        auto& e = proc.getEngine();
        const float x = b.getRight() - 56.0f, y = tall ? 44.0f : 40.0f, h = tall ? 84.0f : 64.0f;
        static const char* band[] = { "L", "M", "H" };
        for (int k = 0; k < 3; ++k)
        {
            const juce::Rectangle<float> r (x + (float) k * 14.0f, y, 10.0f, h);
            drawPanel (g, r, col::well, rgb (36, 36, 44), 2.0f);
            const float gr = juce::jlimit (0.0f, 1.0f, std::abs (e.squashGr[k].load()) / 12.0f);
            if (gr > 0.001f)
            {
                g.setColour (t.acc.withAlpha (0.85f));
                g.fillRoundedRectangle (r.reduced (2.0f).withHeight ((r.getHeight() - 4.0f) * gr), 1.5f);
            }
            text (g, r.getCentreX(), r.getBottom() + 3.0f, band[k], col::muted, 5.6f, W::bold, 0);
        }
        text (g, x + 17.0f, y - 10.0f, "SQUASH NOW", col::muted, 5.6f, W::bold, 0, 0.3f);
    }

    g.setColour (col::edge.interpolatedWith (t.acc, 0.25f));
    g.fillRect (14.0f, tall ? 232.0f : 144.0f, b.getWidth() - 28.0f, 1.0f);

    // the output meters, bottom right
    const float mx = b.getRight() - 34.0f, my = tall ? 244.0f : 154.0f, mh = tall ? 48.0f : 44.0f;
    for (int c = 0; c < 2; ++c)
        segMeter (g, { mx + (float) c * 10.0f, my, 7.0f, mh }, lvl[(size_t) c], 12, t.lo, t.acc, juce::Colours::white, 1.2f,
                  pk[(size_t) c] > 0.02f ? pk[(size_t) c] : -1.0f);
    text (g, mx + 8.5f, my + mh + 3.0f, "OUT", col::muted, 6.5f, W::bold, 0);
}

//============================================================================== 808 CORE
CorePanel::CorePanel (ToxnAudioProcessor& p)
    : proc (p), wave (p.apvts, "osc_wave", { "SINE", "TRI", "SQR", "SAW", "FM" }),
      decay (p.apvts, "amp_decay", "DECAY"), drop (p.apvts, "drop_amt", "DROP"), time (p.apvts, "drop_time", "TIME"),
      click (p.apvts, "click", "CLICK"), level (p.apvts, "core_level", "LEVEL"), body (p.apvts, "body", "BODY")
{
    wave.gap = 4; wave.setFontSize (8.0f);
    body.noGlow();
    for (auto* k : { &decay, &drop, &time, &click, &level, &body }) { k->titleSize = 7.0f; k->valueSize = 8.5f; k->brightValue = true; k->titleH = 12; k->valueH = 14; }
    time.noGlow(); click.noGlow(); level.noGlow();
    drop.format = [] (float v) { return "+" + juce::String (juce::roundToInt (v)); };
    time.format = [] (float v) { return v >= 1000.0f ? juce::String (v / 1000.0f, 1) + "s" : juce::String (juce::roundToInt (v)) + "ms"; };
    decay.format = [this] (float v)
    {
        return v >= 1000.0f ? juce::String (v / 1000.0f, 1) + " s" : juce::String (juce::roundToInt (v)) + " ms";
    };
}

void CorePanel::paintBoard (juce::Graphics& g)
{
    const auto& t = themeOf (*this);
    drawPanel (g, box(), editorFill, col::edge, 6.0f);
    const float r = text (g, 30.0f, 538.0f, "808 CORE", t.acc, 9.5f, W::extraBold, -1, 1.6f);
    text (g, r + 10.0f, 539.0f, "the 808 itself: wave, drop and length", col::muted, 7.5f, W::medium);
    text (g, 30.0f, 582.0f, "PLAY IT FROM A MIDI CLIP.", col::muted, 7.0f, W::bold, -1, 0.6f);
    text (g, 30.0f, 594.0f, "Overlap notes and it glides.", col::label, 8.0f, W::medium);   // GLIDE ALWAYS lives in the 808 module
    text (g, 30.0f, 606.0f, "The oscillators and SUB are above.", col::label, 8.0f, W::medium);
}

void CorePanel::resized()
{
    put (wave, 30.0f, 556.0f, 176.0f, 16.0f);
    Knob* ks[] = { &decay, &drop, &time, &click, &level, &body };
    for (int j = 0; j < 6; ++j) putKnob (*ks[j], 236.0f + (float) j * 38.0f, 562.0f, 13.0f, 40.0f);
}

} // namespace toxn::ui
