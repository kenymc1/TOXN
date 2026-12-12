#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Presets.h"
#include "Bank808.h"

using namespace toxn;

static juce::String formatValue (const ParamDef& d, float v)
{
    if ((d.id == "drv_low" || d.id == "mono_below" || d.id == "smp_lowcut" || d.id == "osc_lowcut") && v < 0.5f) return "Off";
    if (d.unit == "note") return noteName (juce::roundToInt (v));
    if (d.id == "oa_uni" || d.id == "ob_uni") return v < 1.5f ? juce::String ("Off") : juce::String (juce::roundToInt (v)) + " voices";
    if (d.id == "squash_amt" && v < 0.5f) return "Off";
    if (d.unit == "oct") return (v > 0.5f ? "+" : "") + juce::String (juce::roundToInt (v)) + " oct";
    if (d.unit == "%")  return juce::String (juce::roundToInt (v)) + "%";
    if (d.unit == "dB") return (v > 0.05f ? "+" : "") + juce::String (v, 1) + " dB";
    if (d.unit == "Hz") return v >= 1000.0f ? juce::String (v / 1000.0f, 1) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz";
    if (d.unit == "ms") return v >= 1000.0f ? juce::String (v / 1000.0f, 2) + " s" : juce::String (juce::roundToInt (v)) + " ms";
    if (d.unit == "st") return (v > 0.05f ? "+" : "") + juce::String (v, std::abs (v - std::round (v)) < 0.05f ? 0 : 1) + " st";
    if (d.unit == "ct") return (v > 0.5f ? "+" : "") + juce::String (juce::roundToInt (v)) + " ct";
    return juce::String (v, 2);
}

juce::AudioProcessorValueTreeState::ParameterLayout ToxnAudioProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    for (const auto& d : paramDefs())
    {
        const juce::ParameterID id { d.id, 1 };
        switch (d.kind)
        {
            case ParamDef::Float:
            {
                juce::NormalisableRange<float> range (d.min, d.max);
                if (d.centre > 0.0f) range.setSkewForCentre (d.centre);
                auto def = d;
                layout.add (std::make_unique<juce::AudioParameterFloat> (id, d.name, range, d.def,
                    juce::AudioParameterFloatAttributes()
                        .withLabel (d.unit)
                        .withStringFromValueFunction ([def] (float v, int) { return formatValue (def, v); })));
                break;
            }
            case ParamDef::Bool:
                layout.add (std::make_unique<juce::AudioParameterBool> (id, d.name, d.def > 0.5f));
                break;
            case ParamDef::Choice:
            {
                juce::StringArray items;
                for (auto& c : d.choices) items.add (c);
                layout.add (std::make_unique<juce::AudioParameterChoice> (id, d.name, items, (int) d.def));
                break;
            }
            case ParamDef::Int:
            {
                auto def = d;
                layout.add (std::make_unique<juce::AudioParameterInt> (id, d.name, (int) d.min, (int) d.max, (int) d.def,
                    juce::AudioParameterIntAttributes().withStringFromValueFunction ([def] (int v, int) { return formatValue (def, (float) v); })));
                break;
            }
        }
    }
    return layout;
}

ToxnAudioProcessor::ToxnAudioProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "TOXN", createLayout())
{
    for (const auto& d : paramDefs())
    {
        paramMap[d.id] = apvts.getRawParameterValue (d.id);
        rangedParams.push_back (apvts.getParameter (d.id));
        apvts.getParameter (d.id)->addListener (this);
    }
    for (auto& a : ccMap) a.store (-1);
    paramIndexFast ("glide");   // builds its lookup table now, not on the audio thread
    factoryWavetables();
    resetMacros();
    setSimpleView (true);   // a new TOXN opens in SIMPLE
    formats.registerBasicFormats();
    refreshUserPresets();
}

ToxnAudioProcessor::~ToxnAudioProcessor()
{
    for (const auto& d : paramDefs()) apvts.getParameter (d.id)->removeListener (this);
}

bool ToxnAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void ToxnAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, std::max (32, samplesPerBlock));
    takes.prepare (sampleRate);
}

EngineParams ToxnAudioProcessor::readParams() const
{
    // MACROS: each assigned knob is pushed along its travel by the macro's value times its depth
    std::array<std::pair<int, float>, kNumMacros * kMacroSlots> offs {};
    int nOff = 0;
    for (int k = 0; k < kNumMacros; ++k)
    {
        static const char* const ids[kNumMacros] = { "macro1", "macro2", "macro3", "macro4" };
        const float mv = p (ids[k])->load() * 0.01f;
        if (mv <= 0.0f) continue;
        for (auto& slot : macros[(size_t) k])
        {
            const int idx = slot.param.load (std::memory_order_relaxed);
            if (idx < 0 || idx >= (int) rangedParams.size()) continue;
            const float o = slot.depth.load (std::memory_order_relaxed) * mv;
            int j = 0;
            while (j < nOff && offs[(size_t) j].first != idx) ++j;
            if (j == nOff) offs[(size_t) nOff++] = { idx, 0.0f };
            offs[(size_t) j].second += o;
        }
    }
    if (nOff == 0) return paramsFrom ([this] (const std::string& id) { return p (id)->load(); });
    return paramsFrom ([&] (const std::string& id)
    {
        const float v = p (id)->load();
        const int idx = paramIndexFast (id);
        for (int j = 0; j < nOff; ++j)
            if (offs[(size_t) j].first == idx)
            {
                auto* rp = rangedParams[(size_t) idx];
                const float n = juce::jlimit (0.0f, 1.0f, rp->convertTo0to1 (v) + offs[(size_t) j].second);
                return rp->convertFrom0to1 (n);
            }
        return v;
    });
}

EngineParams ToxnAudioProcessor::paramsFrom (const std::function<float (const std::string&)>& v)
{
    auto b = [&v] (const std::string& id) { return v (id) > 0.5f; };
    auto i = [&v] (const std::string& id) { return (int) std::lround (v (id)); };
    EngineParams e;
    e.poly = i ("voice_mode") == 1;
    e.glideMs = v ("glide");
    e.glideAlways = i ("glide_mode") == 1; e.glideCurve = i ("glide_curve");
    e.bendRange = i ("bend");

    e.coreOn = b ("core_on"); e.coreLevel = v ("core_level") * 0.01f;
    e.wave = i ("osc_wave"); e.shape = v ("osc_shape") * 0.01f;
    e.tuneSt = (float) i ("osc_tune") + v ("osc_fine") * 0.01f;
    e.dropSt = v ("drop_amt"); e.dropMs = v ("drop_time");
    e.sustain = v ("amp_sustain") * 0.01f;
    e.oneShot = i ("note_mode") == 1;
    e.attackMs = v ("amp_attack"); e.decayMs = v ("amp_decay"); e.releaseMs = v ("amp_release");
    e.click = v ("click") * 0.01f;
    e.body = v ("body") * 0.01f;

    for (int o = 0; o < 2; ++o)
    {
        auto& op = e.osc[(size_t) o];
        op.on = b (oscId (o, "on"));
        op.type = i (oscId (o, "type"));
        op.table = i (oscId (o, "table"));
        op.pos = v (oscId (o, "pos")) * 0.01f;
        op.shape = v (oscId (o, "shape")) * 0.01f;
        op.pitchSt = 12.0f * (float) i (oscId (o, "oct")) + (float) i (oscId (o, "semi")) + v (oscId (o, "fine")) * 0.01f;
        op.uni = i (oscId (o, "uni"));
        op.detune = v (oscId (o, "detune")) * 0.01f;
        op.level = v (oscId (o, "level")) * 0.01f;
    }
    e.oscLowCut = v ("osc_lowcut");
    e.oscDetune = v ("osc_detune") * 0.01f;

    e.subOn = b ("sub_on"); e.subLevel = v ("sub_level") * 0.01f; e.subWave = i ("sub_wave"); e.subOct = i ("sub_oct");

    e.smpOn = b ("smp_on"); e.smpLevelDb = v ("smp_level"); e.smpRoute = i ("smp_route");
    e.smpFollow = i ("smp_keys") == 0; e.smpRoot = i ("smp_root"); e.smpTune = v ("smp_tune");
    e.smpHold = i ("smp_mode") == 1; e.smpStart = v ("smp_start") * 0.01f; e.smpLowCut = v ("smp_lowcut");

    e.drvOn = b ("drv_on"); e.drvType = i ("drv_type"); e.drvAmt = v ("drv_amt") * 0.01f;
    e.drvTone = v ("drv_tone") * 0.01f; e.drvMix = v ("drv_mix") * 0.01f; e.drvLow = v ("drv_low");

    e.filtOn = b ("filt_on"); e.filtType = i ("filt_type"); e.filtHz = v ("filt_cutoff");
    e.filtReso = v ("filt_reso") * 0.01f; e.filtDrive = v ("filt_drive") * 0.01f; e.filtKey = v ("filt_key") * 0.01f;

    e.lfoRate = i ("lfo_rate"); e.lfoWave = i ("lfo_wave"); e.lfoEachNote = i ("lfo_retrig") == 1;
    e.envAttackMs = v ("menv_attack"); e.envDecayMs = v ("menv_decay");
    for (int s = 0; s < kModSources; ++s)
        for (int d = 0; d < kModDests; ++d)
        {
            const bool inSemis = d == kDestPitch || d == kDestFilter;
            e.mod[(size_t) s][(size_t) d] = v (modId (s, d)) * (inSemis ? 1.0f : 0.01f);
        }

    e.squashAmt = v ("squash_amt") * 0.01f; e.squashStyle = i ("squash_style");
    e.monoBelow = v ("mono_below"); e.width = v ("width") * 0.01f;
    e.clip = i ("clip"); e.outDb = v ("out_gain");
    e.duckOn = b ("duck_on"); e.duckDepth = v ("duck_depth") * 0.01f; e.duckMs = v ("duck_time");

    applySimple (e, v ("simple_sub") * 0.01f, v ("simple_punch") * 0.01f, v ("simple_length") * 0.01f,
                 v ("simple_drive") * 0.01f, v ("simple_tone") * 0.01f);
    return e;
}

void ToxnAudioProcessor::applySimple (EngineParams& e, float sub, float punch, float length, float drive, float tone)
{
    sub = juce::jlimit (0.0f, 1.0f, sub); punch = juce::jlimit (0.0f, 1.0f, punch);
    drive = juce::jlimit (0.0f, 1.0f, drive);
    const float len = juce::jlimit (-1.0f, 1.0f, (length - 0.5f) * 2.0f), tn = juce::jlimit (-1.0f, 1.0f, (tone - 0.5f) * 2.0f);

    // SUB: the clean sub comes in, the lows go mono and stay out of the drive and the oscillators
    if (sub > 0.0005f)
    {
        e.subLevel = e.subOn ? juce::jlimit (0.0f, 1.0f, e.subLevel + sub * 0.6f) : sub * 0.85f;
        e.subOn = true;
        e.monoBelow = std::max (e.monoBelow, 120.0f + sub * 130.0f);
        e.drvLow = std::max (e.drvLow, sub * 150.0f);
        e.oscLowCut = std::max (e.oscLowCut, sub * 110.0f);
    }
    // PUNCH: more click, a bigger and faster drop, a harder attack
    if (punch > 0.0005f)
    {
        e.click = juce::jlimit (0.0f, 1.0f, e.click + punch * 0.6f);
        e.dropSt = juce::jlimit (0.0f, 48.0f, e.dropSt + punch * 12.0f);
        e.dropMs = juce::jlimit (5.0f, 1000.0f, e.dropMs * (1.0f - 0.4f * punch));
        e.attackMs *= 1.0f - punch;
    }
    // LENGTH: shorter to the left, longer to the right (a quarter to four times DECAY)
    if (std::abs (len) > 0.001f)
    {
        e.decayMs = juce::jlimit (50.0f, 10000.0f, e.decayMs * std::exp2 (len * 2.0f));
        e.releaseMs = juce::jlimit (5.0f, 3000.0f, e.releaseMs * std::exp2 (len * 1.3f));
    }
    // DRIVE: warmth up to grit, with the 808's BODY and the clipper
    if (drive > 0.0005f)
    {
        if (! e.drvOn) { e.drvOn = true; e.drvAmt = 0.0f; e.drvMix = 1.0f; e.drvLow = std::max (e.drvLow, 70.0f); }
        e.drvAmt = juce::jlimit (0.0f, 1.0f, e.drvAmt + drive * 0.8f);
        e.body = juce::jlimit (0.0f, 1.0f, e.body + drive * 0.4f);
        if (e.clip == 0 && drive > 0.5f) e.clip = 1;
    }
    // TONE: darker to the left (closes a low-pass, turning it on if it's off), brighter to the right
    if (std::abs (tn) > 0.001f)
    {
        if (tn < 0.0f)
        {
            if (! e.filtOn) { e.filtOn = true; e.filtType = 0; e.filtHz = 18000.0f; e.filtReso = 0.1f; e.filtDrive = 0.0f; e.filtKey = 0.5f; }
            e.filtHz = juce::jlimit (30.0f, 18000.0f, e.filtHz * std::exp2 (tn * (e.filtHz > 6000.0f ? 6.5f : 4.0f)));
            e.filtReso = juce::jlimit (0.0f, 1.0f, e.filtReso - tn * 0.15f);
            for (auto& o : e.osc) o.level *= 1.0f + tn * 0.5f;
        }
        else
        {
            if (e.filtOn) e.filtHz = juce::jlimit (30.0f, 18000.0f, e.filtHz * std::exp2 (tn * 3.0f));
            e.filtReso = juce::jlimit (0.0f, 1.0f, e.filtReso + tn * 0.2f);
            for (auto& o : e.osc) o.level = std::min (1.0f, o.level * (1.0f + tn * 0.6f));
            e.shape = juce::jlimit (0.0f, 1.0f, e.shape + tn * 0.3f);
        }
    }
}

void ToxnAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();
    Transport t;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            t.hasHost = wrapperType != wrapperType_Standalone;
            t.playing = pos->getIsPlaying();
            if (auto bpm = pos->getBpm()) t.bpm = *bpm;
            if (auto q = pos->getPpqPosition()) t.ppq = *q; else t.playing = false;
            if (auto sig = pos->getTimeSignature()) { t.numerator = std::max (1, sig->numerator); t.denominator = std::max (1, sig->denominator); }
        }
    handleMidiLearn (midi);
    keyboardState.processNextMidiBuffer (midi, 0, buffer.getNumSamples(), true);
    int hitAt = -1, hitNote = 36;
    for (const auto meta : midi)
        if (meta.getMessage().isNoteOn()) { hitAt = meta.samplePosition; hitNote = meta.getMessage().getNoteNumber(); break; }
    auto e = readParams();
    if (p ("rel_sync")->load() > 0.5f)   // RELEASE SYNC: a note length at the track's tempo
    {
        const double bpm = std::clamp (t.bpm > 1.0 ? t.bpm : 120.0, 30.0, 300.0);
        e.releaseMs = (float) std::clamp (releaseSyncQuarters (releaseSyncIndex (e.releaseMs)) * 60000.0 / bpm, 5.0, 16000.0);
    }
    engine.process (buffer, midi, e, t);
    takes.process (buffer, hitAt, hitNote, engine.soundingNow.load());   // for DRAG OUT
}

//==============================================================================
// MIDI learn. A learned CC moves its parameter like the host's own automation would. The notes still play.
void ToxnAudioProcessor::handleMidiLearn (const juce::MidiBuffer& midi)
{
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        if (! m.isController()) continue;
        const int slot = (m.getChannel() - 1) * 128 + m.getControllerNumber();
        if (slot < 0 || slot >= numCcSlots) continue;
        const int learning = learnParam.exchange (-1);
        if (learning >= 0 && learning < (int) rangedParams.size())
        {
            for (auto& a : ccMap) { int expected = learning; a.compare_exchange_strong (expected, -1); }
            ccMap[(size_t) slot].store (learning);
            lastLearnedParam.store (learning);
            ++learnSerial;
        }
        const int idx = ccMap[(size_t) slot].load();
        if (idx >= 0 && idx < (int) rangedParams.size())
        {
            auto* prm = rangedParams[(size_t) idx];
            const float v = (float) m.getControllerValue() / 127.0f;
            if (std::abs (prm->getValue() - v) > 1.0e-4f) prm->setValueNotifyingHost (v);
        }
    }
}

void ToxnAudioProcessor::forgetMidi (const std::string& id)
{
    const int idx = paramIndex (id);
    if (idx < 0) return;
    for (auto& a : ccMap) { int expected = idx; a.compare_exchange_strong (expected, -1); }
    if (learnParam.load() == idx) learnParam.store (-1);
}

juce::String ToxnAudioProcessor::midiLabel (const std::string& id) const
{
    const int idx = paramIndex (id);
    if (idx < 0) return {};
    for (int s = 0; s < numCcSlots; ++s)
        if (ccMap[(size_t) s].load() == idx)
            return "CC " + juce::String (s % 128) + ", channel " + juce::String (s / 128 + 1);
    return {};
}

std::string ToxnAudioProcessor::learningParam() const
{
    const int idx = learnParam.load();
    return idx >= 0 && idx < (int) paramDefs().size() ? paramDefs()[(size_t) idx].id : std::string();
}

std::string ToxnAudioProcessor::lastLearned() const
{
    const int idx = lastLearnedParam.load();
    return idx >= 0 && idx < (int) paramDefs().size() ? paramDefs()[(size_t) idx].id : std::string();
}

juce::ValueTree ToxnAudioProcessor::midiMapTree() const
{
    juce::ValueTree t ("MIDIMAP");
    for (int s = 0; s < numCcSlots; ++s)
    {
        const int idx = ccMap[(size_t) s].load();
        if (idx < 0 || idx >= (int) paramDefs().size()) continue;
        juce::ValueTree c ("CC");
        c.setProperty ("channel", s / 128 + 1, nullptr);
        c.setProperty ("cc", s % 128, nullptr);
        c.setProperty ("param", juce::String (paramDefs()[(size_t) idx].id), nullptr);
        t.appendChild (c, nullptr);
    }
    return t;
}

void ToxnAudioProcessor::loadMidiMap (const juce::ValueTree& t)
{
    for (auto& a : ccMap) a.store (-1);
    learnParam.store (-1);
    if (! t.isValid()) return;
    for (const auto& c : t)
    {
        const int ch = (int) c.getProperty ("channel", 0), cc = (int) c.getProperty ("cc", -1);
        const int idx = paramIndex (c.getProperty ("param").toString().toStdString());
        if (ch >= 1 && ch <= 16 && cc >= 0 && cc < 128 && idx >= 0)
            ccMap[(size_t) ((ch - 1) * 128 + cc)].store (idx);
    }
}

//==============================================================================
void ToxnAudioProcessor::setParamPlain (const juce::String& id, float plain)
{
    if (auto* param = apvts.getParameter (id))
    {
        param->beginChangeGesture();
        param->setValueNotifyingHost (param->convertTo0to1 (plain));
        param->endChangeGesture();
    }
}

void ToxnAudioProcessor::beginBulkEdit()
{
    if (gestureDepth++ == 0) gestureStart = captureValues();
}

void ToxnAudioProcessor::endBulkEdit()
{
    if (gestureDepth > 0 && --gestureDepth == 0) pushUndo (std::move (gestureStart));
}

//==============================================================================
// Undo and redo keep whole settings, so one step puts back a knob move, a preset, ROLL or a snapshot.
ToxnAudioProcessor::Values ToxnAudioProcessor::captureValues() const
{
    Values v;
    v.reserve (paramDefs().size());
    for (const auto& d : paramDefs()) v.push_back (p (d.id)->load());
    return v;
}

void ToxnAudioProcessor::applyValues (const Values& v, bool keepLevels)
{
    const auto& defs = paramDefs();
    if (v.size() != defs.size()) return;
    applyingBulk = true;
    for (size_t i = 0; i < defs.size(); ++i)
    {
        const auto& d = defs[i];
        if (keepLevels && d.id == "out_gain") continue;
        if (std::abs (p (d.id)->load() - v[i]) > 1.0e-6f) setParamPlain (d.id, v[i]);
    }
    applyingBulk = false;
}

void ToxnAudioProcessor::applyPresetValues (const std::vector<std::pair<std::string, float>>& values)
{
    Values v;
    for (const auto& d : paramDefs())
    {
        float x = d.def;
        for (const auto& [id, val] : values) if (id == d.id) x = val;
        v.push_back (x);
    }
    applyValues (v, true);
}

void ToxnAudioProcessor::pushUndo (Values before, juce::String beforeName)
{
    if (before == captureValues()) return;
    undoStack.push_back ({ std::move (before), beforeName.isNotEmpty() ? beforeName : getPresetName() });
    if (undoStack.size() > 64) undoStack.erase (undoStack.begin());
    redoStack.clear();
}

void ToxnAudioProcessor::parameterGestureChanged (int, bool starting)
{
    if (applyingBulk || ! juce::MessageManager::existsAndIsCurrentThread()) return;
    if (starting)
    {
        if (gestureDepth++ == 0) gestureStart = captureValues();
    }
    else if (gestureDepth > 0 && --gestureDepth == 0)
        pushUndo (std::move (gestureStart));
}

void ToxnAudioProcessor::undo()
{
    if (undoStack.empty()) return;
    redoStack.push_back ({ captureValues(), getPresetName() });
    auto e = std::move (undoStack.back());
    undoStack.pop_back();
    applyValues (e.values, false);
    apvts.state.setProperty ("presetName", e.name, nullptr);
}

void ToxnAudioProcessor::redo()
{
    if (redoStack.empty()) return;
    undoStack.push_back ({ captureValues(), getPresetName() });
    auto e = std::move (redoStack.back());
    redoStack.pop_back();
    applyValues (e.values, false);
    apvts.state.setProperty ("presetName", e.name, nullptr);
}

//==============================================================================
juce::File ToxnAudioProcessor::presetFolder()
{
   #if JUCE_MAC
    const auto root = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Library/Audio/Presets");
    const auto dir = root.getChildFile ("McEastlandAudio/TOXN"), old = root.getChildFile ("McEastland Media Group/TOXN");
   #else
    const auto root = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
    const auto dir = root.getChildFile ("McEastlandAudio/TOXN/Presets"), old = root.getChildFile ("McEastland Media Group/TOXN/Presets");
   #endif
    // The company is now McEastlandAudio: bring presets saved under the old name across, once
    if (! dir.isDirectory() && old.isDirectory())
        old.copyDirectoryTo (dir);
    return dir;
}

void ToxnAudioProcessor::refreshUserPresets()
{
    presets.clear();
    const auto& f = factoryPresets();
    for (int i = 0; i < (int) f.size(); ++i)
        presets.push_back ({ f[(size_t) i].name, f[(size_t) i].category, f[(size_t) i].tag, i, {} });
    auto files = presetFolder().findChildFiles (juce::File::findFiles, false, "*.toxnpreset");
    files.sort();
    for (const auto& file : files)
        if (auto xml = juce::XmlDocument::parse (file))
            presets.push_back ({ xml->getStringAttribute ("name", file.getFileNameWithoutExtension()), "YOURS",
                                 xml->getStringAttribute ("tag", "YOUR PRESET"), -1, file });
}

int ToxnAudioProcessor::getPresetIndex() const
{
    const auto name = getPresetName();
    for (int i = 0; i < (int) presets.size(); ++i) if (presets[(size_t) i].name == name) return i;
    return -1;
}

juce::String ToxnAudioProcessor::getPresetTag() const
{
    const int i = getPresetIndex();
    if (i >= 0) return presets[(size_t) i].tag;
    if (getPresetName().startsWith ("RANDOM")) return "RANDOM";
    return getPresetName().startsWith ("ROLL") ? "ROLLED" : "EDITED";
}

void ToxnAudioProcessor::loadPreset (int index)
{
    if (index < 0 || index >= (int) presets.size()) return;
    const auto& pr = presets[(size_t) index];
    const auto before = captureValues();
    const auto beforeName = getPresetName();
    if (pr.factoryIndex >= 0)
    {
        const auto& fp = factoryPresets()[(size_t) pr.factoryIndex];
        if (fp.macros.empty()) resetMacros();
        else
        {
            for (auto& mm : macros) for (auto& sl : mm) { sl.param = -1; sl.depth = 0.0f; }
            for (const auto& m : fp.macros) assignMacro (m.macro - 1, m.id, m.depth);
            ++macroChanges;
        }
        applyPresetValues (fp.values);
    }
    else if (auto xml = juce::XmlDocument::parse (pr.file))
    {
        // your macros, and your wavetable (kept inside the preset, so it travels with it)
        if (auto* me = xml->getChildByName ("MACROS")) loadMacroTree (juce::ValueTree::fromXml (*me));
        else resetMacros();
        if (auto* we = xml->getChildByName ("WAVETABLE"))
            if (auto wt = wavetableFromTree (juce::ValueTree::fromXml (*we))) setUserWavetable (wt);
        std::vector<std::pair<std::string, float>> vals;
        for (auto* e : xml->getChildWithTagNameIterator ("PARAM"))
            vals.emplace_back (e->getStringAttribute ("id").toStdString(), (float) e->getDoubleAttribute ("value"));
        migrateLegacy (vals);   // a preset saved before 0.6
        // your preset remembers which file its SAMPLE was: load it again if it isn't the one loaded now
        if (auto* se = xml->getChildByName ("SAMPLE"))
        {
            const juce::File f (se->getStringAttribute ("path"));
            const auto cur = getSample();
            if (f.existsAsFile() && (cur == nullptr || cur->path != f.getFullPathName())) loadSampleFile (f);
        }
        applyPresetValues (vals);
    }
    apvts.state.setProperty ("presetName", pr.name, nullptr);
    pushUndo (before, beforeName);
}

void ToxnAudioProcessor::stepPreset (int delta)
{
    if (presets.empty()) return;
    const int n = (int) presets.size();
    int i = getPresetIndex();
    i = i < 0 ? (delta > 0 ? 0 : n - 1) : ((i + delta) % n + n) % n;
    loadPreset (i);
}

juce::String ToxnAudioProcessor::saveUserPreset (const juce::String& rawName)
{
    const auto name = rawName.trim();
    if (name.isEmpty()) return "Give the preset a name first.";
    const auto folder = presetFolder();
    if (! folder.createDirectory()) return "Couldn't create the preset folder " + folder.getFullPathName();
    juce::XmlElement xml ("ToxnPreset");
    xml.setAttribute ("name", name);
    const bool synth = p ("oa_on")->load() > 0.5f || p ("ob_on")->load() > 0.5f;
    xml.setAttribute ("tag", synth ? "YOUR BASS" : "YOUR 808");
    xml.setAttribute ("version", JucePlugin_VersionString);
    for (const auto& d : paramDefs())
    {
        if (d.id == "out_gain") continue;
        auto* e = xml.createNewChildElement ("PARAM");
        e->setAttribute ("id", juce::String (d.id));
        e->setAttribute ("value", (double) p (d.id)->load());
    }
    if (auto sd = getSample(); sd != nullptr && sd->path.isNotEmpty())
    {
        auto* se = xml.createNewChildElement ("SAMPLE");
        se->setAttribute ("path", sd->path);
        se->setAttribute ("name", sd->name);
    }
    if (auto mx = macroTree().createXml()) xml.addChildElement (mx.release());
    auto usesYours = [this] (int o) { return p (oscId (o, "on"))->load() > 0.5f && (int) std::lround (p (oscId (o, "type"))->load()) == 0
                                             && (int) std::lround (p (oscId (o, "table"))->load()) == kUserTable; };
    if (auto wt = engine.getUserWavetable(); wt != nullptr && (usesYours (0) || usesYours (1)))
        if (auto wx = wavetableTree (*wt).createXml()) xml.addChildElement (wx.release());
    const auto file = folder.getChildFile (juce::File::createLegalFileName (name) + ".toxnpreset");
    if (! xml.writeTo (file)) return "Couldn't write " + file.getFullPathName();
    refreshUserPresets();
    apvts.state.setProperty ("presetName", name, nullptr);
    return {};
}

void ToxnAudioProcessor::rollPreset()
{
    // a random factory preset as a starting point, then its tone knobs nudged and now and then the DRIVE type swapped
    const auto before = captureValues();
    const auto beforeName = getPresetName();
    const auto& f = factoryPresets();
    std::vector<int> pool;
    for (int i = 1; i < (int) f.size(); ++i)
        if (juce::String (f[(size_t) i].name) != getPresetName()) pool.push_back (i);
    if (pool.empty()) return;
    const int pick = pool[(size_t) random.nextInt ((int) pool.size())];
    applyPresetValues (f[(size_t) pick].values);
    applyingBulk = true;
    static const char* const knobs[] = { "osc_shape", "drv_amt", "drv_tone", "filt_cutoff", "filt_reso", "oa_pos", "ob_pos",
                                         "oa_shape", "ob_shape", "oa_detune", "ob_detune", "osc_detune", "body", "click", "squash_amt" };
    for (auto* id : knobs)
    {
        const auto* d = findDef (id);
        if (d == nullptr) continue;
        const float range = d->max - d->min;
        setParamPlain (id, juce::jlimit (d->min, d->max, p (id)->load() + range * 0.12f * (random.nextFloat() * 2.0f - 1.0f)));
    }
    if (p ("drv_on")->load() > 0.5f && random.nextFloat() < 0.4f)
        setParamPlain ("drv_type", (float) random.nextInt ((int) driveTypes().size()));
    applyingBulk = false;
    apvts.state.setProperty ("presetName", juce::String ("ROLL from ") + f[(size_t) pick].name, nullptr);
    pushUndo (before, beforeName);
}

//==============================================================================
// Snapshots: four complete settings you can flip between. The active one follows your edits.
juce::ValueTree ToxnAudioProcessor::snapshotTree (int i, bool create)
{
    auto snaps = apvts.state.getChildWithName ("SNAPSHOTS");
    if (! snaps.isValid())
    {
        if (! create) return {};
        snaps = juce::ValueTree ("SNAPSHOTS");
        apvts.state.appendChild (snaps, nullptr);
    }
    for (auto c : snaps) if ((int) c.getProperty ("slot", -1) == i) return c;
    if (! create) return {};
    juce::ValueTree c ("SNAP");
    c.setProperty ("slot", i, nullptr);
    snaps.appendChild (c, nullptr);
    return c;
}

bool ToxnAudioProcessor::snapshotHasData (int i) const
{
    return const_cast<ToxnAudioProcessor*> (this)->snapshotTree (i, false).isValid();
}

static void storeSnapshot (juce::ValueTree t, int slot, const std::vector<float>& v, const juce::String& presetName)
{
    t.removeAllProperties (nullptr);
    t.setProperty ("slot", slot, nullptr);
    const auto& defs = paramDefs();
    for (size_t i = 0; i < defs.size(); ++i) t.setProperty (juce::Identifier (defs[i].id), v[i], nullptr);
    t.setProperty ("presetName", presetName, nullptr);
}

void ToxnAudioProcessor::selectSnapshot (int i)
{
    i = juce::jlimit (0, 3, i);
    const int cur = getActiveSnapshot();
    if (i == cur) return;
    const auto now = captureValues();
    const auto nowName = getPresetName();
    storeSnapshot (snapshotTree (cur, true), cur, now, nowName);
    auto t = snapshotTree (i, false);
    apvts.state.setProperty ("snapshot", i, nullptr);
    if (! t.isValid()) return;   // an empty snapshot starts as a copy of what you have now
    Values v = now;
    const auto& defs = paramDefs();
    migrateLegacy ([&t] (const std::string& id) { return (float) t.getProperty (juce::Identifier (id)); },
                   [&t] (const std::string& id, float x) { t.setProperty (juce::Identifier (id), x, nullptr); },
                   [&t] (const std::string& id) { return t.hasProperty (juce::Identifier (id)); });   // a snapshot saved before 0.6
    for (size_t k = 0; k < defs.size(); ++k)
        if (t.hasProperty (juce::Identifier (defs[k].id))) v[k] = (float) t.getProperty (juce::Identifier (defs[k].id));
    applyValues (v, false);
    apvts.state.setProperty ("presetName", t.getProperty ("presetName", nowName), nullptr);
    pushUndo (now, nowName);
}

void ToxnAudioProcessor::copySnapshotTo (int i)
{
    i = juce::jlimit (0, 3, i);
    storeSnapshot (snapshotTree (i, true), i, captureValues(), getPresetName());
}

//==============================================================================
void ToxnAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("pluginVersion", JucePlugin_VersionString, nullptr);
    state.removeChild (state.getChildWithName ("PRINT"), nullptr);
    state.removeChild (state.getChildWithName ("SAMPLE"), nullptr);
    if (auto sd = engine.getSample(); sd != nullptr && ! sd->samples.empty())
    {
        // your SAMPLE is kept inside the session too (16-bit), so the Live set still has it on another computer
        juce::MemoryBlock mb (sd->samples.size() * sizeof (juce::int16));
        auto* d = static_cast<juce::int16*> (mb.getData());
        for (size_t i = 0; i < sd->samples.size(); ++i)
            d[i] = juce::ByteOrder::swapIfBigEndian ((juce::int16) juce::jlimit (-32767, 32767, juce::roundToInt (sd->samples[i] * 32767.0f)));
        juce::ValueTree st ("SAMPLE");
        st.setProperty ("rate", sd->sampleRate, nullptr);
        st.setProperty ("name", sd->name, nullptr);
        st.setProperty ("path", sd->path, nullptr);
        st.setProperty ("data", mb.toBase64Encoding(), nullptr);
        state.appendChild (st, nullptr);
    }
    state.removeChild (state.getChildWithName ("WAVETABLE"), nullptr);
    if (auto wt = engine.getUserWavetable(); wt != nullptr) state.appendChild (wavetableTree (*wt), nullptr);
    state.removeChild (state.getChildWithName ("MACROS"), nullptr);
    state.appendChild (macroTree(), nullptr);
    state.removeChild (state.getChildWithName ("MIDIMAP"), nullptr);
    state.appendChild (midiMapTree(), nullptr);   // your MIDI learn travels with the Live set
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, destData);
}

void ToxnAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            // PRINT left TOXN in 0.5: a set that has one just drops it
            if (auto pt = tree.getChildWithName ("PRINT"); pt.isValid()) tree.removeChild (pt, nullptr);
            // 0.6: LENGTH MODE became SUSTAIN, and the SIMPLE LENGTH knob folds into DECAY and RELEASE (before unknown ids are dropped)
            {
                auto child = [&tree] (const std::string& id)
                {
                    for (auto c : tree) if (c.hasType ("PARAM") && c.getProperty ("id").toString() == juce::String (id)) return c;
                    return juce::ValueTree();
                };
                migrateLegacy ([&] (const std::string& id) { return (float) child (id).getProperty ("value", 0.0f); },
                               [&] (const std::string& id, float x)
                               {
                                   auto c = child (id);
                                   if (! c.isValid()) { c = juce::ValueTree ("PARAM"); c.setProperty ("id", juce::String (id), nullptr); tree.appendChild (c, nullptr); }
                                   c.setProperty ("value", x, nullptr);
                               },
                               [&] (const std::string& id) { return child (id).isValid(); });
                if (auto snaps = tree.getChildWithName ("SNAPSHOTS"); snaps.isValid())
                    for (auto sn : snaps)
                        migrateLegacy ([&sn] (const std::string& id) { return (float) sn.getProperty (juce::Identifier (id)); },
                                       [&sn] (const std::string& id, float x) { sn.setProperty (juce::Identifier (id), x, nullptr); },
                                       [&sn] (const std::string& id) { return sn.hasProperty (juce::Identifier (id)); });
            }
            // and the tearout controls it had (GRIT, TALK, MOVE, MANGLE...) aren't carried along
            for (int i = tree.getNumChildren(); --i >= 0;)
            {
                const auto c = tree.getChild (i);
                if (c.hasType ("PARAM") && findDef (c.getProperty ("id").toString().toStdString()) == nullptr) tree.removeChild (i, nullptr);
            }
            auto st = tree.getChildWithName ("SAMPLE");
            std::shared_ptr<SampleData> sd;
            if (st.isValid())
            {
                juce::MemoryBlock mb;
                if (mb.fromBase64Encoding (st.getProperty ("data").toString()) && mb.getSize() >= 2)
                {
                    sd = std::make_shared<SampleData>();
                    sd->sampleRate = (double) st.getProperty ("rate", 44100.0);
                    sd->name = st.getProperty ("name").toString();
                    sd->path = st.getProperty ("path").toString();
                    const auto* d = static_cast<const juce::int16*> (mb.getData());
                    sd->samples.resize (mb.getSize() / sizeof (juce::int16));
                    for (size_t i = 0; i < sd->samples.size(); ++i)
                        sd->samples[i] = (float) juce::ByteOrder::swapIfBigEndian (d[i]) / 32767.0f;
                }
                tree.removeChild (st, nullptr);
            }
            const auto map = tree.getChildWithName ("MIDIMAP");
            loadMidiMap (map);
            if (map.isValid()) tree.removeChild (map, nullptr);
            const auto wtt = tree.getChildWithName ("WAVETABLE");
            auto wt = wavetableFromTree (wtt);
            if (wtt.isValid()) tree.removeChild (wtt, nullptr);
            const auto mt = tree.getChildWithName ("MACROS");
            if (mt.isValid()) { loadMacroTree (mt); tree.removeChild (mt, nullptr); }
            else resetMacros();   // a set saved before 0.4: the standard assignments (the macros sit at 0, so nothing changes)
            // a set saved before 0.5 is the tearout TOXN: it opens in FULL with its 808 as it was
            const bool before05 = ! tree.hasProperty ("uiView");
            apvts.replaceState (tree);
            if (before05)
            {
                // the 808 is always on in 0.4 and its sub was one knob: carry that over
                if (p ("sub_level")->load() > 0.5f) setParamPlain ("sub_on", 1.0f);
                setSimpleView (false);
            }
            setSampleData (sd);
            setUserWavetable (wt);
            undoStack.clear(); redoStack.clear();
        }
}

//==============================================================================
// SAMPLE: your own sound, played with each note
void ToxnAudioProcessor::setSampleData (std::shared_ptr<const SampleData> sd)
{
    sampleKeep[1] = sampleKeep[0];
    sampleKeep[0] = engine.getSample();
    engine.setSample (std::move (sd));
}

juce::String ToxnAudioProcessor::loadSampleFile (const juce::File& f)
{
    if (! f.existsAsFile()) return "Couldn't find " + f.getFullPathName();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (f));
    if (reader == nullptr) return f.getFileName() + " isn't a sound file TOXN can read. Try WAV, AIFF, FLAC, OGG or MP3.";
    if (reader->sampleRate < 8000.0 || reader->lengthInSamples < 64) return f.getFileName() + " is too short to play.";
    const auto len = (int) std::min<juce::int64> (reader->lengthInSamples, (juce::int64) (reader->sampleRate * maxSampleSeconds));
    const int ch = (int) juce::jlimit (1u, 2u, reader->numChannels);
    juce::AudioBuffer<float> buf (ch, len);
    if (! reader->read (&buf, 0, len, 0, true, ch > 1)) return "Couldn't read " + f.getFileName();
    auto sd = std::make_shared<SampleData>();
    sd->sampleRate = reader->sampleRate;
    sd->name = f.getFileNameWithoutExtension();
    sd->path = f.getFullPathName();
    sd->samples.resize ((size_t) len);
    for (int i = 0; i < len; ++i)
    {
        float x = buf.getSample (0, i);
        if (ch > 1) x = 0.5f * (x + buf.getSample (1, i));   // the layer is mono, like the 808
        sd->samples[(size_t) i] = std::isfinite (x) ? juce::jlimit (-1.0f, 1.0f, x) : 0.0f;
    }
    setSampleData (sd);
    if (p ("smp_on")->load() < 0.5f) setParamPlain ("smp_on", 1.0f);
    autoTuneSample (false);   // only find its note: a layer (or a song reopening) keeps its own ROOT and TUNE
    return {};
}

//==============================================================================
// AUTO TUNE: find a one-shot's pitch, so it plays the note you play
float ToxnAudioProcessor::detectPitch (const float* x, int n, double sampleRate)
{
    if (x == nullptr || n < 64 || sampleRate < 4000.0) return -1.0f;
    // down to about 4 kHz (plenty for 25 to 250 Hz), averaging as we go
    const int step = std::max (1, (int) std::floor (sampleRate / 4000.0));
    const double rate = sampleRate / step;
    std::vector<float> y;
    y.reserve ((size_t) (n / step + 1));
    for (int i = 0; i + step <= n; i += step)
    {
        float acc = 0.0f;
        for (int k = 0; k < step; ++k) acc += x[i + k];
        y.push_back (acc / (float) step);
    }
    // skip the attack (the click and the pitch drop): start 60 ms after the loudest point, look at up to 0.5 s
    int pk = 0;
    for (int i = 0; i < (int) y.size() && i < (int) (rate * 0.3); ++i) if (std::abs (y[(size_t) i]) > std::abs (y[(size_t) pk])) pk = i;
    const int minLag = (int) std::floor (rate / 250.0), maxLag = (int) std::ceil (rate / 25.0);
    // 150 ms in, most 808s have finished their pitch drop; a short one starts at 60 ms
    int start = pk + (int) (rate * 0.15);
    if ((int) y.size() - start - maxLag - 2 < (int) (rate * 0.2)) start = pk + (int) (rate * 0.06);
    const int win = std::min ((int) (rate * 0.5), (int) y.size() - start - maxLag - 2);
    if (win < 2 * maxLag) return -1.0f;
    // YIN: the cumulative mean normalised difference, then the first dip under the threshold
    std::vector<double> d ((size_t) maxLag + 2, 0.0);
    for (int lag = 1; lag <= maxLag + 1; ++lag)
    {
        double acc = 0.0;
        for (int i = 0; i < win; ++i) { const double e = (double) y[(size_t) (start + i)] - (double) y[(size_t) (start + i + lag)]; acc += e * e; }
        d[(size_t) lag] = acc;
    }
    double run = 0.0;
    std::vector<double> c ((size_t) maxLag + 2, 1.0);
    for (int lag = 1; lag <= maxLag + 1; ++lag)
    {
        run += d[(size_t) lag];
        c[(size_t) lag] = run > 0.0 ? d[(size_t) lag] * lag / run : 1.0;
    }
    int best = -1;
    for (int lag = std::max (2, minLag); lag <= maxLag; ++lag)
        if (c[(size_t) lag] < 0.2)
        {
            while (lag + 1 <= maxLag && c[(size_t) (lag + 1)] < c[(size_t) lag]) ++lag;
            best = lag;
            break;
        }
    if (best < 0)
    {
        double m = 1.0e9;
        for (int lag = std::max (2, minLag); lag <= maxLag; ++lag) if (c[(size_t) lag] < m) { m = c[(size_t) lag]; best = lag; }
        if (m > 0.45) return -1.0f;   // nothing clearly pitched
    }
    // between the samples
    double lagF = best;
    {
        const double a = c[(size_t) best - 1], b = c[(size_t) best], cc = c[(size_t) best + 1];
        const double den = a - 2.0 * b + cc;
        if (std::abs (den) > 1.0e-12) lagF += juce::jlimit (-0.5, 0.5, 0.5 * (a - cc) / den);
    }
    const double hz = rate / lagF;
    if (hz < 20.0 || hz > 300.0) return -1.0f;
    return (float) (69.0 + 12.0 * std::log2 (hz / 440.0));
}

void ToxnAudioProcessor::autoTuneSample (bool apply)
{
    auto sd = engine.getSample();
    const float note = sd != nullptr && ! sd->samples.empty() ? detectPitch (sd->samples.data(), (int) sd->samples.size(), sd->sampleRate) : -1.0f;
    apvts.state.setProperty ("smpPitch", note, nullptr);
    if (! apply || p ("smp_autotune")->load() < 0.5f || note < 0.0f) return;
    // the root is the nearest note at or under it, and TUNE takes up the cents, so playing C1 plays a C1
    int root = (int) std::lround (note);
    float tune = (float) root - note;
    while (root < 24) { root += 12; }
    while (root > 84) { root -= 12; }
    beginBulkEdit();
    setParamPlain ("smp_root", (float) root);
    setParamPlain ("smp_tune", tune + (float) (root - (int) std::lround (note)));
    setParamPlain ("smp_keys", 0.0f);
    endBulkEdit();
}

void ToxnAudioProcessor::setAutoTune (bool on)
{
    setParamPlain ("smp_autotune", on ? 1.0f : 0.0f);
    if (on) autoTuneSample (true);
    else
    {
        beginBulkEdit();
        setParamPlain ("smp_root", 36.0f);
        setParamPlain ("smp_tune", 0.0f);
        endBulkEdit();
    }
}

//============================================================================== the 808 picker
juce::File ToxnAudioProcessor::folder808()
{
    const auto dir = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("McEastlandAudio/TOXN/808s");
    if (! dir.isDirectory()) dir.createDirectory();
    return dir;
}

std::vector<ToxnAudioProcessor::Sound808> ToxnAudioProcessor::list808() const
{
    std::vector<Sound808> out;
    const auto& m = models808();
    for (int i = 0; i < (int) m.size(); ++i) out.push_back ({ m[(size_t) i].name, m[(size_t) i].kind, i, {} });
    auto files = folder808().findChildFiles (juce::File::findFiles, true, "*.wav;*.aif;*.aiff;*.flac");
    files.sort();
    for (const auto& f : files) out.push_back ({ f.getFileNameWithoutExtension(), "YOURS", -1, f });
    return out;
}

juce::String ToxnAudioProcessor::pick808 (const Sound808& s)
{
    if (s.model >= 0 && s.model < (int) models808().size())
    {
        const auto& md = models808()[(size_t) s.model];
        beginBulkEdit();
        for (const auto& id : model808Ids())
        {
            float v = findDef (id)->def;
            for (const auto& [k, x] : md.values) if (k == id) v = x;
            if (std::abs (getPlain (id) - v) > 1.0e-5f) setParamPlain (id, v);
        }
        // a WAV that was playing as the 808 steps aside
        if (current808().startsWith ("YOURS:") && getPlain ("smp_on") > 0.5f) setParamPlain ("smp_on", 0.0f);
        endBulkEdit();
        apvts.state.setProperty ("sound808", juce::String (md.name), nullptr);
        return {};
    }
    if (! s.file.existsAsFile()) return "Couldn't find " + s.file.getFullPathName();
    beginBulkEdit();
    auto err = loadSampleFile (s.file);
    if (err.isEmpty())
    {
        // your WAV is the 808 now: through DRIVE and TONE, following the keys, let go with RELEASE
        setParamPlain ("core_on", 0.0f);
        setParamPlain ("smp_route", 1.0f);
        setParamPlain ("smp_mode", 1.0f);
        setParamPlain ("smp_keys", 0.0f);
        setParamPlain ("smp_level", 0.0f);
        setParamPlain ("smp_start", 0.0f);
        setParamPlain ("smp_lowcut", 0.0f);
        setAutoTune (p ("smp_autotune")->load() > 0.5f);   // tuned to your keys, or as recorded on C1
        apvts.state.setProperty ("sound808", "YOURS:" + s.name, nullptr);
    }
    endBulkEdit();
    return err;
}

void ToxnAudioProcessor::clearSample()
{
    setSampleData (nullptr);
    if (p ("smp_on")->load() > 0.5f) setParamPlain ("smp_on", 0.0f);
}

//==============================================================================
// DRAG OUT: what you last played, written as a WAV for the DAW
juce::File ToxnAudioProcessor::bounceFolder()
{
    auto music = juce::File::getSpecialLocation (juce::File::userMusicDirectory);
    if (! music.isDirectory()) music = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);
    return music.getChildFile ("McEastlandAudio").getChildFile ("TOXN Bounces");
}

juce::File ToxnAudioProcessor::writeTake (juce::String& error)
{
    auto take = takes.copyTake();
    if (take.audio.getNumSamples() < 16 || take.sampleRate <= 0.0) { error = "Play a note first, then drag."; return {}; }
    const auto folder = bounceFolder();
    if (! folder.createDirectory()) { error = "Couldn't make the folder " + folder.getFullPathName(); return {}; }
    auto name = getPresetName().trim();
    if (name.isEmpty()) name = "Init";
    const juce::String base = juce::File::createLegalFileName ("TOXN " + name + " " + juce::String (noteName (take.note)));
    auto file = folder.getNonexistentChildFile (base, ".wav", false);
    std::unique_ptr<juce::OutputStream> out (file.createOutputStream().release());
    if (out == nullptr) { error = "Couldn't write " + file.getFullPathName(); return {}; }
    juce::WavAudioFormat wav;
    auto w = wav.createWriterFor (out, juce::AudioFormatWriterOptions{}.withSampleRate (take.sampleRate)
                                                                      .withNumChannels (2).withBitsPerSample (24));
    if (w == nullptr) { file.deleteFile(); error = "Couldn't write a WAV at this sample rate."; return {}; }
    if (! w->writeFromAudioSampleBuffer (take.audio, 0, take.audio.getNumSamples())) { error = "Couldn't write " + file.getFullPathName(); return {}; }
    w.reset();
    return file;
}

//==============================================================================
// RANDOM: a fresh patch from scratch. Everything is picked inside ranges that keep it musical, then a short note
// is rendered off-screen: near silence or plain noise is thrown away and another is rolled.
namespace
{
/** How noise-like a sound is, 0 (pure tone) to 1 (white noise), over 100 Hz to 10 kHz. */
float flatness (const std::vector<float>& x, double sr)
{
    constexpr int order = 11, n = 1 << order;
    if ((int) x.size() < n + (int) (sr * 0.02)) return 1.0f;
    juce::dsp::FFT fft (order);
    std::vector<float> buf ((size_t) n * 2);
    double sumLog = 0.0, sum = 0.0; int bins = 0;
    const int lo = (int) (100.0 * n / sr), hi = std::min (n / 2 - 1, (int) (10000.0 * n / sr));
    for (int start = (int) (sr * 0.02); start + n <= (int) x.size(); start += n)
    {
        for (int i = 0; i < n; ++i) buf[(size_t) i] = x[(size_t) (start + i)] * (0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) n));
        std::fill (buf.begin() + n, buf.end(), 0.0f);
        fft.performFrequencyOnlyForwardTransform (buf.data());
        for (int k = lo; k <= hi; ++k)
        {
            const double pw = (double) buf[(size_t) k] * buf[(size_t) k] + 1.0e-12;
            sumLog += std::log (pw); sum += pw; ++bins;
        }
    }
    if (bins == 0) return 1.0f;
    return (float) (std::exp (sumLog / bins) / (sum / bins));
}
} // namespace

void ToxnAudioProcessor::randomPatch (int kind)
{
    // kind 0: a bass (OSC A and B over the 808), kind 1: an 808
    const auto before = captureValues();
    const auto beforeName = getPresetName();
    const auto& defs = paramDefs();

    auto build = [&] (Values& v)
    {
        auto at = [&] (const std::string& id) -> float& { return v[(size_t) paramIndex (id)]; };
        auto set = [&] (const std::string& id, float x) { const auto* d = findDef (id); if (d != nullptr) at (id) = juce::jlimit (d->min, d->max, x); };
        auto rnd = [&] (float a, float b) { return a + (b - a) * random.nextFloat(); };
        auto chance = [&] (float pr) { return random.nextFloat() < pr; };
        auto pick = [&] (std::initializer_list<std::pair<int, float>> w)
        {
            float total = 0.0f; for (auto& x : w) total += x.second;
            float r = random.nextFloat() * total;
            for (auto& x : w) { if ((r -= x.second) <= 0.0f) return x.first; }
            return w.begin()->first;
        };
        // everything that shapes the sound starts from its default, then gets rolled. What you play with stays yours:
        // MONO/POLY, glide, bend, tune, output and your SAMPLE.
        static const char* const keep[] = { "voice_mode", "glide", "glide_mode", "glide_curve", "bend", "osc_tune", "osc_fine",
                                            "out_gain", "mono_below", "clip" };
        for (size_t k = 0; k < defs.size(); ++k)
        {
            const auto& id = defs[k].id;
            bool kept = id.rfind ("smp_", 0) == 0;
            for (auto* x : keep) kept = kept || id == x;
            if (! kept) v[k] = defs[k].def;
        }

        // ---- 808
        set ("core_on", 1.0f);
        set ("osc_wave", (float) pick ({ { 0, 4.0f }, { 1, 2.0f }, { 2, 1.0f }, { 3, 1.0f }, { 4, 2.0f } }));
        set ("osc_shape", rnd (0, kind == 1 ? 45 : 30));
        set ("drop_amt", chance (0.25f) ? 0.0f : rnd (5, 24));
        set ("drop_time", rnd (35, 160));
        set ("click", rnd (0, 45));
        set ("body", chance (0.4f) ? rnd (5, 40) : 0.0f);
        set ("amp_attack", rnd (0, 4));
        set ("amp_release", rnd (60, 300));
        if (kind == 0 && chance (0.55f)) { set ("amp_sustain", chance (0.6f) ? 100.0f : rnd (50, 90)); set ("amp_decay", rnd (400, 2000)); }
        else { set ("amp_sustain", 0.0f); set ("amp_decay", rnd (kind == 1 ? 900.0f : 500.0f, 3200)); }

        // ---- SUB
        if (chance (kind == 1 ? 0.35f : 0.55f))
        {
            set ("sub_on", 1.0f); set ("sub_level", rnd (30, 75));
            set ("sub_wave", (float) pick ({ { 0, 4.0f }, { 1, 1.0f }, { 2, 1.0f } }));
            set ("sub_oct", (float) pick ({ { 1, 3.0f }, { 0, 1.0f } }));
        }

        if (kind == 1)
        {
            set ("core_level", rnd (75, 95));
            // an 808: now and then some drive, a touch of filter
            if (chance (0.5f))
            {
                set ("drv_on", 1.0f);
                set ("drv_type", (float) pick ({ { 0, 4.0f }, { 1, 2.0f }, { 5, 2.0f }, { 4, 1.0f }, { 2, 1.0f }, { 3, 0.5f } }));
                set ("drv_amt", rnd (15, 70)); set ("drv_tone", rnd (-20, 30)); set ("drv_low", rnd (60, 150));
            }
            if (chance (0.25f)) { set ("filt_on", 1.0f); set ("filt_cutoff", std::exp2 (rnd (std::log2 (900.0f), std::log2 (6000.0f)))); set ("filt_reso", rnd (5, 35)); }
            if (chance (0.5f)) set ("squash_amt", rnd (20, 60));
            return;
        }

        // ---- OSC A and B
        set ("core_level", rnd (40, 85));
        const int style = pick ({ { 0, 3.0f }, { 1, 3.0f }, { 2, 2.0f } });   // 0 reese, 1 saw/square bass, 2 table bass
        for (int o = 0; o < 2; ++o)
        {
            const bool on = o == 0 || style == 0 || chance (0.55f);
            set (oscId (o, "on"), on ? 1.0f : 0.0f);
            if (! on) continue;
            const int type = style == 2 ? (o == 0 ? 0 : pick ({ { 0, 2.0f }, { 1, 2.0f }, { 2, 1.0f } }))
                           : style == 0 ? pick ({ { 1, 4.0f }, { 0, 2.0f } })
                                        : pick ({ { 1, 3.0f }, { 2, 3.0f }, { 3, 1.0f }, { 0, 1.0f } });
            set (oscId (o, "type"), (float) type);
            set (oscId (o, "table"), (float) random.nextInt (kNumFactoryTables));
            set (oscId (o, "pos"), rnd (0, 100));
            set (oscId (o, "shape"), chance (0.4f) ? rnd (10, 60) : 0.0f);
            set (oscId (o, "oct"), (float) pick ({ { 0, 4.0f }, { -1, 2.0f }, { 1, 1.0f } }));
            set (oscId (o, "semi"), o == 1 && chance (0.15f) ? 7.0f : 0.0f);
            set (oscId (o, "fine"), o == 1 ? rnd (3, 18) * (chance (0.5f) ? 1.0f : -1.0f) : 0.0f);
            const bool uni = style == 0 ? chance (0.7f) : chance (0.35f);
            set (oscId (o, "uni"), uni ? (float) (2 + random.nextInt (4)) : 1.0f);
            set (oscId (o, "detune"), rnd (8, 45));
            set (oscId (o, "level"), rnd (55, 85));
        }
        set ("osc_detune", style == 0 ? rnd (25, 70) : rnd (0, 30));
        set ("osc_lowcut", chance (0.6f) ? rnd (60, 160) : 0.0f);

        // ---- DRIVE
        if (chance (0.75f))
        {
            set ("drv_on", 1.0f);
            set ("drv_type", (float) random.nextInt ((int) driveTypes().size()));
            set ("drv_amt", rnd (20, 75)); set ("drv_tone", rnd (-25, 30)); set ("drv_mix", rnd (60, 100)); set ("drv_low", rnd (70, 160));
        }

        // ---- FILTER
        const bool filt = chance (0.7f);
        if (filt)
        {
            set ("filt_on", 1.0f);
            set ("filt_type", (float) pick ({ { 0, 6.0f }, { 1, 1.0f }, { 3, 0.5f } }));
            set ("filt_cutoff", std::exp2 (rnd (std::log2 (350.0f), std::log2 (3500.0f))));
            set ("filt_reso", rnd (10, 60)); set ("filt_drive", rnd (0, 40)); set ("filt_key", rnd (30, 80));
        }

        // ---- MOD: a slow move or a wobble, and the MOD envelope on the filter
        if (chance (0.55f))
        {
            set ("lfo_rate", (float) pick ({ { 0, 2.0f }, { 1, 2.0f }, { 2, 2.0f }, { 3, 2.0f }, { 4, 1.0f } }));
            set ("lfo_wave", (float) pick ({ { 0, 4.0f }, { 1, 2.0f }, { 2, 1.0f }, { 3, 1.0f }, { 4, 0.5f } }));
            set ("lfo_retrig", chance (0.3f) ? 1.0f : 0.0f);
            if (filt && chance (0.7f)) set (modId (kSrcLfo, kDestFilter), rnd (8, 36));
            else set (modId (kSrcLfo, kDestPos), rnd (20, 60));
            if (chance (0.3f)) set (modId (kSrcLfo, kDestDetune), rnd (15, 45));
        }
        if (filt && chance (0.45f)) { set ("menv_decay", rnd (150, 900)); set (modId (kSrcEnv, kDestFilter), rnd (12, 40)); }
        set (modId (kSrcWheel, kDestFilter), 24.0f);

        // ---- SQUASH and width
        if (chance (0.7f)) { set ("squash_amt", rnd (25, 70)); set ("squash_style", (float) random.nextInt (3)); }
        set ("width", rnd (20, 70));
    };

    // roll, render a short note, keep the first one that sounds like something (or the best of the tries)
    const double rate = 48000.0;
    Values best;
    float bestScore = -1.0e9f;
    for (int tryNo = 0; tryNo < 10; ++tryNo)
    {
        Values v = captureValues();
        build (v);
        auto prm = paramsFrom ([&] (const std::string& id) { return v[(size_t) paramIndex (id)]; });
        prm.smpOn = false;
        const auto out = Engine::renderNote (prm, rate, (double) engine.bpm.load(), 36, 1.2, nullptr, engine.getUserWavetable());
        double sq = 0.0; bool finite = ! out.empty();
        for (auto x : out) { if (! std::isfinite (x)) { finite = false; break; } sq += (double) x * x; }
        if (! finite) continue;
        const float rmsDb = juce::Decibels::gainToDecibels ((float) std::sqrt (sq / (double) out.size()), -120.0f);
        const float flat = flatness (out, rate);
        // loud enough to hear, not plain noise, not too loud
        const float score = -std::max (0.0f, -30.0f - rmsDb) - std::max (0.0f, rmsDb + 4.0f) - 60.0f * std::max (0.0f, flat - 0.25f);
        if (score > bestScore) { bestScore = score; best = v; }
        if (score >= 0.0f) break;
    }
    if (best.empty()) return;
    applyValues (best, true);
    apvts.state.setProperty ("presetName", juce::String (kind == 0 ? "RANDOM Bass " : "RANDOM 808 ") + juce::String (++randomCount), nullptr);
    pushUndo (before, beforeName);
}

juce::AudioProcessorEditor* ToxnAudioProcessor::createEditor() { return new ToxnAudioProcessorEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ToxnAudioProcessor(); }

//==============================================================================
// WAVETABLE: your own WAV as the LAYER's table
juce::ValueTree wavetableTree (const Wavetable& wt)
{
    juce::MemoryBlock mb (wt.raw.size() * sizeof (juce::int16));
    auto* d = static_cast<juce::int16*> (mb.getData());
    for (size_t i = 0; i < wt.raw.size(); ++i)
        d[i] = juce::ByteOrder::swapIfBigEndian ((juce::int16) juce::jlimit (-32767, 32767, juce::roundToInt (wt.raw[i] * 32767.0f)));
    juce::ValueTree t ("WAVETABLE");
    t.setProperty ("name", wt.name, nullptr);
    t.setProperty ("path", wt.path, nullptr);
    t.setProperty ("frames", wt.numFrames, nullptr);
    t.setProperty ("data", mb.toBase64Encoding(), nullptr);
    return t;
}

std::shared_ptr<const Wavetable> wavetableFromTree (const juce::ValueTree& t)
{
    if (! t.isValid()) return nullptr;
    juce::MemoryBlock mb;
    const int frames = (int) t.getProperty ("frames", 0);
    if (frames <= 0 || ! mb.fromBase64Encoding (t.getProperty ("data").toString())
        || mb.getSize() < (size_t) frames * Wavetable::frameLen * sizeof (juce::int16)) return nullptr;
    std::vector<float> raw ((size_t) frames * Wavetable::frameLen);
    const auto* d = static_cast<const juce::int16*> (mb.getData());
    for (size_t i = 0; i < raw.size(); ++i) raw[i] = (float) juce::ByteOrder::swapIfBigEndian (d[i]) / 32767.0f;
    return makeWavetable (std::move (raw), frames, t.getProperty ("name").toString(), t.getProperty ("path").toString());
}

void ToxnAudioProcessor::setUserWavetable (std::shared_ptr<const Wavetable> wt)
{
    tableKeep[1] = tableKeep[0];
    tableKeep[0] = engine.getUserWavetable();
    engine.setUserWavetable (std::move (wt));
}

juce::String ToxnAudioProcessor::loadWavetableFile (const juce::File& f, int osc)
{
    if (! f.existsAsFile()) return "Couldn't find " + f.getFullPathName();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (f));
    if (reader == nullptr) return f.getFileName() + " isn't a sound file TOXN can read. Try a WAV.";
    const auto len = (int) std::min<juce::int64> (reader->lengthInSamples, (juce::int64) 256 * Wavetable::frameLen);
    if (len < 16) return f.getFileName() + " is too short to use as a wave.";
    const int ch = (int) juce::jlimit (1u, 2u, reader->numChannels);
    juce::AudioBuffer<float> buf (ch, len);
    if (! reader->read (&buf, 0, len, 0, true, ch > 1)) return "Couldn't read " + f.getFileName();
    std::vector<float> mono ((size_t) len);
    for (int i = 0; i < len; ++i)
    {
        float x = buf.getSample (0, i);
        if (ch > 1) x = 0.5f * (x + buf.getSample (1, i));
        mono[(size_t) i] = std::isfinite (x) ? x : 0.0f;
    }
    std::vector<float> raw;
    const int frames = wavesFromAudio (mono.data(), len, raw);
    auto wt = makeWavetable (std::move (raw), frames, f.getFileNameWithoutExtension(), f.getFullPathName());
    if (wt == nullptr) return "Couldn't make a wavetable from " + f.getFileName();
    setUserWavetable (wt);
    osc = juce::jlimit (0, 1, osc);
    if ((int) std::lround (p (oscId (osc, "table"))->load()) != kUserTable) setParamPlain (oscId (osc, "table"), (float) kUserTable);
    if (p (oscId (osc, "type"))->load() > 0.5f) setParamPlain (oscId (osc, "type"), 0.0f);
    if (p (oscId (osc, "on"))->load() < 0.5f) setParamPlain (oscId (osc, "on"), 1.0f);
    return {};
}

std::shared_ptr<const Wavetable> ToxnAudioProcessor::currentWavetable (int osc) const
{
    const int t = (int) std::lround (p (oscId (juce::jlimit (0, 1, osc), "table"))->load());
    if (t >= kUserTable)
        if (auto u = engine.getUserWavetable()) return u;
    return factoryWavetables()[(size_t) juce::jlimit (0, kNumFactoryTables - 1, t)];
}

//==============================================================================
// MACROS
bool ToxnAudioProcessor::canAssignToMacro (const std::string& id)
{
    const auto* d = findDef (id);
    return d != nullptr && (d->kind == ParamDef::Float || d->kind == ParamDef::Int) && ! isMacroId (id) && id != "out_gain";
}

std::vector<ToxnAudioProcessor::MacroTarget> ToxnAudioProcessor::macroTargets (int m) const
{
    std::vector<MacroTarget> r;
    if (m < 0 || m >= kNumMacros) return r;
    const auto& defs = paramDefs();
    for (int k = 0; k < kMacroSlots; ++k)
    {
        const int idx = macros[(size_t) m][(size_t) k].param.load();
        if (idx >= 0 && idx < (int) defs.size()) r.push_back ({ defs[(size_t) idx].id, macros[(size_t) m][(size_t) k].depth.load(), k });
    }
    return r;
}

int ToxnAudioProcessor::macroOf (const std::string& id) const
{
    const int idx = paramIndexFast (id);
    if (idx < 0) return -1;
    for (int m = 0; m < kNumMacros; ++m)
        for (auto& s : macros[(size_t) m]) if (s.param.load() == idx) return m;
    return -1;
}

bool ToxnAudioProcessor::assignMacro (int m, const std::string& id, float depth)
{
    if (m < 0 || m >= kNumMacros || ! canAssignToMacro (id)) return false;
    const int idx = paramIndexFast (id);
    for (auto& s : macros[(size_t) m]) if (s.param.load() == idx) { s.depth = depth; ++macroChanges; return true; }
    for (auto& s : macros[(size_t) m])
        if (s.param.load() < 0)
        {
            unassignMacro (id);
            s.depth = juce::jlimit (-1.0f, 1.0f, depth);
            s.param = idx;
            ++macroChanges;
            return true;
        }
    return false;
}

void ToxnAudioProcessor::unassignMacro (const std::string& id)
{
    const int idx = paramIndexFast (id);
    for (auto& mm : macros) for (auto& s : mm) if (idx >= 0 && s.param.load() == idx) { s.param = -1; s.depth = 0.0f; ++macroChanges; }
}

void ToxnAudioProcessor::setMacroDepth (int m, int slot, float depth)
{
    if (m < 0 || m >= kNumMacros || slot < 0 || slot >= kMacroSlots) return;
    macros[(size_t) m][(size_t) slot].depth = juce::jlimit (-1.0f, 1.0f, depth);
    ++macroChanges;
}

juce::ValueTree ToxnAudioProcessor::macroTree() const
{
    juce::ValueTree t ("MACROS");
    for (int m = 0; m < kNumMacros; ++m)
        for (const auto& mt : macroTargets (m))
        {
            juce::ValueTree a ("ASSIGN");
            a.setProperty ("macro", m + 1, nullptr);
            a.setProperty ("id", juce::String (mt.id), nullptr);
            a.setProperty ("depth", mt.depth, nullptr);
            t.appendChild (a, nullptr);
        }
    return t;
}

void ToxnAudioProcessor::loadMacroTree (const juce::ValueTree& t)
{
    for (auto& mm : macros) for (auto& s : mm) { s.param = -1; s.depth = 0.0f; }
    for (auto a : t)
        if (a.hasType ("ASSIGN"))
            assignMacro ((int) a.getProperty ("macro", 0) - 1, a.getProperty ("id").toString().toStdString(), (float) a.getProperty ("depth", 0.5));
    ++macroChanges;
}

void ToxnAudioProcessor::resetMacros()
{
    for (auto& mm : macros) for (auto& s : mm) { s.param = -1; s.depth = 0.0f; }
    // 1 TONE, 2 DIRT, 3 WIDTH, 4 WOBBLE
    assignMacro (0, "filt_cutoff", 0.45f); assignMacro (0, "oa_pos", 0.6f); assignMacro (0, "ob_pos", 0.6f);
    assignMacro (1, "drv_amt", 0.6f);      assignMacro (1, "body", 0.3f);
    assignMacro (2, "osc_detune", 0.7f);   assignMacro (2, "width", 0.4f);
    assignMacro (3, "lfo_to_filter", 0.25f); assignMacro (3, "lfo_to_pos", 0.2f);
    ++macroChanges;
}
