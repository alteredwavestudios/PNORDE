# PNORDE v0.9.3 COMPOSITION (candidate)

BAND and the old COMPOSITION generator are now **one composer, called
COMPOSITION**. It writes rhythmic, humanised chord parts you can play a lead
over, or a melody. It works in any key or scale, including jazz scales and
real EDO tunings.

## COMPOSITION (GENERATE → COMPOSITION…)

- **Chords OR melody, one at a time (default).** CHORDS uses CHORD priority:
  SEQ triggers each chord and STRUM plays the rhythm. MELODY uses NOTE
  priority. *CHORDS + MELODY together* (CHORD on its own clock) only happens
  when you pick it.
- **KEY and SCALE selectors:**
  - Choose any key and any scale: modes, jazz scales or an EDO scale.
  - Switch on **AUTO** to hear every change live (about 0.2 s after you stop
    moving a control).
  - Diatonic progressions are re-spelled into the scale you pick. For
    example, Pop in Dorian gives i–IV instead of vi–IV, and in harmonic minor
    the V becomes a true major V7.
- **SWING:** genre feel, straight, or 54–75 %, for both the strum and the
  melody. Swung melodies are written on an 1/8 grid so the swing is heard.
- **HUMAN:** how loose the playing is. It follows the genre until you move it.
- **22 genres.** New: **Orchestral** (held chords → pulsing 8ths →
  tremolo, with CC1/CC11 crescendos), **Cinematic**, **Blues**, **Gospel**
  (with sustain pedal).

### HARMONY: progressions are written by a grammar, not just picked from a list

- **Functional grammar.** Chords move tonic → pre-dominant → dominant → tonic.
  Each genre has its own family (12 in all), with its own chord pool and move
  weights:
  - major, minor and modal rock;
  - jazz (applied dominants, tritone substitutions);
  - classical (cadential 6/4, strict voice leading);
  - cinematic, blues, gospel, dorian vamp, Andalusian, city pop, metal.
- **Cadences:** every phrase ends on an authentic (V–I), half or plagal
  cadence.
- **Voice leading by optimisation.** The voicing path is chosen over the
  *whole* progression, not chord by chord. It uses dynamic programming
  (Viterbi) to keep voice movement low. Classical also avoids parallel
  fifths and octaves.
- 8-bar songs now really have a B section. Before, the second half repeated
  the first.

### Richer MIDI

- Every generated part writes **VELOCITY** and **AFTERTOUCH** lanes. The
  dynamics follow the phrase arc, or the build-up for Orchestral/Cinematic.
- **Sustain pedal lane** for keys in Gospel, R&B and similar genres. The
  pedal is lifted at each chord change.
- **Mod wheel (CC1) and Expression (CC11) lanes** for orchestral swells.
- CC Macros are never touched.

## STRUM

- **HUMAN** (lane menu → HUMAN):
  - every note of a chord gets its own velocity and timing;
  - beats are accented, up-strokes are softer and shorter, and often miss the
    low strings;
  - strums are slightly uneven and laid back (never early);
  - block chords get a tiny roll, and staccato lengths vary;
  - with experimental poly pressure on, sustained notes swell.
- **GUITAR SLIDES:** a chord shape that moves 1–2 frets glides there with
  pitch bend, like a real barre slide. Off for microtonal scales, where pitch
  bend is already used for tuning.
- **KEYS chip** (on the STRUM lane, shown when KEYS THRU is on): choose
  whether your keyboard notes are strummed. **Off by default:** your keys
  play exactly as you play them.

## SCALES AND EDO

The scale menu is grouped (modes, pentatonic, jazz, world, one submenu per
EDO) and has 39 new scales:

- **Jazz / chromatic (12-TET):**
  - Bebop Major, Bebop Dorian, Bebop Melodic Minor;
  - Jazz Blues 9, Dorian ♭2, Lydian Augmented, Locrian ♮2;
  - Harmonic Major, Hungarian Minor, Neapolitan Minor;
  - Augmented hexatonic, Prometheus.
- **EDO, built on real step patterns:**
  - **full gamuts** of 5, 7, 17, 19, 22, 24, 31 and 53-EDO;
  - superpyth and neutral scales in 17-EDO;
  - meantone major/minor in 19 and 31-EDO;
  - superpyth, porcupine and Pajara decatonic in 22-EDO;
  - harmonic 7th and neutral scales in 31-EDO;
  - 24-EDO maqamat: Rast, Bayati, Saba, Sikah, Hijaz;
  - 53-EDO Turkish makams (AEU): Rast, Uşşak, Hicaz.
- **EDO melodies:**
  - they move in real scale steps, not rounded semitones;
  - Tenney-height consonance scoring picks the strong notes;
  - full gamuts use microtonal neighbour notes with glides;
  - the phrase cadences on the tonic.
- The new scales are on a new append-only host parameter. Old projects load
  unchanged.

Note: the 24-EDO maqam spellings are the usual notational approximation;
real maqam intonation varies by region and performer.

## Tests

- New: `PnordeV0903CompositionTests`:
  - the scale catalogue;
  - grammar cadences;
  - modal re-spelling (church modes exact in every genre);
  - voice leading;
  - defaults;
  - swing;
  - EDO melodies on the grid with off-grid notes heard;
  - HUMAN performer;
  - slides;
  - poly pressure.
- The STRUM MIDI test now covers:
  - KEYS plain by default;
  - HUMAN velocity and timing (never early);
  - slides returning to centre;
  - scale catalogue round-trip;
  - saving and loading of the new settings.
