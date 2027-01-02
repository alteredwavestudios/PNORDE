# PNORDE on Linux

For 64 bit PCs (x86_64), with a Linux from 2022 or newer: Ubuntu 22.04, Mint 21, Debian 12, Fedora 36, Arch and others.

> **Download:** [the main page](https://github.com/alteredwavestudios/PNORDE#get-it). This version is new, and PNORDE is made on Windows. Please keep a copy of your songs, and tell us what works
> and what does not.

## Put it in its place

Close your DAW, unpack the file, open a terminal in the folder, and type:

```bash
bash install.sh
```

It needs no password. Or copy the files yourself:

| File | What for | Folder |
|---|---|---|
| `PNORDE - Dream Sequencer.vst3` | Bitwig, REAPER, Ardour, Carla. Take this one if your DAW can use it | `~/.vst3` |
| `PNORDE - Dream Sequencer.lv2` | Qtractor, Ardour, Carla, REAPER | `~/.lv2` |
| `PNORDE - Dream Sequencer` | without a DAW | anywhere, `~/.local/bin` for example |

**Why the VST3?** It tells PNORDE the exact beat of the song. An LV2 made with JUCE does not get it, so PNORDE works it out
from the time and the tempo. After a change of tempo it needs until the next bar to be exact.

## Where the notes go

[Setup for your DAW](https://github.com/alteredwavestudios/PNORDE/blob/main/docs/MIDI_SETUP.md). In Ardour, Qtractor and Carla: connect the MIDI output of
PNORDE with the MIDI input of your synth.

**The program** runs beside your DAW, so it needs a bridge to play a synth in there. "Midi Through" is such a virtual cable, and it is already there: choose it as
**MIDI OUT** in PNORDE (bottom left), and as the MIDI input in your DAW. Without a DAW: start a synth first (for example Qsynth, or ZynAddSubFX), then choose it as
**MIDI OUT**. In **SETUP** choose ALSA or JACK. With PipeWire both work.

**PNORDE MIDI CABLE** is a MIDI port of PNORDE itself, for knobs and for notes. Switch it on with the cog; then your DAW has an input with that name.
In REAPER: *Options → Preferences → MIDI Inputs*, and switch it on there. [How to use it](https://github.com/alteredwavestudios/PNORDE/blob/main/docs/MIDI_SETUP.md#pnorde-midi-cable-any-knob-of-your-daw).
It needs the sequencer of ALSA, which nearly every Linux has. If it is missing: `sudo modprobe snd-seq`. A DAW from Flatpak may not see it.

## Good to know

- Settings are in `~/.config/Altered Wave Studios/PNORDE`.
- On Wayland, PNORDE needs XWayland. Nearly every desktop has it.
- It says "GLIBC ... not found"? Then your Linux is older than 2022. Build it yourself, that works there, too.

## Build it yourself

```bash
bash scripts/build-linux.sh --packages     # once: what is needed (Ubuntu, Debian, Mint)
bash scripts/build-linux.sh --install      # builds, tests, and puts it into your own folders
```
