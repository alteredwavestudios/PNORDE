# PNORDE on a Mac

For **Apple Silicon** (M1 and newer) and **Intel**, in the same file. macOS 11 or newer.

> **There is no download for the Mac yet**, because it is not tested enough. [Build it yourself](#build-it-yourself) if you like to try it. The VST3 plays in Ableton Live on Apple Silicon; other DAWs have not been tried yet. Please keep a copy of your
> songs, and tell us what works and what does not.

## Put it in its place

Close your DAW. In the Finder: *Go → Go to Folder*, and paste the folder name.

| File | What for | Folder |
|---|---|---|
| `PNORDE - Dream Sequencer.vst3` | **Ableton Live**, Bitwig, Cubase, REAPER, ... Take this one if your DAW can use it | `~/Library/Audio/Plug-Ins/VST3` |
| `PNORDE - Dream Sequencer.component` | Logic Pro, GarageBand (AU) | `~/Library/Audio/Plug-Ins/Components` |
| `PNORDE - Dream Sequencer.app` | without a DAW | Applications |
| `PNORDE - Dream Sequencer.lv2` | Ardour, Carla | `~/Library/Audio/Plug-Ins/LV2` |

**Why the VST3?** It can play a synth on another track and turn its knobs. An AU cannot do that in Ableton Live, and the program runs beside your DAW.
They need a bridge: the virtual MIDI cable that every Mac has, see below.

## Your DAW does not find it?

- Is it in the folder **VST3**, and not in **VST**?
- macOS may have locked it, because it came from the internet. Open the *Terminal* and type:
  `xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/"PNORDE - Dream Sequencer.vst3"`
- Let the DAW look again. In Ableton Live: *Settings → Plug-Ins*, switch on *Use VST3 Plug-In System Folders*, hold **Option** and click **Rescan**.

## "Apple could not verify ..."

PNORDE is not signed with a certificate from Apple, so macOS stops it the first time.

- **The program:** open it once, then *System Settings → Privacy & Security → Open Anyway*.
- **The plug-ins:** the same place, after your DAW has looked for them.

Only do this for files from <https://github.com/alteredwavestudios/PNORDE>.

## Where the notes go

[Setup for your DAW](https://github.com/alteredwavestudios/PNORDE/blob/main/docs/MIDI_SETUP.md), also for Logic Pro.

**The bridge**, for the program and for an AU in Ableton Live: open *Audio MIDI Setup* → *Window → Show MIDI Studio*, double-click *IAC Driver* and tick
*Device is online*. Then choose it as **MIDI OUT** in PNORDE (bottom left), and as the MIDI input in your DAW.

## Build it yourself

You need Xcode, CMake and Ninja. `bash scripts/build-mac.sh --install` builds everything, tests it and puts the plug-ins in your own folders.
