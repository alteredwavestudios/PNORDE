# PNORDE v0.9.7 FEEL (candidate)

v0.9.7 makes strummed chords sound played rather than programmed. The strum
editor now edits the STRUM cell it was opened from, and COMPOSITION opens
exactly as you left it.

## HUMAN FEEL

HUMAN was one amount. FEEL splits it into six controls. Open it from a STRUM
cell's menu or the STRUM lane menu (HUMAN FEEL...):

- **TIMING**: how far notes land behind the grid (a slow drift plus a little jitter).
- **VELOCITY**: beat accents (the one, the on-beats, lighter off-16ths) and
  note-to-note loudness.
- **ROLL**: each strum gets its own speed, up to ±50%, so no two strums are
  alike.
- **STROKE SHAPE**: the first strings struck land hardest and the end of the
  stroke thins out, as in a real strum.
- **UPSTROKE CATCH**: upstrokes catch fewer strings (at 100, only the top
  three).
- **LAY BACK**: a steady 0–30 ms behind the beat. PNORDE plays live, so it
  never lands early.

Each control can be **AUTO**, which follows HUMAN exactly as before. Old
songs are all AUTO and sound the same. There are 10 presets: TIGHT STUDIO,
RELAXED STRUMMER, FLAMENCO FIRE, REGGAE SKANK, FUNK CHOP, LO-FI DRUNK,
CLASSICAL FINGERS, PIANO HANDS and CAMPFIRE.

COMPOSITION has a **FEEL** menu next to HUMAN:

- **GENRE** picks the genre's player (Flamenco → FLAMENCO FIRE, Reggae →
  REGGAE SKANK, keys → PIANO HANDS...).
- **KEEP MINE** leaves your FEEL alone.
- You can also pick any preset.

The feel goes into DRAG CHORDS clips too.

Fix: GROOVE accents (BACKBEAT and the others) are now heard at HUMAN 0.
Before, they were dropped.

## Strum editor

- **Edit the cell you clicked.** STRUM EDITOR... in a cell's menu edits that
  step. Choosing a pattern in the editor puts it into the cell.
- **Presets are editable.** The first change makes a **THIS SONG copy**: the
  cell switches to it, and the preset itself never changes. THIS SONG copies
  belong to this PNORDE only, are saved in the Ableton set, and never fill up
  MY PATTERNS.
  - SAVE TO MY PATTERNS keeps one for every project.
  - DELETE PATTERN removes it, and its steps go back to BLOCK.
  - There are 12 THIS SONG slots in total, shared by all PNORDEs in the set.
    When they are all in use, the editor says so.
- **Notes are drawn where they sound.** Each string in a strummed column is
  offset by STRUM ms at the song tempo: low→high for down, high→low for up. A
  pale band behind each note shows how far HUMAN / FEEL timing can drift it.
  Before, the editor drew the written grid while playback rolled the strings,
  which made strums look like block chords.

## COMPOSITION remembers

Closing and reopening COMPOSITION brings back everything:

- genre, player, length, harmony, key, scale, swing, HUMAN, FEEL;
- complexity, extensions, chords-as, voicing, groove, depth, balance;
- the toggles, YOUR CHORDS, the seed and the 8VA marks.

Reopening shows the same preview and writes **nothing**, even with AUTO on,
until you change something. This is saved with the project.

## Safety

- THIS SONG text in a project gets the same hardening as MY PATTERNS: digit
  indexes only, finite clamped numbers, and at most 256 lines.
- Slots are claimed per instance and released when that PNORDE is deleted.
- Loading a set re-claims slots and moves the steps that use them.
- New project keys: `PnordeHumanFeel`, `PnordeSongStrums` and
  `PnordeCompositionMemory`. No host parameters were added or changed.

## Tests

- New `PnordeV0907FeelTests`. AUTO matches the explicit HUMAN amount. Each
  control is checked: TIMING 0 lands on the grid, VELOCITY 0 gives flat
  velocities, the stroke shape is front-loaded, upstroke catch keeps the top
  string, lay back is exact, and roll gives many distinct strum lengths.
  Also covered: GROOVE at HUMAN 0, the presets, THIS SONG slot ownership,
  COMPOSITION feel per genre, and FEEL in DRAG MIDI.
- A JUCE block covers HUMAN FEEL and COMPOSITION memory save/load. It also
  checks that THIS SONG patterns follow their steps when another PNORDE holds
  the slot, reuse their slot on reload, are released on delete and on
  destruction, and survive damaged project text.

Screenshots are in `docs/screenshots/feel_v097`.

## Next: v0.9.8

- DRAG MIDI for the whole sequencer, a bars/beats render of every lane
  except the channel lane.
- A bigger guitar strum library.
