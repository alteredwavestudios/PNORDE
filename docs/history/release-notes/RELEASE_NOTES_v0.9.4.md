# PNORDE v0.9.4 TUNING (candidate)

This release changes how PNORDE talks to your synth (EDO tuning and per-note
expression) and adds a strum pattern editor. It also lets each chord
choose whether it follows the global OCTAVE.

## OUT + EXPRESS (footer, main page)

- **OUT** sets how notes reach the synth. It was in Settings and now lives
  in the footer, where it is automatable and set by the composer.
  - **STANDARD** – plain MIDI on one channel. One pitch wheel bends the whole
    channel, so only the SEQ melody voice is tuned and chords play 12-TET.
    Works with every synth.
  - **POLY AT** – STANDARD plus polyphonic aftertouch: every held chord,
    strum or keys note gets its own pressure.
  - **MPE** – each note gets its own channel (channel 2 = SEQ melody, then
    members 3–16). Each note can have:
    - its own **pitch bend**: exact EDO tuning plus detune;
    - its own **pressure**;
    - its own **timbre** (CC74).

    PNORDE sends the MPE configuration message. Set the synth's member bend
    range to the BEND dial (MPE default ±48).
  - **KEYMAP** – one MIDI key per EDO step: key 60 is the KEY's tonic.
    **EXPORT .SCL + .KBM** writes the tuning for the current EDO and key to
    `Documents/PNORDE/Tunings`. Load both files in a synth that reads Scala
    files. Notes are never bent, so chords of any size stay in tune.
- **EXPRESS** is one set of controls, translated for each OUT mode:
  - **DEPTH** – 0 = only your AFTERTOUCH lane (the old behaviour); 100 = the
    motion alone.
  - **SPREAD** – how differently the voices of one chord move (phase, delay,
    random path).
  - **MOTION** + **RATE** – STILL, SWELL (strings), BREATHE (pads), SHIMMER,
    DRIFT (slow random), PULSE (trance-gate). Rates from 4 bars to 1/16.
  - **DETUNE** (MPE) – voices fan out ± a few cents, like a chorus or unison
    spread. With DRIFT the detune wanders.
  - **TIMBRE** (MPE) – CC74 per note: higher voices are brighter and move
    with the shape.
  - **Presets:** STRING SWELL, AMBIENT BLOOM, SHIMMER KEYS, DRIFTING PAD,
    TRANCE GATE, WOBBLE STACK.
  - In STANDARD, EXPRESS sends the voices' mean as channel pressure.
  - The panel draws the pressure of four chord voices over two bars, so you
    can see what each control does.

## EDO scales: one complete set

- The 13 old "EDO mood" scales and the two 12-TET quarter-tone
  approximations (Rast, Bayati) are retired.
  - Nine of them have an exact twin in the researched catalogue. Projects
    that use one move onto the twin automatically: the notes are the same
    (tested).
  - The rest stay playable in old songs. The scale menu shows them as
    "retired – kept for this song".
- The scale menu now has one EDO section with one submenu per EDO. Each
  submenu has the **full gamut** (every step) first, then the scales inside
  that EDO.
- **9 new full gamuts:** 10, 11, 13, 15, 16, 23, 26, 34 and 41-EDO. They use
  a new append-only parameter, `pn_scale_cat2`.
- **EDO chords are tuned.** A chord set to FOLLOW SCALE in an EDO scale plays
  its exact tempered pitches in MPE (per-note bend) or KEYMAP (steps). In
  STANDARD / POLY AT it plays 12-TET, as before.

## COMPOSITION

- **8VA badge on every chord tile:**
  - Amber = **MOVE WITH OCTAVE**: the chord follows PNORDE's global OCTAVE.
  - Outline = freed: the chord stays where it is.
  - Click a tile to toggle it. The chord dialog has the same toggle (MOVE
    WITH GLOBAL OCTAVE).
- **SET OUT + EXPRESS** (on by default): APPLY also sets the genre's EXPRESS
  motion, for example strings swell, ambient/cinematic pads bloom, EDM
  pulses and dub techno drifts. For EDO chords it also switches OUT to MPE.
- EDO compositions now write tuned chords (FOLLOW SCALE on), not 12-TET
  ones.

## STRUM EDITOR + MY PATTERNS

- Open it from the STRUM strip menus: **STRUM EDITOR…**
- It is a DAW-style piano roll folded to the chord:
  - one row per chord voice (1 = lowest … 9, O = bass an octave lower),
    with note names for a 3–6-note sample chord;
  - one column per slot of the note value, counted "1 e & a";
  - a STROKE lane (together / strum up / strum down / STOP) and a VELOCITY
    lane.
- **Every preset opens read-only, so you can see how it works:**
  - the family's technique (for example, the strumming hand never stops: down
    on the beat, up on the "&");
  - what every stroke in the score does;
  - the raw score.
- **COPY TO MY PATTERNS** makes an editable copy in one of 16 slots.
  - Editing: click to add a note, drag to move, drag the right edge to change
    the length (Shift for fine steps), right-click / double-click / Delete to
    remove it.
  - Edits play live.
- MY PATTERNS appear in every STRUM menu.
  - They are saved with the project and in
    `Documents/PNORDE/Strums/MyPatterns.txt`, so new projects have them too.
  - The score language gains per-note velocity and length (`3:80:150`) and
    strum marks (`s`, `z`). Every older pattern plays exactly as before.

## Compatibility

- New host parameters only (append-only): `pn_scale_cat2`, `pn_out_mode`,
  `pn_mpe_members`, and `pn_ex_depth` / `spread` / `motion` / `rate` /
  `detune` / `timbre`. No existing parameter range changed.
- Old projects open unchanged:
  - STANDARD output;
  - EXPRESS depth 0;
  - MOVE WITH OCTAVE off.
- The old Settings choice "experimental MPE" maps to OUT = MPE.

## Tests

- New `PnordeV0904TuningTests`:
  - the router in each mode (channels, bends, keymap notes);
  - Scala text;
  - EXPRESS depth 0 = the lane;
  - exact twin equivalence for each retired scale;
  - the new gamuts;
  - the MY PATTERNS score syntax and Performer per-note lengths;
  - the editor round trip for every preset;
  - footer slots.
- `PnordeStrumMidiTests` adds:
  - MPE / KEYMAP 31-EDO chords through the real processor;
  - MOVE WITH OCTAVE on and off;
  - save/load of OUT, EXPRESS, MPE channels, the cat2 scale, octave flags and
    MY PATTERNS;
  - retired-scale migration on load.
