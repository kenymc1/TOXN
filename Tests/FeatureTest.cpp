// Checks TOXN 0.3's three new features against the real processor and window:
// RANDOM (a fresh patch that sounds and can be undone), SAMPLE (your own sound as a layer, saved with the song)
// and DRAG (what you just played, written as a WAV to drag into the DAW).
// Run under a display (xvfb-run on Linux). With FEATURE_SHOTS=/some/dir set it also saves pictures there.
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "gui/Views.h"
#include <cstdio>

static int failures = 0, checks = 0;
#define CHECK(cond, msg) do { ++checks; const bool ok_ = (cond); if (! ok_) ++failures; std::printf ("  %s: %s\n", ok_ ? "ok" : "FAIL", juce::String (msg).toRawUTF8()); } while (0)

#if JUCE_LINUX
namespace juce::detail { bool dispatchNextMessageOnSystemQueue (bool returnIfNoPendingMessages); }
static void waitMs (int ms)
{
    const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) ms;
    while (juce::Time::getMillisecondCounter() < end)
        if (! juce::detail::dispatchNextMessageOnSystemQueue (true))
            juce::Thread::sleep (2);
}
#else
static void waitMs (int ms) { juce::Thread::sleep (ms); }
#endif

template <typename T> static T* findChild (juce::Component& c)
{
    if (auto* t = dynamic_cast<T*> (&c)) return t;
    for (auto* k : c.getChildren()) if (auto* t = findChild<T> (*k)) return t;
    return nullptr;
}

static void shot (juce::Component& c, const char* name)
{
    const auto dir = juce::SystemStats::getEnvironmentVariable ("FEATURE_SHOTS", {});
    if (dir.isEmpty()) return;
    auto img = c.createComponentSnapshot (c.getLocalBounds(), true, 1.0f);
    auto f = juce::File (dir).getChildFile (name);
    f.deleteFile();
    juce::FileOutputStream os (f);
    juce::PNGImageFormat().writeImageToStream (img, os);
}

constexpr double sr = 48000.0;
constexpr int block = 512;

/** Plays one note for `holdS` seconds, then lets it ring for `tailS`. Returns the left channel. */
static std::vector<float> play (ToxnAudioProcessor& p, int note, double holdS, double tailS)
{
    std::vector<float> out;
    const int hold = (int) (holdS * sr), total = hold + (int) (tailS * sr);
    juce::AudioBuffer<float> buf (2, block);
    for (int pos = 0; pos < total; pos += block)
    {
        juce::MidiBuffer m;
        if (pos == 0) m.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) 110), 0);
        if (pos <= hold && hold < pos + block) m.addEvent (juce::MidiMessage::noteOff (1, note), hold - pos);
        p.processBlock (buf, m);
        for (int i = 0; i < block; ++i) out.push_back (buf.getSample (0, i));
    }
    return out;
}

static void silence (ToxnAudioProcessor& p, double seconds)
{
    juce::AudioBuffer<float> buf (2, block);
    for (int pos = 0; pos < (int) (seconds * sr); pos += block) { juce::MidiBuffer m; p.processBlock (buf, m); }
}

static float peak (const std::vector<float>& x) { float m = 0.0f; for (auto v : x) m = std::max (m, std::abs (v)); return m; }
static bool finite (const std::vector<float>& x) { for (auto v : x) if (! std::isfinite (v)) return false; return true; }
static float diffPeak (const std::vector<float>& a, const std::vector<float>& b)
{
    float m = 0.0f;
    for (size_t i = 0; i < std::min (a.size(), b.size()); ++i) m = std::max (m, std::abs (a[i] - b[i]));
    return m;
}

static juce::File makeWav (const juce::File& f, double rate, int channels, double seconds, float hz)
{
    f.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> os (f.createOutputStream().release());
    auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions{}.withSampleRate (rate).withNumChannels (channels).withBitsPerSample (16));
    const int n = (int) (rate * seconds);
    juce::AudioBuffer<float> b (channels, n);
    for (int c = 0; c < channels; ++c)
        for (int i = 0; i < n; ++i)
            b.setSample (c, i, 0.7f * std::sin (juce::MathConstants<float>::twoPi * hz * (float) i / (float) rate) * (1.0f - (float) i / (float) n));
    w->writeFromAudioSampleBuffer (b, 0, n);
    return f;
}

static std::unique_ptr<ToxnAudioProcessor> fresh()
{
    auto p = std::make_unique<ToxnAudioProcessor>();
    p->setPlayConfigDetails (0, 2, sr, block);
    p->prepareToPlay (sr, block);
    return p;
}

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    const auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("toxn-feature-test");
    tmp.deleteRecursively();
    tmp.createDirectory();

    //==========================================================================
    std::printf ("RANDOM\n");
    {
        auto p = fresh();
        p->setParamPlain ("voice_mode", 1.0f);
        p->setParamPlain ("out_gain", -3.0f);
        juce::StringArray names;
        std::vector<float> firstRender;
        int sounding = 0, clean = 0, tries = 8;
        for (int k = 0; k < tries; ++k)
        {
            p->randomPatch (0);
            names.add (p->getPresetName());
            silence (*p, 0.3);
            const auto y = play (*p, 36, 0.5, 0.5);
            if (k == 0) firstRender = y;
            if (peak (y) > 0.05f) ++sounding;
            if (finite (y) && peak (y) < 2.0f) ++clean;
        }
        CHECK (names[0].startsWith ("RANDOM Bass"), "a bass roll is named " + names[0]);
        CHECK (names[0] != names[1], "each roll gets its own name");
        CHECK (sounding == tries, juce::String (sounding) + " of " + juce::String (tries) + " rolls make a sound you can hear");
        CHECK (clean == tries, "every roll stays finite and under +6 dB");
        CHECK (p->getPlain ("voice_mode") > 0.5f && std::abs (p->getPlain ("out_gain") + 3.0f) < 0.01f, "a roll keeps your voice mode and output level");
        CHECK (p->canUndo(), "a roll can be undone");
        p->undo();
        CHECK (p->getPresetName() == names[tries - 2], "undo goes back to the roll before (" + p->getPresetName() + ")");
        p->randomPatch (1);
        CHECK (p->getPresetName().startsWith ("RANDOM 808"), "the clean 808 roll is named " + p->getPresetName());
        CHECK (p->getPresetTag() == "RANDOM", "the preset bar tags it RANDOM");
        silence (*p, 0.3);
        CHECK (peak (play (*p, 36, 0.5, 0.3)) > 0.05f, "the clean 808 roll sounds");
        // the rolls really differ
        int differ = 0;
        auto a = fresh(), b = fresh();
        a->randomPatch (0); b->randomPatch (0); b->randomPatch (0);
        for (const auto& d : toxn::paramDefs()) if (std::abs (a->getPlain (d.id) - b->getPlain (d.id)) > 1.0e-4f) ++differ;
        CHECK (differ > 8, juce::String (differ) + " controls differ between two rolls");
    }

    //==========================================================================
    std::printf ("SAMPLE\n");
    {
        // every comparison renders on a fresh TOXN, so the free-running parts start the same
        const auto wav = makeWav (tmp.getChildFile ("my hit.wav"), 44100.0, 2, 0.6, 330.0f);
        auto render = [&] (std::function<void (ToxnAudioProcessor&)> setup, double hold = 0.4, double tail = 0.4)
        {
            auto q = fresh();
            if (setup) setup (*q);
            return play (*q, 36, hold, tail);
        };
        const auto off = render (nullptr);
        CHECK (diffPeak (off, render (nullptr)) <= 0.0f, "two plain renders from scratch match exactly");

        auto p = fresh();
        CHECK (p->getSample() == nullptr && p->getPlain ("smp_on") < 0.5f, "a new TOXN has no sound loaded and SAMPLE off");
        const auto bad = tmp.getChildFile ("notes.txt");
        bad.replaceWithText ("not audio");
        CHECK (p->loadSampleFile (bad).isNotEmpty() && p->getSample() == nullptr, "a file that isn't audio is refused with a message");
        const auto err = p->loadSampleFile (wav);
        CHECK (err.isEmpty(), "a stereo 44.1 kHz WAV loads" + (err.isEmpty() ? juce::String() : ": " + err));
        auto sd = p->getSample();
        CHECK (sd != nullptr && sd->name == "my hit" && std::abs ((double) sd->samples.size() / sd->sampleRate - 0.6) < 0.01, "it keeps its name and length");
        CHECK (p->getPlain ("smp_on") > 0.5f, "loading a sound switches SAMPLE on");

        const auto on = render ([&] (ToxnAudioProcessor& q) { q.loadSampleFile (wav); });
        CHECK (finite (on) && diffPeak (on, off) > 0.05f, "your sound plays with the note (" + juce::String (diffPeak (on, off), 3) + " added)");
        const auto quiet = render ([&] (ToxnAudioProcessor& q) { q.loadSampleFile (wav); q.setParamPlain ("smp_level", -36.0f); });
        CHECK (diffPeak (quiet, off) < diffPeak (on, off) * 0.1f, "LEVEL turns it down");
        // with DRIVE on, CLEAN keeps your sound untouched and THROUGH sends it through the drive
        const auto onG = render ([&] (ToxnAudioProcessor& q) { q.setParamPlain ("drv_on", 1.0f); q.setParamPlain ("drv_amt", 80.0f); q.loadSampleFile (wav); });
        const auto mangled = render ([&] (ToxnAudioProcessor& q) { q.setParamPlain ("drv_on", 1.0f); q.setParamPlain ("drv_amt", 80.0f); q.loadSampleFile (wav); q.setParamPlain ("smp_route", 1.0f); });
        CHECK (finite (mangled) && diffPeak (mangled, onG) > 0.01f, "THROUGH sends it through the chain instead (" + juce::String (diffPeak (mangled, onG), 3) + " different)");
        const auto loaded = render ([&] (ToxnAudioProcessor& q) { q.loadSampleFile (wav); q.setParamPlain ("smp_on", 0.0f); });
        CHECK (diffPeak (loaded, off) <= 0.0f, "with SAMPLE switched off it sounds exactly like before");
        const auto up = render ([&] (ToxnAudioProcessor& q) { q.loadSampleFile (wav); q.setParamPlain ("smp_keys", 1.0f); });
        CHECK (diffPeak (up, on) <= 0.0f, "FIXED plays it at its own pitch on C1, same as FOLLOW at the root note");

        // one-shot keeps playing after the key is let go, HOLD stops with it
        const auto shotRun = render ([&] (ToxnAudioProcessor& q) { q.loadSampleFile (wav); }, 0.05, 0.5);
        const auto holdRun = render ([&] (ToxnAudioProcessor& q) { q.loadSampleFile (wav); q.setParamPlain ("smp_mode", 1.0f); }, 0.05, 0.5);
        const auto bare = render (nullptr, 0.05, 0.5);
        auto tailE = [&] (const std::vector<float>& y)
        {
            double e = 0;
            for (size_t i = (size_t) (0.25 * sr); i < (size_t) (0.5 * sr) && i < y.size(); ++i) e += (y[i] - bare[i]) * (y[i] - bare[i]);
            return e;
        };
        CHECK (tailE (shotRun) > tailE (holdRun) * 10.0 + 1.0e-6, "ONE-SHOT rings past a short note, HOLD stops with the key");

        // saved with the song
        juce::MemoryBlock state;
        p->getStateInformation (state);
        auto q = fresh();
        q->setStateInformation (state.getData(), (int) state.getSize());
        auto qd = q->getSample();
        bool same = qd != nullptr && sd != nullptr && qd->samples.size() == sd->samples.size();
        if (same) for (size_t i = 0; i < sd->samples.size(); ++i) if (std::abs (qd->samples[i] - sd->samples[i]) > 2.0f / 32768.0f) { same = false; break; }
        CHECK (same && qd->name == "my hit", "your sound is saved inside the song and comes back on reload, even if the file moves");
        CHECK (diffPeak (play (*q, 36, 0.4, 0.4), off) > 0.05f, "it plays after reload");

        // an old song (no SAMPLE in it) loads with nothing in the layer, and sounds as it did
        juce::MemoryBlock oldState;
        fresh()->getStateInformation (oldState);
        q->setStateInformation (oldState.getData(), (int) oldState.getSize());
        CHECK (q->getSample() == nullptr && q->getPlain ("smp_on") < 0.5f, "loading a song saved without a sound clears the layer");

        p->clearSample();
        CHECK (p->getSample() == nullptr && p->getPlain ("smp_on") < 0.5f, "CLEAR takes it out and switches SAMPLE off");
    }

    //==========================================================================
    std::printf ("DRAG\n");
    juce::File dragged;
    {
        auto p = fresh();
        juce::String err;
        silence (*p, 0.5);
        CHECK (! p->getTakes().hasTake() && ! p->writeTake (err).existsAsFile() && err.isNotEmpty(), "nothing to drag before you play");
        play (*p, 40, 0.5, 0.1);
        CHECK (p->getTakes().isRecording(), "playing starts a take");
        silence (*p, 3.0);
        CHECK (! p->getTakes().isRecording() && p->getTakes().hasTake(), "the take ends once the sound rings out");
        err = {};
        dragged = p->writeTake (err);
        CHECK (dragged.existsAsFile() && err.isEmpty(), "the take is written as " + dragged.getFileName());
        CHECK (dragged.getParentDirectory() == ToxnAudioProcessor::bounceFolder(), "in the TOXN Bounces folder, where it stays for your Live set");
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatReader> r (wav.createReaderFor (dragged.createInputStream().release(), true));
        CHECK (r != nullptr && r->numChannels == 2 && r->bitsPerSample == 24 && std::abs (r->sampleRate - sr) < 1.0, "a 24-bit stereo WAV at the session's rate");
        if (r != nullptr)
        {
            const double len = (double) r->lengthInSamples / r->sampleRate;
            juce::AudioBuffer<float> b (2, (int) r->lengthInSamples);
            r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
            int first = -1;
            for (int i = 0; i < b.getNumSamples() && first < 0; ++i) if (std::abs (b.getSample (0, i)) > 1.0e-4f) first = i;
            CHECK (len > 0.45 && len < 3.0, "it holds the note and its tail (" + juce::String (len, 2) + " s), not the silence after");
            CHECK (b.getMagnitude (0, b.getNumSamples()) > 0.05f, "and it isn't silent");
            CHECK (first >= 0 && first < 64, "it starts right on the note, with no silence in front");
        }
        CHECK (dragged.getFileName().startsWith ("TOXN ") && dragged.getFileName().contains ("E1"), "named after the sound and the note");

        // the window's DRAG chip
        std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
        auto* chip = findChild<toxn::ui::DragOut> (*ed);
        CHECK (chip != nullptr && chip->getRight() <= 984 && chip->getY() >= 630, "the window has a DRAG chip at the bottom right");
        if (chip != nullptr)
        {
            juce::String e1, e2;
            const auto f1 = chip->fileForDrag (e1), f2 = chip->fileForDrag (e2);
            CHECK (f1.existsAsFile() && f1 == f2, "dragging the same take twice uses one file");
            waitMs (300);
            shot (*ed, "drag-chip.png");
            f1.deleteFile();
        }
        if (auto* te = dynamic_cast<ToxnAudioProcessorEditor*> (ed.get()))
        {
            const auto wavFile = makeWav (tmp.getChildFile ("Vocal Chop.wav"), 48000.0, 1, 1.5, 180.0f);
            p->loadSampleFile (wavFile);
            te->selectModule (toxn::kSample);
            waitMs (400);
            shot (*ed, "sample-panel.png");
            p->randomPatch (0);
            waitMs (400);
            shot (*ed, "random.png");
        }
        ed.reset();
    }
    //==========================================================================
    std::printf ("0.6: THE 808 PICKER, AUTO TUNE AND OLD SONGS\n");
    {
        // an 808 of our own, made here: a click, a pitch drop from 160 Hz, settling on F#0 (46.25 Hz, MIDI 30, named as Live names it)
        auto make808 = [&] (const juce::File& f, float hz)
        {
            f.deleteFile();
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::OutputStream> os (f.createOutputStream().release());
            auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions{}.withSampleRate (44100.0).withNumChannels (1).withBitsPerSample (24));
            const int n = (int) (44100.0 * 1.4);
            juce::AudioBuffer<float> b (1, n);
            double ph = 0.0;
            for (int i = 0; i < n; ++i)
            {
                const double t = i / 44100.0;
                const double f0 = hz * std::pow (160.0 / hz, std::exp (-t * 30.0));
                ph += f0 / 44100.0;
                const float env = (float) std::exp (-t * 2.2);
                const float click = (float) (i < 60 ? 0.5 * (1.0 - i / 60.0) : 0.0);
                b.setSample (0, i, 0.8f * env * (float) std::tanh (1.6 * std::sin (juce::MathConstants<double>::twoPi * ph)) + click);
            }
            w->writeFromAudioSampleBuffer (b, 0, n);
            return f;
        };
        const auto boom = make808 (tmp.getChildFile ("My Boom F#.wav"), 46.25f);
        {
            juce::AudioFormatManager fm; fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (boom));
            juce::AudioBuffer<float> b (1, (int) r->lengthInSamples);
            r->read (&b, 0, (int) r->lengthInSamples, 0, true, false);
            const float note = ToxnAudioProcessor::detectPitch (b.getReadPointer (0), b.getNumSamples(), r->sampleRate);
            CHECK (std::abs (note - 30.0f) < 0.3f, "AUTO TUNE finds F#0 in an 808 with a click and a pitch drop (" + juce::String (note, 2) + ", want 30)");
            const auto sine = makeWav (tmp.getChildFile ("sine A1.wav"), 48000.0, 1, 1.0, 55.0f);
            std::unique_ptr<juce::AudioFormatReader> r2 (fm.createReaderFor (sine));
            juce::AudioBuffer<float> b2 (1, (int) r2->lengthInSamples);
            r2->read (&b2, 0, (int) r2->lengthInSamples, 0, true, false);
            const float n2 = ToxnAudioProcessor::detectPitch (b2.getReadPointer (0), b2.getNumSamples(), r2->sampleRate);
            CHECK (std::abs (n2 - 33.0f) < 0.3f, "and A0 in a plain 55 Hz tone (" + juce::String (n2, 2) + ")");
            std::vector<float> noise (48000);
            juce::Random rng (3);
            for (auto& x : noise) x = rng.nextFloat() * 2.0f - 1.0f;
            CHECK (ToxnAudioProcessor::detectPitch (noise.data(), (int) noise.size(), 48000.0) < 0.0f, "and says so when there's no clear note (noise)");
        }
        // counts the zero crossings of the settled part, for the pitch you hear
        auto heardHz = [] (const std::vector<float>& y, double from, double to)
        {
            int z = 0;
            for (int i = (int) (from * sr) + 1; i < (int) (to * sr); ++i) if ((y[(size_t) i - 1] < 0.0f) != (y[(size_t) i] < 0.0f)) ++z;
            return (float) z * 0.5f / (float) (to - from);
        };
        {
            auto p = fresh();
            const auto err = p->pick808 ({ "My Boom F#", "YOURS", -1, boom });
            CHECK (err.isEmpty() && p->current808() == "YOURS:My Boom F#", "your WAV becomes the 808 (" + p->current808() + ")");
            CHECK (p->getPlain ("core_on") < 0.5f && p->getPlain ("smp_on") > 0.5f && p->getPlain ("smp_route") > 0.5f,
                   "TOXN's own 808 steps aside and your WAV goes through DRIVE and TONE");
            CHECK (std::abs (p->getSamplePitch() - 30.0f) < 0.3f && (int) p->getPlain ("smp_root") == 30, "AUTO TUNE sets its root to F#0");
            silence (*p, 0.2);
            const auto y = play (*p, 36, 0.8, 0.1);
            const float hz = heardHz (y, 0.35, 0.75);
            CHECK (std::abs (hz - 65.41f) < 2.5f, "so playing C1 plays a C1 (" + juce::String (hz, 1) + " Hz, want 65.4)");
            p->setAutoTune (false);
            silence (*p, 0.2);
            const float hzOff = heardHz (play (*p, 36, 0.8, 0.1), 0.35, 0.75);
            CHECK (std::abs (hzOff - 46.25f) < 2.5f, "AUTO TUNE OFF plays it as recorded on C1 (" + juce::String (hzOff, 1) + " Hz)");
            const auto list = p->list808();
            int models = 0; for (const auto& s : list) if (s.model >= 0) ++models;
            CHECK (models == 24, juce::String (models) + " TOXN 808s in the picker");
            p->pick808 (list[0]);
            CHECK (p->getPlain ("core_on") > 0.5f && p->getPlain ("smp_on") < 0.5f && p->current808() == juce::String (list[0].name),
                   "picking a TOXN 808 brings the 808 back and sets your WAV aside");
        }
        {
            // every built-in 808 sounds, stays clean, and sits near the others in level
            float lo = 10.0f, hi = 0.0f; int good = 0;
            juce::String quietest, loudest;
            const auto list = fresh()->list808();
            for (const auto& s : list)
            {
                if (s.model < 0) continue;
                auto p = fresh();
                p->pick808 (s);
                silence (*p, 0.1);
                const auto y = play (*p, 36, 0.6, 0.3);
                const float pk = peak (y);
                if (finite (y) && pk > 0.1f && pk <= 1.0f) ++good;
                if (pk < lo) { lo = pk; quietest = s.name; }
                if (pk > hi) { hi = pk; loudest = s.name; }
            }
            CHECK (good == 24, juce::String (good) + " of 24 TOXN 808s sound, finite and at 0 dB or under");
            CHECK (hi / std::max (1.0e-6f, lo) < 4.0f, "peaks run " + juce::String (lo, 2) + " (" + quietest + ") to " + juce::String (hi, 2) + " (" + loudest + ")");
        }
        {
            // a song saved with TOXN 0.5: HOLD NOTE on, LENGTH turned up
            auto p = fresh();
            p->setParamPlain ("amp_decay", 400.0f);
            p->setParamPlain ("amp_release", 100.0f);
            juce::MemoryBlock mb; p->getStateInformation (mb);
            auto xml = juce::AudioProcessor::getXmlFromBinary (mb.getData(), (int) mb.getSize());
            auto tree = juce::ValueTree::fromXml (*xml);
            for (int i = tree.getNumChildren(); --i >= 0;)
                if (tree.getChild (i).hasType ("PARAM") && tree.getChild (i).getProperty ("id").toString() == "amp_sustain") tree.removeChild (i, nullptr);
            for (auto [id, v] : { std::pair<const char*, float> { "amp_mode", 1.0f }, { "simple_length", 80.0f } })
            {
                bool done = false;
                for (auto c : tree) if (c.hasType ("PARAM") && c.getProperty ("id").toString() == id) { c.setProperty ("value", v, nullptr); done = true; }
                if (! done) { juce::ValueTree c ("PARAM"); c.setProperty ("id", id, nullptr); c.setProperty ("value", v, nullptr); tree.appendChild (c, nullptr); }
            }
            juce::MemoryBlock old;
            juce::AudioProcessor::copyXmlToBinary (*tree.createXml(), old);
            auto q = fresh();
            q->setStateInformation (old.getData(), (int) old.getSize());
            CHECK (q->getPlain ("amp_sustain") > 99.0f, "an old song with HOLD NOTE on opens with SUSTAIN at 100%");
            CHECK (std::abs (q->getPlain ("amp_decay") - 400.0f * std::exp2 (0.6f * 2.0f)) < 2.0f
                   && std::abs (q->getPlain ("amp_release") - 100.0f * std::exp2 (0.6f * 1.3f)) < 1.0f
                   && std::abs (q->getPlain ("simple_length") - 50.0f) < 0.01f,
                   "and its LENGTH folds into DECAY and RELEASE (" + juce::String (q->getPlain ("amp_decay"), 0) + " ms, "
                   + juce::String (q->getPlain ("amp_release"), 0) + " ms), so it rings as long as before");
        }
        {
            // the new first page on screen
            auto p = fresh();
            p->setSimpleView (true);
            std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
            ed->setVisible (true);
            waitMs (500);
            shot (*ed, "simple-06.png");
            auto* row = findChild<toxn::ui::Sound808Row> (*ed);
            auto* knobs = findChild<toxn::ui::ShapeKnobs> (*ed);
            CHECK (row != nullptr && row->isVisible() && knobs != nullptr && knobs->isVisible(), "SIMPLE shows the 808 row and the eight knobs");
            if (row != nullptr)
            {
                const auto before = p->current808();
                row->step808 (1);
                CHECK (p->current808() != before && p->current808().isNotEmpty(), "> steps to the next 808 (" + p->current808() + ")");
                p->pick808 ({ "My Boom F#", "YOURS", -1, boom });
                waitMs (400);
                shot (*ed, "simple-06-yours.png");
                p->setParamPlain ("duck_on", 1.0f); p->setParamPlain ("rel_sync", 1.0f); p->setParamPlain ("note_mode", 1.0f);
                waitMs (300);
                shot (*ed, "simple-06-switches.png");
            }
            if (auto* te = dynamic_cast<ToxnAudioProcessorEditor*> (ed.get()))
            {
                p->setSimpleView (false);
                waitMs (400);
                shot (*ed, "full-06.png");
                te->selectModule (toxn::kCore);
                waitMs (300);
                shot (*ed, "full-06-808.png");
            }
            ed.reset();
        }
    }
    dragged.deleteFile();
    tmp.deleteRecursively();

    std::printf ("\n%d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
