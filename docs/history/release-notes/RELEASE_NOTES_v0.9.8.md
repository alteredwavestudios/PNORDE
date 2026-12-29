# PNORDE v0.9.8 FLOW (candidate)

v0.9.8 makes generated parts flow: each player keeps to its own instrument's
rhythms, the rhythm changes stay close in feel, and bars can be in 3/4, 6/8,
5/4, 7/8, 9/8 or 12/8. You can also place strum notes by hand, copy STRUM cells,
and drag clips that keep the whole performance.

Earlier notes: RELEASE_NOTES_v0.9.7.md.

## Fixed: THIS SONG patterns played the wrong rhythm (v0.9.7)

In v0.9.7, a STRUM step set to a THIS SONG pattern played the last preset
(the DUB stab) instead of your pattern. It now plays its own score. There is
a test for this.

## Rhythm that flows

- **Main, variation and fill stay close in density.** A variation is at most
  1.5× busier or sparser than the main groove, and a fill at most 2×. Parts no
  longer jump from slow to very fast.
- **Linked patterns.** Patterns that players commonly switch between are linked
  (FOLK ↔ POP ↔ DRIVE, FUNK ↔ FUNK24 ↔ AFROB, MAQSUM ↔ BALADI ↔ SAIDI, ...).
  Variations and fills prefer a linked pattern.
- **Same chord, new pattern.** In SEQ mode and on the own clock, a held chord
  whose STRUM step changes pattern switches pattern without re-striking. A
  chord written over several CHORD steps plays as one bar: no restart on
  every step.

## Each player plays its own instrument

- PLAYER now has **UKULELE, BANJO, MANDOLIN and OUD** as well as GUITAR, KEYS,
  SYNTH and STRINGS.
- Each player only uses its instrument's patterns: guitar → guitar strums;
  keys → piano patterns; synth → arps and keys; strings → bowed strings and
  harp; ukulele, banjo, mandolin and oud → their own.
- New pattern families: **OUD** (risha plectrum; thin voicings of root, 5th and
  octave) and **STRINGS (BOWED)**.
- Genre instrumentation data: each of the 22 genres names its band (for
  example, Flamenco: nylon guitar rasgueado and rumba, palmas, oud colour) and a
  main / variation / fill pick for every player. Hover over PLAYER to see the
  band.
- The preview line shows the chosen rhythms: `RHYTHM: main / variation / fill`.

## A bigger strum library: 59 new patterns (142 in all)

- Guitar: POMPE, TRAIN, B-CHUCK, SEBEN, AFROB, EMO, CUTTING, HALF, 12/8,
  ARP12/8, 5/4, 7/8, 9/8.
- Ukulele: U 3/4, U 6/8, U 5/4, U 7/8, U 9/8, U CALYP.
- Banjo: B 3/4, B 6/8, B 5/4, B 7/8, B 9/8.
- Mandolin: M 3/4, M 6/8, M 5/4, M 7/8, M 9/8, M 16.
- Keys: SHOUT, NEOSOUL, BUBBLE, PIANO16, K 6/8, K 12/8, K 5/4, K 7/8.
- Oud: MAQSUM, BALADI, SAIDI, MALFUF, WAHDA, RISHA, O PULSE, SAMAI (10/8),
  DAWR (7/8), AKSAK (9/8), DRONE.
- Strings (bowed): SUSTAIN, HALVES, SWELL, S TREM, PIZZ, SPICC, MARC, OSTI,
  S 3/4, S 6/8.

Pattern numbers are now 8-bit. The old 83 patterns keep their numbers, and MY
PATTERNS and THIS SONG keep theirs. Old projects load unchanged.

## Time signatures

- COMPOSITION has a **METER** box next to LENGTH: 4/4, 3/4, 6/8, 5/4 (3+2),
  7/8 (2+2+3), 9/8 (2+2+2+3), 12/8.
- Each player picks patterns that fit the bar. APPLY writes one CHORD step per
  beat (3/4, 5/4) or per eighth (6/8, 7/8, 9/8, 12/8). The chord repeats across
  its steps and the strum flows through them. The melody follows the bar's
  groups.
- Strum accents follow the meter. 7/8 is ONE-two THREE-four FIVE-six-seven;
  12/8 has four big beats. Set it by hand in the STRUM lane menu → METER. It is
  saved with the project, and old projects load as 4/4.

## Strum editor by hand

- **Play a note late:** Alt-drag a note sideways, or select it and use
  Left/Right (5% of a slot; Shift for 1%). A note can move past its column. It
  only sounds late, never early, because PNORDE plays live. "Early" means the
  previous column, played late.
- **Shorten / lengthen:** drag the note's edge, or use `[` and `]` (25%; with
  Shift, or `{` and `}`, 5%).
- **Right-click a note:** LENGTH (10%–400%), PLAY LATE (on the grid to 75%),
  reset, delete. (Right-click used to delete straight away; double-click and
  Delete still do.)
- Notes are drawn, and can be clicked, where they sound: strum roll plus offset.
  (v0.9.7 drew rolled notes shifted but clicked them at the old place.)
- Scores write offsets as a 4th number: `voice:velocity:length:offset`.

## Copy STRUM cells

A STRUM cell's menu has **COPY this cell**, **PASTE HERE** and **PASTE INTO
EVERY EMPTY CELL**. Paste-into-empty fills every BLOCK cell in the lane's
length. A copied cell keeps its pattern and its note value.

## DRAG MIDI carries the performance

- **DRAG CHORDS** clips now include:
  - guitar and oud slides as pitch bend (with the bend range set to ±2 by
    RPN 0);
  - the AFTERTOUCH lane as channel pressure;
  - keys' sustain pedal (CC64);
  - orchestral CC1 / CC11 swells.
- Clips carry their time signature, and the bar length follows the meter.
- **Dropping a .mid on YOUR CHORDS** ignores drums (channel 10). If the file
  has several parts, a menu asks which track or channel holds the chords, or
  all of them together.
- Program changes are still never written into a clip.

## Gates and CHORDS + MELODY (unchanged, for reference)

- **CHORDS** (the default COMPOSITION mode): the SEQ steps trigger the chords
  and the GATE lane shapes them. This suits modular work.
- **CHORDS + MELODY together** is chosen on purpose. The chords run on their
  own clock, through STRUM, and ignore the SEQ gates. The SEQ gates and GATE
  lane then shape only the melody.

## Tests

- New `PnordeV0908FlowTests`: every genre × player × meter. Each pattern
  belongs to the player's instrument and fits the bar, with no density jumps.
  Also covers: library numbering, meter accents, hand offsets, THIS SONG
  playback, export controls and time signature, and drop-file parts.
- The JUCE suite adds: THIS SONG playback through the processor, METER
  save/load, and a 7/8 bar on the own clock playing D U D U, not seven
  downstrokes.
- Screenshots: `docs/screenshots/flow_v098/`.
