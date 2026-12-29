# PNORDE v0.23.0 COLOUR (release candidate)

## Chords in colour

- Every chord has the colour of its distance from the **home chord** of your KEY. The home chord has the chord colour of the
  theme, and the same step keeps the same colour in every key.
- Major is full, minor deeper, sus pale, diminished greyish, augmented extra vivid. Extra notes (7, 9, 11, 13) are stripes at
  the bottom of the cell. The more a chord rubs, the stronger its edge glows.
- A bar moves through the chord cells while they play. The header of the CHORD lane is a rainbow.
- One colour again: the gear, or the menu of the CHORD lane.
- An **X** beside the CHORD lane hides it. Your chords stay.

## Lanes

- **Beginning marker**: every lane has one on the left. Drag it, and the steps before it are skipped.
- **Right-click a step number > Crop to this part** takes away everything outside the two markers. It warns you first, and UNDO
  brings it back.
- **MACRO lanes** can be renamed: double-click the name. Names you gave to other lanes before stay.
- MACRO lanes can use 39 CC numbers instead of 20, all of them free in the MIDI standard.
- **LEARN** in the header of a MACRO lane: click it while your synth waits for MIDI Learn. PNORDE wiggles only that CC.

## Ratchets

- Rest the mouse on a step of a RATCHET lane and click the **cog**. This step then gets hits, split, loudness, speed, pitch,
  length and place of its own. Click a hit in the picture to silence it. The window stays until you click somewhere else.
- **UNLOCK**: up to 128 hits in one step. For this step in its window, for all of them in the menu of the lane.
- GLITCH ME ONE, COPY TO ALL ROLLS, LIKE THE LANE AGAIN.
- The number above the mouse grows with its text now.

## Rhythms

- **FIT TO GENRE**, on in a new song. In RHYTHM the genre brings its own hits, swing, note lengths, ghost notes and rolls.
  Pick another STYLE and it goes off.
- In COMPOSITION, page 4, it plays the melody the way the genre does: short, long and ringing notes in GATE LENGTH, and
  soft ghost notes. A bass line gets the idea that suits the genre.
- Genres that roll fill a RATCHET lane, if you added one. Rolls you made yourself are never written over.
- **FCK MY SH*T UP** in RHYTHM: machine gun rolls, stuck loops, octave leaps and wild modulation. Only ticked lanes change.
  Press it again for another mess, RESET tidies up, UNDO brings everything back.
- A new style: DIGITAL HARDCORE.

## COMPOSITION

- **FOLLOW** on page 4 shows which chords the line is made for, by name: THIS WINDOW or MY CHORD LANE. It takes the place of
  OVER MY CHORD LANE. With MY CHORD LANE your chords keep playing after APPLY.
- APPLY asks a simpler question before it replaces your SEQUENCE: REPLACE, KEEP SEQUENCE (ONLY CHANGE CHORDS) or CANCEL.

## Fixed

- Choosing something in the menu of a RATCHET lane jumped back to the top of the lanes.
- The text field of a lane name lay over the name.

## Older songs

- They play exactly as before; only the chord cells look different. What is new is saved only when you use it.
- A song made with this version opens in an older PNORDE, but that one does not know the beginning marker, the settings of
  single RATCHET steps or more than 16 hits, and it turns the new CC numbers into CC 20.
