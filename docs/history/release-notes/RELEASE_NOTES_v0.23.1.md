# PNORDE v0.23.1 NOTE LENGTH (release candidate)

## RHYTHM

- **NOTE LENGTH**: a new slider for notes that are too choppy, or too long. The middle is how the style plays them. To the right
  they get longer, to the left shorter, each one a little differently, like a player. Ghost notes stay small, accents get
  the most room, and a note that leads into an accent keeps a small gap before it.
- It switches the GATE LENGTH lane on, and gives that lane the same length as SEQ, so every note gets its own value.
- **Move notes**: drag a note in the picture to another step. It always lands on the grid, and takes its pitch, loudness and
  length along. Drop it on another note and the two change places. Right-click puts everything back. A click still keeps a
  step on or off.

## COMPOSITION

- **VOICES**: when you drag a note out of its chord, the name and the number on the timeline follow while you drag. C with its
  E moved up to F is Csus4. Drag it back and it is C again. APPLY writes the new chord.

## ACCESSIBILITY (new, in the menu of the gear)

- **COLOUR BY LETTER**: every line, space and note of the sheet music gets the colour of its letter, with the letters in front
  of the staff. The dots, keys and strings of COMPOSITION use the same colours.
- **COLOUR-BLIND FRIENDLY**: eight colours that stay apart for every common kind of colour blindness, in every theme.
- **STRONG CONTRAST**, **BIGGER TEXT**, and **CALM**: nothing flashes or pulses, and HPPD stands still.
- All of it is off at first. It belongs to this computer, not to a song, and never changes the music.

## Good to know

- **The CC MACRO lanes of a new PNORDE start at CC 102** (102 to 109) instead of 20. Some synths already use 20 to 31 for knobs
  of their own, and Ableton can crash while loading a set with such a clip. Your songs keep the numbers they were saved with.
  Only RESET of a program or a starter song gives the new ones. If you use a CC mapper, give it the same numbers. A PNORDE from before v0.23.0 sends CC 20 instead of these.
- Choosing another CC number is an UNDO step now.
- After a change of theme the text in the menus keeps its readable colour (before: only after changing the window's size).
- Songs of older versions open as they were. Older versions open songs of this one, too.
- Not in it yet: using all of PNORDE with the keyboard only, and names for screen readers.

