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
    simpleButton.setTooltip ("SIMPLE: the 808 picker and eight big knobs, the same 8 as your S49. Nothing you set in FULL is lost.");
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
    text (g, 200.0f, 8.0f, shownSimple ? "Eight big knobs, the same 8 as your S49." : "Every setting, one panel at a time.",
          col::muted, 8.0f, W::medium);
    text (g, 576.0f, 9.0f, "SOUNDS", col::muted, 7.5f, W::bold, 1, 1.6f);
}

//============================================================================== 808 SOUND row
namespace
{
const char* const kindNames[] = { "LONG", "PUNCHY", "DIRTY", "YOURS" };

juce::String noteName (float midi)
{
    const int n = (int) std::lround (midi);
    // Live's names: MIDI 36 is C1
    return juce::MidiMessage::getMidiNoteName (n, true, true, 3);
}
}

Sound808Row::Sound808Row (ToxnAudioProcessor& p)
    : proc (p), power808 (p.apvts, "core_on"), powerA (p.apvts, "oa_on"), powerB (p.apvts, "ob_on"), powerSub (p.apvts, "sub_on"),
      powerOwn (p.apvts, "smp_on"), levelA (p.apvts, "oa_level"), levelB (p.apvts, "ob_level"), levelSub (p.apvts, "sub_level"),
      levelOwn (p.apvts, "smp_level")
{
    for (auto* c : std::initializer_list<juce::Component*> { &power808, &powerA, &powerB, &powerSub, &powerOwn }) addAndMakeVisible (c);
    for (auto* k : { &levelA, &levelB, &levelSub, &levelOwn })
    {
        k->showTitle = false; k->valueSize = 7.5f; k->valueH = 12; k->noGlow();
        k->format = [] (float v) { return juce::String (juce::roundToInt (v)) + "%"; };
        addAndMakeVisible (k);
    }
    levelOwn.format = [this] (float v) { return proc.getSample() == nullptr ? juce::String ("off") : juce::String (juce::roundToInt (v)) + " dB"; };
    power808.setTooltip ("Turns the 808 on or off.");
    for (auto* b : { &prev, &next }) { styleChip (*b, 10.0f); addAndMakeVisible (b); }
    prev.setTooltip ("The 808 before this one.");
    next.setTooltip ("The next 808.");
    prev.onClick = [this] { step808 (-1); };
    next.onClick = [this] { step808 (1); };
    for (auto* k : kindNames)
    {
        auto* b = kinds.add (new juce::TextButton (k));
        styleChip (*b, 7.5f);
        const juce::String kind (k);
        b->setTooltip (kind == "YOURS" ? juce::String ("Your own 808s: WAV files in Documents/McEastlandAudio/TOXN/808s.")
                                       : "Only " + kind.toLowerCase() + " 808s when you step with < and >.");
        b->onClick = [this, kind]
        {
            if (kindPick == kind) { kindPick = {}; update(); return; }
            kindPick = kind;
            // jump to the first one of that kind, unless this one already is
            for (const auto& s : proc.list808())
                if (s.kind == kind)
                {
                    const auto cur = proc.current808();
                    bool already = false;
                    for (const auto& t : proc.list808())
                        if (t.kind == kind && (t.model >= 0 ? t.name : "YOURS:" + t.name) == cur) already = true;
                    if (! already) proc.pick808 (s);
                    break;
                }
            update();
        };
        addAndMakeVisible (b);
    }
    for (auto* b : { &tuneOn, &tuneOff })
    {
        styleChip (*b, 7.5f);
        b->setClickingTogglesState (false);
        addAndMakeVisible (b);
    }
    tuneOn.setTooltip ("AUTO TUNE: finds your WAV's note and tunes it, so the key you play is the note you hear.");
    tuneOff.setTooltip ("Plays your WAV as it was recorded: C1 plays it at its own pitch.");
    tuneOn.onClick = [this] { proc.setAutoTune (true); update(); };
    tuneOff.onClick = [this] { proc.setAutoTune (false); update(); };
    update();
}

juce::Rectangle<float> Sound808Row::tile (int i) const
{
    if (i == 0) return { 10.0f, 24.0f, 530.0f, 84.0f };
    const float w = ((float) getWidth() - 10.0f - 550.0f - 20.0f) / 3.0f;
    return { 550.0f + (float) (i - 1) * (w + 10.0f), 24.0f, w, 84.0f };
}

juce::Rectangle<float> Sound808Row::nameBox() const { const auto t = tile (0); return { t.getX() + 86.0f, t.getY() + 4.0f, 210.0f, 28.0f }; }
juce::Rectangle<float> Sound808Row::waveBox() const { const auto t = tile (0); return { t.getX() + 10.0f, t.getY() + 38.0f, 300.0f, 40.0f }; }
juce::Rectangle<float> Sound808Row::subPick() const { const auto t = tile (2); return { t.getX() + 8.0f, t.getY() + 34.0f, t.getWidth() - 58.0f, 18.0f }; }
juce::Rectangle<float> Sound808Row::ownBox() const { const auto t = tile (3); return { t.getX() + 8.0f, t.getY() + 34.0f, t.getWidth() - 58.0f, 18.0f }; }

bool Sound808Row::sampleIs808() const { return proc.current808().startsWith ("YOURS:") && proc.getSample() != nullptr; }

void Sound808Row::resized()
{
    const auto t0 = tile (0);
    power808.setBounds (juce::Rectangle<float> (t0.getX() + 38.0f, t0.getY() + 10.0f, 16.0f, 16.0f).toNearestInt());
    prev.setBounds (juce::Rectangle<float> (t0.getX() + 62.0f, t0.getY() + 8.0f, 20.0f, 20.0f).toNearestInt());
    next.setBounds (juce::Rectangle<float> (t0.getX() + 300.0f, t0.getY() + 8.0f, 20.0f, 20.0f).toNearestInt());
    const float kw[] = { 38.0f, 50.0f, 42.0f, 44.0f };
    float x = t0.getX() + 330.0f;
    for (int i = 0; i < 4; ++i) { kinds[i]->setBounds (juce::Rectangle<float> (x, t0.getY() + 10.0f, kw[i], 17.0f).toNearestInt()); x += kw[i] + 4.0f; }
    tuneOn.setBounds (juce::Rectangle<float> (t0.getX() + 322.0f, t0.getY() + 60.0f, 72.0f, 17.0f).toNearestInt());
    tuneOff.setBounds (juce::Rectangle<float> (t0.getX() + 398.0f, t0.getY() + 60.0f, 36.0f, 17.0f).toNearestInt());

    const auto t1 = tile (1);
    powerA.setBounds (juce::Rectangle<float> (t1.getX() + 8.0f, t1.getY() + 30.0f, 14.0f, 14.0f).toNearestInt());
    powerB.setBounds (juce::Rectangle<float> (t1.getCentreX() + 4.0f, t1.getY() + 30.0f, 14.0f, 14.0f).toNearestInt());
    place (levelA, t1.getX() + t1.getWidth() * 0.25f + 8.0f, t1.getY() + 34.0f, 12.0f, 40.0f);
    place (levelB, t1.getX() + t1.getWidth() * 0.75f + 8.0f, t1.getY() + 34.0f, 12.0f, 40.0f);
    const auto t2 = tile (2), t3 = tile (3);
    powerSub.setBounds (juce::Rectangle<float> (t2.getRight() - 24.0f, t2.getY() + 6.0f, 16.0f, 16.0f).toNearestInt());
    powerOwn.setBounds (juce::Rectangle<float> (t3.getRight() - 24.0f, t3.getY() + 6.0f, 16.0f, 16.0f).toNearestInt());
    place (levelSub, t2.getRight() - 25.0f, t2.getY() + 30.0f, 13.0f, 42.0f);
    place (levelOwn, t3.getRight() - 25.0f, t3.getY() + 30.0f, 13.0f, 42.0f);
}

juce::String Sound808Row::filterKind() const { return kindPick; }

void Sound808Row::step808 (int delta)
{
    const auto all = proc.list808();
    std::vector<const ToxnAudioProcessor::Sound808*> list;
    for (const auto& s : all) if (kindPick.isEmpty() || s.kind == kindPick) list.push_back (&s);
    if (list.empty()) return;
    const auto cur = proc.current808();
    int idx = -1;
    for (int i = 0; i < (int) list.size(); ++i)
        if ((list[(size_t) i]->model >= 0 ? list[(size_t) i]->name : "YOURS:" + list[(size_t) i]->name) == cur) idx = i;
    const int n = (int) list.size();
    idx = idx < 0 ? (delta > 0 ? 0 : n - 1) : ((idx + delta) % n + n) % n;
    proc.pick808 (*list[(size_t) idx]);
    update();
}

void Sound808Row::chooseFile (bool as808)
{
    chooser = std::make_unique<juce::FileChooser> (as808 ? "Load a WAV as TOXN's 808" : "Load a sound into TOXN's SAMPLE layer",
                                                   juce::File::getSpecialLocation (juce::File::userMusicDirectory),
                                                   "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
    juce::Component::SafePointer<Sound808Row> safe (this);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe, as808] (const juce::FileChooser& fc)
    {
        if (safe == nullptr || ! fc.getResult().existsAsFile()) return;
        const auto f = fc.getResult();
        if (as808) safe->proc.pick808 ({ f.getFileNameWithoutExtension(), "YOURS", -1, f });
        else safe->proc.loadSampleFile (f);
        safe->update();
    });
}

void Sound808Row::open808Menu()
{
    juce::PopupMenu m;
    const auto all = proc.list808();
    const auto cur = proc.current808();
    for (const juce::String kind : { "LONG", "PUNCHY", "DIRTY", "YOURS" })
    {
        m.addSectionHeader (kind == "YOURS" ? juce::String ("YOURS (Documents/McEastlandAudio/TOXN/808s)") : kind);
        bool any = false;
        for (int i = 0; i < (int) all.size(); ++i)
            if (all[(size_t) i].kind == kind)
            {
                any = true;
                const auto& s = all[(size_t) i];
                m.addItem (i + 1, s.name, true, (s.model >= 0 ? s.name : "YOURS:" + s.name) == cur);
            }
        if (! any && kind == "YOURS") m.addItem (-1, "none yet", false, false);
    }
    m.addSeparator();
    m.addItem (9001, "Add your own 808s... (opens the folder)");
    m.addItem (9002, "Load a WAV as the 808...");
    juce::Component::SafePointer<Sound808Row> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (nameBox().toNearestInt())), [safe, all] (int r)
    {
        if (safe == nullptr || r <= 0) return;
        if (r == 9001) { ToxnAudioProcessor::folder808().startAsProcess(); return; }
        if (r == 9002) { safe->chooseFile (true); return; }
        if (r - 1 < (int) all.size()) { safe->proc.pick808 (all[(size_t) (r - 1)]); safe->update(); }
    });
}

void Sound808Row::openSubMenu()
{
    juce::PopupMenu m;
    const int w = (int) proc.getPlain ("sub_wave"), oc = (int) proc.getPlain ("sub_oct");
    m.addSectionHeader ("WAVE");
    const auto& ws = def ("sub_wave").choices;
    for (int k = 0; k < (int) ws.size(); ++k) m.addItem (1 + k, upper (ws[(size_t) k]), true, k == w);
    m.addSectionHeader ("OCTAVE");
    const auto& os = def ("sub_oct").choices;
    for (int k = 0; k < (int) os.size(); ++k) m.addItem (11 + k, upper (os[(size_t) k]), true, k == oc);
    juce::Component::SafePointer<Sound808Row> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (subPick().toNearestInt())), [safe] (int r)
    {
        if (safe == nullptr || r <= 0) return;
        if (r >= 11) safe->proc.setParamPlain ("sub_oct", (float) (r - 11)); else safe->proc.setParamPlain ("sub_wave", (float) (r - 1));
        if (safe->proc.getPlain ("sub_on") < 0.5f) safe->proc.setParamPlain ("sub_on", 1.0f);
        safe->update();
    });
}

void Sound808Row::openOwnMenu()
{
    if (proc.getSample() == nullptr) { chooseFile (false); return; }
    juce::PopupMenu m;
    m.addItem (1, "Load another sound...");
    m.addItem (2, sampleIs808() ? "Clear it (your WAV is the 808 right now)" : "Clear the sample");
    juce::Component::SafePointer<Sound808Row> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (ownBox().toNearestInt())), [safe] (int r)
    {
        if (safe == nullptr) return;
        if (r == 1) safe->chooseFile (false);
        else if (r == 2) { safe->proc.clearSample(); safe->update(); }
    });
}

void Sound808Row::mouseUp (const juce::MouseEvent& e)
{
    if (nameBox().contains (e.position)) open808Menu();
    else if (subPick().contains (e.position)) openSubMenu();
    else if (ownBox().contains (e.position)) openOwnMenu();
}

bool Sound808Row::isInterestedInFileDrag (const juce::StringArray& files)
{
    return files.size() == 1 && juce::File (files[0]).hasFileExtension ("wav;aif;aiff;flac;ogg;mp3");
}

void Sound808Row::filesDropped (const juce::StringArray& files, int x, int)
{
    if (files.isEmpty()) return;
    const juce::File f (files[0]);
    if ((float) x < tile (1).getX()) proc.pick808 ({ f.getFileNameWithoutExtension(), "YOURS", -1, f });
    else if ((float) x < tile (2).getX()) proc.loadWavetableFile (f, 0);
    else proc.loadSampleFile (f);
    update();
}

void Sound808Row::update()
{
    for (int i = 0; i < kinds.size(); ++i) kinds[i]->setToggleState (kindPick == kindNames[i], juce::dontSendNotification);
    const bool yours = sampleIs808();
    const bool at = proc.getPlain ("smp_autotune") > 0.5f;
    tuneOn.setVisible (yours); tuneOff.setVisible (yours);
    power808.setVisible (! yours);   // your WAV is the 808: YOUR OWN's power turns it on and off
    tuneOn.setToggleState (at, juce::dontSendNotification);
    tuneOff.setToggleState (! at, juce::dontSendNotification);
    auto sd = proc.getSample();
    if (sd.get() != peaksOf)
    {
        peaksOf = sd.get();
        peaks.clear();
        if (sd != nullptr && ! sd->samples.empty())
        {
            const int n = 150, len = (int) sd->samples.size();
            const int span = std::min (len, (int) (sd->sampleRate * 1.6));
            for (int i = 0; i < n; ++i)
            {
                float pk = 0.0f;
                for (int k = span * i / n; k < span * (i + 1) / n; ++k) pk = std::max (pk, std::abs (sd->samples[(size_t) k]));
                peaks.push_back (pk);
            }
            const float mx = *std::max_element (peaks.begin(), peaks.end());
            if (mx > 0.0f) for (auto& p : peaks) p /= mx;
        }
    }
    juce::String sig;
    sig << proc.current808() << "|" << kindPick << "|" << (yours ? 1 : 0) << (at ? 1 : 0) << proc.getSamplePitch() << "|";
    for (const char* id : { "core_on", "osc_wave", "osc_shape", "body", "amp_decay", "amp_sustain", "drop_amt", "oa_on", "ob_on", "sub_on", "smp_on",
                            "sub_wave", "sub_oct", "smp_tune", "smp_root" })
        sig << proc.getPlain (id) << ",";
    if (sd != nullptr) sig << sd->name;
    if (sig != shown) { shown = sig; repaint(); }
}

void Sound808Row::paint (juce::Graphics& g)
{
    const auto& t = themeOf (*this);
    drawPanel (g, getLocalBounds().toFloat(), panelFill, col::edge, 6.0f);
    const float r = text (g, 14.0f, 8.0f, "808 SOUND", t.acc, 8.5f, W::extraBold, -1, 1.6f);
    text (g, r + 10.0f, 9.0f, "pick your 808, then layer on top. FULL has every setting.", col::muted, 7.5f, W::medium);

    //--- the 808
    const auto t0 = tile (0);
    const bool yours = sampleIs808();
    const bool on808 = yours ? proc.getPlain ("smp_on") > 0.5f : proc.getPlain ("core_on") > 0.5f;
    drawPanel (g, t0, cardFill, on808 ? cardEdge.interpolatedWith (t.acc, 0.35f) : cardEdge, 5.0f);
    text (g, t0.getX() + 10.0f, t0.getY() + 9.0f, "808", on808 ? col::text : col::muted, 13.0f, W::displayBlack, -1, 0.4f);
    const auto nb = nameBox();
    drawPanel (g, nb, rgb (18, 18, 22), cardEdge.interpolatedWith (t.acc, 0.3f), 4.0f);
    auto cur = proc.current808();
    juce::String name = cur.startsWith ("YOURS:") ? cur.fromFirstOccurrenceOf ("YOURS:", false, false) : cur;
    if (name.isEmpty()) name = "Your own setting";
    juce::String kind = yours ? "YOURS" : juce::String();
    int pos = 0, count = 0;
    {
        const auto all = proc.list808();
        for (const auto& s : all)
        {
            if (! kindPick.isEmpty() && s.kind != kindPick) continue;
            ++count;
            if ((s.model >= 0 ? s.name : "YOURS:" + s.name) == cur) { pos = count; kind = s.kind; }
        }
    }
    g.setColour (col::text);
    g.setFont (LnF::inter (W::extraBold, 10.5f, 0.2f));
    g.drawFittedText (name.toUpperCase(), juce::Rectangle<float> (nb.getX() + 8.0f, nb.getY() + 2.0f, nb.getWidth() - 24.0f, 15.0f).toNearestInt(),
                      juce::Justification::centredLeft, 1, 0.8f);
    juce::String sub = kind.isEmpty() ? juce::String ("not one of the list") : kind;
    if (pos > 0) sub << "  .  " << pos << " of " << count;
    if (cur.isEmpty()) sub = "pick one, or turn the knobs";
    text (g, nb.getX() + 8.0f, nb.getY() + 17.0f, sub, col::muted, 6.8f, W::bold, -1, 0.4f);
    juce::Path arrow;
    arrow.addTriangle (nb.getRight() - 12.0f, nb.getCentreY() - 2.0f, nb.getRight() - 5.0f, nb.getCentreY() - 2.0f, nb.getRight() - 8.5f, nb.getCentreY() + 2.0f);
    g.setColour (col::label); g.fillPath (arrow);

    // the wave: your WAV's outline, or TOXN's 808 drawn from its settings
    const auto wb = waveBox();
    drawPanel (g, wb, rgb (16, 16, 20), cardEdge, 4.0f);
    g.setColour (cardEdge); g.fillRect (wb.getX() + 4.0f, wb.getCentreY(), wb.getWidth() - 8.0f, 1.0f);
    juce::Path wave;
    const float h = wb.getHeight() * 0.42f;
    if (yours && ! peaks.empty())
    {
        const int n = (int) peaks.size();
        for (int i = 0; i < n; ++i)
        {
            const float x = wb.getX() + 6.0f + (wb.getWidth() - 12.0f) * (float) i / (float) (n - 1);
            g.setColour (t.acc.withAlpha (on808 ? 0.85f : 0.35f));
            g.fillRect (x, wb.getCentreY() - peaks[(size_t) i] * h, 1.2f, std::max (1.0f, 2.0f * peaks[(size_t) i] * h));
        }
    }
    else
    {
        float cyc[64];
        oscCycle ((int) proc.getPlain ("osc_wave"), proc.getPlain ("osc_shape") / 100.0f, proc.getPlain ("body") / 100.0f, cyc, 64);
        const float decay = std::max (50.0f, proc.getPlain ("amp_decay")), sus = proc.getPlain ("amp_sustain") / 100.0f;
        const float drop = proc.getPlain ("drop_amt");
        const int n = 600;
        const float seconds = 1.6f;
        double phase = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const float tt = seconds * (float) i / (float) (n - 1);
            const float env = sus + (1.0f - sus) * std::exp (-tt * 4600.0f / decay);
            const float hz = 9.0f * std::exp2 (drop / 12.0f * std::exp (-tt * 22.0f));
            phase += hz / (float) n * seconds * 1.0;
            const float s = cyc[(int) (std::fmod (phase, 1.0) * 64.0) & 63] * env;
            const float x = wb.getX() + 6.0f + (wb.getWidth() - 12.0f) * (float) i / (float) (n - 1);
            const float y = wb.getCentreY() - s * h;
            if (i == 0) wave.startNewSubPath (x, y); else wave.lineTo (x, y);
        }
        g.setColour (t.acc.withAlpha (on808 ? 0.9f : 0.35f));
        g.strokePath (wave, juce::PathStrokeType (1.3f));
    }

    // pitch
    const float px = t0.getX() + 322.0f;
    text (g, px, t0.getY() + 38.0f, "PITCH", col::muted, 6.8f, W::bold, -1, 1.4f);
    if (yours)
    {
        const float note = proc.getSamplePitch();
        if (note < 0.0f) text (g, px, t0.getY() + 48.0f, "no clear note found, plays as is", col::label, 7.8f, W::bold);
        else
        {
            const int cents = juce::roundToInt ((note - std::round (note)) * 100.0f);
            juce::String s = "found " + noteName (note);
            if (cents != 0) s << " " << (cents > 0 ? "+" : "") << cents << " ct";
            s << (proc.getPlain ("smp_autotune") > 0.5f ? ", tuned to your keys" : ", as recorded");
            text (g, px, t0.getY() + 48.0f, s, col::text, 7.8f, W::bold);
        }
    }
    else
    {
        text (g, px, t0.getY() + 48.0f, "IN TUNE", t.hi, 9.0f, W::extraBold, -1, 0.6f);
        text (g, px, t0.getY() + 61.0f, "TOXN's own 808 plays the note you play", col::muted, 7.2f, W::medium);
    }

    //--- SYNTH, SUB, YOUR OWN
    const char* titles[] = { "", "SYNTH", "SUB", "YOUR OWN" };
    for (int i = 1; i < 4; ++i)
    {
        const auto c = tile (i);
        const bool on = i == 1 ? (proc.getPlain ("oa_on") > 0.5f || proc.getPlain ("ob_on") > 0.5f)
                               : proc.getPlain (i == 2 ? "sub_on" : "smp_on") > 0.5f && ! (i == 3 && yours);
        drawPanel (g, c, cardFill, on ? cardEdge.interpolatedWith (t.acc, 0.25f) : cardEdge, 5.0f);
        text (g, c.getX() + 9.0f, c.getY() + 8.0f, titles[i], on ? col::text : col::muted, 10.0f, W::extraBold, -1, 0.3f);
    }
    const auto t1 = tile (1);
    text (g, t1.getX() + 26.0f, t1.getY() + 31.0f, "A", col::label, 8.0f, W::extraBold);
    text (g, t1.getCentreX() + 22.0f, t1.getY() + 31.0f, "B", col::label, 8.0f, W::extraBold);
    text (g, t1.getX() + 9.0f, t1.getY() + 20.0f, "layers on top", col::muted, 6.8f, W::medium);
    text (g, tile (2).getX() + 9.0f, tile (2).getY() + 20.0f, "clean low end", col::muted, 6.8f, W::medium);
    text (g, tile (3).getX() + 9.0f, tile (3).getY() + 20.0f, "a sample on top", col::muted, 6.8f, W::medium);
    auto drawPick = [&] (juce::Rectangle<float> pr, const juce::String& s, bool on)
    {
        drawPanel (g, pr, rgb (18, 18, 22), cardEdge, 3.0f);
        g.setColour (on ? col::text : col::muted);
        g.setFont (LnF::inter (W::bold, 7.4f, 0.3f));
        g.drawFittedText (s, pr.reduced (5.0f, 0.0f).withTrimmedRight (9.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.75f);
        juce::Path a;
        a.addTriangle (pr.getRight() - 10.0f, pr.getCentreY() - 2.0f, pr.getRight() - 4.0f, pr.getCentreY() - 2.0f, pr.getRight() - 7.0f, pr.getCentreY() + 2.0f);
        g.setColour (col::label); g.fillPath (a);
    };
    drawPick (subPick(), upper (def ("sub_wave").choices[(size_t) proc.getPlain ("sub_wave")]) + "  "
                       + upper (def ("sub_oct").choices[(size_t) proc.getPlain ("sub_oct")]), proc.getPlain ("sub_on") > 0.5f);
    auto sd = proc.getSample();
    drawPick (ownBox(), yours ? juce::String ("THE 808 NOW") : sd != nullptr ? sd->name.toUpperCase() : juce::String ("LOAD or drop"),
              proc.getPlain ("smp_on") > 0.5f && ! yours);
}

//============================================================================== SHAPE: the eight knobs
namespace
{
const char* const shapeTitles[] = { "PUNCH", "SUSTAIN", "RELEASE", "GLIDE", "DRIVE", "TONE", "COMP", "SUB" };
const char* const shapeSubs[] = { "the hit at the start", "how much it holds", "the tail after you let go", "slides between notes",
                                  "warmth up to grit", "dark to bright", "thick and even", "clean low end" };
const char* const shapeNotes[] = { "click and drop move with it", "ONE-SHOT plays it all out", "SYNC locks it to the tempo", "ALWAYS slides every note",
                                   "the flavour of the drive", "moves the filter", "DUCK makes room for a kick", "kept in mono" };
}

ShapeKnobs::ShapeKnobs (ToxnAudioProcessor& p)
    : proc (p), noteMode (p.apvts, "note_mode", { "HOLD", "ONE-SHOT" }), relSync (p.apvts, "rel_sync", { "FREE", "SYNC" }),
      glideMode (p.apvts, "glide_mode", { "LEGATO", "ALWAYS" }), flavour (p.apvts, "drv_type"), duck (p.apvts, "duck_on", "DUCK")
{
    for (int i = 0; i < 8; ++i)
    {
        auto* k = knobs.add (new Knob (p.apvts, playRowId (i)));
        k->showTitle = false; k->valueSize = 13.0f; k->valueH = 22; k->brightValue = true;
        k->track (2.0f).noGlow();
        k->setTooltip (juce::String (i + 1) + ": " + juce::String (def (playRowId (i)).tip) + " Knob " + juce::String (i + 1) + " on your S49.");
        k->format = [] (float v) { return juce::String (juce::roundToInt (v)) + "%"; };
        addAndMakeVisible (k);
    }
    knobs[2]->format = [this] (float v)
    {
        if (proc.getPlain ("rel_sync") > 0.5f) return juce::String (releaseSyncName (releaseSyncIndex (v)));
        return msText (v);
    };
    knobs[3]->format = [] (float v) { return juce::roundToInt (v) == 0 ? juce::String ("OFF") : juce::String (juce::roundToInt (v)) + " ms"; };
    knobs[6]->format = [] (float v) { return juce::roundToInt (v) == 0 ? juce::String ("OFF") : juce::String (juce::roundToInt (v)) + "%"; };
    knobs[5]->format = [] (float v)
    {
        const int d = juce::roundToInt (v) - 50;
        return d == 0 ? juce::String ("CENTRE") : d < 0 ? "DARK " + juce::String (-d * 2) : "BRIGHT " + juce::String (d * 2);
    };
    for (auto* c : { &noteMode, &relSync, &glideMode }) { c->gap = 3; c->setFontSize (7.2f); addAndMakeVisible (c); }
    for (auto* b : noteMode.buttons) b->setTooltip ("HOLD: the 808 stops when you let go (after RELEASE). ONE-SHOT: it plays out however short you play it.");
    for (auto* b : relSync.buttons) b->setTooltip ("SYNC: RELEASE snaps to note lengths of your song's tempo, from 1/32 to 2 bars.");
    for (auto* b : glideMode.buttons) b->setTooltip ("LEGATO: slides only when notes overlap. ALWAYS: every note slides from the last one.");
    flavour.format = [] (int i) { return upper (driveTypes()[(size_t) juce::jlimit (0, (int) driveTypes().size() - 1, i)]); };
    flavour.fontSize = 7.8f;
    flavour.setTooltip ("The flavour of DRIVE: TAPE, TUBE, HARD CLIP, FOLD, BITCRUSH, GRIT or FUZZ.");
    duck.setTooltip ("DUCK: the 808 dips for a moment at each new hit and comes back up, so a kick on the same beat has room.");
    addAndMakeVisible (flavour);
    addAndMakeVisible (duck);
}

void ShapeKnobs::resized()
{
    const float cw = (float) getWidth() / 8.0f;
    for (int i = 0; i < 8; ++i) place (*knobs[i], cw * ((float) i + 0.5f), 58.0f, 42.0f, cw - 10.0f);
    auto sub = [cw] (int i, float w) { return juce::Rectangle<float> (cw * ((float) i + 0.5f) - w * 0.5f, 188.0f, w, 20.0f).toNearestInt(); };
    noteMode.setBounds (sub (1, cw - 12.0f));
    relSync.setBounds (sub (2, cw - 22.0f));
    glideMode.setBounds (sub (3, cw - 12.0f));
    flavour.setBounds (sub (4, cw - 22.0f));
    duck.setBounds (sub (6, 70.0f));
}

void ShapeKnobs::update()
{
    bool changed = false;
    for (int i = 0; i < 8; ++i)
    {
        float v = proc.getPlain (playRowId (i));
        if (i == 2) v += proc.getPlain ("rel_sync") * 1.0e5f;
        if (std::abs (v - shown[(size_t) i]) > 1.0e-4f) { shown[(size_t) i] = v; changed = true; knobs[i]->repaint(); }
    }
    const int l = learning ? learning() : -1;
    if (l != shownLearn) { shownLearn = l; changed = true; }
    if (changed) repaint();
}

void ShapeKnobs::paint (juce::Graphics& g)
{
    const auto& t = themeOf (*this);
    drawPanel (g, getLocalBounds().toFloat(), panelFill, col::edge, 6.0f);
    const float cw = (float) getWidth() / 8.0f;
    for (int i = 0; i < 8; ++i)
    {
        const float cx = cw * ((float) i + 0.5f);
        if (i > 0) { g.setColour (cardEdge); g.fillRect (cw * (float) i, 18.0f, 1.0f, (float) getHeight() - 36.0f); }
        // the number badge: knob N on your S49
        const float tw = juce::GlyphArrangement::getStringWidth (LnF::inter (W::displayBlack, 14.0f, 0.5f), shapeTitles[i]);
        const juce::Rectangle<float> b (cx - (tw + 20.0f) * 0.5f, 15.0f, 15.0f, 15.0f);
        const bool lit = shownLearn == i;
        g.setColour (lit ? t.acc : t.deep.interpolatedWith (t.acc, 0.35f));
        g.fillRoundedRectangle (b, 3.0f);
        text (g, b.getCentreX(), b.getY() + 2.0f, juce::String (i + 1), lit ? juce::Colours::white : t.hi, 8.0f, W::extraBold, 0);
        text (g, b.getRight() + 5.0f, 14.0f, shapeTitles[i], t.acc, 14.0f, W::displayBlack, -1, 0.5f);
        text (g, cx, 37.0f, shapeSubs[i], col::muted, 7.3f, W::medium, 0);
        text (g, cx, 216.0f, shapeNotes[i], col::muted, 6.8f, W::medium, 0);
    }
    // the pills for the knobs whose extras move with them
    auto pills = [&] (int i, std::initializer_list<const char*> names, bool active)
    {
        float total = 0.0f;
        std::vector<float> w;
        for (auto* n : names) { w.push_back (juce::GlyphArrangement::getStringWidth (LnF::inter (W::bold, 6.8f, 0.3f), n) + 22.0f); total += w.back(); }
        total += 6.0f * (float) (w.size() - 1);
        float x = cw * ((float) i + 0.5f) - total * 0.5f;
        int k = 0;
        for (auto* n : names) { pill (g, { x, 190.0f, w[(size_t) k], 16.0f }, n, active, t); x += w[(size_t) k++] + 6.0f; }
    };
    pills (0, { "CLICK", "DROP" }, proc.getPlain ("simple_punch") > 0.5f);
    pills (5, { "CUTOFF", "RESO" }, std::abs (proc.getPlain ("simple_tone") - 50.0f) > 0.5f);
    pills (7, { "MONO" }, proc.getPlain ("simple_sub") > 0.5f);
}

//============================================================================== OUTPUT strip
OutputStrip::OutputStrip (ToxnAudioProcessor& p)
    : proc (p), width (p.apvts, "width", "WIDTH"), mono (p.apvts, "mono_below", "SUB MONO"), clip (p.apvts, "clip", "CLIP"),
      volume (p.apvts, "out_gain", "VOLUME")
{
    for (auto* k : { &width, &mono, &clip, &volume })
    {
        k->titleSize = 7.0f; k->valueSize = 8.0f; k->titleH = 13; k->valueH = 14; k->noGlow();
        addAndMakeVisible (k);
    }
    width.format = [] (float v) { return juce::String (juce::roundToInt (v)) + "%"; };
    mono.format = [] (float v) { return juce::roundToInt (v) == 0 ? juce::String ("OFF") : juce::String (juce::roundToInt (v)) + " Hz"; };
    clip.format = [] (float v) { return upper (def ("clip").choices[(size_t) juce::jlimit (0, 2, juce::roundToInt (v))]); };
    volume.format = [] (float v) { return (v > 0.05f ? "+" : "") + juce::String (v, 1) + " dB"; };
    styleChip (learn, 8.0f);
    learn.setTooltip ("MIDI LEARN: then turn your S49's knobs one by one. Each lands on the next of the eight big knobs, in order. Click again to stop.");
    learn.onClick = [this] { if (learnStep >= 0) stopLearning(); else startLearning(); };
    addAndMakeVisible (learn);
}

void OutputStrip::startLearning()
{
    learnStep = 0;
    learnSeen = proc.learnCount();
    proc.startMidiLearn (playRowId (0));
    learn.setToggleState (true, juce::dontSendNotification);
    learn.setButtonText ("TURN KNOB 1 OF 8");
}

void OutputStrip::stopLearning()
{
    learnStep = -1;
    proc.cancelMidiLearn();
    learn.setButtonText ("MIDI LEARN");
    learn.setToggleState (false, juce::dontSendNotification);
}

void OutputStrip::update()
{
    if (learnStep >= 0)
    {
        if (proc.learnCount() != learnSeen)
        {
            learnSeen = proc.learnCount();
            if (++learnStep >= 8) { learnStep = -1; learn.setButtonText ("MIDI LEARN"); learn.setToggleState (false, juce::dontSendNotification); }
            else { proc.startMidiLearn (playRowId (learnStep)); learn.setButtonText ("TURN KNOB " + juce::String (learnStep + 1) + " OF 8"); }
        }
        else if (proc.learningParam() != playRowId (learnStep))
        {
            learnStep = -1;
            learn.setButtonText ("MIDI LEARN");
            learn.setToggleState (false, juce::dontSendNotification);
        }
    }
    auto& e = proc.getEngine();
    float top = 0.0f;
    for (int c = 0; c < 2; ++c)
    {
        const float raw = e.outPeakCh[(size_t) c].exchange (0.0f);
        top = std::max (top, raw);
        const float v = juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (raw, -60.0f) + 48.0f) / 48.0f);
        auto& l = lvl[(size_t) c];
        l = v > l ? v : std::max (v, l - 0.025f);
        if (v >= pk[(size_t) c]) { pk[(size_t) c] = v; hold[(size_t) c] = 40; }
        else if (hold[(size_t) c] > 0) --hold[(size_t) c];
        else pk[(size_t) c] = std::max (l, pk[(size_t) c] - 0.015f);
    }
    const float db = juce::Decibels::gainToDecibels (top, -60.0f);
    peakDb = db > peakDb ? db : std::max (db, peakDb - 0.6f);
    repaint();
}

void OutputStrip::resized()
{
    const float xs[] = { 50.0f, 112.0f, 174.0f, 236.0f };
    Knob* ks[] = { &width, &mono, &clip, &volume };
    for (int i = 0; i < 4; ++i) place (*ks[i], xs[i] + 40.0f, 32.0f, 15.0f, 58.0f);
    learn.setBounds (getWidth() - 150, 64, 132, 24);
}

void OutputStrip::paint (juce::Graphics& g)
{
    const auto& t = themeOf (*this);
    drawPanel (g, getLocalBounds().toFloat(), panelFill, col::edge, 6.0f);
    text (g, 14.0f, 10.0f, "OUTPUT", t.acc, 8.5f, W::extraBold, -1, 1.6f);
    // the out meter, left and right
    const juce::Rectangle<float> m (330.0f, 30.0f, 330.0f, 48.0f);
    text (g, m.getX(), 12.0f, "OUT", col::muted, 6.8f, W::bold, -1, 1.4f);
    text (g, m.getRight(), 12.0f, peakDb <= -59.0f ? juce::String ("-inf") : juce::String (peakDb, 1) + " dB",
          peakDb > -0.3f ? col::text : col::label, 7.5f, W::bold, 1);
    for (int c = 0; c < 2; ++c)
    {
        const juce::Rectangle<float> bar (m.getX() + 14.0f, m.getY() + 6.0f + (float) c * 20.0f, m.getWidth() - 14.0f, 9.0f);
        text (g, m.getX(), bar.getY() - 0.5f, c == 0 ? "L" : "R", col::muted, 7.0f, W::bold);
        g.setColour (rgb (16, 16, 20)); g.fillRoundedRectangle (bar, 2.0f);
        const float lv = lvl[(size_t) c];
        const int segs = 44;
        const float sw = bar.getWidth() / (float) segs;
        for (int s = 0; s < segs; ++s)
        {
            const float f = ((float) s + 0.5f) / (float) segs;
            if (f > lv) break;
            const auto colr = f > 0.94f ? rgb (235, 70, 70) : f > 0.8f ? rgb (235, 190, 70) : t.acc;
            g.setColour (colr);
            g.fillRect (bar.getX() + (float) s * sw + 0.5f, bar.getY() + 1.0f, sw - 1.5f, bar.getHeight() - 2.0f);
        }
        const float pkx = bar.getX() + bar.getWidth() * pk[(size_t) c];
        if (pk[(size_t) c] > 0.01f) { g.setColour (t.hi); g.fillRect (pkx - 1.0f, bar.getY(), 1.5f, bar.getHeight()); }
    }
    for (const int dbm : { -36, -24, -12, -6, 0 })
    {
        const float x = m.getX() + 14.0f + (m.getWidth() - 14.0f) * (float) (dbm + 48) / 48.0f;
        text (g, x, m.getBottom() - 1.0f, juce::String (dbm), col::faint, 6.2f, W::medium, 0);
    }
    // the S49 box
    const juce::Rectangle<float> s ((float) getWidth() - 290.0f, 10.0f, 276.0f, (float) getHeight() - 20.0f);
    drawPanel (g, s, cardFill, learnStep >= 0 ? t.acc.withAlpha (0.6f) : cardEdge, 5.0f);
    text (g, s.getX() + 10.0f, s.getY() + 9.0f, "KNOBS 1-8 ARE MADE FOR YOUR S49", col::text, 8.0f, W::extraBold, -1, 0.4f);
    text (g, s.getX() + 10.0f, s.getY() + 24.0f, learnStep >= 0 ? "turn the S49 knob you want on the lit number"
                                                                 : "most hosts already send S49 knobs 1-8 here.",
          col::label, 7.2f, W::medium);
    text (g, s.getX() + 10.0f, s.getY() + 36.0f, learnStep >= 0 ? "click again to stop" : "if not, MIDI LEARN them in order.",
          col::label, 7.2f, W::medium);
}

//============================================================================== PLAY row
PlayRow::PlayRow (ToxnAudioProcessor& p) : proc (p)
{
    static const char* names[] = { "PUNCH", "SUSTAIN", "RELEASE", "GLIDE", "DRIVE", "TONE", "COMP", "SUB" };
    for (int i = 0; i < 8; ++i)
    {
        auto* k = knobs.add (new Knob (p.apvts, playRowId (i), names[i]));
        k->titleSize = 7.5f; k->valueSize = 9.0f; k->brightValue = true; k->titleH = 14; k->valueH = 16;
        k->setTooltip (juce::String (i + 1) + ": " + juce::String (def (playRowId (i)).tip) + " Knob " + juce::String (i + 1)
                       + " on a controller that maps the first eight parameters lands here.");
        addAndMakeVisible (k);
    }
    for (auto* k : knobs) k->format = [] (float v) { return juce::String (juce::roundToInt (v)) + "%"; };
    knobs[2]->format = [this] (float v)
    {
        if (proc.getPlain ("rel_sync") > 0.5f) return juce::String (releaseSyncName (releaseSyncIndex (v)));
        return msText (v);
    };
    knobs[3]->format = [] (float v) { return juce::String (juce::roundToInt (v)) + " ms"; };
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
