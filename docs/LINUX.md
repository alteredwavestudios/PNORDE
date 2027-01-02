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
**MIDI OUT** in PNORDE (bottom left), and as the MIDI input in your DAW. REAPER and Bitwig do not see it: [there it goes like this](#reaper-and-bitwig-the-go-between). Without a DAW: start a synth first (for example Qsynth, or ZynAddSubFX), then choose it as
**MIDI OUT**. In **SETUP** choose ALSA or JACK. With PipeWire both work.

**PNORDE MIDI CABLE** is a MIDI port of PNORDE itself, for knobs and for notes. Switch it on with the cog; then programs that look at the ports of other
programs have an input with that name, for example Ardour. [How to use it](https://github.com/alteredwavestudios/PNORDE/blob/main/docs/MIDI_SETUP.md#pnorde-midi-cable-any-knob-of-your-daw).
It needs the sequencer of ALSA, which nearly every Linux has. If it is missing: `sudo modprobe snd-seq`. A DAW from Flatpak may not see it.

### REAPER and Bitwig: the go-between

These two only see "raw" MIDI devices, and the port of a program is none. So PNORDE MIDI CABLE and "Midi Through" are not in their lists.

**In REAPER you need no cable at all.** The VST3 plays your synth through **Route**, and a knob follows a MACRO lane with
*Param → Parameter modulation/MIDI link → Link from MIDI*. [Step by step](https://github.com/alteredwavestudios/PNORDE/blob/main/docs/MIDI_SETUP.md#reaper).

For the program, or for the MIDI mapping of Bitwig, Linux has a go-between. It is called `snd-virmidi`:

1. Start it in a terminal: `sudo modprobe snd-virmidi midi_devs=1`
2. In the plug-in: the cog, **PNORDE MIDI CABLE...**, **Port**, and choose **VirMIDI**. In the program you can also choose it as **MIDI OUT**.
3. In your DAW: switch on the same VirMIDI as a MIDI input.

It is gone after a restart of the computer. So that it always starts by itself, and never takes the place of your sound card:

```bash
echo "snd-virmidi" | sudo tee /etc/modules-load.d/pnorde.conf
echo "options snd-virmidi index=-2 midi_devs=1" | sudo tee /etc/modprobe.d/pnorde.conf
```

To undo that, delete these two files.

## Good to know

- Settings are in `~/.config/Altered Wave Studios/PNORDE`.
- On Wayland, PNORDE needs XWayland. Nearly every desktop has it.
- It says "GLIBC ... not found"? Then your Linux is older than 2022. Build it yourself, that works there, too.

## Build it yourself

```bash
bash scripts/build-linux.sh --packages     # once: what is needed (Ubuntu, Debian, Mint)
bash scripts/build-linux.sh --install      # builds, tests, and puts it into your own folders
```
