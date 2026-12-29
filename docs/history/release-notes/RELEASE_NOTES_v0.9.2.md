# PNORDE v0.9.2 BAND (candidate)

A genre composer that writes **chord progressions, strum performances and a
melody that fits them**, plus a new way for CHORD to play so chords and melody
sound together.

## BAND / GENRE COMPOSER

Open it from **GENERATE → BAND / GENRE COMPOSER (chords + strum + melody)…**

- **18 genres:** Funk, Soul, R&B, Hip Hop, Pop, J-Pop, Rock, Metal, Math Rock,
  EDM, House, Techno, Jazz, Classical, Bossa Nova, Afro-Cuban, Flamenco and
  Highlife.
  - Each genre has 4–6 progressions written in Roman numerals, so they work
    in any KEY. Examples:
    - J-Pop: royal road IVΔ7–V7–iii7–vi and the marusa progression.
    - Jazz: ii–V–I, rhythm changes, minor ii–V, tritone subs, modal Dorian.
    - Metal: Aeolian/Phrygian power-chord riffs.
    - Flamenco: the Andalusian and Phrygian cadences.
    - Pop: the axis and 50s progressions.
  - Each genre also has its own scale, swing, chord velocity, voicings,
    melody rhythms and melody range.
- **Modes:**
  - Chords + melody.
  - Chords only: your SEQ/PITCH melody is kept and plays on top.
  - Melody only: writes a melody for the chords already in your CHORD lane,
    in your current scale.
- **Player:** genre default, guitar, keys, synth or strings/harp.
  - Each player has its own strum plan and voicing. Examples:
    - Funk guitar: 16th scratch on guitar shapes.
    - Jazz keys: Charleston and stride on rootless voicings.
    - House keys: off-beat stabs.
    - Techno synth: dub stabs on quartal voicings.
    - Afro-Cuban keys: a montuno locked to the clave.
- **The performance mixes patterns:** a main groove, a variation on alternate
  bars, and a fill at the end of each phrase.
  - With 8 bars and high complexity, the second half uses a contrasting
    B progression in the same scale.
- **COMPLEXITY** controls variation bars, fills, the B section and how busy
  the melody is.
- **EXTENSIONS** adds harmony colour in steps:
  - 7ths and 9ths;
  - 11ths, 13ths and ♯11 on major 7ths;
  - altered dominants, only where they resolve down a fifth or a half step.
  - Tensions written into a progression (such as I7(♯9)) are never replaced.
- **Voice leading:** keys, synth and strings choose the inversion that moves
  least. Songs open and end in root position, and 6/4 chords are rare.
  Guitar uses real chord shapes.
- **Bass note:** optionally adds the root an octave below. Slash chords
  always get their bass.
- **The melody** aims at chord tones on strong beats and moves by scale step
  between them.
  - Rhythms answer each other in call-and-response pairs (bars 1 & 3, 2 & 4).
  - The phrase lands on the tonic, or the last chord's root, on beat 4 of the
    last bar.
- **The preview** shows every chord with its strum pattern (MAIN / VAR / FILL)
  and the melody contour.
- **REROLL** gives a new idea. **APPLY BAND** writes everything as one undo
  step, and every chord, pattern and note stays editable.

## CHORDS PLAY… ON THEIR OWN CLOCK

There is a new option in the CHORD lane menu: **Chords play…**

- **With SEQ triggers** (classic, the default for old songs): a step plays
  its chord OR its PITCH note.
- **On their own clock** (set by BAND): every CHORD step plays for its whole
  length through its STRUM pattern, whatever SEQ is doing. SEQ and PITCH play
  the melody on top.
  - Starting playback mid-bar picks up the chord that should be sounding.
  - A FREE STRUM lane can change pattern in the middle of a chord.
  - The submenu also sets an **own-clock MIDI channel** (send chords to a
    different instrument) and an **own-clock velocity**.
  - All of this is saved with the song.

## Also new

- **5 performance patterns,** added at the end of the library so saved
  pattern numbers never move:
  - MONTUNO: piano montuno locked to the clave.
  - HILIFE: interlocking highlife picking.
  - MATH7 and MATH5: 7- and 5-note figures that drift across the bar.
  - DUB: dub-techno chord stabs.
- **CHORD lane names** for chords made by the CHORD builder or BAND now come
  from their recipe, as long as the stored notes still belong to that chord.
  A rootless Dø7 shows as Dø7, not "Fm".

## Tests

- New `PnordeV0902BandTests`: 3,240 genre × player × length × extension × key
  combinations. It checks:
  - every progression parses and every chord is valid;
  - strum patterns exist;
  - melody notes stay in the scale and hit chord tones on strong beats;
  - phrase endings;
  - the same seed gives the same song, and different seeds give different
    songs;
  - written tensions survive the EXTENSIONS slider;
  - voice leading moves less than root-position blocks;
  - melody over your own chords;
  - old pattern indices are unchanged.
- `PnordeStrumMidiTests` gained an end-to-end own-clock test:
  - chords on their own channel and velocity;
  - 8THS strums on the eighth-note grid;
  - SEQ plays single melody notes, not chords;
  - the chord is picked up on a mid-bar start;
  - classic mode is unchanged.
- The full Build-And-Test run passes, and the host lifecycle test passes.
- Screenshots: `docs/screenshots/band_v092` (`band_contact_sheet.png`,
  `band_applied_*.png`).

## Not in this release (planned)

- v0.9.3 TUNING: rebuild the EDO scale selectors and microtonal output.
- v0.9.4: MIDI clip export, bass lane, song form, humanize, factory songs.
