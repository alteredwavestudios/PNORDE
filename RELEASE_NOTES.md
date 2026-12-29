# PNORDE 1.0 beta

The first version for everybody. Please try it, and tell what is odd.

## New

- **PNORDE without a DAW.** *PNORDE - Dream Sequencer* in the Start menu is the whole PNORDE as a program of its own. Press play and you hear
  it. **MIDI OUT** chooses the synth, the box at the top is the tempo, **SETUP** has your sound card and your MIDI keyboard. Your
  work is saved by itself. Presets go both ways between the program and the plug-in.
- **LV2**, for REAPER, Ardour, Carla and others. A tick in the installer. In REAPER the VST3 is enough.
- **Mac, untested.** The code is ready for a Mac now: VST3, AU for Logic, LV2 and the program, for Apple Silicon and Intel in the same file.
  PNORDE is made on Windows and nobody has tried it in a DAW on a Mac yet, so please tell how it goes: [docs/MAC.md](docs/MAC.md).
- **Setup for your DAW**, step by step, and how to turn the knobs of your synth with a CC mapper: [docs/MIDI_SETUP.md](docs/MIDI_SETUP.md).
- **Open source.** GNU AGPL, version 3. Everybody may use, change and share PNORDE, if the credit stays: [NOTICE.md](NOTICE.md).
  The music you make is yours. A click on the logo, or *About PNORDE* in the menu of the cog, shows credit and licence.
- For everybody who wants to look inside: rules for contributors, and an explanation at the top of every file.

## Your songs

- The plug-in plays exactly as v0.25.3 did, and all older songs open as before.
- **Fixed:** when your DAW turned the speed of the SEQ lane (automation, or a knob of your controller), the song was saved with the
  speed from before. Changing it in PNORDE itself was always saved correctly.
- A song from this version also opens in v0.25.3.

## Good to know

- It is a beta. Keep a copy of important songs.
- The installer is not signed. Windows may say "Windows protected your PC": *More info → Run anyway*.
- PNORDE is tested in Ableton Live 12 on Windows. Reports from other DAWs are very welcome.

Older versions: [docs/history/release-notes](docs/history/release-notes).
