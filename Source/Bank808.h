#pragma once
// TOXN - the 808 picker's built-in sounds. Each one is a setting of TOXN's own 808 voice (no samples), so it plays
// in tune on every note. Your own 808 WAVs sit beside them: drop them in the 808s folder and they show up as YOURS.
#include "ParamDefs.h"

namespace toxn
{
struct Model808
{
    const char* name;
    const char* kind;   // LONG, PUNCHY or DIRTY
    std::vector<std::pair<std::string, float>> values;
};

/** What picking a built-in 808 sets. Anything a model leaves out goes back to its default, so each one always sounds the same. */
inline const std::vector<std::string>& model808Ids()
{
    static const std::vector<std::string> k { "core_on", "osc_wave", "osc_shape", "drop_amt", "drop_time", "click", "body",
                                              "amp_attack", "amp_decay", "simple_drive", "drv_type" };
    return k;
}

inline const std::vector<const char*>& kinds808() { static const std::vector<const char*> k { "LONG", "PUNCHY", "DIRTY" }; return k; }

inline const std::vector<Model808>& models808()
{
    // osc_wave 0 Sine 1 Triangle 2 Square 3 Saw 4 FM; drv_type 0 Tube 1 Hard Clip 2 Fold 3 Bitcrush 4 Grit 5 Fuzz 6 Tape
    static const std::vector<Model808> m {
        // ---- LONG: rings for bars, for slow trap, drill and R&B
        { "Boom Deep",      "LONG",   { { "amp_decay", 3400 }, { "drop_amt", 7 },  { "drop_time", 90 }, { "click", 8 } } },
        { "Long Ringer",    "LONG",   { { "amp_decay", 4200 }, { "drop_amt", 12 }, { "drop_time", 70 }, { "click", 15 }, { "body", 15 } } },
        { "Velvet",         "LONG",   { { "osc_wave", 1 }, { "osc_shape", 10 }, { "amp_decay", 3000 }, { "drop_amt", 9 }, { "drop_time", 80 }, { "click", 5 } } },
        { "Floor Shaker",   "LONG",   { { "amp_decay", 5200 }, { "drop_amt", 4 },  { "drop_time", 110 }, { "click", 0 } } },
        { "Warm Hum",       "LONG",   { { "osc_shape", 25 }, { "amp_decay", 2800 }, { "drop_amt", 10 }, { "drop_time", 60 }, { "click", 12 }, { "body", 30 } } },
        { "Night Drive",    "LONG",   { { "osc_wave", 1 }, { "osc_shape", 30 }, { "amp_decay", 3600 }, { "drop_amt", 14 }, { "drop_time", 75 }, { "click", 18 }, { "body", 20 } } },
        { "Slow Bloom",     "LONG",   { { "amp_attack", 6 }, { "amp_decay", 3800 }, { "drop_amt", 5 }, { "drop_time", 140 }, { "click", 0 }, { "body", 10 } } },
        { "Clean Classic",  "LONG",   { { "amp_decay", 2400 }, { "drop_amt", 12 }, { "drop_time", 60 }, { "click", 20 } } },
        // ---- PUNCHY: a hard knock up front, shorter tail
        { "Knock Out",      "PUNCHY", { { "amp_decay", 700 },  { "drop_amt", 20 }, { "drop_time", 38 }, { "click", 60 }, { "osc_shape", 35 }, { "body", 30 } } },
        { "Tight Trap",     "PUNCHY", { { "amp_decay", 900 },  { "drop_amt", 16 }, { "drop_time", 45 }, { "click", 40 }, { "body", 20 } } },
        { "Snap Back",      "PUNCHY", { { "amp_decay", 500 },  { "drop_amt", 24 }, { "drop_time", 30 }, { "click", 55 }, { "osc_shape", 20 } } },
        { "Bounce",         "PUNCHY", { { "osc_wave", 2 }, { "osc_shape", 30 }, { "amp_decay", 900 }, { "drop_amt", 10 }, { "drop_time", 50 }, { "click", 30 } } },
        { "Thump",          "PUNCHY", { { "osc_wave", 1 }, { "osc_shape", 15 }, { "amp_decay", 1200 }, { "drop_amt", 14 }, { "drop_time", 55 }, { "click", 35 }, { "body", 15 } } },
        { "Drill Slide",    "PUNCHY", { { "amp_decay", 1500 }, { "drop_amt", 18 }, { "drop_time", 50 }, { "click", 45 }, { "body", 25 }, { "osc_shape", 15 } } },
        { "Kick Hybrid",    "PUNCHY", { { "amp_decay", 650 },  { "drop_amt", 30 }, { "drop_time", 28 }, { "click", 70 }, { "body", 35 } } },
        { "Rubber",         "PUNCHY", { { "osc_wave", 4 }, { "osc_shape", 18 }, { "amp_decay", 1100 }, { "drop_amt", 12 }, { "drop_time", 45 }, { "click", 25 } } },
        // ---- DIRTY: drive built in, heard on phone speakers
        { "Tape Grit",      "DIRTY",  { { "amp_decay", 2000 }, { "drop_amt", 12 }, { "drop_time", 55 }, { "click", 25 }, { "body", 30 }, { "drv_type", 6 }, { "simple_drive", 45 } } },
        { "Tube Warm",      "DIRTY",  { { "amp_decay", 2400 }, { "drop_amt", 10 }, { "drop_time", 60 }, { "click", 20 }, { "body", 35 }, { "drv_type", 0 }, { "simple_drive", 40 } } },
        { "Distorted Trap", "DIRTY",  { { "osc_shape", 55 }, { "amp_decay", 1800 }, { "drop_amt", 12 }, { "drop_time", 50 }, { "click", 30 }, { "body", 40 }, { "drv_type", 0 }, { "simple_drive", 60 } } },
        { "Clipped",        "DIRTY",  { { "amp_decay", 1400 }, { "drop_amt", 16 }, { "drop_time", 40 }, { "click", 45 }, { "body", 30 }, { "drv_type", 1 }, { "simple_drive", 50 } } },
        { "Fuzz Box",       "DIRTY",  { { "osc_wave", 1 }, { "amp_decay", 1700 }, { "drop_amt", 12 }, { "click", 20 }, { "drv_type", 5 }, { "simple_drive", 45 } } },
        { "Grit Saw",       "DIRTY",  { { "osc_wave", 3 }, { "osc_shape", 20 }, { "amp_decay", 1600 }, { "drop_amt", 10 }, { "click", 20 }, { "drv_type", 4 }, { "simple_drive", 40 } } },
        { "Crushed",        "DIRTY",  { { "amp_decay", 1300 }, { "drop_amt", 14 }, { "drop_time", 45 }, { "click", 35 }, { "body", 20 }, { "drv_type", 3 }, { "simple_drive", 35 } } },
        { "Folded",         "DIRTY",  { { "osc_wave", 1 }, { "osc_shape", 20 }, { "amp_decay", 2000 }, { "drop_amt", 9 }, { "click", 15 }, { "drv_type", 2 }, { "simple_drive", 35 } } },
    };
    return m;
}
} // namespace toxn
