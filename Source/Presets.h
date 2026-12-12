#pragma once
// TOXN - factory presets. Each one lists only what differs from the defaults.
#include "ParamDefs.h"

namespace toxn
{
/** One knob on a macro: which macro (1 to 4), the knob, and how far the macro at 100% moves it (-1..1). */
struct MacroAssign { int macro; std::string id; float depth; };

struct FactoryPreset
{
    const char* name;
    const char* category;   // CLEAN 808, DIRTY 808, SUB, REESE or SYNTH
    const char* tag;        // short line next to the name
    std::vector<std::pair<std::string, float>> values;
    std::vector<MacroAssign> macros {};   // empty: the standard macros
};

using PresetValues = std::vector<std::pair<std::string, float>>;

inline const std::vector<const char*>& presetCategories()
{
    static const std::vector<const char*> c { "CLEAN 808", "DIRTY 808", "SUB", "REESE", "SYNTH" };
    return c;
}

inline const std::vector<FactoryPreset>& factoryPresets()
{
    static const std::vector<FactoryPreset> list = []
    {
        // shorthand for the oscillators: drv types 0 Tube 1 Hard Clip 2 Fold 3 Bitcrush 4 Grit 5 Fuzz 6 Tape;
        // osc types 0 Table 1 Saw 2 Square 3 Triangle 4 Sine; tables 0 Warm Saw 1 Hollow 2 Organ 3 Reso Saw 4 Pulse 5 Grind 6 Vocal 7 Fold 8 Metal;
        // LFO rates 0 1 Bar 1 1/2 2 1/4 3 1/8 4 1/8 T 5 1/16
        std::vector<FactoryPreset> v;
        v.push_back ({ "Init", "CLEAN 808", "CLEAN SINE", {} });

        // ---------------------------------------------------------------- CLEAN 808
        v.push_back ({ "Classic Boom", "CLEAN 808", "CLASSIC 808", {
            { "amp_decay", 2200 }, { "drop_amt", 12 }, { "drop_time", 60 }, { "click", 20 } } });
        v.push_back ({ "Deep Sub", "CLEAN 808", "LOW + LONG", {
            { "amp_decay", 3200 }, { "drop_amt", 4 }, { "drop_time", 90 }, { "click", 0 }, { "mono_below", 300 } } });
        v.push_back ({ "Short Punchy", "CLEAN 808", "TIGHT + PUNCHY", { { "body", 25 },
            { "amp_decay", 380 }, { "amp_release", 60 }, { "drop_amt", 24 }, { "drop_time", 35 }, { "click", 45 }, { "osc_shape", 25 } } });
        v.push_back ({ "Knock", "CLEAN 808", "HARD KNOCK", { { "body", 30 },
            { "amp_decay", 650 }, { "drop_amt", 18 }, { "drop_time", 40 }, { "click", 60 }, { "osc_shape", 35 }, { "clip", 2 } } });
        v.push_back ({ "Long Glide", "CLEAN 808", "SLIDE BETWEEN NOTES", { { "body", 30 },
            { "amp_sustain", 100 }, { "amp_release", 260 }, { "glide", 160 }, { "drop_amt", 7 }, { "drop_time", 80 }, { "osc_shape", 12 }, { "click", 15 } } });
        v.push_back ({ "Square Bounce", "CLEAN 808", "BOUNCY + BRIGHT", {
            { "osc_wave", 2 }, { "osc_shape", 30 }, { "amp_decay", 900 }, { "drop_amt", 10 }, { "drop_time", 50 }, { "click", 30 },
            { "sub_on", 1 }, { "sub_level", 55 }, { "sub_oct", 0 } } });
        v.push_back ({ "Round Thump", "CLEAN 808", "SOFT + ROUND", { { "body", 15 },
            { "osc_wave", 1 }, { "osc_shape", 15 }, { "amp_attack", 3 }, { "amp_decay", 1500 }, { "drop_amt", 9 }, { "drop_time", 70 }, { "click", 10 } } });
        v.push_back ({ "Tight Trap", "CLEAN 808", "SHORT TRAP", { { "body", 20 },
            { "amp_decay", 800 }, { "amp_release", 50 }, { "drop_amt", 16 }, { "drop_time", 45 }, { "click", 35 }, { "glide", 90 },
            { "squash_amt", 25 }, { "squash_style", 0 } } });

        // ---------------------------------------------------------------- DIRTY 808
        v.push_back ({ "Distorted Trap", "DIRTY 808", "DIRTY 808", { { "body", 40 },
            { "amp_decay", 1800 }, { "osc_shape", 55 }, { "click", 30 },
            { "drv_on", 1 }, { "drv_type", 0 }, { "drv_amt", 60 }, { "drv_low", 80 }, { "squash_amt", 30 } } });
        v.push_back ({ "FM 808", "DIRTY 808", "FM BITE", {
            { "osc_wave", 4 }, { "osc_shape", 40 }, { "amp_decay", 1600 }, { "click", 25 },
            { "drv_on", 1 }, { "drv_type", 0 }, { "drv_amt", 30 }, { "drv_low", 100 } } });
        v.push_back ({ "Tape 808", "DIRTY 808", "WARM TAPE", { { "body", 35 },
            { "amp_decay", 2000 }, { "osc_shape", 20 }, { "click", 15 },
            { "drv_on", 1 }, { "drv_type", 4 }, { "drv_amt", 40 }, { "drv_tone", -35 }, { "drv_low", 90 },
            { "filt_on", 1 }, { "filt_cutoff", 4500 }, { "filt_reso", 10 }, { "filt_key", 30 } } });
        v.push_back ({ "Clipped Boom", "DIRTY 808", "LOUD + CLIPPED", { { "body", 45 },
            { "amp_decay", 2400 }, { "drop_amt", 14 }, { "click", 30 },
            { "drv_on", 1 }, { "drv_type", 1 }, { "drv_amt", 50 }, { "drv_low", 70 }, { "clip", 2 } } });
        v.push_back ({ "Fuzz 808", "DIRTY 808", "FUZZED OUT", { { "body", 30 },
            { "osc_wave", 1 }, { "amp_decay", 1700 }, { "click", 20 },
            { "drv_on", 1 }, { "drv_type", 5 }, { "drv_amt", 55 }, { "drv_tone", -15 }, { "drv_low", 110 }, { "squash_amt", 35 } } });
        v.push_back ({ "Crushed 808", "DIRTY 808", "LO-FI CRUSH", {
            { "amp_decay", 1500 }, { "drop_amt", 12 }, { "click", 25 },
            { "drv_on", 1 }, { "drv_type", 3 }, { "drv_amt", 45 }, { "drv_mix", 70 }, { "drv_low", 120 } } });
        v.push_back ({ "Hard Knock", "DIRTY 808", "PUNCH + GRIT", { { "body", 50 },
            { "amp_decay", 700 }, { "drop_amt", 20 }, { "drop_time", 38 }, { "click", 65 }, { "osc_shape", 40 },
            { "drv_on", 1 }, { "drv_type", 1 }, { "drv_amt", 40 }, { "drv_low", 60 }, { "squash_amt", 45 }, { "squash_style", 2 }, { "clip", 2 } } });
        v.push_back ({ "Overdriven Glide", "DIRTY 808", "DIRTY SLIDES", { { "body", 40 },
            { "amp_sustain", 100 }, { "amp_release", 240 }, { "glide", 150 }, { "drop_amt", 6 }, { "osc_shape", 35 },
            { "drv_on", 1 }, { "drv_type", 0 }, { "drv_amt", 55 }, { "drv_low", 90 } } });

        // ---------------------------------------------------------------- SUB
        v.push_back ({ "Pure Sub", "SUB", "SINE SUB", {
            { "core_on", 0 }, { "drop_amt", 0 }, { "amp_sustain", 100 }, { "amp_release", 150 }, { "click", 0 },
            { "sub_on", 1 }, { "sub_level", 85 }, { "sub_oct", 0 }, { "mono_below", 250 } } });
        v.push_back ({ "Warm Sub", "SUB", "WARM SINE", { { "body", 25 },
            { "drop_amt", 2 }, { "amp_sustain", 100 }, { "amp_release", 160 }, { "click", 5 }, { "osc_shape", 10 },
            { "sub_on", 1 }, { "sub_level", 50 }, { "drv_on", 1 }, { "drv_type", 0 }, { "drv_amt", 20 }, { "drv_low", 60 } } });
        v.push_back ({ "Sub Click", "SUB", "SUB + CLICK", {
            { "drop_amt", 3 }, { "amp_decay", 1800 }, { "click", 55 },
            { "sub_on", 1 }, { "sub_level", 70 }, { "sub_oct", 0 } } });
        v.push_back ({ "Triangle Sub", "SUB", "SOFT EDGE", {
            { "core_on", 0 }, { "drop_amt", 0 }, { "amp_sustain", 100 }, { "amp_release", 140 },
            { "sub_on", 1 }, { "sub_level", 85 }, { "sub_wave", 1 }, { "sub_oct", 0 } } });
        v.push_back ({ "Garage Sub", "SUB", "UK GARAGE", { { "body", 20 },
            { "osc_wave", 1 }, { "drop_amt", 5 }, { "drop_time", 40 }, { "amp_decay", 600 }, { "amp_release", 80 }, { "click", 20 },
            { "sub_on", 1 }, { "sub_level", 55 }, { "sub_wave", 2 }, { "sub_oct", 0 }, { "glide", 70 } } });
        v.push_back ({ "Long Sub", "SUB", "HELD SUB", {
            { "drop_amt", 4 }, { "amp_sustain", 100 }, { "amp_release", 400 }, { "click", 10 },
            { "sub_on", 1 }, { "sub_level", 65 }, { "glide", 120 } } });

        // ---------------------------------------------------------------- REESE
        v.push_back ({ "Dark Reese", "REESE", "DARK + PHASING", {
            { "core_level", 55 }, { "drop_amt", 0 }, { "amp_sustain", 100 }, { "amp_release", 180 }, { "click", 0 },
            { "oa_on", 1 }, { "oa_type", 1 }, { "oa_level", 70 }, { "ob_on", 1 }, { "ob_type", 1 }, { "ob_fine", 12 }, { "ob_level", 70 },
            { "osc_detune", 40 }, { "osc_lowcut", 110 },
            { "filt_on", 1 }, { "filt_cutoff", 700 }, { "filt_reso", 25 }, { "filt_key", 40 },
            { "sub_on", 1 }, { "sub_level", 55 }, { "sub_oct", 0 } } });
        v.push_back ({ "Wide Reese", "REESE", "WIDE UNISON", {
            { "core_level", 50 }, { "drop_amt", 0 }, { "amp_sustain", 100 }, { "amp_release", 200 }, { "click", 0 },
            { "oa_on", 1 }, { "oa_type", 1 }, { "oa_uni", 5 }, { "oa_detune", 30 }, { "oa_level", 65 },
            { "ob_on", 1 }, { "ob_type", 1 }, { "ob_uni", 5 }, { "ob_detune", 35 }, { "ob_fine", 9 }, { "ob_level", 65 },
            { "osc_detune", 50 }, { "osc_lowcut", 130 }, { "width", 70 },
            { "filt_on", 1 }, { "filt_cutoff", 1400 }, { "filt_reso", 15 },
            { "sub_on", 1 }, { "sub_level", 60 }, { "sub_oct", 0 } } });
        v.push_back ({ "Reese 808", "REESE", "808 + REESE", { { "body", 20 },
            { "amp_decay", 2600 }, { "drop_amt", 12 }, { "click", 20 },
            { "oa_on", 1 }, { "oa_type", 1 }, { "oa_level", 55 }, { "ob_on", 1 }, { "ob_type", 1 }, { "ob_fine", 10 }, { "ob_level", 55 },
            { "osc_detune", 35 }, { "osc_lowcut", 100 },
            { "filt_on", 1 }, { "filt_cutoff", 1100 }, { "filt_reso", 20 } } });
        v.push_back ({ "Slow Phase Reese", "REESE", "SLOW MOVEMENT", {
            { "core_level", 50 }, { "drop_amt", 0 }, { "amp_sustain", 100 }, { "amp_release", 220 }, { "click", 0 },
            { "oa_on", 1 }, { "oa_type", 1 }, { "oa_level", 70 }, { "ob_on", 1 }, { "ob_type", 1 }, { "ob_fine", 5 }, { "ob_level", 70 },
            { "osc_detune", 25 }, { "osc_lowcut", 110 },
            { "filt_on", 1 }, { "filt_cutoff", 900 }, { "filt_reso", 30 },
            { "lfo_rate", 0 }, { "lfo_wave", 1 }, { "lfo_to_detune", 50 }, { "lfo_to_filter", 10 },
            { "sub_on", 1 }, { "sub_level", 55 }, { "sub_oct", 0 } } });
        v.push_back ({ "Gritty Reese", "REESE", "DRIVEN REESE", {
            { "core_level", 50 }, { "drop_amt", 0 }, { "amp_sustain", 100 }, { "amp_release", 180 }, { "click", 0 },
            { "oa_on", 1 }, { "oa_type", 1 }, { "oa_uni", 3 }, { "oa_level", 70 }, { "ob_on", 1 }, { "ob_type", 2 }, { "ob_fine", 14 }, { "ob_level", 60 },
            { "osc_detune", 45 }, { "osc_lowcut", 120 },
            { "drv_on", 1 }, { "drv_type", 5 }, { "drv_amt", 50 }, { "drv_tone", -20 }, { "drv_low", 130 },
            { "filt_on", 1 }, { "filt_cutoff", 1600 }, { "filt_reso", 25 }, { "filt_drive", 30 },
            { "squash_amt", 45 }, { "sub_on", 1 }, { "sub_level", 55 }, { "sub_oct", 0 } } });
        v.push_back ({ "Hollow Reese", "REESE", "HOLLOW TABLES", {
            { "core_level", 50 }, { "drop_amt", 0 }, { "amp_sustain", 100 }, { "amp_release", 200 }, { "click", 0 },
            { "oa_on", 1 }, { "oa_type", 0 }, { "oa_table", 1 }, { "oa_pos", 40 }, { "oa_level", 70 },
            { "ob_on", 1 }, { "ob_type", 0 }, { "ob_table", 1 }, { "ob_pos", 60 }, { "ob_fine", 11 }, { "ob_level", 70 },
            { "osc_detune", 35 }, { "osc_lowcut", 110 },
            { "lfo_rate", 1 }, { "lfo_to_pos", 30 },
            { "filt_on", 1 }, { "filt_cutoff", 1300 }, { "filt_reso", 20 },
            { "sub_on", 1 }, { "sub_level", 55 }, { "sub_oct", 0 } } });

        // ---------------------------------------------------------------- SYNTH
        v.push_back ({ "Saw Bass", "SYNTH", "CLASSIC SAW", {
            { "core_on", 0 }, { "drop_amt", 0 }, { "amp_sustain", 100 }, { "amp_release", 90 },
            { "oa_on", 1 }, { "oa_type", 1 }, { "oa_level", 75 },
            { "filt_on", 1 }, { "filt_cutoff", 1100 }, { "filt_reso", 25 }, { "menv_decay", 350 }, { "env_to_filter", 20 },
            { "sub_on", 1 }, { "sub_level", 60 } } });
        v.push_back ({ "Fat Square", "SYNTH", "THICK SQUARE", {
            { "core_on", 0 }, { "drop_amt", 0 }, { "amp_sustain", 100 }, { "amp_release", 100 },
            { "oa_on", 1 }, { "oa_type", 2 }, { "oa_level", 70 }, { "ob_on", 1 }, { "ob_type", 2 }, { "ob_oct", -1 }, { "ob_fine", 6 }, { "ob_level", 55 },
            { "osc_detune", 20 }, { "filt_on", 1 }, { "filt_cutoff", 900 }, { "filt_reso", 15 },
            { "sub_on", 1 }, { "sub_level", 55 } } });
        v.push_back ({ "Pluck Bass", "SYNTH", "SHORT PLUCK", {
            { "core_level", 60 }, { "drop_amt", 3 }, { "amp_decay", 450 }, { "amp_release", 70 }, { "click", 20 },
            { "oa_on", 1 }, { "oa_type", 1 }, { "oa_level", 70 },
            { "filt_on", 1 }, { "filt_cutoff", 300 }, { "filt_reso", 30 }, { "menv_decay", 220 }, { "env_to_filter", 40 } } });
        v.push_back ({ "Rubber Bass", "SYNTH", "BOUNCY RUBBER", {
            { "core_level", 60 }, { "drop_amt", 7 }, { "drop_time", 45 }, { "amp_decay", 900 }, { "click", 10 },
            { "oa_on", 1 }, { "oa_type", 3 }, { "oa_shape", 30 }, { "oa_level", 75 },
            { "filt_on", 1 }, { "filt_cutoff", 500 }, { "filt_reso", 45 }, { "menv_decay", 300 }, { "env_to_filter", 30 },
            { "glide", 80 } } });
        v.push_back ({ "Acid Line", "SYNTH", "SQUELCHY ACID", {
            { "core_on", 0 }, { "drop_amt", 0 }, { "amp_sustain", 100 }, { "amp_release", 60 }, { "glide", 90 }, { "glide_mode", 0 },
            { "oa_on", 1 }, { "oa_type", 1 }, { "oa_level", 75 },
            { "filt_on", 1 }, { "filt_cutoff", 450 }, { "filt_reso", 75 }, { "filt_drive", 40 }, { "menv_decay", 260 }, { "env_to_filter", 36 },
            { "drv_on", 1 }, { "drv_type", 0 }, { "drv_amt", 35 }, { "drv_low", 0 } } });
        v.push_back ({ "Organ Bass", "SYNTH", "DRAWBAR ORGAN", {
            { "core_on", 0 }, { "drop_amt", 0 }, { "amp_sustain", 100 }, { "amp_attack", 4 }, { "amp_release", 120 },
            { "oa_on", 1 }, { "oa_type", 0 }, { "oa_table", 2 }, { "oa_pos", 35 }, { "oa_level", 75 },
            { "sub_on", 1 }, { "sub_level", 50 } } });
        v.push_back ({ "Stab Bass", "SYNTH", "SHORT STAB", {
            { "core_level", 55 }, { "drop_amt", 5 }, { "amp_decay", 300 }, { "amp_release", 60 }, { "click", 30 },
            { "oa_on", 1 }, { "oa_type", 1 }, { "oa_uni", 3 }, { "oa_detune", 25 }, { "oa_level", 65 },
            { "ob_on", 1 }, { "ob_type", 2 }, { "ob_semi", 7 }, { "ob_level", 45 },
            { "filt_on", 1 }, { "filt_cutoff", 2200 }, { "filt_reso", 20 }, { "width", 50 } } });
        v.push_back ({ "Glide Lead", "SYNTH", "SLIDING LEAD", {
            { "core_on", 0 }, { "drop_amt", 0 }, { "amp_sustain", 100 }, { "amp_release", 180 }, { "glide", 140 }, { "glide_mode", 1 },
            { "oa_on", 1 }, { "oa_type", 1 }, { "oa_oct", 1 }, { "oa_uni", 3 }, { "oa_detune", 20 }, { "oa_level", 70 },
            { "ob_on", 1 }, { "ob_type", 2 }, { "ob_oct", 1 }, { "ob_fine", 8 }, { "ob_level", 55 },
            { "filt_on", 1 }, { "filt_cutoff", 2500 }, { "filt_reso", 25 },
            { "lfo_rate", 3 }, { "lfo_retrig", 1 }, { "lfo_to_pitch", 0.3f }, { "width", 45 },
            { "sub_on", 1 }, { "sub_level", 40 } } });

        // 0.6: every sound is finished on the first page. Old LENGTH MODE settings become SUSTAIN, a light COMP glues the ones
        // that had none. DUCK stays off: it dips the punch, so it's yours to turn on when a kick shares the beat.
        for (auto& fp : v)
        {
            migrateLegacy (fp.values);
            if (std::string (fp.name) == "Init") continue;
            bool comp = false;
            for (const auto& kv : fp.values) comp = comp || kv.first == "squash_amt";
            if (! comp) { fp.values.emplace_back ("squash_amt", 20.0f); fp.values.emplace_back ("squash_style", 0.0f); }
        }

        // the mod wheel does something on every factory sound (nothing changes until you push it up):
        // it pushes the DRIVE, and opens the FILTER where one is on
        for (auto& fp : v)
        {
            if (std::string (fp.name) == "Init") continue;
            bool hasWheel = false, drive = false, filt = false;
            for (const auto& kv : fp.values)
            {
                hasWheel = hasWheel || kv.first.rfind ("wheel_", 0) == 0;
                drive = drive || (kv.first == "drv_on" && kv.second > 0.5f);
                filt = filt || (kv.first == "filt_on" && kv.second > 0.5f);
            }
            if (hasWheel) continue;
            if (! drive)
            {
                // a gentle tube that only touches the top, at 0 until the wheel moves
                fp.values.emplace_back ("drv_on", 1.0f); fp.values.emplace_back ("drv_amt", 0.0f); fp.values.emplace_back ("drv_low", 150.0f);
            }
            fp.values.emplace_back ("wheel_to_drive", 50.0f);
            if (filt) fp.values.emplace_back ("wheel_to_filter", 24.0f);
        }
        return v;
    }();
    return list;
}
} // namespace toxn
