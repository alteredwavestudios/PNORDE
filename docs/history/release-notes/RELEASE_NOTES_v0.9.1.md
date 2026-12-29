# PNORDE v0.9.1 - PLAYERS (candidate)

Experimental build. Folder: `PNORDE_v0.9.1_PLAYERS_CANDIDATE`, build `build-v091`.
Builds on v0.9.0 STRUM (see RELEASE_NOTES_v0.9.0.md); earlier folders are untouched.

## STRUM, rebuilt from how people actually play
v0.9.0 split each STRUM step into N slots, so a pattern's speed depended on the
step length and rarely matched the tempo. v0.9.1 fixes that at the root:

* **Every pattern has a real note value** (1/4, 1/8, 1/16, 1/8T, 1/16T, 1/32,
  dotted 1/8 or 1/16) and is **locked to the bar**, like a strumming hand that
  keeps moving. FOLK is always D . D U . U D U on eighth notes, whatever the
  step length. A chord that arrives between strums waits for the next one.
* **NOTE VALUE** (click a step): play any pattern at its own value, half-time or
  double-time, triplet or dotted. The step shows what it plays ("1/8", "1/16T
  sw", "ONCE").
* **SWING** (lane menu): each pattern has its own feel (SHUFFLE, BOOGIE,
  CHARL, U SWING are swung); the lane can override it with 50-72%.
* **TIMING LOCK** (lane menu): *bar* (default) or *restart each STRUM step*.
* **One-shot styles** (BLOCK, DOWN, UP, SLOWDN, ROLL, GLISS, CASCADE) play once
  per chord; NOTE REPEAT can still ratchet them.
* The global clock multiplier scales the note values too.

### The new library: 78 patterns
| Family | Patterns |
|---|---|
| BLOCK | BLOCK |
| GUITAR (36) | single strokes DOWN, UP, SLOWDN; strums 4 DOWN, 8 DOWN, FOLK (D-DU-UDU), POP, 8THS, BALLAD, DRIVE, SHUFFLE (swung), BOOM (boom-chick), CARTER (Carter scratch), WALTZ, WALTZ B, 6/8; reggae SKANK, 2SKANK, SKA; FUNK, FUNK24 (16th scratch); Latin TRESIL (tresillo), CLAVE (3-2 son), BOSSA (thumb on the beat, fingers syncopated), SAMBA, RUMBA, RASG (flamenco rasgueado, 1/16T); CHARL (Charleston, swung), 4 BAR (Freddie Green); metal CHUG, GALLOP, SYNCHUG; fingerstyle TRAVIS, PIMA, PIMAMI, ARP 6/8 |
| UKULELE (6) | ISLAND, CHUNK (chuck), U TRIP (triplet roll), U SWING, U CHOP, U PICK |
| BANJO (5) | FWD (forward roll T-I-M), ALT (alternating thumb), FWD-REV, BACK (backward roll), CLAW (clawhammer bum-ditty) |
| MANDOLIN (3, new) | CHOP (bluegrass off-beat chop), TREMOLO (1/32), CROSS (cross-picking) |
| KEYS (12) | ROLL, BLOCK 4, PULSE, HOUSE (off-beat stabs), ALBERTI, STRIDE, OOMPAH, WALTZ, BALLAD, BOOGIE (walking boogie bass, minor-aware), TREM, CHARL |
| HARP (5) | GLISS, CASCADE, HARP, HARP UD, HARPBAS |
| ARPEGGIO (10) | ARP UP, DN, UD, DU, IN, OUT, PED (pedal tone), RND, 2OC, UD2 |

Old v0.9.0 projects load with each step mapped to its new home (e.g. old PICK ->
PIMA, CALYPSO -> ISLAND, U ROLL -> U TRIP); the old split-step rates are
dropped so the steps play at their pattern's real note value.

Instrument rules are stricter: ukulele range 60-84, mandolin 4 notes max,
range 55-91, keys patterns need 3+ notes (BOOGIE only needs a root).

## Real guitar chord shapes for extensions
Guitar comp / Guitar shell voicings now start from a database of the shapes
guitarists actually use (CAGED E/A/D/C/G forms, barre chords, jazz root-6 /
root-5 grips and shells, for all 15 chord qualities) and add extensions the way
a player does: by moving one finger.
* 9 replaces a doubled root or the 5th, 13 replaces the 5th, an 11 over a major
  3rd takes the 3rd's place (no clash), altered tones (b9, #9, #11, b13) likewise.
* The root stays in the bass, the 3rd and 7th stay, tensions sit above them.
* Every shape is playable: four fingers (a barre counts as one), span of 4 frets,
  no doubled unisons. Open and low-position chords are preferred.

Examples it now produces: C x32010, G 320003, F 133211, C7 x32310, C9 x32330,
C11 x3333x, C7#9 x32340, Am9 575557, Fmaj9 1x2213, E7b9 020101, G13 353430.
(Ukulele voicings are unchanged.)

## KEYS THRU - your keyboard plays, PNORDE does the rest
New **KEYS** button in the footer, next to the MIDI output. Click to toggle,
right-click for options.
* **On:** the notes come from your MIDI keyboard. PNORDE stops sending its own
  PITCH / CHORD notes, but keeps sending every modulation: CC lanes, MACROs,
  SLIDE bends, AFTERTOUCH, mod wheel, etc. Incoming CCs and other messages pass
  through.
* Held keys go through **STRUM**: on a styled step the chord you hold is
  strummed / picked / arpeggiated in time; on a BLOCK step keys pass straight
  through, with your own timing and velocity.
* Held keys go through **NOTE REPEAT**: they are ratcheted N times per SEQ step.
  Keys pressed or released mid-step join or leave from the next hit.
* With the transport stopped, keys simply pass through.
* KEYS THRU is saved with the project (not per Quick Program).

## Hear the chord you're recording
When you record a chord into a CHORD step by playing it, the keys are now sent
through so you hear what you enter. Turn it off in the CHORD lane menu ("Hear
the keys while recording a chord") or the KEYS menu.

## Colours
* **Every lane has its own colour.** v0.9.0 cycled 7 colours over 21 lanes, so
  several lanes matched. Now SEQ, PITCH, VELOCITY, OCTAVE, SLIDE and AFTERTOUCH
  keep the theme's pigments, and GATE, the 8 MACROs and the CC lanes take the
  hues farthest from everything already on screen (CHORD and PROGRAM included),
  in two alternating tones, so neighbours never blur together.
* **FREE STRUM** gets its own colour: a violet-shifted sibling of CHORD's.
* **The 12 original themes now use traditional Japanese colours** (dento-shoku).
  Each theme is built around a recognised set: Sakura Haze (shironeri, sakura,
  kon, kobai, gunjo), Indigo Rain (aizome kon, hanada, sangosho, toki), Matcha
  Silk (kinari, urayanagi, akane, kikyo), Neon Matsuri (shojohi, botan, kin
  lanterns), Koi Lantern (washi, koi shu, kohaku), Sumi Moon (sumi, keshizumi,
  namari, seiji), Yuzu Pop (kihada, tamago, benihi, ruri), Ume Shadow (kurobeni,
  umemurasaki, kobai), Shibuya Neon (tetsukon, karakurenai, botan), Matcha Vapor
  (fukamidori, tokiwa), Asakusa Night (kachi, konjo, torii shu, kin), Koi Sunset
  (ebicha, bengara, benihi). Theme names and numbers are unchanged, so saved
  projects keep their theme.

## Saved state
New fields: `PnordeStrumLibrary=2`, `PnordeStrumLock`, `PnordeStrumSwing` (per
Quick Program), `PnordeKeysThru`, `PnordeChordMonitor` (project). All are
validated on load; a project without them loads with the defaults. Older
PNORDE versions ignore them.

## Tests
`scripts\Build-And-Test.ps1 -BuildFolder build-v091`: all 43 test programs pass.
VST3 SHA256 `5BDADFAE3EBE5A9A03CE8991998C2DC23440E007F2DE148188F63F39B83E286B`.
`scripts\Test-HostLifecycle.ps1`: PASS (no hang, no growth).

* `PnordeV0900StrumTests` (rewritten): 78 patterns for 1-12 notes, note values and
  overrides, FOLK lands on beats 0 / 1 / 1.5 / 2.5 / 3 / 3.5 wherever it starts,
  late triggers wait for the next strum, shuffle swing timing, v0.9.0 migration,
  1/64 limit, no stuck notes for every pattern x chord size x stop time x note value.
* `PnordeStrumMidiTests` (real processor): adds FOLK bar-locked and at half time,
  KEYS THRU (only your key sounds, CCs pass, keys strummed by FOLK, ratcheted by
  NOTE REPEAT), chord-record monitor on / off, saving lock / swing / KEYS THRU,
  bad swing refused, a v0.9.0 project migrating.
* `PnordeV0901GuitarShapeTests` (new): the open / barre / extension shapes listed
  above, tensions above the 3rd, and 3,240 root x quality x extension x shell
  combinations all playable (every plain chord voiced, 92% of extension chords).

Screenshots: `docs/screenshots/strum_v091` (`theme_NN.png` / `theme_NN_lanes.png`
per theme, `sheet_themes.png`, `sheet_lanes.png`, `strum_linked.png`, `strum_free.png`).

## Research sources
* Guitar strumming patterns - School of Rock: https://www.schoolofrock.com/resources/guitar/guitar-strumming-patterns
* Funk rhythm guitar - MusicRadar: https://www.musicradar.com/how-to/basic-funk-rhythm-guitar
* Rhythm guitar styles - MusicRadar: https://www.musicradar.com/tuition/guitars/5-essential-rhythm-guitar-styles-642176
* Banjo roll - Wikipedia: https://en.wikipedia.org/wiki/Banjo_roll
* Banjo roll patterns - Dummies: https://www.dummies.com/article/roll-patterns-on-the-banjo-155951
* Forward-reverse roll - Dummies: https://www.dummies.com/article/how-to-play-the-forward-reverse-roll-on-the-bluegrass-banjo-143059
* Bossa nova guitar - Illinois Jazz Guitar: https://publish.illinois.edu/illinoisjazzguitar/2017/10/22/bossa-nova-guitar/
* Left-hand piano accompaniment patterns - Dummies: https://www.dummies.com/article/great-left-hand-accompaniment-patterns-for-the-piano-or-keyboard-153052
* Alberti bass - Wikipedia: https://en.wikipedia.org/wiki/Alberti_bass
* Stride piano basics - Yamaha: https://hub.yamaha.com/keyboards/k-how-to/the-basics-of-stride-piano
