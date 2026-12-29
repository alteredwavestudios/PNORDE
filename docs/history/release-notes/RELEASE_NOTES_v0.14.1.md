# PNORDE v0.14.1 BACK TO NORMAL (release candidate)

One old bug in saving is fixed. Everything from v0.14.0 STRUM CHOICE is in here, too:
RELEASE_NOTES_v0.14.0.md.

## Fixed

Some settings came back by themselves. When you opened a saved song and put one of these back to normal,
the old value was there again the next time you opened the song:

- **METER** of the STRUM lane, back to 4/4
- the length of **DRAG**, back to 4 bars
- the **tuning and capo** of an instrument, back to standard
- the **last strum you made only for this song**, after you deleted it

It could also happen without closing the song: after UNDO, after changing to another program (1 to 4) and
back, and in the clip that DRAG makes. All of these stay the way you set them now.

If the strums of a song find no free place, because other PNORDEs use all of them, they still stay in the
song, as before.

## Your projects

- Songs, presets and host parameters from all earlier versions open and sound as before.
- If an old value already came back in a song, set it to normal once more in this version and save. Then it
  stays.
