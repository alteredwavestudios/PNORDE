# Safety check of PNORDE v0.17.0

Two questions: can PNORDE go online, and can a damaged or malicious file do harm through it?

This was done by the developer's own tests and tools. It is not a certificate, and nobody can promise that a
program has no mistakes left.

## In short

| Question | Answer |
|---|---|
| Does PNORDE go online? | No. No line of its code does. The two network libraries that came along unused are out since v0.17.0. |
| Does it need anything from the internet? | No. Fonts, lessons, presets and help are inside. The Visual C++ runtime is built in since v0.17.0. |
| Can a file write outside PNORDE's memory? | None of the damaged files below did. Three weak spots were found and closed. |
| Can a file set nonsense values? | No. Every saved value has a range in one list, and is checked before it is used. |
| Does it start other programs? | Only the Explorer, to show PNORDE's own folders, when you ask for it. |

## Internet

PNORDE's own source has no web request, no socket and no link that opens a browser. The only call that starts anything
is the one that opens a PNORDE folder.

v0.16.0 still imported `WININET.dll` and `WS2_32.dll`: JUCE, the framework, contains code for web addresses and
sockets. PNORDE never called it, but Windows loaded both libraries. In v0.17.0 `Source/PnordeNoInternet.cpp` gives that
code a dead end, and the finished file no longer names any network library. `scripts/Build-And-Test.ps1` looks for them
in every build and stops with NETWORK LIBRARY FOUND.

Web addresses that are still in the file as text: the licences inside the fonts, and the names of the SVG format. Nothing
opens them.

## What can come from outside

| What | How it is checked |
|---|---|
| A song (from the DAW) | size, then structure, then every value (`PnordeStateLimits.h`, `PnordeSongGate.h`) |
| The four Quick Programs inside it | the same, each for itself |
| A preset (.pnorde) | size, checksum, then like a song |
| A MIDI file dropped on COMPOSITION | at most 4 MB, then every event |
| MIDI from the DAW | data bytes above 127 are thrown away |
| Host parameters | "nan" and "inf" become the normal value |
| PNORDE.settings (this computer) | every number has a range, every text a longest length |
| Your own strums | at most 1 MB, then every value |

A song that is broken as a whole is refused, kept unread and given back when the DAW saves
(`PnordeSongRescue.h`). It is never thrown away.

## Found and fixed

1. **A host parameter could be "not a number".** `pn_manual_bpm` took the word "nan" from a damaged song (it is how JUCE
   reads numbers). Every calculation with it would have been nonsense. Now it becomes the normal tempo.
2. **A counter could overflow.** A MIDI file with millions of notes on one key could make a sum too big for its type while
   PNORDE guessed the chord. The sum has a ceiling now.
3. **MIDI bytes above 127.** A broken driver or host could hand them on, and they were used to look something up. They are
   thrown away at the door.
4. **A large list on the stack.** Reading your strum patterns put a big list on the stack, deep inside a program change. It was
   far from the end, but it is on the heap now.
5. **Preferences without a range**: window size, theme and visual settings are checked now.

## Limits with room to grow

`Source/PnordeLimits.h` has one line for every saved value: lowest, highest, normal and `room`. A range can be raised up
to `room` by changing one number. The test works out how big a song would be if every value used all of its room: the
largest program would have 666 of 1024 kB. So nothing has to be rebuilt for that.

A song that is all right goes through the gate unchanged, letter by letter. The lowest and highest values are the ones that
v0.16.0 accepted, so no older song changes.

## How it was tested

`tests/test_v1700_safety.cpp`, twice: the normal build, and a build with AddressSanitizer and a checked C++ library. That
build stops at the first access outside a list. (First it had to find a mistake made on purpose. It did.)

| Tried | How many | Result |
|---|---|---|
| Songs with one wrong value, for every line of the list | 1353 | 1337 opened and mended, 16 refused and kept |
| Songs with wrong host parameters | 825 | all opened, no value outside its range |
| Songs with random damage | 500 | 489 opened, 11 refused and kept |
| Windows opened with damaged settings | 194 | no crash |
| Visual settings made of nonsense | 3000 | no crash |
| Damaged MIDI files | 40000 | no crash, every pitch read from them is a real one |
| Strums made of nonsense | 1500 | no crash |
| Damaged presets | 4000 | no crash |

With AddressSanitizer: no memory error in any of these. The same build also ran the test that saves and opens random songs,
the tests of the BASS tab (with 2500 random mouse actions) and those of the RHYTHM window: no memory error either.

A finished v0.17.0 plug-in, loaded like a DAW loads it: six kinds of broken songs came back to the host byte for byte.

## Protection in the finished file

- `PNORDE_HARDENED`: lists of the C++ library check their own borders while PNORDE runs. A mistake stops the program instead
  of writing somewhere else.
- Control Flow Guard and CET shadow stack are on, next to ASLR and DEP, which were on before.
- Windows' own libraries are only loaded from Windows' own folder.

## What this does not cover

- The DAW and other plug-ins share the same memory. PNORDE cannot protect itself from them.
- JUCE and Windows are taken as they are.
- The plug-in is not signed, so Windows cannot tell you who made it. That matters once you give it to others.
