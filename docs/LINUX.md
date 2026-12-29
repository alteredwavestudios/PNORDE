# PNORDE on Linux

For 64 bit PCs (x86_64), with a Linux from 2022 or newer: Ubuntu 22.04, Mint 21, Debian 12, Fedora 36, Arch and others.

> **This version is new and not tried in a DAW yet.** PNORDE is made on Windows. Please keep a copy of your songs, and tell us what works
> and what does not.

## Put it in its place

Close your DAW, unpack the file, open a terminal in the folder, and type:

```bash
bash install.sh
```

It needs no password. Or copy the files yourself:

| File | What for | Folder |
|---|---|---|
| `PNORDE - Dream Sequencer.lv2` | Ardour, Qtractor, Carla, REAPER | `~/.lv2` |
| `PNORDE - Dream Sequencer.vst3` | Bitwig, REAPER, Ardour, Carla | `~/.vst3` |
| `PNORDE - Dream Sequencer` | without a DAW | anywhere, `~/.local/bin` for example |

Do you have the choice? Take the **VST3** first. It tells PNORDE the exact beat of the song. An LV2 made with JUCE does not get it, so PNORDE works it out
from the time and the tempo. After a change of tempo it needs until the next bar to be exact.

## Where the notes go

[Setup for your DAW](https://github.com/alteredwavestudios/PNORDE/blob/main/docs/MIDI_SETUP.md). In Ardour, Qtractor and Carla: connect the MIDI output of
PNORDE with the MIDI input of your synth.

**The program:** start a synth first (for example Qsynth, or ZynAddSubFX), then choose it as **MIDI OUT**. "Midi Through" is a cable
that is already there: PNORDE sends into it, and your DAW listens to it. In **SETUP** choose ALSA or JACK. With PipeWire both work.

## Good to know

- Settings are in `~/.config/Altered Wave Studios/PNORDE`.
- On Wayland, PNORDE needs XWayland. Nearly every desktop has it.
- It says "GLIBC ... not found"? Then your Linux is older than 2022. Build it yourself, that works there, too.

## Build it yourself

```bash
bash scripts/build-linux.sh --packages     # once: what is needed (Ubuntu, Debian, Mint)
bash scripts/build-linux.sh --install      # builds, tests, and puts it into your own folders
```
