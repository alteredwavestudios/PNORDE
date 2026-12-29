# PNORDE v0.13.0 GUIDE (release candidate)

The same tools, much easier to understand. You hear and see the strum while you compose,
pictures of chords and strums get big when you rest the mouse on them, COMPOSITION and the
main window explain themselves, and EXPRESS shows what it does.

Earlier notes: RELEASE_NOTES_v0.12.0.md.

## Important fix: songs that came back empty

About one song in 85 (one in 43 with all four Quick Programs in use) could be saved, but not
opened again: PNORDE came back empty. The data was complete, but PNORDE's own safety check took
a number at its beginning for text and refused it. Every version since v0.6.29 (or earlier) had this. The
same check stands in front of presets, Quick Programs, UNDO and DRAG, so now and then one of
them did nothing, too.

- Fixed. **This version also opens the songs that came back empty before**, unless they were
  saved again after that.
- Checked with the finished plug-in files: v0.12.0 saved 400 different test songs and could not
  open 2 of them again. v0.13.0 opened those 2 as well, and all 400 test songs of its own.
- A song with many long strum patterns of your own was refused as well. Fixed.
- UNDO can no longer get stuck on one step.

## You hear what you compose

- **PLAY** in COMPOSITION plays your chords with their real strum, bass and slides, also
  while your DAW stands still. WITH RHYTHM off = plain chords.
- Every stroke stands on the chord blocks as a small arrow or dot, so you see the strum
  without playing anything. A line shows where PLAY is; click a chord to go on from there.
- Change something while it plays and you hear it at once.

## The strum patterns are easy to find

Page 2 is now called **STRUM**.
- Three cards: MAIN STRUM, VARIATION and FILL. **CHANGE** opens every pattern your player can
  use, as pictures: good for this genre, calm, flowing, busy, once per chord, your own.
- **WHICH CHORD PLAYS WHAT**: every chord with its strum. Click one to give it another.

## Big pictures

Rest the mouse on a guitar grip, a keyboard, a chord card or a rhythm: a large picture
opens beside it, with every finger, every note and its job in the chord.

## VOICES explains itself

- **WHAT IS THIS?** Voice leading in ten seconds, shown and played with your own chords.
- **THIS CHORD**: every shape and inversion of one chord your player can hold, best fitting
  first. Choose the LOWEST NOTE, go LOWER or HIGHER, LET THE OTHERS FOLLOW.
- **WHOLE SONG**: the ready-made ways through all chords, as before.

## New here? Start with these

- **MY KEY** (page 1): only the chords that fit, in three columns: HOME, AWAY, TENSION.
  3, 4 or 5 notes per chord. **TRY** writes and plays the oldest recipe there is.
- **GUIDE** on every page of COMPOSITION: one part after the other, with something to try.
- **SHOW ME AROUND** (the ? button): the main window in 13 notes, beginning with how to hear
  PNORDE in Ableton Live.

## EXPRESS

It makes held chords grow, breathe, pump or shimmer instead of standing still.
- The button appears as soon as you have a CHORD lane (or KEYS is on).
- **12 movements as pictures**; six are new: FADE AWAY, PUMP, RIPPLE, HEARTBEAT, RANDOM STEPS,
  BRIGHT TOP.
- **HEAR IT** plays two chords, also while the DAW stands still. ON / OFF to compare.
- **STARTS**: the movement runs through, or begins again with every chord.
- Sounds that ignore aftertouch: EXPRESS can move the mod wheel, volume, brightness or
  breath as well.
- It works for the notes you play through KEYS, and it is part of DRAG SEQUENCE.
- **OUTPUT** has a window of its own: STANDARD, POLY AT, MPE and KEYMAP as pictures, with
  what your synth needs for each.

## Fixed

- Switching EXPRESS off while a chord was held could leave the synth on the last pressure.
- The tooltip of KEYS promised a strum that is a choice of its own: right-click KEYS to have
  the chords you hold strummed.

## Your projects

Old projects open and sound as before; nothing was renumbered. Three host parameters are
new, at the end of the list. An old project with KEYS or a CHORD lane shows EXPRESS as before.
