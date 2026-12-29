# PNORDE v0.13.1 SAFE SONGS (release candidate)

Short strums no longer sound chopped, and when PNORDE cannot read what is saved in a song, it
tells you and nothing gets lost. Everything from v0.13.0 GUIDE is in here, too:
RELEASE_NOTES_v0.13.0.md.

## Strums that sounded chopped

The strum patterns themselves are the same as in v0.12.0 and v0.13.0, note for note. But many of
their strokes are written very short: a stab sounds for less than half of its step, a muted stroke
only for an instant. On a guitar that sounds right, on many synths it sounds chopped and mechanical.
Since v0.13.0 you hear it more often, because PLAY in COMPOSITION plays the real strum. In v0.12.0
it only held the chords. Now:

- **LENGTH** is a new slider in COMPOSITION, on the page STRUM and in the list of patterns: 0 = as
  written, 50 = natural (where it starts), 100 = every stroke sounds until the next one. Move it
  while a pattern plays.
- **NOTE LENGTH** in the menu of the STRUM lane does the same for a song you already have.
- **Your saved songs sound as they did**: they open with "As written" until you change it.
- Strums you drew yourself always sound as you drew them. A copy of a ready-made strum sounds like
  the original did.
- Plain chords instead of the strum: switch WITH RHYTHM off, next to PLAY.

## PLAY sounds like the song

PLAY and DRAG CHORDS had small differences to what APPLY writes. They are gone:

- A rhythm that rolls on over the chord changes does so in PLAY, too. It used to start again with
  every chord, which sounded odd in EDM, K-Pop and Bossa Nova.
- PLAY has the same loudness and the same note lengths as the song, and HUMAN moves the same notes.
- The sustain pedal stays down while a chord is held over several steps.

Fixed in the song itself: with LOCK set to "Restart at every STRUM step", a chord beside a melody
sometimes began in the middle of its rhythm.

## A song PNORDE cannot read

This can happen when a file was damaged, or when a newer PNORDE saved the song. Until now
PNORDE opened with a new pattern and said nothing, and the next time you saved the song, that
pattern replaced your own. Now:

- **A message over the whole window** says what happened, what is safe and what you can do. If a
  newer PNORDE saved the song, it says which one.
- **The unread data stays in your song exactly as it was**, also when you save the song, and also
  when you never open PNORDE's window.
- PNORDE is silent until you decide, so a pattern that is not yours never plays in your song.
- **START NEW** puts the unread data into a file first, in `Documents\Altered Wave
  Studios\PNORDE\Rescued songs`. LOAD PRESET can try these files again later.
- When your DAW loads a song that can be read, the message goes away by itself.

## Everything else that cannot be read

PNORDE says it, and changes nothing:

- a **preset**
- a **Quick Program**: PNORDE stays on the program you hear, and the damaged one stays in the song
  as it is. It can no longer be copied over a good one.
- a step of **UNDO** or REDO
- a **DRAG SEQUENCE** clip or a preset that could not be written

## Your projects

Saved songs, presets and host parameters stay as they are. v0.13.0 and v0.13.1 open each other's
songs; v0.13.0 plays them with the short strokes as written.
