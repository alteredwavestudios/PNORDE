# PNORDE v0.14.0 STRUM CHOICE (release candidate)

Chords and strums can run in every direction, every chord can be moved with arrows, and every chord
gets the strum you want for it. Everything from v0.13.1 SAFE SONGS is in here, too:
RELEASE_NOTES_v0.13.1.md.

## CHORD and STRUM have a direction

- **Right-click the name CHORD, then Direction**: Forwards, Backwards, Ping Pong or Random, like the
  other lanes.
- **REVERSE takes the chords along.** They turn round at the chord they are on, like the other lanes.
  "Go along with REVERSE" in the same menu switches that off.
- **STRUM** goes the way of the chords while it is LINKED. When it is FREE it has a Direction of its own.
- **Play patterns backwards** (right-click the name STRUM): No, When the chords go backwards, or Always.
  It starts with No, so the chords can go backwards while every strum still plays as it is written.
  Backwards, the first stroke of a pattern stays first and the others follow from the end, so the strong
  beat stays strong.
- Slides between chords (ropes) go the other way when the chords go backwards.

## Arrows on every chord

Rest the mouse on a chord in the CHORD lane, or on a block in COMPOSITION, and a small strip opens:

- **SEMITONE**: the same kind of chord, half a step lower or higher.
- **SCALE**: every note moves one step in your scale, so the kind of chord changes with it: Cmaj7, Dm7,
  Em7, Fmaj7 ... A chord with notes from outside your scale moves into it first.
- **OCTAVE**: the same notes, an octave lower or higher. If the instrument cannot play them there, you
  get the closest shape that it can.
- **SMOOTH** picks a shape that this player would really use, close to the chords before and after.
  Notes they share stay where they are, and up still sounds like up. **SAME SHAPE** slides the
  whole grip along instead.

You hear every click, only this one chord changes, and UNDO takes it back.

## A strum for every chord

- **Click a chord in COMPOSITION, page STRUM**, and the list of strums opens for that chord. The best
  ones for your genre come first, with one to three stars.
- MAIN, VARIATION and FILL are tags now. **Filter** by tag, genre, instrument, calm or busy, your
  favourites or your own strums. **SHOW ALL** takes every filter away.
- A single chord may borrow a strum from another instrument.
- **USE FOR ALL CHORDS** gives one strum to the whole song.
- **Favourites**: click the heart on a card. They are there in every song.
- **Lock**: the padlock on a chord keeps its strum.
- **Copy**: drag one chord onto another in WHICH CHORD PLAYS WHAT.

## NEW PERFORMANCE

It used to change only small things in the timing most of the time. Now every click plays other strums
that suit your genre, the best ones more often, and it says which ones. Strums you chose yourself and
locked chords stay. **< and >** beside it bring back up to 16 earlier takes; they are saved with the song.

There are **143 new strums**, 361 in all, so every player has more to choose from in every genre.

## Also fixed

- A song file that was damaged in one particular way, with an entry in it twice, was opened and then
  saved so that it could not be opened again. PNORDE recognises it now, keeps the data as it is and
  tells you, like with every other song it cannot read.

## Your projects

- Saved songs, presets and host parameters stay as they are, and older songs sound as they did.
- In an older song the chords keep going forwards, also when REVERSE is on or automated. They go along
  as soon as you click REVERSE yourself, or switch it on in the menu of the CHORD lane.
- v0.13.1 opens songs from v0.14.0. It plays the most similar older strum instead of a new one, and the
  chords forwards.
