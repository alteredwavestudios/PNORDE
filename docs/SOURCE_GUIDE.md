# PNORDE source code, explained

For everybody who wants to change something, also without much C++. Written for v1.0 beta.

- [The big picture](#the-big-picture)
- [Where is ...?](#where-is-) - from what you see to the file that does it
- [How do I ...?](#how-do-i-) - recipes for the most common changes
- [Rules that keep old songs working](#rules-that-keep-old-songs-working)
- [Safety](#safety)
- [What happens to one note](#what-happens-to-one-note)
- [How COMPOSITION works](#how-composition-works)
- [Every file in one line](#every-file-in-one-line)
- [Tests and tools](#tests-and-tools)
- [A small C++ dictionary](#a-small-c-dictionary)

Every source file also starts with its own explanation: what it does, who uses it, how to change it.

## The big picture

```text
   YOU                            THE DAW (Ableton, ...)
    |  mouse, keyboard                 |  "give me the next few milliseconds"
    v                                  v
PluginEditor  ---- writes values --->  PluginProcessor  ---- MIDI ---->  synth
(the window)  <--- shows values -----  (the engine)
    |                                  |
    +------------ Pnorde*.h -----------+
      small files with one job each: scales, swing, rhythms, harmony, pictures ...
```

1. **`PluginProcessor`** is the engine. It holds everything a song contains and makes the MIDI. It runs without the window.
2. **`PluginEditor`** is the window. Close it and the music goes on.
3. **`Pnorde*.h`** are helpers. Most of them know nothing about JUCE or the DAW, so a tiny test program can check them in a second.
4. **`Pnorde*.inl`** are big windows cut out of `PluginEditor.cpp`, which includes them.

**Two threads.** The *audio thread* calls `processBlock()` and must never wait. The *message thread* does everything else (window, files, generators).
They share values only through `std::atomic`. If a file says "never used from the audio callback", it may take its time.

## Where is ...?

| You see | Look in |
|---|---|
| A lane, a cell, the header, the footer | `PluginEditor.cpp`; sizes in `PnordeLayoutGeometry.h`, `PnordeFooterGeometry.h` |
| COMPOSITION window: frame, key, genre, the strip of chords, MORE TOOLS | `PnordeComposerPanel.inl` |
| ... page 1 CHORDS (table, WHERE NEXT?, GENERATE, ENDING) | `PnordeComposerChords.inl` |
| ... ... CHANGE: one chord alone, its length, THE OTHERS, where a new chord goes | `PnordeComposerChange.inl`; the time a chord gives or takes: `moveBorder()` in `PnordeProgression.h` |
| ... UNDO and REDO | `noticeChange()` and `keepForUndo()` in `PnordeComposerPanel.inl`; in RHYTHM: `goBack()` and `goForward()` in `PnordeRhythmPanel.inl` |
| ... ... its YOUR CHORDS tab: the exact shapes of your song | `PnordeComposerYours.inl` |
| ... ... its MY KEY tab | `PnordeComposerMyKey.inl` |
| ... page 2 VOICES, WHOLE SONG (dots, ropes, list of ways, tab) | `PnordeComposerVoices.inl` |
| ... ... THIS CHORD, WHAT IS THIS? | `PnordeComposerShapes.inl` |
| ... page 3 STRUM: the row of cards, SHOW (strokes, tab, shapes), scrolling, padlocks | `PnordeComposerCards.inl` |
| ... ... the switch STRUM PATTERNS, NEW PERFORMANCE and its takes, TIMING, THE PLAYER, THE SOUND, choosing a strum | `PnordeComposerStrum.inl` |
| ... ... the list of strums (click a card): cards, stars, filters, hearts | `PnordeRhythmPicker.inl` |
| ... ... ... TIME: which time signatures the list shows, strums across the bars, PUT THE SONG IN 7/8 | `inTime()`, `runsAcross()` and `songIn` in `PnordeRhythmPicker.inl`; which bars a strum fits: `timesOf()` in `PnordeFlow.h`; how its picture counts: `countIn()` in `PnordeStrumEdit.h`; the bar a strum has when it is heard alone or practised in LEARN: `barAlone()` in `PnordeFlow.h` |
| ... WHOLE SONG: move everything, on every page | `PnordeComposerShift.inl`; PNORDE goes along: `shiftBand()` in `PluginEditor.cpp` |
| ... ... which strum is good for what: tags and stars | `PnordeStrumGuide.h`; `stars()` in `PnordeFlow.h` |
| ... ... what NEW PERFORMANCE chooses | `perform()` in `PnordeFlow.h` |
| ... page 4 MELODY / BASS LINE (the picture, colours, ideas) | `PnordeComposerMelody.inl`; the maths in `PnordeMelody.h` and `PnordeBassLines.h` |
| ... FOLLOW: this window or MY CHORD LANE | `follow()` in `PnordeComposerMelody.inl`; the chords of the lane: `chordsInLane()` in `PluginEditor.cpp` |
| ... FIT TO GENRE | `PnordeGenreFit.h`, one line per genre |
| ... REPLACE or KEEP SEQUENCE? the question before your own notes are replaced | `PnordeAskBox.h`; `askAboutLine()` in `PnordeComposerPanel.inl` |
| ... page 5 LEARN: YOUR SONG, what your own chords do | `PnordeComposerMySong.inl` |
| ... ... YOUR STRUM, the moving hand | `PnordeComposerMyStrum.inl` |
| ... ... PRACTICE: how many rounds, how fast | `PnordePractice.h`; the button, the count, STEADY SPEED and KEEP KEYS STILL: `PnordeComposerPractice.inl` |
| ... ... PRACTICE: the whole song, or one change, chord by chord | `PnordeComposerPracticeSong.inl`; cutting a piece out of the song: `cut()` in `PnordePractice.h` |
| ... ... YOUR LINE: neck, keys, TAB, notes | `PnordeComposerLine.inl` |
| ... ... which string, which fret, which finger | `PnordeFingering.h` |
| ... ... what SEQ + PITCH really play, for this lesson | `PnordeLaneLine.h` |
| ... ... the other topics (lessons, chord cards) | `PnordeComposerLearn.inl` |
| ... GENERATE: BY MOOD, LIKE REAL SONGS | `PnordeSongBook.h` |
| ... what a chord shape is called, shapes every guitarist learns | `PnordeShapeBook.h` |
| ... PLAY, HEAR, the small arrows on the chords | `PnordeComposerPlay.inl` |
| ... which picture gets big / the big picture itself | `PnordeComposerZoom.inl` / `PnordeChordZoom.inl` |
| ... what GUIDE says | `PnordeComposerGuide.inl` |
| SHOW ME AROUND (main window) | `showGuide()` in `PluginEditor.cpp` |
| How a guide looks and moves | `PnordeGuide.inl` |
| A message over the whole window: a song, a preset or a program cannot be read | words: `PluginEditor.cpp` under MESSAGES; look: `PnordeNotice.inl` |
| What happens to a song PNORDE cannot read | `PnordeSongRescue.h`; `setStateInformation()` in `PluginProcessor.cpp` |
| What the lessons, cadences and loops say | `PnordeTheory.h`, `lessons()` |
| Which chord is grey, HOME / AWAY / TENSION | `PnordeTheory.h`, `inKey()` and `roleOf()` |
| Smooth or jumping voicings | `PnordeVoiceLeading.h` |
| The arrows on a chord: what they do to it | `PnordeChordArrows.h` |
| ... the strip with the arrows | `PnordeChordStrip.inl` |
| ... in the CHORD lane / in COMPOSITION | `PnordeLaneArrows.inl` / `moveChord()` in `PnordeComposerPanel.inl` |
| Direction of a lane, REVERSE | `PnordePlayback.h`, `PnordeGlobalReverse.h`; CHORD and STRUM: `chordStepAtBeat` in `PluginProcessor.cpp` |
| A strum read backwards | `backwards` in `PnordeStrum.h` |
| Genres | `PnordeGenreBook.h` (v0.12.0), `PnordeBand.h` (older ones) |
| Strums, picking, piano patterns | `PnordeStrum.h` |
| How long short strokes sound (LENGTH in COMPOSITION, NOTE LENGTH in the menu of the STRUM lane) | `PnordeStrum.h` under NOTE LENGTH |
| RHYTHM window | `PnordeRhythmPanel.inl`; the maths in `PnordeRhythm.h` |
| ... PITCH PLAYS A: MELODY or BASS LINE | `PnordeRhythmNotes.inl`; the maths in `PnordeRhythmLine.h` |
| ... FIT TO GENRE, FCK MY SH*T UP | `PnordeRhythmPanel.inl` under those names; the maths in `PnordeGenreFit.h` and `PnordeMess.h` |
| ... the little wave: a shape for one lane | `PnordeRhythmShapes.inl`; the maths in `PnordeLaneShape.h` |
| ... NOTE LENGTH: longer and shorter notes, ghosts stay small | `balance()` in `PnordeRhythm.h` |
| ... notes moved by hand | `carryNote()` in `PnordeRhythmPanel.inl`; `moveNotes()` in `PnordeRhythm.h` |
| The name of a chord after you moved one of its notes | `reread()` in `PnordeChordArrows.h`; `renotes()` in `PnordeComposerVoices.inl` |
| ACCESSIBILITY: colours, contrast, big text, calm | `PnordeAccess.h`; the window is `PnordeAccessPanel.inl`; themes: `adapted()` in `PluginEditor.cpp` |
| Colours of the chords, the rainbow | `PnordeChordColour.h`; painted by `paintChordNotes()` in `PluginEditor.cpp` |
| Beginning marker, Crop to this part | `PnordeLaneMarkers.inl`; what is played: `laneBegins` in `PluginProcessor.cpp` |
| LEARN in a MACRO lane, the list of CC numbers | `PnordeLearn.h`, `PnordeSafeCC.h` |
| PNORDE MIDI CABLE: macros to knobs of the DAW, and notes, bends, aftertouch, controllers | `PnordeCable.h`; its MIDI port on Windows: `midicable/PnordeMidiCable.cpp`, on Linux and Mac: `PnordeCableUnix.h`; the port is there before anything uses it: `keepCableReady()`; its channel beside MIDI OUT: `cableChannelMenu()`, `placeCableChannel()`; what a new PNORDE starts with: `applyUserPreferencesToNewInstance()` and PREFERENCES (`PnordePreferencesPanel`); the switch in the settings (off at first): `isOn()`, `setCableSwitch()`; the ticks: `Passes`, `cableSettingsMenu()`; the button of a lane and the help: `showCables()`, `cableMenu()`, `explainCable()` in `PluginEditor.cpp` |
| Right-click on a step: CHANCE, PLAYS EVERY 2nd ... time, TIMING (early or late) | the window and the small signs in the steps: `PnordeCellWindow.inl`; the numbers: `PnordeRounds.h`, `PnordeNudge.h` |
| ... every step of SEQ sits out: the pale steps, the plate, the warnings | `Whole` in `PnordeRounds.h`; `seqTogether()` in `PluginProcessor.cpp` |
| The M of a lane | the box and the veil: `PnordeMuteButtons.inl`; what a muted lane does: look for `isLaneMuted` in `PluginProcessor.cpp` |
| MUTATE lane | what changes, and how much: `PnordeMutate.h`; the lane, its buttons and the bright frames in the other lanes: `PnordeMutateLane.inl`; when it changes something while the music plays: `advanceMutation()`, and how it ends safely: `endMutation()`, both in `PluginProcessor.cpp` |
| When PNORDE plays: WITH DAW, HOLD A KEY | `PnordeTransport.h`, `transportNow()` in `PluginProcessor.cpp`; the buttons: `PnordeFooter.inl` |
| Chords that go along with KEY and SCALE, MATCH KEY | `PnordeChordFollow.h`; the names in the lane, MATCH KEY and RESTORE: `PnordeChordHeader.inl` |
| KEYS and its window | `PnordeKeysPanel.inl`; MOVE, the sequence follows the key you press: `PnordeKeysMove.h` |
| NUMERALS: ii7 instead of Dm7 | `PnordeNumerals.h`; used in `chordLabelForStep()` in `PluginEditor.cpp`, and in `nameOf()` in `PnordeComposerPanel.inl` |
| The cog of a RATCHET step and its window | `PnordeRatchetCell.inl`; what a step can wish for: `Own` in `PnordeRatchet.h` |
| The wild rolls after DIGITAL HARDCORE | the rolls: `PnordeWildRolls.h`; the question and when it comes: `askForWild()` in `PnordeRhythmPanel.inl` |
| Two players on the same key (a bass line and a chord) | `PnordeSharedKeys.h`, used in `emit` in `PluginProcessor.cpp` |
| RATCHET lane | how a step is split: `PnordeRatchet.h`; played in `processBlock` of `PluginProcessor.cpp`; drawn by `paintRatchetHits()`, its menu in `showLaneDirectionMenu()` |
| what is written in and above the cells | `paintCellWords()` in `PluginEditor.cpp`: in the lane, or above the dimmer when DARKNESS is used; how bright a bar is above the dimmer: `fillLight()` in `PnordeLights.h` |
| ... EUCLIDEAN tab (rings) | `PnordeRhythmRings.inl`; the maths in `PnordeEuclidLanes.h` |
| ... BASS tab (only in songs with a BASS lane from v0.17.0 - v0.20.0) | `PnordeBassPanel.inl`; the ideas in `PnordeBassLines.h` |
| The BASS lane of older songs, and MOVE IT INTO SEQ + PITCH | `PnordeBassStrip.inl` |
| Which note the bass plays, and when | `PnordeBass.h` |
| How far a saved value may go | `PnordeLimits.h` |
| Guitar, ukulele, banjo, oud and piano pictures | `PnordeChordDiagram.h` finds the grip, `PnordeDiagramView.h` draws it |
| Tunings and capo | `PnordeStringTunings.h` |
| Left-handed pictures | the switch: `PnordeHandedness.h`; mirrored in `PnordeDiagramView.h`, `PnordeComposerLearn.inl` and `PnordeComposerMyStrum.inl` |
| Sheet music | drawing and switch: `PnordeSheetMusic.h`; used in `PnordeDiagramView.h`; the SHEET view of the STRUM page: `PnordeComposerCards.inl` |
| The volume of the chords | the arithmetic: `PnordeChordVolume.h`; the slider: `PnordeChordFader.h`; used where the notes leave: `bandEmit` in `PluginProcessor.cpp`, and `performChords()` in `PnordeMidiExport.h` for PLAY |
| Which instrument a chord of the CHORD lane is drawn on | `laneInstrument()` in `PnordeLaneArrows.inl` |
| Swing, groove, human feel | `PnordeSwing.h`, `PnordeGroove.h`, `PnordeFeel.h` |
| EXPRESS and OUTPUT windows | `PnordeExpressPanel.inl` |
| What EXPRESS, MPE and slides between chords do to the notes | `PnordeTuningOutput.h` |
| Hearing something while the DAW stands still | `PnordeHearLoop.h` |
| STOP: RESET in the footer (back to step 1 when the DAW stops) | `setResetOnStop()` in `PluginProcessor.h` |
| Telling the DAW "this song is not saved yet" | `PnordeUnsaved.h`; `lookForChanges()` in `PluginEditor.cpp` |
| INTERFACE SIZE | `PnordeInterfaceSize.h`; `applyInterfaceSize()` in `PluginEditor.cpp` |
| The starter songs in LOAD PRESET | `PnordeStarterSongs.h` (a list, easy to add to); opening one: `PnordeStarterSongs.inl` |
| The program without a DAW | `PnordeStandaloneApp.cpp` (window, SETUP), `PnordeStandalone.h` (what is different from the plug-in) |
| Windows, Mac or Linux | `#if JUCE_MAC` / `#if JUCE_LINUX` / `#if defined(_WIN32)`; the name of the key for shortcuts is `PNORDE_CTRL` in `PnordeStyle.h`; the Mac formats are in `CMakeLists.txt` |
| The double-click installer | `tools/installer/`: words in `PnordeSetup.cpp`, files in `PnordeInstallCore.h`; made by `scripts/Make-Installer.ps1` |
| Drag MIDI into the DAW | `PnordeMidiExport.h` (COMPOSITION), `PnordeSequenceRender.h` (all lanes) |
| HPPD visuals | `PnordeHppdModel.h` (numbers), `PnordeVibes.h` (drawing), `PnordeHppdPanel.h` (window) |
| Is HPPD unlocked on this computer? | `PnordeSecrets.h`; the switch in SETTINGS calls `switchHppdMode()` in `PluginEditor.cpp` |
| Colour themes | `themes[]` at the top of `PluginEditor.cpp`; the button in the footer: `themeSelect`; the theme of a new PNORDE: `defaultTheme` in the preferences |
| Everything that glides, slides or fades | how long and along which curve: `PnordeMotion.h`; who moves when: `PnordeMovement.inl` |
| ... the four corner brackets under the mouse | `PnordeCursor` in `PnordeMotion.h`; what they go around: `thingUnderMouse()` in `PnordeMovement.inl`, `spotUnder()` in the windows |
| The page kept as pictures while music plays or a window glides (on a Mac and on Linux always) | `PnordeLayers.h`; what belongs to which layer: `paintLayer()` in `PnordeMovement.inl`; when: `layersHelp()` there |
| ... on a Mac and on Linux, where the processor has to paint | how the pictures are put together: `PnordeOnePass.h`; how cells, frames, plates and the background are painted: `PnordeQuickPainter.h`; the letters: `PnordeLetters.h`; the threads that help: `PnordeHelpers.h`; how a finished piece gets to the screen of a Mac: `PnordeTile.h` |
| Graphics quality: AUTO, HIGH, NORMAL, LOW, TOASTER | what each of them does, and how AUTO decides: `PnordeGraphics.h`; the menu, and where AUTO is asked: `setGraphics()`, `readGraphics()` and `animationTick()` in `PluginEditor.cpp` |
| ... the old colours, dots and pixels of TOASTER | `PnordeToaster.h`; which colours: `oldColour()` in `PnordeGraphics.h` |
| CRT screen: lines, colour dots, dark edges, glow | `PnordeCrt.h` (strengths at the top); switched by `setCrt()` in `PluginEditor.cpp` |
| The note "In Ableton Live, use the VST3" for the AU | `tellAboutBridge()` in `PluginEditor.cpp` |
| Buttons, menus, sliders: their look | `PnordeThemeLookAndFeel` near the end of `PluginEditor.cpp`, `PnordeStyle.h` |
| The `?` page | `PnordeHelpPanel.inl` |

## How do I ...?

### ... add a genre
1. Copy a page in `PnordeGenreBook.h`, put it at the end, change what is different, raise `count`.
2. Add its name at the end of `enum Genre` in `PnordeBand.h` (before `genreCount`).
3. Run `PnordeV0902BandTests` and `PnordeV0908FlowTests`. They try every progression with every player and tell you which name is misspelled.

### ... add a chord progression
To a mood: one line in `lines()` of `PnordeSongBook.h` (mood, name, scale, chords). `PnordeV1500TheoryTests` tells you when it cannot be read or stands there twice.
For the older genres: one line in `extras()` of `PnordeBand.h`. For the newer ones: a free place (`none`) in `progressions` or `more` on the genre's page; when all are taken, make `more` longer in `struct Page`.
Chords are Roman numerals, so one line works in every key:

| Write | Means |
|---|---|
| `I IV V` | major chords on steps 1, 4, 5 |
| `ii vi` | minor chords |
| `bVII` | the root one half step lower |
| `V7 Imaj7 ii7 iih7 viio7` | sevenths (`h7` = m7b5, `o7` = dim7) |
| `V7(b9) ii7(9)` | with tensions |
| `I/III` | another note in the bass |
| `-` | hold the chord |

### ... add a rhythm (strum, picking, piano pattern)
`PnordeStrum.h`, at the END of `library()`; raise `librarySize`. The letters (`D` = down, `U` = up, `B` = bass ...) are explained at the top of that file. Then give it one line in `PnordeStrumGuide.h`: what it is good for (M, V, F = STEADY, CHANGE, ENDING on the screen) and which moods it has. The stars on the cards, the filters and NEW PERFORMANCE follow from that. To make it the favourite of a genre, name it in `PnordeFlow.h`, too. Some letters are short by themselves (`S`, `c`, `X`, `M`); in `A:90:45` the last number is the length of the stroke, 45 hundredths of a slot. New songs play very short strokes a little longer, see NOTE LENGTH in the same file. To hear a rhythm exactly as it is written, set LENGTH to 0.

### ... add a lesson, a cadence or a loop
One line in `lessons()` of `PnordeTheory.h`: topic, name, what musicians call it, one short sentence, 1 = major or 2 = minor, the chords. A line with topic `endings` appears in LEARN **and** in the ENDING menu, one with `loops` in LEARN **and** in GENERATE.

### ... add a kind of chord to the table
One line in `kinds()` of `PnordeTheory.h`.

### ... add a guitar shape
One line in `forms()` of `PnordeShapeBook.h`: the letter it is named after, the kind of chord, the frets. The test checks that the frets really are that chord.

### ... change what the melody likes
The prices in `leap()`, `alone()` and `price()` of `PnordeMelody.h`. A new shape of the line: a name in `shapeName()` and a line in `height()`. A new colour or way to move: `Colour`, `Moves` and their prices, at the END only (songs save the number). Where the rules come from: [MELODY_RESEARCH_v0.15.0.md](MELODY_RESEARCH_v0.15.0.md), [LINE_RESEARCH_v0.21.0.md](LINE_RESEARCH_v0.21.0.md).

### ... decide what MORE TOOLS hides
`onlyMore({ ... })` at the end of a page's `make...Page()`. What stands there must also have a line in `hiddenSettings()`, so the button gets its star when something hidden is in use.

### ... add a way of voice leading
One line in `tastes()` of `PnordeVoiceLeading.h`. Each number is a price: high = avoid, negative = please do.

### ... add a guitar tuning
One line in `tunings()` of `PnordeStringTunings.h`. Tabs, grips and voice leading follow.

### ... add a rhythm style or a Euclidean ring
`styles()` at the end of the table in `PnordeRhythm.h` (where it rolls and how controllers move are the last three values); a new shape for lanes: `Kind`, `usual()` and `valueAt()` in `PnordeLaneShape.h`; `famous()` in `PnordeEuclidLanes.h`.

### ... change how a genre plays its notes
Its line in `table()` of `PnordeGenreFit.h`: the style of RHYTHM, three note lengths, ghost notes, rolls.

### ... add an idea for the bass
One entry at the END of `ideas()` in `PnordeBassLines.h`: a name, one sentence, and a few bars written with letters (the list is at the top of the file). Then name it in `fitsFor()` for the genres it suits. Its card appears by itself. `PnordeV1700BassTests` reads every letter and plays every line over many chords.

### ... add a setting that is saved with the song
1. The variable in `PluginProcessor.h`, with the value an OLD song should have.
2. A getter and a setter.
3. One line where songs are saved: `captureCurrentProgram()` when every Quick Program has its own value, `writeSong()` when there is one for the whole song. And one where they are opened: `loadValidatedTree()` (check the range, and do it above the line with `onlyLook`!).
   Should songs that do not use it stay exactly as they are? Then save it with `onlyWhenUsed(name, is it used?, value)`, never with an `if` around `setProperty`. Otherwise the old value comes back when somebody sets it to normal again.
4. A control in the window that calls the setter inside `beginEdit()` ... `finishEdit()`. UNDO then works by itself.
5. One line in `rules()` of `PnordeLimits.h`: its lowest, highest and normal value. `PnordeV1700SafetyTests` names the setting when you forget it.
6. The setter in `scramble()` of `tests/test_juce_program_state.cpp`. That test saves songs with random settings and opens them again: it finds a setting that gets lost, and a song that is refused. A setting written with `onlyWhenUsed` also gets a line in the list of `backToNormal()`; the test tells you when it is missing.

### ... let the DAW automate something
A new line at the VERY END of `createParameterLayout()`. Never in the middle.

### ... move or resize something in the window
Find its `...Bounds()` function. Painting, mouse and tooltips all use it. In the COMPOSITION pages, controls are placed in `place...Page()`.

### ... change what GUIDE or SHOW ME AROUND says
One `put(where, title, text, something to try)` for every part: `guideStops()` in `PnordeComposerGuide.inl` for COMPOSITION, `showGuide()` in `PluginEditor.cpp` for the main window. The note finds its own place. In the main window a fifth value names a lane: the window scrolls there first. `PnordeV1300WindowTests --only f` checks that every part lies inside the window and every text fits.

### ... tell the person at the screen that something went wrong
One line where it goes wrong, in the window: `say("WHAT HAPPENED", "What that means. What to do now.");`. A file as the third value adds a button that shows it. The engine has no window: there, add a kind to `News` in `PluginProcessor.h`, call `tell()`, and give it words in `tellNews()` in `PluginEditor.cpp`. The window tells it as soon as it is open.

### ... add a movement to EXPRESS
A new card with a movement that exists: one line at the END of `pnordeMovements()` in `PnordeExpressPanel.inl`. A new kind of movement: see the top of `PnordeTuningOutput.h`.

### ... give something a big picture under the mouse
Give the place a `Spot` kind and add it to `zoomCard()` and `zoomArea()` in `PnordeComposerZoom.inl`.

### ... make the movement faster, slower or different
All times are at the top of `PnordeMotion` in `PnordeMotion.h`, in thousandths of a second (`windowOpens`, `pageTurns` ...). The curves are in `PnordeCurve`: four numbers, like the curve editor of an animation program. Nothing may wait for a movement: change the value first, then let the picture follow. Everything must stand still when `movementAllowed()` says no (CALM, animations off).

### ... add a colour theme
One entry at the end of `themes[]` in `PluginEditor.cpp` (`themeCount` counts by itself). The 16 themes fill three host parameters completely, so a 17th also needs a new parameter at the end of `createParameterLayout()`, and `setThemeIndex()` / `getThemeIndex()` have to know it. Changing the colours of an existing theme needs nothing else.

## Rules that keep old songs working

1. **Lists only grow at the end.** Songs store numbers, not names: scales, genres, players, rhythms, styles, tunings, lanes.
2. **Host parameters only grow at the end**, and a range never changes.
3. **Every loaded value is checked.** A song can come from anywhere. What cannot be read is kept and goes back into the song; it is never thrown away (`PnordeSongRescue.h`).
4. **A missing value means "old song"**, so give it the old behaviour.
5. **Nothing waits on the audio thread**: no files, no locks, no new memory, no text.

## Safety

A song file, a preset, a MIDI file or a settings file can be damaged, or made by somebody who means harm. So:

1. **One list of limits.** `PnordeLimits.h` names every saved value with its lowest, highest and normal value, and with `room`: how far `highest` can be raised later without rebuilding anything. The setters, the loader and the test all read this one list.
2. **One gate.** Every loaded song goes through `PnordeSongGate::tidy()` before anything is taken over. A number that is too big becomes the biggest one allowed, a text that is no number becomes the normal value. A song that is all right is not touched.
3. **A song that is broken as a whole is refused and kept**, never thrown away (`PnordeSongRescue.h`).
4. **Files have a largest size** before they are read: songs and programs in `PnordeStateLimits.h`, presets in `PnordePresetFormat.h`, MIDI in `PnordeMidiExport.h`.
5. **Lists check their own borders** while PNORDE runs (`PNORDE_HARDENED` in `CMakeLists.txt`). A mistake would stop the program instead of writing into other memory.
6. **No internet.** `PnordeNoInternet.cpp` gives JUCE's network code a dead end. `Build-And-Test.ps1` stops with NETWORK LIBRARY FOUND when a network library comes back. (The one exception is a separate file: Microsoft's `Windows.Devices.Midi2.dll`, loaded only for the PNORDE MIDI CABLE. See THIRD_PARTY_NOTICES.md.)

`-DPNORDE_ASAN=ON` makes a slow build that finds every access outside a list. Run `PnordeV1700SafetyTests` with it after bigger changes, in a build folder of its own, and never give that build to anybody. What was checked for v0.17.0: [audit/SECURITY_v0.17.0.md](audit/SECURITY_v0.17.0.md).

## What happens to one note

```text
DAW: tempo + position
      v
processBlock()                     audio thread, many times per second
      v
which step is every lane on?       PnordeRetainedTransport, PnordeSwing, PnordePlayback, PnordeRotation
      v
does it play?                      SEQ, PnordeProbability
      v
PITCH or CHORD?                    PnordePitchPriority
      v
which note exactly?                PnordeRelativePitch, PnordeChordTransform
      v
when does each string sound?       PnordeStrum::Performer, PnordeGroove, PnordeFeel
      v
how is it sent?                    PnordeTuningOutput (standard, MPE, tuned keys)
      v
MidiBuffer, at the exact sample    -> synth
```

**Quick Programs** are too big to load on the audio thread. It leaves a small note (`PnordeProgramRequests.h`); a timer finds it 120 times a second and does the work.

## How COMPOSITION works

```text
the strip: PnordeProgression::Progression           your chords, lengths, ropes, own notes
      v   forGenerator()
PnordeBand::generate()                              rhythm and voicings for this genre and player;
      v                                             the melody: PnordeMelody::make() over those chords
      v
PnordeVoiceLeading::variations()                    ten ways through the chords, smooth ... wild
      v   the one you choose
PLAY  -> PnordeHearLoop                             a tape the engine plays, with or without the DAW
APPLY -> showBandPanel() in PluginEditor.cpp        writes CHORD, STRUM and melody lanes
DRAG  -> PnordeMidiExport                           writes a MIDI file
```

PLAY and DRAG go through the chord steps exactly as the song does: `performChords()` in `PnordeMidiExport.h` is a copy of what "CHORD PLAY: OWN CLOCK" does in `PluginProcessor.cpp`. Change one and you must change the other; `PnordeV1310StrumTests --only d` compares them note for note, for every genre.

**WHOLE SONG** moves every chord with the same rule as the small arrows on one chord (`PnordeChordArrows::move()`), so the shape of each chord stays. When the lanes of PNORDE still hold exactly what COMPOSITION wrote, `shiftBand()` writes the KEY, the chords, their slides and the changed notes of the melody, and nothing else. One note of your own in there, and it leaves the lanes alone.

A **rope** ties a voice of one chord to a voice of the next. When both notes differ, the engine starts the second chord with that voice on the old pitch and bends it to the new one. With OUT = MPE every note has its own bend. In the other modes one bend moves the whole channel, so only chords whose voices all move by the same amount glide; for other ropes the engine plays the notes on the way.

**The melody** works the same way. For every note there are about ten possible pitches, every pair of neighbours has a price, and the cheapest line wins. Then PNORDE turns the price of notes outside the chord until their share is what CHORD NOTES asks for. A song keeps the wishes and the dice (`tune...` in the memory), not the notes. Compositions without `tune` use the older melodies and stay as they were.

**Voice leading** gives every change a price: distance of each voice, movement of the hand, new fingers, a left hand that comes and goes. It then looks for the cheapest way through all chords *and back to the first*. A "taste" is another set of prices, that is all.

## Every file in one line

**Engine and clocks**

| File | Job |
|---|---|
| `PluginProcessor.cpp/.h` | the MIDI engine, saving, Quick Programs |
| `PnordeStandalone.h` | what is different without a DAW: tempo, where the notes go, which MIDI ports are virtual cables |
| `PnordeStandaloneApp.cpp` | the program itself: its window, SETUP, sound card, saving your work, `--self-test` |
| `PnordePlayback.h` | which cell comes next: forward, backward, ping-pong, random |
| `PnordeRetainedTransport.h`, `PnordeManualTempo.h` | beats, tempo, jumps in the song |
| `PnordeSwing.h`, `PnordeRotation.h`, `PnordeGlobalReverse.h` | swing, shifting, REVERSE (for the chords, too) |
| `PnordeProbability.h` | the dice behind CHANCE |
| `PnordeRounds.h`, `PnordeNudge.h` | a step that plays every Nth time; a step that comes early or late |
| `PnordeMutate.h` | the MUTATE lane: how other lanes change, and what never changes |
| `PnordeTransport.h` | when PNORDE plays: with the DAW, by itself, while a key is held |
| `PnordeBeatFinder.h` | works out the beat when the DAW does not tell it (LV2) |
| `PnordeChordFollow.h` | a chord in another KEY and SCALE |
| `PnordeKeysMove.h` | KEYS: MOVE, the sequence follows the key you press |
| `PnordeTempoGlide.h`, `PnordeAftertouchGlide.h` | how long glides take |
| `PnordeLane.h`, `PnordeSafeCC.h` | optional lanes and allowed controllers |
| `PnordeProgramLane.h`, `PnordeProgramRequests.h`, `PnordeProgramPolling.h` | changing programs in time |
| `PnordeSafeAutomation.h`, `PnordeStateLimits.h` | protection against broken values |
| `PnordeLimits.h`, `PnordeSongGate.h` | how far every saved value may go, and the gate that checks it |
| `PnordeNoInternet.cpp` | keeps JUCE's network code out of the plug-in |
| `PnordePresetFormat.h`, `PnordeProjectVersion.h` | .pnorde files, version numbers |
| `PnordeSongRescue.h` | keeps a song that cannot be read, until you decide |
| `PnordeUnsaved.h` | notices that a song was changed, for the DAW |
| `PnordeMidiBlackBox.h`, `PnordeDeveloperStats.h`, `PnordeShutdownTrace.h`, `PnordeUiCost.h` | finding problems |

**Notes, scales, tuning**

| File | Job |
|---|---|
| `PnordeScales.h`, `PnordeTunings.h` | the scales |
| `PnordeRelativePitch.h`, `PnordeScaleDegreeEdit.h` | from a PITCH cell to a note |
| `PnordeMicroOutput.h`, `PnordeTuningOutput.h` | sending notes between the keys, MPE, EXPRESS, slides |
| `PnordeLegacyTuning.h` | songs from before v0.10.0 |

**Chords**

| File | Job |
|---|---|
| `PnordeChordBuilder.h`, `PnordeChordExtensions.h`, `PnordeAdvancedVoicings.h` | from "Cmaj9, Drop 2" to notes |
| `PnordeChordBuilderState.h`, `PnordeChordMemory.h` | how a chord is stored |
| `PnordeChordNaming.h` | from notes to a name |
| `PnordeChordClock.h`, `PnordeChordTransform.h`, `PnordePitchPriority.h` | playing the CHORD lane |
| `PnordeGuitarShapes.h`, `PnordePiano.h`, `PnordeHands.h` | what real hands do |
| `PnordeStringTunings.h`, `PnordeChordDiagram.h`, `PnordeDiagramView.h` | tab and keyboard pictures |

**Rhythm**

| File | Job |
|---|---|
| `PnordeStrum.h`, `PnordeStrumEdit.h` | the rhythms of chords, and the editor for your own |
| `PnordeStrumGuide.h` | what every strum is good for: tags and stars |
| `PnordeGroove.h`, `PnordeFeel.h`, `PnordeMeter.h` | groove, human feel, time signatures |
| `PnordeRhythm.h`, `PnordeEuclidean.h`, `PnordeEuclidLanes.h` | the RHYTHM window |
| `PnordeBass.h`, `PnordeBassLines.h` | the ideas that write bass lines; the BASS lane of older songs |
| `PnordeRatchet.h` | rolls: how one step is split into hits |
| `PnordeGenreFit.h` | FIT TO GENRE: note lengths, ghost notes and rolls of every genre |
| `PnordeMess.h` | FCK MY SH*T UP: breaks a rhythm on purpose |
| `PnordeChordColour.h` | which colour a chord has |
| `PnordeAccess.h`, `PnordeAccessPanel.inl` | the switches of ACCESSIBILITY and their colours |
| `PnordeCable.h` | PNORDE MIDI CABLE: one MIDI port for all PNORDEs of a DAW, a channel for each of them, what goes through it, and LEARN |
| `PnordeCableUnix.h` | the MIDI port of the cable on Linux (ALSA) and Mac |
| `PnordeLearn.h` | LEARN: one wiggle of one controller, and the gate that keeps everything else silent meanwhile |
| `PnordeLaneShape.h` | waves, stairs and drum beats for the values of a lane |
| `PnordeRhythmLine.h` | gives the hits of a rhythm their notes: a melody or a bass line |
| `PnordePatternLibrary.h`, `PnordeFactoryPresets.h` | small ready-made patterns |
| `PnordeStarterSongs.h/.inl` | twelve small songs with chords, strum and bass |

**Composing**

| File | Job |
|---|---|
| `PnordeBand.h` | the composer |
| `PnordeGenreBook.h`, `PnordeFlow.h` | genres, and who plays what |
| `PnordeTheory.h` | roles, WHERE NEXT?, lessons |
| `PnordeMelody.h` | a melody in which every note has a job |
| `PnordeSongBook.h` | progressions by mood, and what 99 rock songs do next |
| `PnordeShapeBook.h` | guitar shapes with their names, inversions, drop 2 and 3 |
| `PnordeProgression.h` | the strip of chords |
| `PnordeVoiceLeading.h` | ways through the chords |
| `PnordeChordArrows.h` | moves one chord: half step, step in the scale, octave |
| `PnordeCompositionEngine.h`, `PnordeCompositionApply.h` | melodies, and how they get into lanes |
| `PnordeMidiExport.h`, `PnordeSequenceRender.h` | MIDI files, and the tape for PLAY |
| `PnordeHearLoop.h` | the tape machine: plays a tape round and round |
| `PnordeFingering.h` | string, fret and finger for every note of a line |
| `PnordeLaneLine.h` | reads the notes of SEQ + PITCH the way the player does |
| `PnordeSpelling.h` | G# or Ab: the names of the notes in a key |
| `PnordeNumerals.h` | the name of a chord as a Roman numeral |
| `PnordePractice.h` | the tape for PRACTICE: count-in, rounds, speeds |

**The window**

| File | Job |
|---|---|
| `PluginEditor.cpp/.h` | the main window |
| `PnordeComposer*.inl`, `PnordeRhythm*.inl`, `PnordeBassPanel.inl`, `PnordeExpressPanel.inl`, `PnordeHelpPanel.inl` | the big pop-up windows |
| `PnordeChordZoom.inl`, `PnordeGuide.inl`, `PnordeNotice.inl` | the big picture under the mouse, the guides, messages |
| `PnordeChordStrip.inl`, `PnordeLaneArrows.inl` | the strip with the arrows, and what it does in the CHORD lane |
| `PnordeFooter.inl` | the bottom row: groups, icons, colours, playing |
| `PnordeChordHeader.inl` | the names of the chords in the lane, MATCH KEY, RESTORE |
| `PnordeCellWindow.inl`, `PnordeKeysPanel.inl` | the window of one step, the KEYS window |
| `PnordeMuteButtons.inl`, `PnordeMutateLane.inl` | the M of every lane; the MUTATE lane on the screen |
| `PnordeBassStrip.inl` | the bass strip under the CHORD lane, and the messenger between the BASS tab and the engine |
| `PnordeLayoutGeometry.h`, `PnordeFooterGeometry.h`, `PnordeUIViewport.h` | sizes and positions |
| `PnordeVisualOrder.h`, `PnordeFullLaneOrder.h`, `PnordeChordColumns.h` | the order of things on the screen |
| `PnordeStyle.h`, `PnordeLights.h`, `PnordeLaneHover.h`, `PnordeVisualPolicy.h` | the look |
| `PnordeDials.h`, `PnordeDarknessMeter.h` | special controls |
| `PnordeFonts.h/.cpp`, `PnordeFont*.h`, `AudiowideEmbedded.h` | the fonts (big, never edit by hand) |
| `PnordeUserPreferences.h`, `PnordeShortcutScopes.h` | preferences and shortcuts |
| `PnordeInterfaceSize.h`, `PnordeHandedness.h` | how big everything is drawn, left-handed pictures |
| `PnordeSheetMusic.h` | chords, strums and lines as notes on a staff |
| `PnordeChordVolume.h`, `PnordeChordFader.h` | the volume of the chords, and its slider |
| `PnordeHppdModel.h`, `PnordeHppdPanel.h`, `PnordeVibes.h` | HPPD |
| `PnordeSecrets.h` | features that stay hidden until somebody finds them |
| `PnordeMotion.h`, `PnordeMovement.inl` | smooth movement: the curves and times, and the window that uses them |
| `PnordeSharedKeys.h` | when does a key go up that two players hold? |
| `PnordeWildRolls.h` | extremely fast rolls that change from cell to cell |
| `PnordeLayers.h` | keeps the page as pictures, so that only what changed is drawn again |
| `PnordeOnePass.h` | Mac and Linux: puts these pictures together in one go, with HPPD and the glows |
| `PnordeQuickPainter.h`, `PnordeLetters.h` | Mac and Linux: paint cells, frames, plates, the background and letters many times as fast as JUCE |
| `PnordePoints.h` | Mac and Linux: the arithmetic for a row of points of a picture |
| `PnordeTile.h`, `.cpp` | a finished piece of the page. A Mac shows it without copying it first (the `.cpp` is for Macs only) |
| `PnordeHelpers.h` | Mac and Linux: a few threads that share this work |
| `PnordePictures.h` | halos and soft shades, made once and remembered: much faster than a new gradient every time |
| `PnordeGraphics.h` | how much is drawn: the quality modes, and AUTO, which measures and decides |
| `PnordeToaster.h` | TOASTER: turns a finished picture into one of 1990 |
| `PnordeCrt.h` | the CRT screen in front of everything |

## Tests and tools

- `scripts/Build-And-Test.ps1` builds everything and runs every test, several at the same time. Run it last: the installer only accepts the exact file that was tested. What each test said is in `<build folder>/test-logs`.
- `scripts/build-mac.sh` does the same on a Mac, and packs the ZIP. `.github/workflows/mac.yml` runs it on one of GitHub's Macs.
- `scripts/build-linux.sh` does the same on Linux (`.github/workflows/linux.yml`). `scripts/install-linux.sh` is the `install.sh` in the download.
- `scripts/Tested.ps1` is used by the other scripts: it remembers in `TESTED.txt` exactly which files passed, and refuses any others. `scripts/Install-Local.ps1` installs those files on your own computer, `scripts/Make-Installer.ps1` and `scripts/Make-Release.ps1` pack them for others.
- `scripts/Get-JUCE.ps1` and `scripts/Setup-JUCE-Submodule.ps1` fetch JUCE. `scripts/embed_fonts.py` turns the fonts into `PnordeFontChakraPetch.h` and `PnordeFontJetBrainsMono.h` (read by `PnordeFonts.cpp`).
- `tools/check_comments.py` lists files and longer functions without an explanation. `scripts/Test-HostLifecycle.ps1` opens and closes the plug-in many times, like a DAW does.
- `tests/test_*.cpp` are small programs. Each prints PASS, or the line that failed. The number in the name is the version that added it.
- A new test needs three lines in `CMakeLists.txt` (copy a neighbour) and its name in `tests/all-tests.txt`. Behind the name, `windows` means: not on a Mac or Linux.
- `PnordeV1300WindowTests` works the real windows: `--only a` ... `--only f` runs one group (PLAY, patterns, big pictures, VOICES, EXPRESS, MY KEY + GUIDE), `--pictures <folder> <1..9>` draws every page.
- `PnordeV1310RescueTests` damages songs in every way it can think of. `--only a` ... `--only c`: songs, programs, the window; `--only d <number> <rounds>`: random damage, another one for every number; `--pictures <folder>` draws the messages.
- `PnordeV1310StrumTests` checks NOTE LENGTH and that older songs still sound the same. `--only a` ... `--only d`: the strum engine, songs, the window, PLAY = the song (`--part 1 4` ... `--part 4 4` run a quarter each), `--pictures <folder>` draws the LENGTH slider. `PNORDE_TELL=Jazz` prints both lists of notes for that genre.
- `PnordeV1400ChordTests` checks the direction of CHORD and STRUM, strums played backwards, the arrows on chords, the list of strums and NEW PERFORMANCE. `--only a` ... `--only e` runs one group, `--pictures <folder>` draws the new windows.
- `PnordeV1500MelodyTests` and `PnordeV1500TheoryTests` are pure arithmetic: every chord, shape, progression and melody is worked out a second time in another way. `PnordeV1500WindowTests` checks the pages and STOP: RESET (`--only a` ... `--only d`, `--pictures <folder>`).
- `PnordeV1600BlockTests`: BLOCK chords, the STRUM switch, older songs, YOUR STRUM. `--only a` ... `--only d` runs one group (`a` and `d` also in parts: `--part 1 4`), `--pictures <folder>` draws the pages.
- `PnordeV1700BassTests` is pure arithmetic: every bass idea over many chords, meters and lengths. `PnordeV1700BassLaneTests` checks that the picture, HEAR IT, DRAG BASS and the song are the same, saving, hanging notes, the mouse, and VARY (`--only a` ... `--only f`; `a` and `e` also in parts: `--part 1 4`; `--pictures <folder>`).
- `PnordeV1700SafetyTests` opens songs, presets, MIDI and settings with wrong and damaged values. `--only a` ... `--only h` runs one group, `--seed <n> --rounds <n>` other and longer random damage.
- `PnordeV2100FingeringTests` is pure arithmetic: the fingering is compared with every possible way to play short lines. `PnordeV2100LineTests`: the MIDI clips byte by byte, note names, melodies, bass lines, page 4, RHYTHM, moving old BASS lanes, YOUR LINE (`--only a` ... `--only h`, `--pictures <folder>`). `--songs <file> 600` writes down 600 songs in the old format (`tests/SongList.h`); build that file with an older version, too, and both lists must be the same.
- `PnordeV2200RatchetTests`: how steps are split, what is played and saved, and that YOUR LINE and DRAG do the same (`--only a` ... `--only e`). `PnordeV2200ScreenTests`: shapes, new styles, how the RATCHET lane looks (`--only a` ... `--only d`, `--pictures <folder>`).
- `PnordeV2300ColourTests`: rolls with settings of their own, the BEGINNING marker, chord colours, names, LEARN, the window of a RATCHET step, FOLLOW, FIT TO GENRE, FCK MY SH*T UP (`--only a` ... `--only n`, `--pictures <folder>`).
- Two versions can be compared: `PnordeV1100WindowTests --rhythms <file>` (what RHYTHM writes), `--make <folder> 400` with the older one, then `--hear <folder> <file>` with both (old NOTE REPEAT lanes), and `PnordeV2100LineTests --songs <file> 300` (COMPOSITION). The files must be equal.
- `PnordeV2400SmoothTests`: the theme button, LEARN, hidden HPPD, movement, and the page in layers compared with the page drawn directly, point by point (`--only a` ... `--only h`, `--pictures <folder>`; `--processor yes`: everything as a Mac and Linux paint it). It turns the clock of the movement by hand: `PnordeMotion::testClock()`.
- `PnordeBeta3CableTests`: the PNORDE MIDI CABLE with a pretend MIDI port: the hub, a playing PNORDE, songs, LEARN, the button, the switch, notes that must not hang, the settings, channels you pick yourself, the preferences for a new PNORDE (`--only a` ... `--only k`, `--pictures <folder>`). It never opens a real port, except group j, which exists only on Linux: the port of ALSA, heard by a second program.
- `PnordeBeta2GraphicsTests`: AUTO on pretend computers (fast, slow, onboard graphics that show pictures too late), the old colours, every quality mode and the CRT screen in the window (`--only a` ... `--only e`). And what a Mac and Linux do: the page put together in one go must look as JUCE makes it (`f`), every quick shape, letter and background, too, also hundreds of random ones on top of each other (`g`), and the helper threads must not forget anything (`h`). `--pictures <folder>`.
- `PnordeSpeed` measures how many pictures a second the window really shows, and what each costs. It opens a visible window, so it is not one of the tests: `bash scripts/build-mac.sh --speed`, or `build-linux.sh --speed`. It compares PNORDE's own way of drawing with JUCE's. On a Mac there are two ways to bring pictures to the screen, and `PnordeSpeedOldMac` is the same program with the other one.
- `PnordeV2410WildTests`: the cog in the cell, ratchet cells above the darkness, the question and the wild rolls, chords under a bass line, and random songs in which players share keys (`--only a` ... `--only h`, `--pictures <folder>`).
- `PnordeV2500EvolveTests`: every Nth time, early and late, mutes, MUTATE, KEYS, numerals, strums by time signature, SHOW ME AROUND, and 120 random songs whose clips must hold exactly what is heard. Group `r` is the safety test for every Nth time (every step of every lane sits out), group `h` changes everything in one thread while the music plays in another. `--only a` ... `--only z` runs one group (the list is at the end of the file), `--pictures <folder>`. `--processor yes` paints as a Mac and Linux do; there the page is tried twice, painted by JUCE and by PNORDE itself.
- `PnordeV2530PracticeTests`: the tab PRACTICE: every note you hear is in the picture (`--only a` ... `--only e`, `--pictures <folder>`).
- `PnordeV2530StressTests`: the audit. `--only a`: a wild DAW, `b`: new audio settings in the middle of a song, `c`: four PNORDEs with threads, `d`: every bug the audit found. `--seeds 20`: 20 times as many songs, `--song <n>`: one of them, with everything that happened after a note that hangs.
- `PnordeBeta1ProgramTests`: the program without a DAW. `PnordeBeta1Lv2Tests`: the LV2 plays exactly the same messages as the VST3, and saves and opens songs.
- `PnordeV1800CardsTests`: the STRUM page. `--only a` ... `--only d`: the row of cards, choosing and padlocks, WHOLE SONG, what is saved. `--pictures <folder>` draws every state in three themes.
- Tests that open the window must call `PolyrhythmMIDIEditor::settingsFileForTests` first, so they never touch the preferences of the person running them. Clips then go into a temporary folder, too (`midiClipFolder()`), never into the documents.
- `tools/editor_snapshot.cpp` makes pictures of the window, `tools/hppd_preview.cpp` of HPPD, `tools/perf_audit.cpp` measures speed and finds places that are not redrawn (`--windows`: only while PLAY and HEAR IT run, `--pictures <folder>`: shows the difference; `--layers`: what one picture costs with and without layers, `--commands`, `--pieces`, `--where`: which drawing command is slow), `tools/host_lifecycle.cpp` opens and closes the finished plugin like a DAW does. It can also check saved songs between two versions: `--save-songs <folder>` lets one version save 400 test songs, `--open-songs <folder>` lets another version open them. `--strums <file>` plays every strum pattern and writes down each MIDI message, so two versions can be compared. `--damaged-songs` checks that a song PNORDE cannot read goes back to the DAW as it came. It sets `PNORDE_RESCUED_SONGS`, so that PNORDE puts its files there and not into your documents.

## A small C++ dictionary

| You read | It means |
|---|---|
| `.h` / `.cpp` / `.inl` | a list of things / the things themselves / a piece that another file includes |
| `struct`, `class` | a group of values with the functions that belong to them |
| `namespace X { }`, `X::name` | a drawer called X, and something out of it |
| `std::array<int, 16>` | exactly 16 numbers |
| `std::vector<T>` | a list that can grow (not on the audio thread) |
| `std::atomic<int>` | a number two threads may use at the same time |
| `const`, `constexpr` | does not change / is known before the program runs |
| `noexcept` | promises never to throw an error |
| `inline` | may be written in a `.h` file |
| `[this] { ... }` | a small function to be called later, for example on a click |
| `&`, `*` | the thing itself instead of a copy / where a thing is (can be nothing) |
| `a ? b : c` | if a, then b, otherwise c |
| `x & 1`, `x >> 4`, `1 << n` | working with single bits; sets of notes are stored that way |
| `ValueTree`, `MidiBuffer`, `Graphics` | JUCE: saved values, a list of MIDI messages, the brush |
