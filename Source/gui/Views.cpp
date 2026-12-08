#include "Views.h"
#include "PluginProcessor.h"
#include "Presets.h"
#include "dsp/Modules.h"

namespace toxn::ui
{
namespace
{
juce::Colour rgb (int r, int g, int b, float a = 1.0f) { return juce::Colour ((juce::uint8) r, (juce::uint8) g, (juce::uint8) b, a); }
const juce::Colour panelFill = rgb (22, 22, 27), cardFill = rgb (27, 27, 33), cardEdge = rgb (44, 44, 54);

juce::String msText (float ms)
{
    return ms >= 1000.0f ? juce::String (ms / 1000.0f, ms >= 10000.0f ? 0 : 1) + " s" : juce::String (juce::roundToInt (ms)) + " ms";
}

juce::String upper (const std::string& s) { return juce::String (s).toUpperCase(); }

void place (Knob& k, float cx, float y, float r, float w)
{
    const float d = 2.0f * r + 2.0f, ww = std::max (w, d);
    const float th = k.showTitle ? (float) k.titleH : 0.0f, vh = k.showValue ? (float) k.valueH : 0.0f;
    k.setBounds (juce::Rectangle<float> (cx - ww * 0.5f, y, ww, th + d + vh).toNearestInt());
}

/** A small rounded pill with a label, lit or not. */
void pill (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& s, bool lit, const Theme& t)
{
    g.setColour (lit ? t.deep.interpolatedWith (t.acc, 0.2f) : rgb (30, 30, 37));
    g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
    g.setColour (lit ? t.acc.withAlpha (0.7f) : cardEdge);
    g.drawRoundedRectangle (r.reduced (0.5f), r.getHeight() * 0.5f, 1.0f);
    g.setColour (lit ? t.hi : col::muted);
    g.fillEllipse (r.getX() + 6.0f, r.getCentreY() - 2.0f, 4.0f, 4.0f);
    text (g, r.getX() + 13.0f, r.getCentreY() - 4.0f, s, lit ? col::text : col::label, 6.8f, W::bold, -1, 0.3f);
}
} // namespace

//============================================================================== VIEW BAR
ViewBar::ViewBar (ToxnAudioProcessor& p, std::function<void (bool)> cb) : proc (p), onView (std::move (cb))
{
    for (auto* b : { &simpleButton, &fullButton })
    {
        styleChip (*b, 10.0f);
        b->setClickingTogglesState (false);
        addAndMakeVisible (b);
    }
    simpleButton.setTooltip ("SIMPLE: five big knobs that each move several settings. Nothing you set in FULL is lost.");
    fullButton.setTooltip ("FULL: every setting, one panel at a time.");
    simpleButton.onClick = [this] { if (onView) onView (true); };
    fullButton.onClick = [this] { if (onView) onView (false); };
    for (auto* c : presetCategories())
    {
        auto* b = chips.add (new juce::TextButton (c));
        styleChip (*b, 8.0f);
        b->setTooltip (juce::String ("Pick a ") + juce::String (c).toLowerCase() + " preset.");
        const juce::String cat (c);
        b->onClick = [this, b, cat]
        {
            juce::PopupMenu m;
            m.addSectionHeader (cat);
            const auto& list = proc.getPresets();
            const int cur = proc.getPresetIndex();
            for (int i = 0; i < (int) list.size(); ++i)
                if (list[(size_t) i].factoryIndex >= 0 && list[(size_t) i].category.equalsIgnoreCase (cat))
                    m.addItem (i + 1, list[(size_t) i].name, true, i == cur);
            juce::Component::SafePointer<ViewBar> safe (this);
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (b), [safe] (int r)
            {
                if (safe != nullptr && r > 0) { safe->proc.loadPreset (r - 1); safe->update(); }
            });
        };
        addAndMakeVisible (b);
    }
    update();
}

void ViewBar::update()
{
    const bool simple = proc.isSimpleView();
    const int i = proc.getPresetIndex();
    const juce::String cat = i >= 0 ? proc.getPresets()[(size_t) i].category : juce::String();
    if (simple == shownSimple && cat == shownCategory && simpleButton.getToggleState() == simple) return;
    shownSimple = simple; shownCategory = cat;
    simpleButton.setToggleState (simple, juce::dontSendNotification);
    fullButton.setToggleState (! simple, juce::dontSendNotification);
    for (auto* b : chips) b->setToggleState (b->getButtonText().equalsIgnoreCase (cat), juce::dontSendNotification);
    repaint();
}

void ViewBar::resized()
{
    simpleButton.setBounds (0, 0, 90, 26);
    fullButton.setBounds (96, 0, 90, 26);
    static const int w[] = { 72, 72, 44, 52, 52 };
    int x = 586;
    for (int k = 0; k < chips.size(); ++k) { chips[k]->setBounds (x, 1, w[k], 24); x += w[k] + 8; }
}

void ViewBar::paint (juce::Graphics& g)
{
    text (g, 200.0f, 8.0f, shownSimple ? "Five big knobs, each moves several settings." : "Every setting, one panel at a time.",
          col::muted, 8.0f, W::medium);
    text (g, 576.0f, 9.0f, "SOUNDS", col::muted, 7.5f, W::bold, 1, 1.6f);
}

//============================================================================== SOUND row
namespace
{
const int rowModules[] = { kCore, kOscA, kOscB, kSub, kSample };
const char* rowLevelIds[] = { "core_level", "oa_level", "ob_level", "sub_level", "smp_level" };
}

SoundRow::SoundRow (ToxnAudioProcessor& p) : proc (p)
{
    for (int i = 0; i < 5; ++i)
    {
        auto* pw = power.add (new PowerButton (p.apvts, moduleOnId (rowModules[i])));
        addAndMakeVisible (pw);
        auto* k = levels.add (new Knob (p.apvts, rowLevelIds[i]));
        k->showTitle = false; k->valueSize = 7.5f; k->valueH = 12; k->noGlow();
        if (i == 4) k->format = [this] (float v) { return proc.getSample() == nullptr ? juce::String ("off") : juce::String (juce::roundToInt (v)) + " dB"; };
        else k->format = [] (float v) { return juce::String (juce::roundToInt (v)) + "%"; };
        addAndMakeVisible (k);
    }
}

juce::Rectangle<float> SoundRow::cardRect (int i) const
{
    const float w = ((float) getWidth() - 16.0f - 40.0f) / 5.0f;
    return { 8.0f + (float) i * (w + 10.0f), 24.0f, w, 50.0f };
}

juce::Rectangle<float> SoundRow::pickRect (int i) const
{
    const auto c = cardRect (i);
    return { c.getX() + 8.0f, c.getY() + 26.0f, c.getWidth() - 56.0f, 17.0f };
}

void SoundRow::resized()
{
    for (int i = 0; i < 5; ++i)
    {
        const auto c = cardRect (i);
        power[i]->setBounds (juce::Rectangle<float> (c.getRight() - 72.0f, c.getY() + 5.0f, 16.0f, 16.0f).toNearestInt());
        place (*levels[i], c.getRight() - 24.0f, c.getY() + 6.0f, 10.0f, 40.0f);
    }
}

juce::String SoundRow::pickText (int i) const
{
    switch (i)
    {
        case 0: return upper (def ("osc_wave").choices[(size_t) proc.getPlain ("osc_wave")]);
        case 1: case 2:
        {
            const int o = i - 1;
            const int type = (int) proc.getPlain (oscId (o, "type"));
            juce::String s;
            if (type == 0)
            {
                const int t = (int) proc.getPlain (oscId (o, "table"));
                auto tab = proc.currentWavetable (o);
                s = t == kUserTable && tab != nullptr ? tab->name.toUpperCase() : upper (def (oscId (o, "table")).choices[(size_t) t]);
            }
            else s = upper (def (oscId (o, "type")).choices[(size_t) type]);
            const int oct = (int) proc.getPlain (oscId (o, "oct")), semi = (int) proc.getPlain (oscId (o, "semi"));
            const int fine = juce::roundToInt (proc.getPlain (oscId (o, "fine")));
            if (oct != 0) s << "  " << (oct > 0 ? "+" : "") << oct << " oct";
            if (semi != 0) s << "  " << (semi > 0 ? "+" : "") << semi << " st";
            if (fine != 0) s << "  " << (fine > 0 ? "+" : "") << fine << " ct";
            return s;
        }
        case 3:
            return upper (def ("sub_wave").choices[(size_t) proc.getPlain ("sub_wave")]) + "  "
                 + upper (def ("sub_oct").choices[(size_t) proc.getPlain ("sub_oct")]);
        default:
            if (auto s = proc.getSample()) return s->name.toUpperCase();
            return "LOAD or drop";
    }
}

void SoundRow::update()
{
    juce::String sig;
    for (int i = 0; i < 5; ++i) sig << pickText (i) << (proc.getPlain (moduleOnId (rowModules[i])) > 0.5f ? "1" : "0") << "|";
    if (sig != shown) { shown = sig; repaint(); }
}

void SoundRow::paint (juce::Graphics& g)
{
    const auto& t = themeOf (*this);
    drawPanel (g, getLocalBounds().toFloat(), panelFill, col::edge, 6.0f);
    const float r = text (g, 14.0f, 8.0f, "SOUND", t.acc, 8.5f, W::extraBold, -1, 1.6f);
    text (g, r + 10.0f, 9.0f, "pick what plays, then blend it. FULL has every setting for each one.", col::muted, 7.5f, W::medium);
    for (int i = 0; i < 5; ++i)
    {
        const auto c = cardRect (i);
        const bool on = proc.getPlain (moduleOnId (rowModules[i])) > 0.5f;
        drawPanel (g, c, cardFill, on ? cardEdge.interpolatedWith (t.acc, 0.25f) : cardEdge, 5.0f);
        text (g, c.getX() + 9.0f, c.getY() + 7.0f, moduleTitle (rowModules[i]), on ? col::text : col::muted, 10.0f, W::extraBold, -1, 0.3f);
        const auto pr = pickRect (i);
        drawPanel (g, pr, rgb (18, 18, 22), cardEdge, 3.0f);
        g.setColour (on ? col::text : col::muted);
        g.setFont (LnF::inter (W::bold, 7.8f, 0.3f));
        g.drawFittedText (pickText (i), pr.reduced (6.0f, 0.0f).withTrimmedRight (10.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.8f);
        juce::Path arrow;
        arrow.addTriangle (pr.getRight() - 11.0f, pr.getCentreY() - 2.0f, pr.getRight() - 5.0f, pr.getCentreY() - 2.0f, pr.getRight() - 8.0f, pr.getCentreY() + 2.0f);
        g.setColour (col::label); g.fillPath (arrow);
    }
}

void SoundRow::mouseUp (const juce::MouseEvent& e)
{
    for (int i = 0; i < 5; ++i)
        if (pickRect (i).contains (e.position)) { openMenu (i); return; }
}

void SoundRow::openMenu (int i)
{
    juce::PopupMenu m;
    juce::Component::SafePointer<SoundRow> safe (this);
    const auto area = localAreaToGlobal (pickRect (i).toNearestInt());
    auto set = [this] (const std::string& id, float v) { proc.setParamPlain (id, v); };
    if (i == 0)
    {
        const auto& ch = def ("osc_wave").choices;
        const int cur = (int) proc.getPlain ("osc_wave");
        for (int k = 0; k < (int) ch.size(); ++k) m.addItem (k + 1, upper (ch[(size_t) k]), true, k == cur);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (area), [safe, set] (int r)
        {
            if (safe == nullptr || r <= 0) return;
            set ("osc_wave", (float) (r - 1));
            if (safe->proc.getPlain ("core_on") < 0.5f) set ("core_on", 1.0f);
        });
    }
    else if (i == 1 || i == 2)
    {
        const int o = i - 1;
        const int type = (int) proc.getPlain (oscId (o, "type")), table = (int) proc.getPlain (oscId (o, "table"));
        const auto& tabs = def (oscId (o, "table")).choices;
        m.addSectionHeader ("WAVETABLE");
        for (int k = 0; k < (int) tabs.size(); ++k)
        {
            if (k == kUserTable && proc.getUserWavetable() == nullptr) continue;
            m.addItem (100 + k, k == kUserTable ? "YOURS: " + proc.getUserWavetable()->name.toUpperCase() : upper (tabs[(size_t) k]),
                       true, type == 0 && table == k);
        }
        m.addItem (99, "Load your own WAV...");
        m.addSectionHeader ("CLASSIC");
        const auto& types = def (oscId (o, "type")).choices;
        for (int k = 1; k < (int) types.size(); ++k) m.addItem (200 + k, upper (types[(size_t) k]), true, type == k);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (area), [safe, set, o] (int r)
        {
            if (safe == nullptr || r <= 0) return;
            if (r == 99)
            {
                safe->chooser = std::make_unique<juce::FileChooser> ("Load a wavetable into TOXN",
                    juce::File::getSpecialLocation (juce::File::userMusicDirectory), "*.wav;*.aif;*.aiff;*.flac;*.ogg");
                safe->chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                    [safe, o] (const juce::FileChooser& fc)
                    {
                        if (safe != nullptr && fc.getResult().existsAsFile()) { safe->proc.loadWavetableFile (fc.getResult(), o); safe->update(); }
                    });
                return;
            }
            safe->proc.beginBulkEdit();
            if (r >= 200) set (oscId (o, "type"), (float) (r - 200));
            else { set (oscId (o, "type"), 0.0f); set (oscId (o, "table"), (float) (r - 100)); }
            if (safe->proc.getPlain (oscId (o, "on")) < 0.5f) set (oscId (o, "on"), 1.0f);
            safe->proc.endBulkEdit();
        });
    }
    else if (i == 3)
    {
        const int w = (int) proc.getPlain ("sub_wave"), oc = (int) proc.getPlain ("sub_oct");
        m.addSectionHeader ("WAVE");
        const auto& ws = def ("sub_wave").choices;
        for (int k = 0; k < (int) ws.size(); ++k) m.addItem (1 + k, upper (ws[(size_t) k]), true, k == w);
        m.addSectionHeader ("OCTAVE");
        const auto& os = def ("sub_oct").choices;
        for (int k = 0; k < (int) os.size(); ++k) m.addItem (11 + k, upper (os[(size_t) k]), true, k == oc);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (area), [safe, set] (int r)
        {
            if (safe == nullptr || r <= 0) return;
            if (r >= 11) set ("sub_oct", (float) (r - 11)); else set ("sub_wave", (float) (r - 1));
            if (safe->proc.getPlain ("sub_on") < 0.5f) set ("sub_on", 1.0f);
        });
    }
    else
    {
        if (proc.getSample() == nullptr) { chooseSample(); return; }
        m.addItem (1, "Load another sound...");
        m.addItem (2, "Clear the sample");
        m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (area), [safe] (int r)
        {
            if (safe == nullptr) return;
            if (r == 1) safe->chooseSample();
            else if (r == 2) { safe->proc.clearSample(); safe->update(); }
        });
    }
}

void SoundRow::chooseSample()
{
    chooser = std::make_unique<juce::FileChooser> ("Load a sound into TOXN's SAMPLE", juce::File::getSpecialLocation (juce::File::userMusicDirectory),
                                                   "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
    juce::Component::SafePointer<SoundRow> safe (this);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe] (const juce::FileChooser& fc)
    {
        if (safe != nullptr && fc.getResult().existsAsFile()) { safe->proc.loadSampleFile (fc.getResult()); safe->update(); }
    });
}

bool SoundRow::isInterestedInFileDrag (const juce::StringArray& files)
{
    return files.size() == 1 && juce::File (files[0]).hasFileExtension ("wav;aif;aiff;flac;ogg;mp3");
}

void SoundRow::filesDropped (const juce::StringArray& files, int x, int)
{
    if (files.isEmpty()) return;
    const juce::File f (files[0]);
    const float fx = (float) x;
    if (fx >= cardRect (1).getX() && fx < cardRect (3).getX())
        proc.loadWavetableFile (f, fx < cardRect (2).getX() ? 0 : 1);
    else
        proc.loadSampleFile (f);
    update();
}

//============================================================================== SIMPLE knobs
namespace
{
const char* simpleIds[] = { "simple_sub", "simple_punch", "simple_length", "simple_drive", "simple_tone" };
const char* simpleTitles[] = { "SUB", "PUNCH", "LENGTH", "DRIVE", "TONE" };
const char* simpleSubs[] = { "clean low end under it all", "the hit at the start", "short knock to long ring", "warmth up to grit", "dark to bright" };
const char* simpleDrives[5][3] = { { "SUB OSC", "MONO", "LOW KEEP" }, { "CLICK", "DROP", "ATTACK" }, { "DECAY", "RELEASE", "HOLD" },
                                   { "SATURATE", "CLIP", "BODY" }, { "CUTOFF", "RESO", "OSC MIX" } };
}

SimpleKnobs::SimpleKnobs (ToxnAudioProcessor& p) : proc (p)
{
    for (int i = 0; i < 5; ++i)
    {
        auto* k = knobs.add (new Knob (p.apvts, simpleIds[i]));
        k->showTitle = false; k->valueSize = 16.0f; k->valueH = 26; k->brightValue = true;
        k->track (2.0f).noGlow();
        k->setTooltip (def (simpleIds[i]).tip);
        k->format = [] (float v) { return juce::String (juce::roundToInt (v)) + "%"; };
        addAndMakeVisible (k);
    }
    knobs[2]->format = [this] (float v)
    {
        const float len = juce::jlimit (-1.0f, 1.0f, (v / 100.0f - 0.5f) * 2.0f);
        if (proc.getPlain ("amp_mode") > 0.5f)
            return "HOLD +" + msText (juce::jlimit (5.0f, 3000.0f, proc.getPlain ("amp_release") * std::exp2 (len * 1.3f)));
        return msText (juce::jlimit (50.0f, 10000.0f, proc.getPlain ("amp_decay") * std::exp2 (len * 2.0f)));
    };
}

void SimpleKnobs::resized()
{
    const float cw = (float) getWidth() / 5.0f;
    for (int i = 0; i < 5; ++i) place (*knobs[i], cw * ((float) i + 0.5f), 64.0f, 46.0f, cw - 10.0f);
}

void SimpleKnobs::update()
{
    bool changed = false;
    for (int i = 0; i < 5; ++i)
    {
        const float v = proc.getPlain (simpleIds[i]) + (i == 2 ? proc.getPlain ("amp_decay") * 0.001f + proc.getPlain ("amp_mode") * 7.0f : 0.0f);
        if (std::abs (v - shown[(size_t) i]) > 1.0e-4f) { shown[(size_t) i] = v; changed = true; }
    }
    if (changed) { repaint(); for (auto* k : knobs) k->repaint(); }
}

void SimpleKnobs::paint (juce::Graphics& g)
{
    const auto& t = themeOf (*this);
    drawPanel (g, getLocalBounds().toFloat(), panelFill, col::edge, 6.0f);
    const float cw = (float) getWidth() / 5.0f;
    for (int i = 0; i < 5; ++i)
    {
        const float cx = cw * ((float) i + 0.5f);
        if (i > 0) { g.setColour (cardEdge); g.fillRect (cw * (float) i, 22.0f, 1.0f, (float) getHeight() - 44.0f); }
        text (g, cx, 16.0f, simpleTitles[i], t.acc, 19.0f, W::displayBlack, 0, 0.6f);
        text (g, cx, 42.0f, simpleSubs[i], col::muted, 7.8f, W::medium, 0);
        const float v = proc.getPlain (simpleIds[i]) / 100.0f;
        const bool active = (i == 2 || i == 4) ? std::abs (v - 0.5f) > 0.005f : v > 0.005f;
        text (g, cx, 206.0f, "DRIVES", col::muted, 6.8f, W::bold, 0, 1.4f);
        // the three things it moves: two on the first line, one under them
        const auto& d = simpleDrives[i];
        float w[3];
        for (int k = 0; k < 3; ++k) w[k] = juce::GlyphArrangement::getStringWidth (LnF::inter (W::bold, 6.8f, 0.3f), d[k]) + 22.0f;
        const float x0 = cx - (w[0] + w[1] + 6.0f) * 0.5f;
        pill (g, { x0, 220.0f, w[0], 15.0f }, d[0], active, t);
        pill (g, { x0 + w[0] + 6.0f, 220.0f, w[1], 15.0f }, d[1], active, t);
        pill (g, { cx - w[2] * 0.5f, 240.0f, w[2], 15.0f }, d[2], active, t);
    }
}

//============================================================================== PLAY row
PlayRow::PlayRow (ToxnAudioProcessor& p) : proc (p)
{
    static const char* names[] = { "CUTOFF", "RESO", "DRIVE", "DROP", "DECAY", "GLIDE", "DETUNE", "SQUASH" };
    for (int i = 0; i < 8; ++i)
    {
        auto* k = knobs.add (new Knob (p.apvts, playRowId (i), names[i]));
        k->titleSize = 7.5f; k->valueSize = 9.0f; k->brightValue = true; k->titleH = 14; k->valueH = 16;
        k->setTooltip (juce::String (i + 1) + ": " + juce::String (def (playRowId (i)).tip) + " Knob " + juce::String (i + 1)
                       + " on a controller that maps the first eight parameters lands here.");
        addAndMakeVisible (k);
    }
    knobs[4]->format = [] (float v) { return msText (v); };
    knobs[5]->format = [] (float v) { return juce::String (juce::roundToInt (v)) + " ms"; };
    knobs[3]->format = [] (float v) { return "+" + juce::String (juce::roundToInt (v)) + " st"; };
    knobs[0]->format = [] (float v) { return v >= 1000.0f ? juce::String (v / 1000.0f, 2) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz"; };
    styleChip (learn, 8.0f);
    learn.setTooltip ("MIDI LEARN: then turn your controller's knobs one by one. Each lands on the next of these eight, in order. "
                      "Click again to stop.");
    learn.onClick = [this]
    {
        if (learnStep >= 0) { learnStep = -1; proc.cancelMidiLearn(); learn.setButtonText ("MIDI LEARN"); learn.setToggleState (false, juce::dontSendNotification); }
        else startLearning();
    };
    addAndMakeVisible (learn);
}

void PlayRow::startLearning()
{
    learnStep = 0;
    learnSeen = proc.learnCount();
    proc.startMidiLearn (playRowId (0));
    learn.setToggleState (true, juce::dontSendNotification);
    learn.setButtonText ("LEARNING 1/8");
}

void PlayRow::update()
{
    if (learnStep < 0) return;
    if (proc.learnCount() != learnSeen)
    {
        learnSeen = proc.learnCount();
        if (++learnStep >= 8)
        {
            learnStep = -1;
            learn.setButtonText ("MIDI LEARN");
            learn.setToggleState (false, juce::dontSendNotification);
        }
        else
        {
            proc.startMidiLearn (playRowId (learnStep));
            learn.setButtonText ("LEARNING " + juce::String (learnStep + 1) + "/8");
        }
        repaint();
    }
    else if (proc.learningParam() != playRowId (learnStep))
    {
        // learning was cancelled, or moved to another control with a right-click
        learnStep = -1;
        learn.setButtonText ("MIDI LEARN");
        learn.setToggleState (false, juce::dontSendNotification);
        repaint();
    }
}

void PlayRow::resized()
{
    learn.setBounds (14, 64, 110, 22);
    for (int i = 0; i < 8; ++i) place (*knobs[i], 224.0f + (float) i * 101.0f, 16.0f, 14.0f, 80.0f);
}

void PlayRow::paint (juce::Graphics& g)
{
    const auto& t = themeOf (*this);
    drawPanel (g, getLocalBounds().toFloat(), panelFill, col::edge, 6.0f);
    text (g, 14.0f, 14.0f, "PLAY", t.acc, 9.0f, W::extraBold, -1, 1.8f);
    text (g, 14.0f, 34.0f, "the 8 knobs on your keyboard land here", col::label, 7.8f, W::medium);
    g.setColour (cardEdge);
    g.fillRect (168.0f, 14.0f, 1.0f, (float) getHeight() - 28.0f);
    for (int i = 0; i < 8; ++i)
    {
        const auto kb = knobs[i]->getBounds().toFloat();
        const juce::Rectangle<float> b (kb.getX() + 4.0f, kb.getBottom() - 14.0f, 12.0f, 12.0f);
        const bool lit = learnStep == i;
        g.setColour (lit ? t.acc : t.deep.interpolatedWith (t.acc, 0.35f));
        g.fillRoundedRectangle (b, 2.5f);
        text (g, b.getCentreX(), b.getY() + 1.5f, juce::String (i + 1), lit ? juce::Colours::white : t.hi, 7.5f, W::extraBold, 0);
    }
}

//============================================================================== NOTE
NotePanel::NotePanel (ToxnAudioProcessor& p) : proc (p)
{
    for (auto& c : counts) c = 0;
    proc.keyboardState.addListener (this);
    setTooltip ("NOTE: the note you are playing and how in tune it is, so the 808 sits in key. "
                "Under it, the root your clip keeps coming back to. Double-click to start counting again.");
}

NotePanel::~NotePanel() { proc.keyboardState.removeListener (this); }

void NotePanel::handleNoteOn (juce::MidiKeyboardState*, int, int n, float) { counts[(size_t) (n % 12)].fetch_add (1); }

void NotePanel::mouseDoubleClick (const juce::MouseEvent&) { for (auto& c : counts) c = 0; shownText = {}; update(); }

void NotePanel::update()
{
    auto& e = proc.getEngine();
    if (e.envNow.load() > 0.001f || e.notesDown.load() > 0) note = e.pitchNow.load();
    juce::String sig = juce::String (note, 1);
    for (auto& c : counts) sig << "," << c.load();
    if (sig != shownText) { shownText = sig; repaint(); }
}

void NotePanel::paint (juce::Graphics& g)
{
    const auto& t = themeOf (*this);
    const auto b = getLocalBounds().toFloat();
    drawPanel (g, b, panelFill, col::edge, 6.0f);
    const float r = text (g, 14.0f, 10.0f, "NOTE", t.acc, 8.5f, W::extraBold, -1, 1.8f);
    text (g, r + 10.0f, 11.0f, "what you are playing, so the 808 sits in key", col::muted, 7.2f, W::medium);

    const bool have = note >= 0.0f;
    const int nearest = have ? juce::roundToInt (note) : -1;
    const float cents = have ? (note - (float) nearest) * 100.0f : 0.0f;
    static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    if (have)
    {
        // TOXN names octaves the way Ableton does: C3 is middle C
        const juce::String nm = juce::String (names[nearest % 12]) + juce::String (nearest / 12 - 2);
        text (g, 16.0f, 34.0f, nm, col::text, 34.0f, W::displayBlack);
        const float hz = 440.0f * std::exp2 ((note - 69.0f) / 12.0f);
        text (g, 104.0f, 38.0f, juce::String (hz, hz < 100.0f ? 2 : 1) + " Hz", col::text, 12.0f, W::bold);
    }
    else
    {
        text (g, 16.0f, 34.0f, "--", col::muted, 34.0f, W::displayBlack);
        text (g, 104.0f, 40.0f, "play a note", col::muted, 9.0f, W::medium);
    }
    // the root and key the notes you play point to
    int total = 0, root = 0;
    for (int k = 0; k < 12; ++k) { total += counts[(size_t) k].load(); if (counts[(size_t) k].load() > counts[(size_t) root].load()) root = k; }
    if (total > 0)
    {
        const bool minor = counts[(size_t) ((root + 3) % 12)].load() >= counts[(size_t) ((root + 4) % 12)].load();
        text (g, 104.0f, 58.0f, juce::String (names[root]) + (minor ? " minor" : " major") + "  \xc2\xb7  root of your clip", col::muted, 7.5f, W::medium);
    }

    // cents meter
    const float x0 = 22.0f, x1 = b.getRight() - 22.0f, y = 92.0f;
    g.setColour (cardEdge);
    g.fillRect (x0, y, x1 - x0, 1.0f);
    for (int k = 0; k <= 10; ++k)
    {
        const float x = x0 + (x1 - x0) * (float) k / 10.0f;
        g.fillRect (x, y - (k == 5 ? 4.0f : 2.0f), 1.0f, k == 5 ? 9.0f : 5.0f);
    }
    text (g, x0, y + 6.0f, "-50 ct", col::muted, 6.5f, W::medium, -1);
    text (g, x1, y + 6.0f, "+50 ct", col::muted, 6.5f, W::medium, 1);
    if (have)
    {
        const bool inTune = std::abs (cents) < 5.0f;
        const float x = x0 + (x1 - x0) * (0.5f + juce::jlimit (-0.5f, 0.5f, cents / 100.0f));
        drawGlow (g, { x - 4.0f, y - 4.0f, 9.0f, 9.0f }, t.acc, 3.0f, 4.0f, 1.0f);
        g.setColour (inTune ? t.acc : t.hi); g.fillEllipse (x - 4.0f, y - 4.0f, 9.0f, 9.0f);
        text (g, b.getCentreX(), y + 7.0f, inTune ? juce::String ("IN TUNE")
                                                 : (cents > 0 ? "+" : "") + juce::String (juce::roundToInt (cents)) + " ct",
              inTune ? t.acc : col::label, 7.0f, W::bold, 0, 0.6f);
    }
}

//============================================================================== MOD strip
ModStrip::ModStrip (ToxnAudioProcessor& p, std::function<void()> openMatrix)
    : proc (p), rate (p.apvts, "lfo_rate", { "1 BAR", "1/2", "1/4", "1/8", "1/8T", "1/16" }),
      wave (p.apvts, "lfo_wave", { "SIN", "TRI", "SAW", "SQR", "RND" }),
      lfoDepth (p.apvts, modId (kSrcLfo, kDestFilter), "LFO DEPTH"),
      envCut (p.apvts, modId (kSrcEnv, kDestFilter), "ENV > CUT"),
      wheelDrive (p.apvts, modId (kSrcWheel, kDestDrive), "WHEEL > DRIVE")
{
    rate.gap = 4; rate.setFontSize (7.5f);
    wave.gap = 4; wave.setFontSize (7.5f);
    for (auto* k : { &lfoDepth, &envCut, &wheelDrive }) { k->titleSize = 6.8f; k->valueSize = 8.0f; k->titleColour = col::muted; k->noGlow(); }
    styleChip (matrix, 7.5f);
    matrix.setTooltip ("MATRIX: route the LFO, the envelope, velocity and your mod wheel to anything, in the MOD panel above.");
    matrix.onClick = [openMatrix] { if (openMatrix) openMatrix(); };
    for (juce::Component* c : { (juce::Component*) &rate, (juce::Component*) &wave, (juce::Component*) &lfoDepth,
                                (juce::Component*) &envCut, (juce::Component*) &wheelDrive, (juce::Component*) &matrix })
        addAndMakeVisible (c);
}

void ModStrip::resized()
{
    rate.setBounds (196, 8, 252, 18);
    matrix.setBounds (456, 8, 62, 18);
    wave.setBounds (292, 33, 226, 17);
    place (lfoDepth, 324.0f, 54.0f, 9.0f, 64.0f);
    place (envCut, 404.0f, 54.0f, 9.0f, 64.0f);
    place (wheelDrive, 484.0f, 54.0f, 9.0f, 64.0f);
}

void ModStrip::update()
{
    const float ph = proc.getEngine().lfoPhase.load();
    if (std::abs (ph - phase) > 0.004f) { phase = ph; repaint (12, 32, 272, 64); }
}

void ModStrip::paint (juce::Graphics& g)
{
    const auto& t = themeOf (*this);
    drawPanel (g, getLocalBounds().toFloat(), panelFill, col::edge, 6.0f);
    const float r = text (g, 14.0f, 11.0f, "MOD", t.acc, 9.0f, W::extraBold, -1, 1.8f);
    text (g, r + 10.0f, 12.0f, "LFO, envelope, velocity and mod wheel", col::muted, 7.2f, W::medium);

    const juce::Rectangle<float> gr (12.0f, 34.0f, 270.0f, 60.0f);
    drawPanel (g, gr, col::well, rgb (36, 36, 44), 3.0f);
    const int w = (int) proc.getPlain ("lfo_wave");
    juce::Path p, fill;
    for (int i = 0; i <= 160; ++i)
    {
        const float x01 = (float) i / 160.0f;
        const float v = w == 4 ? (float) (((int) (x01 * 8.0f) * 37 + 5) % 11) / 10.0f : lfoShape (w, std::fmod (x01 * 2.0f, 1.0f));
        const float x = gr.getX() + 3.0f + (gr.getWidth() - 6.0f) * x01, y = gr.getBottom() - 6.0f - v * (gr.getHeight() - 20.0f);
        if (i == 0) { p.startNewSubPath (x, y); fill.startNewSubPath (x, gr.getBottom() - 3.0f); }
        p.lineTo (x, y); fill.lineTo (x, y);
    }
    fill.lineTo (gr.getRight() - 3.0f, gr.getBottom() - 3.0f);
    fill.closeSubPath();
    g.setColour (t.acc.withAlpha (0.12f)); g.fillPath (fill);
    strokeGlow (g, p, t.hi, 1.2f, 0.7f);
    const float px = gr.getX() + 3.0f + (gr.getWidth() - 6.0f) * 0.5f * juce::jlimit (0.0f, 1.0f, phase);
    g.setColour (juce::Colours::white.withAlpha (0.6f)); g.fillRect (px, gr.getY() + 2.0f, 1.0f, gr.getHeight() - 4.0f);
    text (g, gr.getX() + 6.0f, gr.getY() + 4.0f, "LFO", col::muted, 6.5f, W::bold, -1, 0.5f);
    // where the LFO goes most
    int best = -1; float most = 0.0f;
    for (int d = 0; d < kModDests; ++d)
    {
        const auto& df = def (modId (kSrcLfo, d));
        const float a = std::abs (proc.getPlain (modId (kSrcLfo, d))) / std::max (1.0f, df.max);
        if (a > most + 1.0e-4f) { most = a; best = d; }
    }
    static const char* to[] = { "PITCH", "POSITION", "CUTOFF", "DRIVE", "DETUNE", "LEVEL" };
    text (g, gr.getRight() - 6.0f, gr.getY() + 4.0f, best < 0 ? juce::String ("NOT ROUTED") : "TO: " + juce::String (to[best]),
          best < 0 ? col::muted : col::label, 6.5f, W::bold, 1, 0.5f);
}
} // namespace toxn::ui
