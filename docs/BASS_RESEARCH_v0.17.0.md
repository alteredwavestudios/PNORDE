# Where the bass lines of v0.17.0 come from

The 21 ideas in `Source/PnordeBassLines.h` were written for PNORDE. No existing bass line was copied. This page says
which musical rules stand behind them, where they are described, and what is only taste.

The sources were read as search summaries, not from cover to cover. Most are guides by instrument makers and music
magazines, one is a study.

## Walking bass

| Rule in PNORDE | Where it is described |
|---|---|
| The root when a chord begins, notes of the chord on beats 1 and 3, others in between | [Guitar World](https://www.guitarworld.com/lessons/bring-a-new-level-of-rhythm-and-groove-to-your-guitar-playing-with-jazz-walking-basslines) |
| Beat 2: a note of the chord or of its scale | [Dummies](https://www.dummies.com/article/academics-the-arts/music/instruments/bass-guitar/how-to-create-a-walking-bass-line-198174/) |
| Beat 4 leads into the next root: a half step, a step in the scale, or the fifth of the new chord | [Dummies](https://www.dummies.com/article/academics-the-arts/music/instruments/bass-guitar/how-to-create-a-walking-bass-line-198174/), [Yamaha, keyboard bass](https://hub.yamaha.com/keyboards/k-how-to/what-to-do-when-theres-no-bass-player-part-2/) |
| Which notes of a chord come first: root, fifth, third, seventh | [Yamaha, walking basslines](https://hub.yamaha.com/guitars/bass/how-to-construct-walking-basslines) |

These are habits, not laws. A study of recorded jazz bass lines says that no strict set of rules has been established:
[FiloBass](https://arxiv.org/pdf/2311.02023).

What PNORDE makes of it (`tests/test_v1700_bass.cpp`, 600 lines over many progressions): notes of the
chord on beats 1 and 3 every time, and in 87.6 % of the cases the last note leads into the next root by a step.

## Styles

| Idea | Rule | Where it is described |
|---|---|---|
| ROOT + FIVE | root and fifth of every chord, at home in country and bluegrass | [Wikipedia: Bassline](https://www.wikipedia.org/wiki/Bassline), [Yamaha, seven genres](https://hub.yamaha.com/guitars/bass/how-to-groove-in-seven-different-musical-genres/) |
| OCTAVES | root and its octave in turn | [LANDR](https://blog.landr.com/10-basslines-every-producer-should-know), [Splice](https://splice.com/blog/how-to-make-basslines/) |
| TUMBAO | built on 3-3-2, with root and fifth | [Wikipedia: Tumbao](https://www.wikipedia.org/wiki/Tumbao) |
| 3 - 3 - 2 | the same grouping outside Latin music | [Wikipedia: Tumbao](https://www.wikipedia.org/wiki/Tumbao) |

## No source found

- The holes of REGGAE, and the bass of TUMBAO that plays the next root early: written by ear.
- `fitsFor()`, the three ideas PNORDE suggests for each genre: taste. Change it as you like.
- BUSY, NOTE LENGTH, ghost notes, strengths: chosen so that they sound right, not measured on recordings.
