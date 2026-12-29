# Audit of PNORDE v0.25.3

The last big check before version 1.0. Two questions: does PNORDE do what it says, whatever a DAW and a player do to it,
and does every song come back as it was saved?

This was done by the developer's own tests and tools. It is not a certificate, and nobody can promise that a program has
no mistakes left. PNORDE was not tried inside Ableton Live for this report.

## What was checked

| What | How |
|---|---|
| Code: the engine, saving, loading, program switching | read line by line |
| Code: the engine and the window | Microsoft's code analysis (`/analyze`): warnings about names, false alarms, no real mistake |
| Memory | AddressSanitizer while a wild DAW plays, with threads |
| A wild DAW | 1200 random songs: jumps, stops, tempo 0 or "not a number", odd block lengths, somebody playing the keys and turning everything meanwhile. No note may hang, every MIDI message has to be valid and in order |
| New audio settings in the middle of a song | 2400 random songs. No note may hang, and afterwards the song has to play exactly like a freshly opened copy |
| Four PNORDEs at once | each with an audio thread of its own, while they are edited, saved, loaded and switched |
| Speed | the slowest block of all these songs took less than 1 ms |
| Songs of older versions | songs saved by v0.12.0 to v0.25.2 opened here, and songs of this version opened there |
| PRACTICE | 126 practices: every note you hear is compared with the picture |
| All other test programs | 80 programs, run by `scripts/Build-And-Test.ps1` |

The tests of this audit stay: `tests/test_v2530_stress.cpp` (with `--seeds 20` it tries 20 times as many songs) and
`tests/test_v2530_practice.cpp`.

## Found and fixed

All of these are older than this version.

1. **Notes could hang after new audio settings.** `prepareToPlay()` forgot which keys the synth still held. Now the first block
   afterwards ends them, and every player begins anew.
2. **KEYS THRU and RECORD.** You hold a key, press RECORD with the chord monitor off, and let go: the key hung.
3. **KEYS THRU and a strummed step.** A key you let go of waited for the next strum, 20 ms later. When the music stopped just then,
   the key hung.
4. **A shifted lane that was made shorter later, with a BEGINNING marker.** Its shift was read in another way when it came back: other
   cells played after UNDO, PASTE or opening the song. Now it comes back as the very number that was saved.
5. Small things: the glow value in SETTINGS was cut off, the diagnostics page named an old version.

For numbers 1 to 4 there is a test that fails with the old code and passes with the new one (group d).

## Known, and left as it is

- Opening and closing the window 50 times adds about 40 MB of memory. It stays there until the DAW closes, and it does not
  matter in normal use.
- "FCK MY SH*T UP" leaves a MACRO lane untouched about once in 170 presses.
- PROGRAM changes and the CHANNEL lane are not in a clip you drag out. That is on purpose.
- PNORDE cannot be used with the keyboard alone yet, and a screen reader does not get a name for everything.

## Open before a public release

- The licence: JUCE wants either the AGPLv3 (the source is open for everybody) or a commercial agreement.
  See [PUBLISHING_AND_LICENSING.md](../PUBLISHING_AND_LICENSING.md).
- The licence text of the Audiowide font has to go along (`scripts/Get-Audiowide-License.ps1` fetches it).
- The installer is not signed, so Windows warns about it.
- pluginval, the usual test program for plug-ins, has not been run. It would have to be downloaded.
