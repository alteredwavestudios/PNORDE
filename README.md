# PNORDE - Dream Sequencer

**A polyrhythmic MIDI sequencer that helps you write.** Every lane has its own length, speed and direction. PNORDE also writes
rhythms, bass lines, chords, strums and melodies with you, and shows the chords as tab, on a keyboard or as sheet music, so you
can play them yourself.

![The main window: every lane has its own length](docs/screenshots/v1.0.0-overview.png)

**1.0 beta 2** · Windows 10 and 11, and Linux, 64 bit · VST3, LV2 and a program of its own · free and open source ([AGPL 3](LICENSE))

## Get it

| Windows 10 and 11, 64 bit | Download | |
|---|---|---|
| **Installer** (easiest) | **[PNORDE Setup](https://github.com/alteredwavestudios/PNORDE/releases/download/v1.0.0-beta.2/PNORDE.Setup.1.0.0.exe)** | puts everything in the right place, you choose the parts |
| **VST3 plug-in** (take this one if your DAW can use it) | [PNORDE-VST3-Windows.zip](https://github.com/alteredwavestudios/PNORDE/releases/download/v1.0.0-beta.2/PNORDE-VST3-Windows.zip) | Ableton Live, FL Studio, REAPER, Bitwig, Cubase, Studio One. Notes and knobs go straight to your synth |
| Standalone program | [PNORDE-Standalone-Windows.zip](https://github.com/alteredwavestudios/PNORDE/releases/download/v1.0.0-beta.2/PNORDE-Standalone-Windows.zip) | PNORDE without a DAW. To play a synth *in* a DAW it needs a bridge, see below |
| LV2 plug-in | [PNORDE-LV2-Windows.zip](https://github.com/alteredwavestudios/PNORDE/releases/download/v1.0.0-beta.2/PNORDE-LV2-Windows.zip) | Ardour, Carla and others without VST3 |
| Everything in one ZIP | [PNORDE-Windows.zip](https://github.com/alteredwavestudios/PNORDE/releases/download/v1.0.0-beta.2/PNORDE-Windows.zip) | VST3, program and LV2 |

| Linux, 64 bit (x86_64), from 2022 or newer | Download | |
|---|---|---|
| **Everything** (easiest) | **[PNORDE-Linux.tar.gz](https://github.com/alteredwavestudios/PNORDE/releases/download/v1.0.0-beta.2/PNORDE-Linux.tar.gz)** | VST3, program and LV2. Unpack it and type `bash install.sh` in its folder |
| **VST3 plug-in** (take this one if your DAW can use it) | [PNORDE-VST3-Linux.tar.gz](https://github.com/alteredwavestudios/PNORDE/releases/download/v1.0.0-beta.2/PNORDE-VST3-Linux.tar.gz) | REAPER, Bitwig, Ardour, Carla |
| Standalone program | [PNORDE-Standalone-Linux.tar.gz](https://github.com/alteredwavestudios/PNORDE/releases/download/v1.0.0-beta.2/PNORDE-Standalone-Linux.tar.gz) | PNORDE without a DAW |
| LV2 plug-in | [PNORDE-LV2-Linux.tar.gz](https://github.com/alteredwavestudios/PNORDE/releases/download/v1.0.0-beta.2/PNORDE-LV2-Linux.tar.gz) | Qtractor, Ardour, Carla |

The ZIPs are for copying the files yourself; **READ ME** inside says where to. [All versions](https://github.com/alteredwavestudios/PNORDE/releases)

**Why the VST3?** It sends its notes, and the MACRO lanes that turn the knobs of your synth, to another track inside your DAW. The program cannot do
that, and on a Mac an AU cannot do it in Ableton Live. They need a **bridge**: a virtual MIDI cable, such as loopMIDI on Windows
or the IAC Driver that every Mac has. [How the bridge works](docs/MIDI_SETUP.md#3-the-bridge-a-virtual-midi-cable)

**On Linux:** [how to install it, and where the notes go](docs/LINUX.md). **On a Mac** there is no download yet, because the Mac version is not tested enough.
The code is ready for it, so you can [build it yourself](docs/MAC.md#build-it-yourself).

**On Windows:** close your DAW first. A version you already have is kept as a backup in `Documents\PNORDE-Backups`. Windows may say "Windows protected your
PC", because the installer is not signed: *More info → Run anyway*. To remove PNORDE, use the Windows list of apps.

This is a beta: please keep a copy of important songs. PNORDE never goes online.

## The first sound

**In a DAW:** PNORDE makes notes, your synth makes the sound. So you need two tracks:

1. PNORDE on a MIDI track.
2. A synth on a second MIDI track. Set its MIDI input to the track with PNORDE, and switch monitoring on.
3. Press play.

**Without a DAW:** open the program *PNORDE - Dream Sequencer* (Windows: in the Start menu) and press play.

**[Setup for your DAW](docs/MIDI_SETUP.md)**: Ableton Live, FL Studio, REAPER, Bitwig, Cubase, Studio One, Logic Pro and others. It also shows
how the MACRO lanes turn the knobs of your synth. For that we recommend a **CC mapper**, and the page explains which one and how.

In PNORDE, **?** and then **SHOW ME AROUND** explains the whole window.

## What it can do

- **Lanes with their own clock**: notes, pitch, velocity, length, octave, slides, pressure, ratchets, and up to 8 MACRO lanes for the knobs of your synth
- **COMPOSITION**: chords, voicings, strums, melody and bass by genre. **RHYTHM**: patterns by style, Euclidean rings
- **LEARN**: practise your own song on guitar, ukulele, bass, piano and more
- **MUTATE**: a lane that lets the others change by themselves, and brings them back
- Scales with notes between the keys, MPE, per-note expression
- Drag everything into your DAW as a MIDI clip
- 16 themes, and accessibility settings: safe colours, contrast, big text, calm
- **Graphics quality**. PNORDE looks at your computer and draws as much as it can take. For slow ones, and for fun, there is
  **TOASTER**, a screen from 1990. And a **CRT screen**, an old television, for every look

![The COMPOSITION window: chords that fit, and how to play them](docs/screenshots/v1.0.0-composition.png)

## For the curious

- [What's new](RELEASE_NOTES.md) · [Build it yourself](docs/BUILDING.md) · [Help with PNORDE](CONTRIBUTING.md)
- [The code in plain English](docs/SOURCE_GUIDE.md): what is where, and recipes for common changes
- Where the musical rules come from: [rhythm](docs/RHYTHM_AND_TUNING_RESEARCH_v0.11.0.md), [chords](docs/PROGRESSION_RESEARCH_v0.12.0.md),
  [melody](docs/MELODY_RESEARCH_v0.15.0.md), [bass](docs/BASS_RESEARCH_v0.17.0.md), [piano](docs/PIANO_RESEARCH_v0.10.0.md)
- How it was checked: [the last audit](docs/audit/AUDIT_v0.25.3.md), [no internet](docs/audit/SECURITY_v0.17.0.md)

## Credit and licence

Created by **LДNTERNS**, Altered Wave Studios · [l4nterns.bandcamp.com](https://l4nterns.bandcamp.com)

**AI disclosure:** PNORDE is designed by LДNTERNS. The code and the guides were written with the help of AI (Claude, by Anthropic).

PNORDE is free software under the **GNU Affero General Public License, version 3**. Use it, change it, share it. Keep the credit, and share
your changes under the same licence: [NOTICE.md](NOTICE.md). **The music you make with it is yours.**

Parts made by others: [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
