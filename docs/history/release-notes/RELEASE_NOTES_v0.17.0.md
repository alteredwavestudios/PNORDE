# PNORDE v0.17.0 BASS (release candidate)

A bass player for your chords, a VARY that always finds something new, and a PNORDE that stays off the
internet and trusts nothing it reads.

## A bass line under your chords

- **RHYTHM** has a third tab: **BASS**. It reads the chords of your CHORD lane and the genre of your song, and
  marks the three ideas that suit them best. Click one and it plays.
- 21 ideas: LONG NOTES, ON THE BEAT, EIGHTHS, OCTAVES, OFFBEAT, ROOT + FIVE, BOSSA, WALKING, SHUFFLE, FUNK, TUMBAO,
  3-3-2, REGGAE, SUB / 808, GALLOP, ONE NOTE, SINGING, ROLLING, SOUL, BOUNCE and LIKE THE STRUM, which plays along
  with your own strums.
- **The bass follows your chords.** Change a chord, move it, turn the lane backwards: the bass moves with it.
- The picture is a piano roll. Click for a new note, drag it, pull its right end, right-click to take it out, turn
  the wheel over it for louder or softer. A new note goes to the nearest note of the chord.
- **BUSY**, **NOTE LENGTH**, **SWING** and **LOWEST NOTE** shape it. REROLL, VARY and BACK work as you know them.
- **HEAR IT** plays the bass with your chords, also while the DAW stands still. **DRAG BASS** gives you the clip.
- A strip under the CHORD lane shows the line and switches it on and off. Before there is one, **+ BASS** hangs there.

### A synth of its own for the bass

Ableton Live puts all channels of a plug-in together when it sends its notes to another track
([Ableton's help page](https://help.ableton.com/hc/en-us/articles/209070189-Accessing-the-MIDI-output-of-a-VST-plug-in)).
Two ways around that:

- Drag the bass out with **DRAG BASS** onto the track of your bass synth.
- Or duplicate the track with PNORDE. In BASS, set **PLAYS** to ONLY THE BASS in one of them and to ALL BUT THE BASS
  in the other. Changes you make later belong into both.

In a DAW that keeps the channels apart, **CHANNEL** is enough.

## Fixed

- **VARY** sometimes gave you a pattern you had just heard. Now it keeps track, in STYLES, EUCLIDEAN and BASS.
- **The sentence across your chords in COMPOSITION** is gone. It was not a leftover on the screen: with "over my
  CHORD lane" switched on, on the MELODY page, every page wrote it over the chords. They are only dimmed now, and
  the button that switches back stands beside them.
- In a tall window, UNDO, REDO and the program buttons 2 to 4 were cut off to "UN..." and "...". They fit now.

## Safer

- **No internet.** PNORDE never went online, but the framework it is built with brought two Windows network
  libraries along, and Windows loaded them. They are out. Fonts, lessons and presets have always been inside.
- **Nothing to install first.** The Visual C++ runtime is built in.
- **Every saved value has a limit**, in one list, with room to grow. A wrong value in a song is put right; the rest of
  the song stays as it is.
- Tens of thousands of damaged songs, presets, MIDI files and settings were tried, also with a tool that watches every
  access to memory. What was found and done: [docs/audit/SECURITY_v0.17.0.md](docs/audit/SECURITY_v0.17.0.md).

## Your projects

- Songs, presets and host parameters from all earlier versions open and sound as before.
- A song without a bass line is saved as in v0.16.0, with nothing about a bass in it.
- A song with a bass line also opens in v0.13.1 and later. They play everything but the bass, and the line is still in
  the song when you come back.
