# PNORDE v0.11.0 RHYTHM (stable release candidate)

One rhythm engine instead of three, tunings and capo for every string instrument,
a switch on the CHORD lane, menus you can see, and a lighter plug-in.

Earlier notes: RELEASE_NOTES_v0.10.0.md. Research and sources: docs/RHYTHM_AND_TUNING_RESEARCH_v0.11.0.md.

## RHYTHM (replaces the Euclidean, Groove and random generators)

GENERATE > RHYTHM. Everything is heard live; one Undo takes the whole visit back.

- **42 styles** in seven families: essentials, funk / hip hop, electronic, Latin /
  Caribbean, African, rock / jazz, experimental. Each starts from its own pattern.
- **HITS, SYNCOPATION, ACCENTS, SWING, VARIATION, FILL**: PNORDE builds many candidates and keeps
  the one closest to the syncopation you asked for that still sounds like the style.
- **Phrases, not loops**: longer patterns answer themselves (A, A', B, by VARIATION) and
  end with a FILL.
- **Every lane joins in.** PITCH, VELOCITY, GATE, OCTAVE, SLIDE, repeats, pan and macros
  follow the accents, also when their lanes have other lengths and speeds.
- **Seven methods** under ADVANCED: style map, even spread (Euclidean), 16 claves and
  bells, push, cells of 2 and 3, layered pulses, chance.
- **Pin a step** (click it on, off or free) and REROLL works around it. VARY changes a
  little, BACK returns, SAVE keeps a rhythm in MY RHYTHMS for every project.
- **One click**, in the GENERATE menu: Surprise me, Vary what I have (a little, more, a
  lot), New pattern for one lane, New lane lengths and speeds.

## Tunings, capo, and clearer tab

- A **TUNING** and a **CAPO** drop-down in the CHORD window, STRUM EDITOR and COMPOSITION.
  Guitar 20 tunings, ukulele 5, banjo 8, mandolin family 7, oud 3.
- The string names are above the neck and beside the tab, the fretted notes below it.
- **What you see is what plays**: in another tuning, with a capo, and on banjo, mandolin
  and oud, the chord becomes the shape you would finger there. Standard guitar and
  ukulele voicings are unchanged.
- **Piano**: finger numbers on the keys, C2 / C3 / C4 marked, note names on the roll.
- Sharps and flats fit the chord: E is E G# B, C minor is C Eb G.
- COPY TAB names the instrument, tuning, capo and shape.
- Tunings are saved with the project.

## Easier to use

- **CHORDS | MELODY | BOTH** is a switch on the CHORD lane header.
- **Every lane has a menu button.** All lane menus share one layout and show the current
  settings. ADD LANE is grouped into notes, sound and switching.
- **Copy, paste and clear a lane**, also between Quick Programs and between PNORDEs.
- **"?"** beside the cog: every mouse and keyboard gesture on one page.
- Captions under the lane dials, "REVERSE: OFF", "KEYS: OFF / THRU", and drop-down
  arrows you can see in the light themes.

## Performance

Measured on the development PC, v0.10.0 against v0.11.0.

| | v0.10.0 | v0.11.0 |
|---|---|---|
| Real window, visuals off: share of the UI thread | 23 % | 9 - 11 % |
| Real window, visuals off: one frame | 7.8 ms | 3.8 ms |
| Real window, NODAL WEB | 26 % | 18 % |
| Real window, NODAL WEB + SYMMETRY | 28 % | 18 - 19 % |
| Saving the project | 8.2 ms | 3.5 - 3.8 ms |

Playing costs 0.04 - 0.16 % of one core and never allocates memory. Only what changed is
redrawn: checked against full redraws, frame by frame, with no visible difference.

## Fixed

- "Double it" also doubles the chances of the steps.
- Mouse movement no longer redraws the whole window.

## Compatibility

No host parameter, saved scale, genre, pattern, player or voicing number moved.
Projects from older versions open as they were, in standard tuning. Patterns made with
the old generators are ordinary steps, so they stay. Mandolin, banjo and oud chords
already in a project keep their notes until you apply a chord again.
