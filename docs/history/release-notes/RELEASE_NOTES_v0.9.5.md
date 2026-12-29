# PNORDE v0.9.5 CONTROL (candidate)

This release gives you control of the COMPOSITION generator: you choose the
chords and it works out the voicings, voice leading and patterns. It also
makes the chord performance feel more played: groove templates, correlated
humanise and balance between the notes of a chord.

## YOUR CHORDS (COMPOSITION, right column)

- Type a progression in the box:
  - chord names: `C Am F G7`, `Dm7 G7 Cmaj7`, `F#m7b5 B7b9 Em`,
    `C/E`, `Ab6/9`, `G7alt`, `D5`;
  - or Roman numerals: `I vi IV V`, `ii7 V7 Imaj7`;
  - `|` between bars (up to 2 chords per bar, up to 8 bars), `-` holds a chord.
- HARMONY switches to **YOUR CHORDS** while you type. Mistakes are shown in
  the column ("can't read 'H7'"), and nothing is written until the chords
  read correctly.
- **FROM LANE** writes the chords of your CHORD lane into the box (by bar,
  using PNORDE's own chord names), so you can reshape a progression you
  already have.
- A short progression loops to the chosen LENGTH (3 bars typed → 4 bars).
- **CHORDS AS** decides what COMPOSITION may change:
  - **EXACT** – every chord stays as typed. Only the voicing, inversion and
    octave are chosen.
  - **COLOUR** – adds this genre's 7ths / 9ths / 11ths / 13ths (EXTENSIONS
    slider). Tensions you typed are kept.
  - **REHARMONISE** – also:
    - **substitutes** that share most of their notes with the original:
      I → vi7 / iii7, IV → ii7 or the borrowed iv6, V7 → bII7 (tritone
      substitute) or V7sus4;
    - **approach chords** on the half bar, leading into the next chord: its
      own V7, its tritone substitute, a passing diminished 7th (when the bass
      climbs a whole step) or a backdoor bVII7 into I.

    COMPLEXITY sets how often this happens, and every REROLL gives a
    different version. The chord grid marks them **SUB** and **APP**.

## VOICING (all progressions)

- **STYLE PICK** – the voicing this genre's player uses (the old behaviour).
- **NEW VOICING EACH REROLL** – each REROLL tries a different voicing that
  suits the player.
- Or choose one. The list only shows voicings that suit the instrument:
  - guitar: comp / shell shapes, ukulele, close;
  - keys: close, shell, rootless A/B, drop 2, guide tones, wide, quartal,
    cluster, organ block;
  - synth: drop 2/3, wide, quartal, So What, quintal, cluster, octaves;
  - strings: drop 2, drop 2+4, drop 3, wide, octaves.
- Voice leading still picks the smoothest inversion and octave for every
  chord across the whole progression.

## GROOVE, DRIFT and VOICE BALANCE (chord / strum performance)

- **GROOVE** gives each 16th of the bar a timing offset and an accent. The
  column draws the template: dots = how late each 16th lands, bars = accent.
  - Templates: BACKBEAT, LAID BACK, DRUNK 16THS, PUSHED, 16TH SWING 58%,
    SAMBA LILT, AFRO 12/8 PULL, ONE DROP.
  - **DEPTH** scales the template.
  - Offsets are never early and at most 45 ms. PNORDE plays live with no
    look-ahead, so a "pushed" feel is made by laying the other notes back.
  - Each genre has a default (Bossa = samba lilt, Hip Hop = drunk 16ths,
    Soul / R&B / Jazz / Blues / Gospel = laid back, Rock / Metal = pushed,
    electronic and orchestral = on the grid).
  - Also in the STRUM lane menu: GROOVE (template + depth).
- **HUMAN now drifts.** Most of its timing and loudness change is now a
  smooth 1/f-like curve rather than a new random number for every note. The
  player leans ahead for a bar, then settles, and gets a little louder
  through a phrase. The curve depends only on song time, so playback is
  repeatable and a seek never changes it. Still never early.
- **VOICE BALANCE** (column and STRUM lane menu): within each chord the top
  note sings (+14% velocity at 100), the bass stays solid (+6%) and the inner
  voices sit under them (−8%). COMPOSITION sets it per player (keys 55,
  strings 40, guitar 25, synth 20).
- **Melody velocities** now have four parts:
  - metric accents;
  - "higher = a little louder" (±6);
  - a phrase arc (grows to the middle of each 4 bars, relaxes at the end);
  - slow drift instead of pure randomness.

## Compatibility

- No new host parameters. GROOVE, DEPTH and VOICE BALANCE are saved with
  the project.
- Old projects open unchanged: GROOVE off (grid), VOICE BALANCE 0.
- HUMAN on old songs now uses drift. It keeps the same overall amount and
  stays never early.
- v0.9.4 install issue: Install-Local refused the build because the plugin
  was rebuilt after its tests. v0.9.4 was re-tested and installs again; this
  build runs the full tests last.

## Tests

- New `PnordeV0905ControlTests`:
  - YOUR CHORDS parsing: names, Roman numerals, PNORDE's own symbols, bars,
    holds, slash chords, errors;
  - EXACT keeps every chord;
  - COLOUR adds colour;
  - REHARMONISE: approach chords on the half bar that lead into the next
    chord, substitutes, and a new version each REROLL;
  - chosen and rerolled voicings (only ones that suit the instrument);
  - close voice leading through typed chords;
  - groove templates (never early, 45 ms cap, depth, interpolation);
  - drift is smooth, bounded, centred, correlated and repeatable;
  - VOICE BALANCE;
  - phrased melody velocities;
  - the performer plays LAID BACK exactly late by the template.
- `PnordeStrumMidiTests` adds:
  - LAID BACK FOLK strokes through the real processor;
  - v0.9.5 defaults for old songs;
  - GROOVE / DEPTH / VOICE BALANCE save/load.
