# TOXN

An 808 and bass synth by McEastlandAudio, in the same family as HITT, VRTX, GLIS and LUMN. Play it from a MIDI clip: a clean 808 to start, two oscillators and a SUB to build basses on top of it.

![TOXN in SIMPLE](docs/screenshots/toxn-simple.png)

![TOXN in FULL](docs/screenshots/toxn-full.png)

- **SIMPLE and FULL:** TOXN opens in SIMPLE, one page with everything you reach for. **808 SOUND** at the top: step through 24 of TOXN's own 808s with < and > (LONG, PUNCHY and DIRTY), or pick your own WAV. Beside it, SYNTH (OSC A and B), SUB and YOUR OWN layer on top. Then **SHAPE**: eight big knobs, one job each, in the same order as your S49's eight knobs: PUNCH, SUSTAIN, RELEASE, GLIDE, DRIVE (with its flavour), TONE, COMP (with DUCK) and SUB. **OUTPUT** under them: width, sub mono, clip, volume and the meter. FULL has every setting, one panel at a time. Switching never loses anything.
- **The 808 picker and AUTO TUNE:** your own 808 one-shots go in Documents/McEastlandAudio/TOXN/808s (WAV, AIFF or FLAC) and show up under YOURS, or drop a WAV on the 808 card. TOXN finds each one's note, and with AUTO TUNE on it tunes it so the key you play is the note you hear. OFF plays it as recorded on C1. Your WAV goes through DRIVE and TONE like TOXN's own 808, and RELEASE lets it go.
- **SOUNDS:** beside the SIMPLE and FULL switch, five banks (CLEAN 808, DIRTY 808, SUB, REESE, SYNTH). Tap one for its presets.
- **808:** sine, triangle, square, saw or FM, with a pitch drop, click and body. DECAY fades each note like a classic 808; SUSTAIN holds it at a level while the key is down (100% is the old HOLD NOTE), and RELEASE lets it go, in ms or in time with your track (SYNC). HOLD stops it with the key; ONE-SHOT plays it out however short the MIDI note. MONO glides between overlapping notes; POLY plays up to 8 at once. GLIDE MODE: OVERLAP slides only when notes overlap, ALWAYS slides into every note; GLIDE CURVE picks SMOOTH, LINEAR or SWOOP.
- **OSC A and OSC B:** two synth oscillators that play with the 808. Each is a wavetable (nine original tables, with POSITION, or LOAD your own WAV or drop it on the panel) or a classic shape (saw, square, triangle, sine, with SHAPE), with OCTAVE, SEMI, FINE, UNISON up to 7, DETUNE and LEVEL. Detune B against A for reese and synth basses. Your wavetable is saved with your set and your presets. LOW CUT keeps them off the 808 and SUB.
- **SUB:** a clean sine, triangle or rounded square, the same, one or two octaves under the note. It follows the 808's pitch drop and never goes through DRIVE or FILTER.
- **SAMPLE:** your own sound as a layer. LOAD a WAV, AIFF, FLAC, OGG or MP3 (or drop one on the panel) and it plays with every note: CLEAN keeps it untouched, DRIVE sends it through the drive and filter. It follows your notes from its ROOT, or stays FIXED; ONE-SHOT lets it ring out, HOLD stops it with the key. The sound is saved inside your Live set, so it comes back even if the file moves.
- **DRIVE:** one distortion for the whole bass: TAPE, TUBE, HARD CLIP, FOLD, BITCRUSH, GRIT or FUZZ, with TONE, MIX, BODY and LOW KEEP, which leaves the lows under it clean.
- **FILTER:** low-pass, band-pass, high-pass or notch on everything but the SUB, with resonance, its own drive and key follow.
- **MOD:** one LFO in time with your track (1 bar down to 1/16, sine, triangle, saw, square or random), an envelope on each hit, velocity and your **mod wheel**, routed in one matrix to pitch, position, filter, drive, detune and level. The MOD strip under the panels has the quick ones: LFO DEPTH, ENV > CUT and WHEEL > DRIVE.
- **MASTER:** COMP (light, medium or heavy: thick and even, the quiet parts come up), DUCK (the 808 dips at each new hit and swells back, so a kick on the same beat has room), SUB MONO, WIDTH and CLIP.
- **NOTE:** shows the note you're playing, its frequency, how in tune it is, and the key of your clip, so the 808 sits in key.
- **The eight knobs:** PUNCH, SUSTAIN, RELEASE, GLIDE, DRIVE, TONE, COMP and SUB are TOXN's first eight controls, so a controller that follows the plugin lands on them. They're the SHAPE knobs in SIMPLE and the PLAY row in FULL. MIDI LEARN maps all eight in one go: press it, then turn your controller's knobs in order.
- **DRAG:** bottom right. Play something, then drag the chip into Live and it drops what you just played as a WAV clip: from the first note until it rings out, up to 30 seconds. The files stay in Music/McEastlandAudio/TOXN Bounces so your sets never lose them. Right-click it to save a copy somewhere else or open the folder.
- **MACROS:** press MACROS above the display. Four macro knobs (TONE, DIRT, WIDTH, WOBBLE to start), each turning up to eight others at once. Right-click any knob and pick Assign to Macro. They MIDI learn like any knob.
- **S49 and other controllers:** right-click any control to MIDI learn it; the mapping is saved with your set. See INSTALL.md.

## Your look

- **COLOR**, bottom right: Lava Red, Acid Lime or Chrome.
- **Analyzer**, top right of the display: WAVE (one hit of the 808 with its pitch drop), HEAT (spectrum bars), PRISM (before and after the chain) or WATERFALL (the last few seconds).

- **KEYS**, bottom left: drops an on-screen keyboard down under TOXN, five octaves from C0 (Ableton's naming). Click to play, lower on a key to play harder; notes from your MIDI clip light up. - and + move it an octave.

All three are saved with your Live set, so each TOXN on each track keeps its own.

VST3 and standalone on Mac and Windows, Audio Unit on Mac. Every control can be automated.

## Presets, snapshots, undo

37 factory presets: Init, CLEAN 808 (Classic Boom, Deep Sub, Short Punchy, Knock, Long Glide, Square Bounce, Round Thump, Tight Trap), DIRTY 808 (Distorted Trap, FM 808, Tape 808, Clipped Boom, Fuzz 808, Crushed 808, Hard Knock, Overdriven Glide), SUB (Pure Sub, Warm Sub, Sub Click, Triangle Sub, Garage Sub, Long Sub), REESE (Dark Reese, Wide Reese, Reese 808, Slow Phase Reese, Gritty Reese, Hollow Reese) and SYNTH (Saw Bass, Fat Square, Pluck Bass, Rubber Bass, Acid Line, Organ Bass, Stab Bass, Glide Lead). Every one has the mod wheel set up. Save your own with SAVE (your macros and your own wavetable go in the preset too), use four snapshots A to D, and UNDO and REDO.

To turn your own presets into factory presets: `python3 tools/preset_to_factory.py "My Preset.toxnpreset"` prints the line for Source/Presets.h, with only what differs from the defaults (and your macros, if you changed them). Saved presets live in ~/Library/Audio/Presets/McEastlandAudio/TOXN on Mac and %APPDATA%\McEastlandAudio\TOXN\Presets on Windows.

**RANDOM** rolls a fresh bass from scratch: oscillators, sub, drive, filter, a synced LFO and squash, each picked from ranges that stay musical. TOXN plays each roll quietly to itself first and throws away anything silent or just noise. Your voice mode, glide, bend, tuning, output and SAMPLE stay as they are, and UNDO takes a roll back. Right-click RANDOM for a clean 808 instead, or to vary a factory preset.

**Coming from TOXN 0.5:** old sets open with the same sound: HOLD NOTE comes back as SUSTAIN 100% and the old LENGTH knob is folded into DECAY and RELEASE. Automation on the old Length Mode is gone, automation on Drive Type lands one flavour later from BITCRUSH on (ASYM is now called GRIT, and TAPE is new), and controller knobs 1 to 8 now land on the new eight.

**Coming from TOXN 0.4:** the tearout parts (GROWL, MANGLE, TALK, MOVE, the three GRIT stages and PRINT) are gone. Old sets open with their 808, sub, filter, squash, sample and MIDI learn, in FULL; their tearout sound doesn't come back.

## Building

Needs CMake 3.22+ and a C++20 compiler. JUCE 8.0.10 is downloaded automatically (or pass `-DJUCE_SOURCE_DIR=/path/to/JUCE`).

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

Tests:

- `ToxnDspTests`: the sound engine (pitch drop, glide, both oscillators, SUB, DRIVE, FILTER, MOD, the mod wheel, MASTER, SAMPLE, wavetables, stability with everything on).
- `ToxnHostTest path/to/TOXN.vst3`: loads the VST3 the way a DAW does, plays MIDI, automates it, plays every factory preset, saves and reloads it with color, analyzer, keyboard, SIMPLE or FULL, macros, MIDI learn and your own wavetable, opens a 0.4 set, and opens the screen.
- `ToxnFeatureTest` (Linux, under a display): RANDOM, SAMPLE and DRAG against the real processor and window.
- `ToxnAboutTest` (Linux, under a display): the About splash. With `ABOUT_SHOTS=/some/dir` it also saves pictures of SIMPLE and each FULL panel there.
- `ToxnUiPreview path/to/TOXN.vst3 [seconds] [width] ["Param=0..1" ...] [theme=0..2] [analyzer=0..3] [module=0..7] [view=simple|full] [keys=1]`: opens the screen with a bass line playing.

Installers are built on GitHub Actions: every push runs the Linux build and tests; press **Run workflow** on the Actions tab for the Mac .pkg and Windows .exe. See INSTALL.md for installing.
