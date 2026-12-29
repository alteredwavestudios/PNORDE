# Where the lines and fingerings of v0.21.0 come from

This page says which ideas stand behind `PnordeFingering.h` and the melody colours in `PnordeMelody.h`, and what is only
taste. The works below are named from general knowledge. They were not read again for this version, and no code or
tables were taken from them.

## Fingering

- **The best way, not a guess note by note.** Every place of a note costs something, every move costs something, and the
  way with the lowest sum wins. The method is dynamic programming (Richard Bellman, 1950s). Samir Sayegh described it
  for string instruments: "Fingering for String Instruments with the Optimum Path Paradigm", Computer Music Journal, 1989.
- **Piano.** Comfortable and wide stretches between two fingers, the thumb passing under, weak fingers, thumb on black
  keys: Parncutt, Sloboda, Clarke, Raekallio and Desain, "An Ergonomic Model of Keyboard Fingering for Melodic
  Fragments", Music Perception, 1997. PNORDE uses the same kind of rules with its own, simpler numbers.
- **The numbers** in `stay()`, `go()` and `keyCost()` are PNORDE's own. They were set so that common exercises come out as
  they are usually taught, not measured on players.

What the test makes of it (`tests/test_v2100_fingering.cpp`): 6000 lines with 192,000 notes. Short lines are compared
with every possible way to play them. The C major scale comes out as it is usually taught, on guitar and on piano.

## Melody colours

- Thirds and sixths, fourths and fifths, sevenths and ninths, elevenths and thirteenths are the usual names for how far a
  note is from the root of its chord. Which group is called SWEET or DREAMY is taste.
- After a big jump the line turns round: common advice in counterpoint and songwriting books.

## Bass lines

The ideas are those of v0.17.0: [BASS_RESEARCH_v0.17.0.md](BASS_RESEARCH_v0.17.0.md).
