# PNORDE v0.9.6 DRAG (candidate)

v0.9.6 lets you build progressions in COMPOSITION by dragging chords instead
of typing them, and drag the result out to your DAW as MIDI. It also adds:

- more progressions for every genre;
- playing rules for each genre's instruments;
- velocity lollipops in the STRUM EDITOR;
- security fixes for MY PATTERNS.

The v0.9.5 notes are in `RELEASE_NOTES_v0.9.5.md`.

## YOUR CHORDS: slots you drag into

- The right column now has **16 chord slots**: 8 bars, each split into two
  halves. The text box stays below them, and the two stay in sync.
- Ways to fill the slots:
  - **KEY CHORDS palette** (under the preview): the scale's 7 chords
    (coloured tonic / predominant / dominant) and 6 common borrowed or
    secondary chords: V7, II7, III7, iv, bVI, bVII (in minor: V7, V, IV,
    bII, I7, vii°7). Drag one into a slot, or click it to put it in the
    next free slot.
  - **Preview chords**: drag any chord from the preview grid into a slot.
    A click still toggles 8VA.
  - **A .mid file** from Explorer: drop it on the panel. PNORDE reads the
    notes in each half bar and names them, bass first, so slash chords keep
    their bass. Short passing notes are ignored.
  - **FROM LANE**, as before.
- To edit the slots:
  - drag a slot onto another to swap them;
  - drag a slot out of the grid to remove it;
  - right-click a slot to change its chord type (major … m7b5 … aug), add
    or remove a 9 or 13, hold the previous chord, copy it to the next slot,
    or clear.

## DRAG MIDI out

- **DRAG CHORDS** and **DRAG MELODY** (bottom right) drag the composition
  into your DAW as a MIDI clip. Clicking one saves the .mid instead, to
  `Documents\PNORDE\MIDI`, and shows it in Explorer.
- The chord clip is rendered by PNORDE's own STRUM engine, with the same:
  - pattern and note value;
  - swing, GROOVE and HUMAN drift;
  - voice balance and VELOCITY lane.

  So the clip sounds the way PNORDE plays it, and the same settings always
  give the same file.
- The file is a Standard MIDI File (format 0, 480 ticks per beat) and
  carries the session tempo and 4/4.
- EDO melodies are rounded to the nearest semitone, because a MIDI clip
  has no microtones.

## More progressions, and each genre's players

- Every genre has **8 more progressions**, so 284 in total. Each name starts
  with the song section it suits: VERSE, CHORUS, BRIDGE, TURN, LOOP, DROP,
  BUILD, BREAKDOWN, THEME, MONTUNO, CADENCE, OUTRO…
  - Examples: rhythm-changes A and bridge (Jazz), royal road and canon bass
    walk (J-Pop), phrygian chug (Metal), II7 – bII7 walk (Bossa), por medio
    (Flamenco), 1-1-4-#4dim (Gospel).
  - The classics keep their place in the HARMONY list, so saved choices
    still point at the same progression.
- **Each genre's players** now have their own register, note count and way
  of playing. The rule shows next to the genre description. Examples:
  - Metal guitar: low power chords, 3 notes.
  - Funk guitar: 9th / 13th chops high on the neck, 4 strings.
  - Jazz keys: rootless left hand, A2–A5.
  - Gospel keys: full two-hand voicings, up to 7 notes.
  - Classical / Orchestral strings: SATB, 4 parts.
  - Highlife guitar: high interlocking triads.
- If a voicing has too many notes for the player, PNORDE drops a doubled
  note first, then the 5th. The bass and the top voice always stay.

## STRUM EDITOR: velocity lollipops

- Notes that start together no longer draw one bar on top of another. Each
  note gets its own stem and circle, fanned out from the low voice on the
  left, as in Ableton's velocity lane.
- To change velocity:
  - drag a single note's circle;
  - drag between circles to set the whole column;
  - **Ctrl-drag a note in the roll** up or down (Shift = finer steps). The
    selected note is highlighted and shows its value.

## Security and reliability

- **MY PATTERNS loading is hardened.** A damaged or hand-edited
  `MyPatterns.txt`, or a shared project, can no longer put NaN, infinity or
  out-of-range numbers into the strum timing.
  - Slot numbers must be plain digits 0–15.
  - Names lose control characters.
  - At most 256 lines are read.
- **Two projects in one Ableton session keep their own MY PATTERNS.** When a
  project's pattern would replace a different pattern that another open
  PNORDE uses in that slot, it moves to a free slot, and that project's STRUM
  steps follow it. Loading the same project twice reuses its slot.
- Dropped .mid files are read defensively:
  - at most 4 MB;
  - SMPTE timing is refused;
  - a fuzz test with 3000 garbage files is part of the test suite. It found
    one real crash (data bytes ≥ 128), which is fixed.

## Unchanged

- No new host parameters, and the saved-project format is unchanged.
- The VST3 identity is unchanged.

## Tests

- `PnordeV0906DragTests` covers:
  - every extra progression parses and has a section tag;
  - all 22 genres × 4 players × every progression generate correctly: no
    chord over the player's note count, every note inside the player's
    range, average 2.2 semitones from the player's centre;
  - MY PATTERNS clamping;
  - DRAG MIDI: notes belong to their chord, they are deterministic, and
    HUMAN varies the velocities;
  - the .mid writer → reader round trip, running status, the fuzz test, and
    melody export.
- `PnordeStrumMidiTests` covers hostile MY PATTERNS text and two projects
  sharing one session.

Install it with:
`scripts\Install-Local.ps1 -BuildFolder build-v096 -AllowExperimentalInstall`
in an Administrator PowerShell, with Ableton closed.
