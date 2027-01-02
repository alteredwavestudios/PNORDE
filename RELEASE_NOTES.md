# Next version (not published yet)

- **PNORDE MIDI CABLE**: PNORDE has a MIDI port of its own. A MACRO lane can move any knob of your DAW, in Ableton Live with Ctrl + M. No loopMIDI
  and no Max for Live. Notes, pitch bend, aftertouch and controllers can go through it, too: you tick what. Every PNORDE has a channel of its own.
  It is off until you switch it on in the cog menu. [How it works](docs/MIDI_SETUP.md#pnorde-midi-cable-any-knob-of-your-daw). Windows 11
  25H2 or newer, and Linux; on an older Windows with loopMIDI. Its channel has a button of its own, right beside **MIDI OUT**.
  On Windows it uses Microsoft's new MIDI, which is still a preview.
- **Your own defaults** (cog, *Preferences*): where every new PNORDE plays, its channel on the cable, and whether a new MACRO lane goes to the synth or
  to the cable. Songs keep what they have.
- **LEARN in a MACRO lane** is one click, one wiggle: the controller goes up and down once. Everything else is silent for that moment: notes, bends,
  pressure and all other controllers, also from your keyboard. Your synth or DAW hears only the one number it should learn. Not caught? Click again.
- **Fixed:** a new PNORDE that was not saved yet went back to your preferred columns, window size and theme each time you opened its window.

# PNORDE 1.0 beta 2

For Windows, and now for Linux, too.

## New

- **Linux.** VST3, LV2 and the program, for 64 bit PCs with a Linux from 2022 or newer. Unpack it and type `bash install.sh`:
  [docs/LINUX.md](docs/LINUX.md). It is new, so please tell us how it goes.
- **Graphics quality**, in the menu of the cog. **AUTO** looks at your computer when PNORDE opens for the first time, and later at how fast it really
  draws. When that is too much, or the graphics chip is late, it takes a lighter mode. Or choose one yourself: **HIGH**, **NORMAL**, **LOW** or **TOASTER**.
- **TOASTER** looks like a computer from 1990: few colours, dots, hard edges, glows made of a few squares. It is also the fastest.
- **CRT screen**, in the same menu: PNORDE on an old television, with lines, colour dots and a soft glow. It works with every mode and theme.
- **Much faster window on Linux** (and on a Mac, if you build it yourself). There the processor has to draw the window, not the graphics card. PNORDE has a way of drawing of its own for
  that now: it needs only a fraction of the time, above all on sharp screens and with HPPD.
- **Which plug-in should I take?** The VST3. It is the first one in all guides now, and there is a page about the bridge (a virtual MIDI cable) that
  the program and an AU in Ableton Live need: [docs/MIDI_SETUP.md](docs/MIDI_SETUP.md#which-version-of-pnorde). An AU in Live says so itself.

## Fixed

- Some DAWs open a song on a thread of its own (on Linux nearly all). If you switched a program at the very same moment, the four programs could get
  mixed up.

Your songs open and sound as before.

## Good to know

- **No Mac download yet.** The Mac version is not tested enough. You can build it yourself: [docs/MAC.md](docs/MAC.md).
- It is a beta. Keep a copy of important songs.
- The Windows installer is not signed. Windows may say "Windows protected your PC": *More info → Run anyway*.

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
