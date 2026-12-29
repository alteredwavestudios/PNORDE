# PNORDE v0.9.8 FLOW: plan

The goal is generated chord parts that sound like one player, holding one
groove with one instrument, in any time signature. Hand-editing gets finer
control, and dragged clips carry the whole performance.

## 1. Rhythm that flows

**The problem:** each genre player has a main, a variation and a fill
pattern, and they were picked from any instrument family. The variation or
fill could jump from quarter notes to 16th arpeggios (BLOCK 4 → ROLL →
GLISS), which sounds random rather than played.

- Every pattern gets a **density**: strikes per beat, worked out from its
  score.
- Variations and fills come from the **same instrument** and the **same
  pattern family**, such as FOLK / POP / 8THS / BALLAD, or SKANK / 2SKANK /
  SKA.
- A variation stays within about ×1.5 of the main pattern's density, and a
  fill within ×2. Fills happen only at phrase ends.
- BUILD-UP genres grow one density step at a time instead of jumping.
- A STRUM step that changes pattern while the same chord rings now switches
  patterns. Before, the new pattern was ignored until the chord changed.

## 2. Each instrument plays its own patterns

- **New players:** UKULELE, BANJO, MANDOLIN and OUD join GUITAR, KEYS, SYNTH
  and STRINGS.
- **New strum families:** OUD and STRINGS (bowed).
- In COMPOSITION, a player only uses its own family:
  - guitar → guitar;
  - ukulele → ukulele;
  - banjo → banjo;
  - mandolin → mandolin;
  - oud → oud;
  - keys → keys;
  - synth → arpeggios;
  - strings → bowed strings and harp.
- The STRUM lane itself still lets you pick anything by hand.

## 3. Genre instrumentation data

- A new table for each of the 22 genres. It lists:
  - which players are idiomatic, ranked (the "genre default" player comes
    from it);
  - each player's main, variation and fill pattern lists, from that
    player's family;
  - a one-line description of how the genre uses the instrument.
- Pattern groups ("links") record which patterns players commonly switch
  between.

## 4. A bigger strum library (about 60 new patterns)

- **Pattern numbering:** STRUM steps can now hold 256 pattern numbers
  instead of 128. Old projects load unchanged, and MY PATTERNS and THIS SONG
  keep their numbers.
- **Guitar:** country, bluegrass, gypsy-jazz la pompe, palm-wine/highlife,
  soukous, afrobeat, emo/math, J-pop, 12/8 slow blues, gospel and more.
- **Oud:** risha pulse, tremolo, and the maqsum, saidi, malfuf, wahda and
  sama'i rhythms.
- **Strings (bowed):** sustained, swells, tremolo, pizzicato, spiccato 8ths,
  marcato and ostinato.
- **Ukulele, banjo, mandolin and keys:** genre and odd-meter additions.

## 5. Time signatures

- **COMPOSITION METER:** 4/4, 3/4, 6/8, 5/4 (3+2), 7/8 (2+2+3), 9/8 (aksak
  2+2+2+3) and 12/8.
- **Chords:** they move in beats on the CHORD lane, repeating within a
  chord. The same chord keeps the strum flowing; it doesn't re-strike every
  beat.
- **Strum patterns:** only patterns that fit the bar are used, and odd-meter
  patterns are provided for each instrument.
- **Accents:** VELOCITY and the strum accents follow the meter's grouping.
  In 7/8 that's ONE-two | THREE-four | FIVE-six-seven.
- **Melody:** rhythms are fitted to the bar and land the phrase in time.
- **DRAG MIDI:** clips carry the time signature.

## 6. Strum editor by hand

- **Offset:** Alt-drag a note sideways, or use the Left/Right arrow keys,
  to play it early or late by up to half a slot. It's saved in the score as
  `n:V:L:±O`.
- **Shorten:** drag a note's right edge, as before (Shift for fine steps).
  The [ and ] keys also shorten or lengthen the selected note, and a
  right-click on a note gives quick lengths.
- **Fix:** v0.9.7 drew rolled notes shifted but still detected clicks at
  the old position. Clicks and drags now follow the drawn note.

## 7. Copy STRUM cells

- New cell menu items: **COPY**, **PASTE HERE** and **PASTE INTO EVERY EMPTY
  CELL**.

## 8. DRAG MIDI carries the performance

- **Dragged clips:** guitar slides become pitch bend, and pressure becomes
  poly or channel aftertouch. Keys get the sustain pedal (CC64) from the
  composition.
- **Dropping a .mid file:** drums (channel 10) are ignored. When the file
  has more than one part, a menu asks which track or channel holds the
  chords. The file's time signature is read.

## Answers and recommendations (not built in this version)

- **Gates with chords + melody together:** chords move to their own clock,
  so SEQ gates and the GATE lane shape only the melody. That's deliberate,
  so the melody can breathe while the harmony keeps going. The default stays
  CHORDS only, where SEQ gates drive the chords, which is what modular use
  needs.
- **Later:**
  - the whole-sequencer DRAG MIDI render;
  - sample-accurate PROGRAM switching (prepared scenes swapped on the beat);
  - "program change → Quick Program" as an opt-in;
  - song sections (verse/chorus) with their own density;
  - a bass part that follows the chords.
