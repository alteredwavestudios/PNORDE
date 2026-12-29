# PNORDE v0.25.0 EVOLVE (release candidate)

## Not every time (right-click a step)

- **PLAYS EVERY 2nd, 3rd ... 8th time**: a step can sit out some rounds of its lane. Every round has a box, so you choose in
  which of them it plays. That makes a long loop out of a short one: a fill at the end of every fourth bar, a note that is
  only there every other time.
- **TIMING**: a step of SEQ can come a little early or a little late. It never passes the step beside it.
- **CHANCE** is in the same window now. BACK TO NORMAL takes all of it back, WHOLE LANE TO NORMAL does it for the whole lane.
- Small signs in the step remind you. While it plays, a step that is silent in this round is pale.
- And if every step of SEQ sits out? Then PNORDE rests, and comes back by itself after 7 rounds at the latest. SEQ says when,
  the window says which rounds are silent, and DRAG tells you when a clip would be empty.

## M: silence a lane

- Every lane has a small **M**. One click silences it, another click brings it back, in time. Nothing in it is lost. Your DAW
  or a MIDI controller can do it, too.

## The MUTATE lane

- **+ ADD LANE > MUTATE**: other lanes change by themselves, little by little. Each of its steps says how much ("20%"), a dash
  means nothing happens, and the round arrow is RESTORE: back to what you wrote.
- You choose which lanes change. A bright frame shows every step that plays something else now, in all of them.
- **What you wrote is never erased.** RESTORE brings it back at once. LOCK keeps the version you hear, also in the saved song.
  REROLL throws other dice. Only "Write what I hear into the lanes" replaces something, and it asks first.
- A clip you drag into your DAW changes just as PNORDE does when it plays from the start.

## KEYS: play the sequence from your keyboard

- A click on **KEYS** opens a small window with three cards: PLAY ALONG, PLAY THE NOTES (it was called THRU) and, new,
  **MOVE THE SEQUENCE**: PNORDE plays in the key you press. Melody, chords, strums and bass all come along.
- You do not have to change KEY or SCALE for it: press D, and it plays in D.
- Three questions: does a new key GO ON from where the lanes are, or START AGAIN? When you let go, does it KEEP PLAYING, or
  STOP? Do the notes keep THE SAME SHAPE, or STAY IN MY SCALE?

## Chords as Roman numerals

- ii7 instead of Dm7, everywhere: in COMPOSITION, in the CHORD lane, in LEARN. The switch is called **NUMERALS** in COMPOSITION.
  It is also in the menu of the CHORD lane, behind the gear and in the Preferences, and PNORDE remembers it.

## Strums by time signature

- The list of strums has a **TIME** box: MY BAR (as before), ODD TIMES, or 3/4, 5/4, 6/8, 7/8, 9/8, 12/8. The menus of the
  STRUM lane and the STRUM EDITOR have it, too.
- **33 new strums** in 5/4, 7/8 and 9/8, for guitar, piano, ukulele, banjo, mandolin, oud, strings and arpeggios. Their
  pictures, their sheet music and LEARN count to five, seven or nine.
- A strum in 7/8 may play in a song in 4/4: it runs across the bars and lands somewhere else in every bar. Or one click puts
  the whole song in 7/8.

## Also new

- The cog of a RATCHET step is much smaller and sits in its corner. A click in the middle no longer opens the settings.
- SHOW ME AROUND shows all of this, and goes to the lanes further down.

## Repaired

- A clip you drag holds exactly what you hear. Rolls could be missing in it.
- Notes of a new bass line or melody could be silent: the steps still had the chance of an older pattern.
- Removing a lane mixed up the speed, swing, direction and chances of the lanes below it.
- A chord could come one step of SEQ too late, or be missing: with swing and triplets, or after a RESET in the middle of a beat.
- A lane with a START marker could begin on the wrong step when the chance of its first step failed.
- A note could hang when KEYS was switched while a key was held.
- The light of the PROGRAM lane follows its BEGINNING marker. Removing a page of steps also removes their chances and slides.

## Good to know

- Your older songs sound as they did, apart from the repairs above.
- Older versions open songs of this one. They play them without the new things and leave those in the song. Only a new strum
  (5/4, 7/8, 9/8) becomes a similar older one there.
