# PNORDE v0.9.0 - STRUM (candidate)

Experimental build. Folder: `PNORDE_v0.9.0_STRUM_CANDIDATE`, build `build-v090`.
Previous versions kept untouched (`PNORDE_v0.8.2_HPPD_LIGHT_CANDIDATE` has the
HPPD performance work, which is included here too - see RELEASE_NOTES_v0.8.2.md).

## STRUM - how each chord is played
CHORD says *which* notes. STRUM says *how* they are played.

* **Where:** a drawer under the CHORD lane. Click the small **STRUM** tab under
  CHORD's length box to open it; click **STRUM** in the strip to close it (the
  steps keep playing while it's closed; a dot on the tab means STRUM is in use).
* **Lights:** its steps light up with the playhead like every other lane.
* **LINKED** (default): STRUM step N styles CHORD step N - same length and clock.
* **FREE:** click LINKED -> FREE. The strip gets its own length (right-click for
  the menu), clock and timing dials, so e.g. a 3-step strum cycles against a
  4-step progression. It starts from the CHORD clock, so nothing jumps.
  Ctrl+click a STRUM step to set its start.
* **Click a step** to choose a pattern. Each instrument family is a sub-menu;
  patterns a real player couldn't play on that chord are greyed out with the
  reason (e.g. "banjo: needs 3-5 notes") and show "!" if you set
  them anyway (they still play). The **RATE** sub-menu splits the step into N
  slots and shows the resulting note value, including dotted / triplet timing
  ("Split step in 4 = 1/16T"). Values shorter than 1/64 are refused.
* **FEEL** (lane menu): how spread out each strum is, 25%-300%.

### The pattern library (40)
| Family | Patterns |
|---|---|
| BLOCK | all notes together (the classic PNORDE chord) |
| GUITAR | strum down / up (once), quarter downstrokes, folk D-DU-UDU, eighths, ballad, reggae skank, funk 16ths, boom-chick, Travis picking, fingerpicked arpeggio, power chug, rasgueado, bossa nova |
| UKULELE | island strum, chunk, calypso, uke roll |
| BANJO | forward roll, backward roll, forward-reverse roll, clawhammer |
| KEYS | rolled chord, Alberti bass, stride, eighth pulse, oom-pah, tremolo |
| HARP | gliss, harp arpeggio, harp up & down |
| ARP | up, down, up-down, down-up, converge, diverge, random, up 2 octaves |

Guitar shapes need 3-6 notes in guitar range (or a guitar voicing), ukulele 3-4
notes in its range, banjo 3-5; keys, harp and arps take any chord.
Hover a STRUM step for what the pattern is and when it fits.

## NOTE REPEAT lane (ratchets)
* **+ ADD LANE -> NOTE REPEAT (ratchets)**. A normal grid lane: same length,
  clock, timing, pages, probability and playhead as the others.
* Each step: **- (off)** or **x2 ... x16** even hits inside that SEQ step, each
  hit gated by GATE LENGTH. Works on single notes (keeps the pitch bend /
  slide) and on chords (each hit re-strikes the chord or its strum).
* **Limit:** no hit shorter than a 1/64 note - on a short step extra hits are
  simply dropped (x16 on a 1/16 step plays 4).
* Multi-slot STRUM patterns (arps, picking) already subdivide the step, so they
  ignore NOTE REPEAT; single strokes (BLOCK, DOWN, UP...) repeat.

## Saving
STRUM steps and settings are saved per Quick Program with the project (older
projects load with STRUM hidden and every step BLOCK, i.e. exactly as before).
Bad STRUM data in a file is rejected without touching the project.

## Tests
* All 42 test programs pass, including two new ones:
  * `PnordeV0900StrumTests` - the library: every pattern, availability rules,
    1/64 limit, strum spacing, arp grid, step changes, note repeat, no stuck notes.
  * `PnordeStrumMidiTests` - a REAL processor played with a fake 120 BPM
    transport: BLOCK unchanged, down strum low->high 14 ms apart, up strum
    high->low, FEEL 200%, arp exactly on the 1/16 grid, NOTE REPEAT x4 on a
    note, x16 on a chord limited to 4 hits, FREE 3-vs-4 polyrhythm, all 40
    patterns stopped mid-way with nothing left hanging, save/load per Quick Program.
* Host lifecycle test: PASS (no hang, no growth).
* Screenshots: `docs/screenshots/strum_v090` (made by the new
  `tools/editor_snapshot.cpp` developer tool).

## Not done yet / please try in Ableton
* Listen to the patterns on real instruments: the timings follow real playing
  styles but the feel is worth tuning by ear (FEEL helps).
* The Ableton set-switch freeze: still being traced - see v0.8.2 notes for the
  `%TEMP%\PNORDE_shutdown.log` comparison.
