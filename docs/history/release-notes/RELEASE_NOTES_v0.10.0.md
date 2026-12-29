# PNORDE v0.10.0 PIANO (candidate)

A piano player, redone keys, four new genres, chord and strum windows that show
instead of explain, a CHORD lane you add when you want it, and no more EDO.

Earlier notes: RELEASE_NOTES_v0.9.9.md. Research and sources: docs/PIANO_RESEARCH_v0.10.0.md.

## PIANO (new) and KEYS (redone)

- **PIANO is its own player** in COMPOSITION. It thinks in two hands: the left hand
  takes the bass (and slash basses), the right hand takes the chord and its colours.
  Every chord it writes is one two hands can hold (tested over every genre).
- **Six piano voicings**: two hands, shell + colours, open tenths, open fifths,
  locked hands, octave triad. Each genre picks its own.
- **38 piano patterns**: ballad, broken tenths, pop, rock, J-pop, J-rock, stride,
  ragtime, Charleston, comping, bossa, montuno, tumbao, funk, disco, house, 3-3-2,
  12/8 gospel, shout, ska, motor eighths, swirl, math 7 and 5, nocturne, ostinato,
  lo-fi loop, neo-soul, highlife, and 3/4, 6/8, 5/4, 7/8 and 9/8.
- **KEYS** is now electric piano, organ and clavinet: 6 new patterns (clavinet 16ths,
  organ hold, organ off-beats, electric piano ballad, combo organ, 9/8).
- **New genres**: Ballad, Post-Punk, Ska, Psychedelic Rock (29 in all).

## See it, then play it on a real instrument

- **Diagrams instead of explanations.** The texts for chord voicings and strum
  patterns are gone. In their place: a fretboard with finger numbers and tab, or a
  keyboard coloured by hand, with the strokes above and the count below.
- Guitar, piano, ukulele, banjo, mandolin and oud. If a chord can't be held on an
  instrument as PNORDE plays it, you see the nearest shape with the same note names,
  and the picture says so.
- **COPY TAB** copies chord + rhythm as text.
- Strum menus show each pattern's strokes next to its name.

## SIMPLE first, ADVANCED when you want it

- **CHORD window**: root, chord type, instrument, feel. APPLY writes the chord and its
  rhythm. ADVANCED has the voicing, extension and bass lists.
- **STRUM EDITOR**: click a column to change what the hand does there (strings: down,
  up, stop; two hands: both, left, right). ADVANCED is the full piano roll.
- **COMPOSITION**: genre, player, key, length, chords, ENERGY and COLOUR. Point at a
  chord to see it. ADVANCED has everything else.
- STRUM menus: common choices first, clocks and fine settings under ADVANCED.

## CHORD lane: add it when you need it

New instances open without the CHORD lane. **ADD LANE > CHORD + STRUM** brings it in;
the lane's menu takes it out again (muted, chords kept). Projects and presets from
older versions open with the lane showing, exactly as before.

## EDO removed

EDO scales, EDO HARMONY and their windows are gone. Old projects that used them load
as FREE with every melody step kept within 0.05 semitone. Chords set to FOLLOW SCALE
in such a project become ordinary 12-tone chords. Maqam, makam, slendro-like and
Thai-like scales stay.

## Chord clean-up and better maths

- Voice leading now measures how far every voice really moves, in both directions
  (the old measure missed notes that appear or vanish).
- Low, muddy intervals cost as much as they sound rough (a dissonance curve).
- Rootless voicings on dominant 13ths are the pianist's 3-13-b7-9 / b7-9-3-13, and
  the A and B forms alternate over ii-V-I.
- "Organ" was a copy of "Octave doubling"; it is now the full chord over a pedal bass.
  "Wide" is a true open position. Ukulele triads use all four strings (C = 0003).
- Removed: an old COMPOSITION window and engine no menu could reach, unused pattern
  name lists, a retired visuals file.

## Compatibility

No host parameter, saved scale, genre, pattern, player or voicing number moved.
Voicings already saved in a project are notes, so they sound as they did.
