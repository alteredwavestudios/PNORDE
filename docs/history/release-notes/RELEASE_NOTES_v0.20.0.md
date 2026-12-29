# PNORDE v0.20.0 SCORE (release candidate)

## Volume of the chords

- When chords and melody play together (**BOTH** in the CHORD lane), there is a slider with a loudspeaker at the bottom of
  the lane's header. It makes the chords quieter or louder while they play. No menu needed.
- It works like the fader of an audio track: every stroke gets quieter by the same amount in dB, so accents stay accents
  and soft strokes stay soft. Above 100 % the loudest strokes have a soft ceiling and are not squashed together.
- **Your strums are never rewritten.** The volume is used only on the way out. Back at 100 % you get exactly the old notes.
- 0 % is silence. Double-click = 100 %, Shift + drag = fine steps, one drag = one step of UNDO.
- It is saved in the song, separately for each Quick Program. PLAY in COMPOSITION and DRAG BARS are as loud as the song.
  DRAG CHORDS keeps its own loudness.
- Channel and strength of the strokes are still in the right-click menu.

## Sheet music

- Every picture of a chord can be **sheet music** instead of a diagram, for every instrument. The button SHEET MUSIC is in
  COMPOSITION, in the chord window and in the strum editor. It is also in the gear menu, in Preferences and in the tuning
  menu. PNORDE remembers it for all your songs.
- Page STRUM of COMPOSITION has a fourth view, **SHEET**: every strum with note values, rests, ties, triplets, muted
  strokes, the direction of the strokes and the count below.
- Keys and strings get the treble staff, the bass staff or both. Guitar, banjo and oud are written an octave higher than
  they sound, as in every songbook (the small 8 says so). Ukulele and mandolin are written as they sound.
- The letter of every note stands beside it, and a sharp or flat right in front of it, so there is no key signature to
  remember.

## Ukulele, banjo and mandolin

- They are now always drawn on their own neck. Before, a chord whose exact notes do not fit one hand was drawn on a piano
  keyboard. For the mandolin that was nearly every chord, for the ukulele about one in twelve. Now you see the nearest
  shape with the same name, and PNORDE says so.
- The chord window and the strum editor of the CHORD lane showed a piano when a chord was a BLOCK chord. Now they show the
  instrument you chose in COMPOSITION.
- Only pictures changed. Your songs sound exactly the same.

## Your projects

- A song that does not use the new volume is saved exactly as in v0.19.0. A song that does can still be opened in older
  versions, they play its chords at 100 %. Presets and host parameters are unchanged.
