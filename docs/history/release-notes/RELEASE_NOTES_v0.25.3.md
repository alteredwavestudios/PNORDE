# PNORDE v0.25.3 PRACTICE (release candidate)

## LEARN: practise your whole song

- A new tab **PRACTICE** next to YOUR SONG. It takes you through all your chords, also when they are plain BLOCK chords.
  A strum is not needed.
- On the left the chord you play **NOW**, on the right the **NEXT** one, below them the beats. On guitar, piano and all the
  other instruments.
- START counts you in, starts slowly and gets faster. **STEADY SPEED**, the speed box and **KEEP KEYS STILL** work as in YOUR STRUM.
- **ONLY THIS CHANGE**: just the chosen chord and the one after it, round and round.
- **JUST THE CHORDS**: every chord is struck once and held, so you can work on the changes. **CLICK**: a tick on every beat.

## PITCH lane

- The power button of a cell shows only while the mouse is on that cell, and it is smaller. A cell that is off still says OFF.

## Found by the audit, and fixed

- **Hanging notes**: a note could go on sounding when the DAW changed its audio settings (another sample rate or audio device)
  while something played.
- **Hanging notes with KEYS THRU**: when you pressed RECORD while holding a key, and when the music stopped just after you let
  go of a key on a strummed step.
- **A shifted lane** that was made shorter later, and has a BEGINNING marker, could play other cells after UNDO, PASTE or
  opening the song. Now it comes back exactly as it was.
- The glow value in SETTINGS is no longer cut off.

What was checked, and how: [docs/audit/AUDIT_v0.25.3.md](docs/audit/AUDIT_v0.25.3.md).

## Your songs

- Older songs sound as before, and nothing in them is changed.
- A song from this version also opens in v0.25.2.
