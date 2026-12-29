# PNORDE v0.9.9 RENDER (candidate)

v0.9.9 lets you drag what PNORDE actually plays into your DAW. It also adds three
genres (J-Rock, Disco, Progressive Rock) and EDO HARMONY, a new chord option for
EDO scales.

Earlier notes: RELEASE_NOTES_v0.9.8.md.

## DRAG SEQUENCE: drag the whole performance as a clip

A new amber handle sits in the header, under UNDO / REDO and next to the four
quick-program buttons. It shows the length it will capture, for example
**DRAG 4 BARS**, **DRAG 2+1** (2 bars + 1 beat) or **DRAG 3 BEATS**.

- **Drag it** into your DAW. PNORDE plays a hidden copy of itself from the start,
  faster than real time, for that length and drops the result as a .mid file.
  Every lane runs on its own length and clock: SEQ, PITCH, VELOCITY, GATE,
  OCTAVE, SLIDE, AFTERTOUCH and the added lanes, plus chords, STRUM, NOTE REPEAT,
  HUMAN FEEL and THIS SONG patterns. Polyrhythms between lanes (for example SEQ
  on 3 steps against VELOCITY on 5) evolve through the clip as they do live.
- **Click it** to open the length menu:
  - **Bars**: 0 to 128.
  - **+ Beats**: 0 up to one less than a bar.
  - Bars and beats follow your DAW's time signature, so 2 bars + 3 beats in 7/8
    is 8.5 quarter notes.
  - The same menu can **save the clip as a .mid** and **show the MIDI folder**
    (Documents/PNORDE/MIDI).
  - The length is saved with your project. The default is 4 bars.
- **Left out on purpose**, because they are PNORDE controls rather than music:
  - The CHANNEL lane: every note stays on PNORDE's own channel.
  - The PROGRAM lane and all program-change messages.
  - Channel-mode messages (CC 120-127).
- **Clean ends.**
  - Notes still sounding at the end are closed exactly on the last tick.
  - A held sustain pedal is lifted.
  - Pitch bend is re-centred and aftertouch reset.
  - Note-offs with no matching note-on are dropped.
  - The clip carries the tempo and time signature, and ends at its exact length.
- **Your live PNORDE is not touched.** The copy runs separately: your pattern,
  playhead, THIS SONG patterns and saved state are unchanged (there is a test
  for this). A 64-bar render takes about 0.2 s.

The DRAG CHORDS / DRAG MELODY handles in COMPOSITION are unchanged. They drag
only the generated part, not the whole sequence.

## New genres

All three are appended to the genre list, so genres saved in older projects keep
their numbers.

- **J-Rock.** Anime-rock changes: vi IV V I lifts, royal-road choruses,
  bVI-bVII-I finales, minor-circle bridges. The band is overdriven cutting
  guitar, fast 16th piano and synth leads. Pushed groove, hard velocity.
- **Disco.** Seventh-chord grooves: Philly cycles, descending-seventh choruses,
  one-chord minor pockets, ii-V vamps. Guitar plays 16th chicken-scratch, piano
  plays off-beats, synth plays octaves, strings play sweeps. Straight 16ths.
- **Progressive Rock.** Lydian lifts, aeolian anthems, modal and mediant moves,
  long builds. The band is odd-grouped guitar figures (MATH7 / MATH5), organ and
  mellotron-style strings, and synth arps. Try it with the 7/8, 5/4 or 9/8
  meters.

Each genre has 6 library progressions and 8 section-tagged extras. Each also
has its own harmony-grammar family, HUMAN FEEL preset, groove and an
instrumentation pick for every PLAYER. In the genre menu, Disco sits under
"GROOVE / SOUL / DISCO", and J-Rock and Progressive Rock under "POP / ROCK".

## EDO HARMONY

A new choice in COMPOSITION → HARMONY: **"NEW: EDO HARMONY"**. It builds chords
from the EDO scale's own tuning instead of bending 12-TET chords into it.

- Each chord's 3rd, 5th and (with EXTENSIONS at 40 or more) 7th is the most
  consonant one the tuning really has. Consonance is measured on the tempered
  intervals, by how simple a ratio each one is close to.
  - **31-EDO meantone major** gives the sweet 5/4 thirds of a full diatonic
    set: Imaj7 ii7 iii7 IVmaj7 V7 vi7 viiø7.
  - **31-EDO Harmonic 7th** gives a home chord of **I7 with a true 7/4
    seventh**.
  - **Neutral scales** give neutral triads.
- The progression moves between chord roots by consonant intervals (3/2, 4/3,
  5/4, 6/5, 7/4 ...) and ends with a consonant move home. COMPLEXITY lets it
  wander further.
- The chords are written as Roman numerals (their nearest 12-TET spelling) and
  played in the EDO tuning (OUT: MPE / KEYMAP), so voicing, voice leading,
  STRUM and DRAG CHORDS all work as normal.
- With SCALE set to an EDO, that EDO is used. Otherwise it picks a 31-EDO scale
  that suits the genre:
  - meantone major for most genres;
  - meantone minor for genres with minor harmony (the minor, cinematic,
    andalusian, metal and prog grammars);
  - the harmonic-7th mode for dominant-7th harmony (the blues, gospel, modal
    rock and dorian-vamp grammars).

## Fixes

- Menus that showed "â€”" instead of a dash now show a plain dash: GENERATE →
  RANDOM, the swing mode menu, and two preview labels.

## Tests

- `PnordeV0909RenderTests` (pure):
  - render length maths;
  - clip clean-up;
  - the .mid file read back;
  - every new genre × player × progression × meter;
  - the harmony grammar for the new families;
  - EDO HARMONY on 12 EDO scales: real tempered 5ths, names that follow the
    sound, a 7/4 in 31-EDO, neutral triads, 31-EDO picked per genre.
- The JUCE MIDI test (v0.9.9 block):
  - the render matches live playback note for note and time for time;
  - VELOCITY cycles on its own 5 steps against SEQ's 3;
  - 7/8 bars + beats;
  - 64 bars in about 0.2 s;
  - the CHANNEL lane is left out while the live lane stays on;
  - no program changes;
  - THIS SONG patterns play in the copy and are not released;
  - the length is saved.
- Screenshots: `docs/screenshots/render_v099`.

## Install

Close Ableton, then in an Administrator PowerShell:

    powershell -ExecutionPolicy Bypass -File .\scripts\Install-Local.ps1 -BuildFolder build-v099 -AllowExperimentalInstall
