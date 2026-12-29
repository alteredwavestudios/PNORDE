# Where the musical rules of v0.15.0 come from

Three new things in COMPOSITION rest on music theory: the melody, the progressions and the chord shapes.
This page says which rule comes from where, how PNORDE turns it into a number, and how it is checked.

## 1. The melody (`PnordeMelody.h`)

Every note has a job. A note without a job is never written.

| Job | The rule | Source |
|---|---|---|
| CHORD NOTE | belongs to the chord that sounds | |
| PASSING, NEIGHBOUR, ESCAPE, LEANING, EARLY | how the note is reached and left: by step or by leap, in the same direction or back | [Open Music Theory: embellishing tones][emb] |
| SUSPENSION | **preparation** (the note belongs to the old chord), **suspension** (it stays while the chord changes, on the strong beat), **resolution** (one step down into the new chord) | [Open Music Theory: fourth species][fourth] |
| RETARDATION | the same with one step up | [embellishing tones][emb] |

The line as a whole:

| Rule | What PNORDE does | Source |
|---|---|---|
| small steps are more common than leaps | a step costs nothing, a leap does, a tritone and a seventh cost most | [a study of melodic intervals][steps] |
| after a leap a melody tends to turn back | a leap that goes on in the same direction is expensive | [Open Music Theory: first species][first], [regression in music][regress] |
| one clear high point | ONE BIG ARCH, the shape you start with, is a curve with a single highest place after the middle | [first species][first] |
| some notes clash with the chord for as long as they last, like the fourth over a major chord | no note outside the chord may stay: each one has to step on to where it belongs, and those that last longer than a beat cost more | [avoid notes][avoid], [extensions and avoid notes][ext] |
| sixths and thirds follow a voice sweetly | ABOVE THE CHORDS: SIXTHS or THIRDS over the top note of the chord, counted in steps of the scale | [sixths on the guitar][sixths], [harmonising a melody line][yamaha] |
| the third and the seventh say which chord it is | on strong beats they are a little cheaper than the root | |
| pop melodies may ignore the chord for a while | CHORD NOTES goes down to 60 %, and the slider is yours | [the melodic-harmonic divorce][divorce] |

**How it is worked out.** For each note there are about ten possible pitches, and every pair of
neighbours has a price. The cheapest way through the whole line wins (dynamic programming: it finds
the best line for these prices, not just a good guess). The price of notes outside the chord is then
turned until the share of chord notes is the one you asked for.

**Check.** `PnordeV1500MelodyTests` finds the job of every note again with code of its own, in 3000
random songs. `PnordeV1500TheoryTests` compares the notes in the lanes, in the picture and in the
MIDI file, in every genre.

## 2. The progressions (`PnordeSongBook.h`)

**By mood.** 140 progressions in twelve moods, as Roman numerals. They are common property: patterns that many
songs share, not the harmony of one song.

**LIKE REAL SONGS** uses a count. Trevor de Clercq and David Temperley wrote down the harmony of 99 rock songs
by hand and printed how often each root goes to each other root:
[A corpus analysis of rock harmony][rock] (Popular Music 30/1, 2011). That is 9151 moves. Some of what it says:

| From | To | How often |
|---|---|---|
| V | I | 53 of 100 |
| the most common chord of all | I | 33 of 100 chords |
| after that | IV, then V, then bVII | 23, 16 and 8 of 100 |

PNORDE draws the next chord with exactly these odds, under one condition: after the last bar the way
has to lead home. (A Markov chain with a fixed end. The odds of the way home are worked out backwards
first, so nothing has to be thrown away and drawn again.)

**Check.** The shares of the single roots, added up from the table, differ from the ones printed elsewhere in
the paper by at most 0.7 percentage points, so the table was copied correctly. For progressions of three chords, 200 000 draws
match the odds worked out by hand to 0.3 percentage points.

**What it is not.** These are rock songs, from the 1950s to the 1990s. Jazz moves differently.
That is why ANYTHING THAT FITS still begins with your genre.

## 3. The chord shapes (`PnordeShapeBook.h`)

82 guitar shapes: the open chords, the barre shapes that move along the neck, the small shapes on three and
four strings. PNORDE knows them as fret numbers and works everything else out. For the piano and for
four-note chords it says which note is at the bottom, and whether the chord is a close one, drop 2 or
drop 3 (the second or third voice from the top goes down an octave).

**Check** (`PnordeV1500TheoryTests`):

- 30 kinds of chord on 12 roots have the notes that a table in the test says.
- 47 630 shapes on guitar, ukulele, banjo, mandolin, oud and piano: the frets in the picture are the
  notes that sound, no shape is wider than four frets, none needs more than four fingers.
- All 82 shapes of the book are the chord they say, with the root at the bottom. The 75 open ones come back
  exactly as they stand on a chord chart when PNORDE only gets their notes.

## 4. What stands under YOUR SONG on the LEARN page

| Line | How it is worked out |
|---|---|
| THE MOVE | HOME, AWAY, TENSION from `PnordeTheory::roleOf()` |
| THE ROOT | half steps between the two roots |
| THE GLUE | the notes that both chords have |
| IT RESOLVES / THE STEPS | voices that move by one or two half steps, with their place in both chords |
| YOUR HANDS | the same numbers as on the VOICES page |
| IN ROCK SONGS | the table from part 2. Rare moves have no number, because a few songs prove nothing |

[emb]: https://human.libretexts.org/Bookshelves/Music/Music_Theory/Open_Music_Theory_2e_(Gotham_et_al.)/04%3A_Diatonic_Harmony_Tonicization_and_Modulation/4.04%3A_Embellishing_Tones
[first]: https://human.libretexts.org/Bookshelves/Music/Music_Theory/Open_Music_Theory_2e_(Gotham_et_al.)/02%3A_Counterpoint_and_Galant_Schemas/2.02%3A_First-Species_Counterpoint
[fourth]: https://human.libretexts.org/Bookshelves/Music/Music_Theory/Open_Music_Theory_2e_(Gotham_et_al.)/02%3A_Counterpoint_and_Galant_Schemas/2.05%3A_Fourth-Species_Counterpoint
[steps]: https://arxiv.org/html/2408.12635v4
[regress]: https://shanahdt.github.io/mus-345-445/emp_methods_workshop/regression_in_music.html
[avoid]: https://en.wikipedia.org/wiki/Avoid_note
[ext]: https://harmonious.nfshost.com/p/05/Extensions-Avoid-Notes
[sixths]: https://www.guitarworld.com/acoustic-nation/lesson-sixths-sense
[yamaha]: https://hub.yamaha.com/keyboards/k-how-to/how-to-harmonize-a-melody-line
[divorce]: https://www.ethanhein.com/wp/2024/the-melodic-harmonic-divorce-in-pop/
[rock]: https://rockcorpus.midside.com/2011_paper/declercq_temperley_2011.pdf
