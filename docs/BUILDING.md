# Building PNORDE yourself

**You need** (Windows 10 or 11, 64 bit): Visual Studio 2022 or newer with *Desktop development with C++*, CMake 3.22 or newer, and Git.

```powershell
git clone --recurse-submodules https://github.com/alteredwavestudios/PNORDE.git
cd PNORDE
powershell -ExecutionPolicy Bypass -File .\scripts\Build-And-Test.ps1
```

Did you download a ZIP instead of using Git? Then get JUCE first: `powershell -ExecutionPolicy Bypass -File .\scripts\Get-JUCE.ps1`

`Build-And-Test.ps1` builds everything and runs every test. It takes a while, and nothing is installed.
Do you have JUCE 9.0.4 already? `-JucePath 'PATH\TO\JUCE'`. Another folder for the build: `-BuildFolder build-mine`.

| You get, in `build\PnordeDreamSequencer_artefacts\Release` | Where it belongs |
|---|---|
| `VST3\PNORDE - Dream Sequencer.vst3` | `C:\Program Files\Common Files\VST3` |
| `LV2\PNORDE - Dream Sequencer.lv2` | `C:\Program Files\Common Files\LV2` |
| `Standalone\PNORDE - Dream Sequencer.exe` | anywhere |

`scripts\Make-Installer.ps1` makes the double-click installer from it.

**The PNORDE MIDI CABLE** needs one more thing: Microsoft's package *Windows.Devices.Midi2* (0.99.107-preview.15 or newer), from
<https://github.com/microsoft/MIDI/releases>. A `.nupkg` is a ZIP file: unpack it, and add `-Midi2Path 'PATH\TO\IT'` to `Build-And-Test.ps1`. Without it
PNORDE works as usual, and the PNORDE MIDI CABLE needs another cable such as loopMIDI.

## On a Mac

You need Xcode, CMake and Ninja (`brew install cmake ninja`).

```bash
bash scripts/build-mac.sh              # VST3, AU, LV2 and the program, for Apple Silicon and Intel, and all tests
bash scripts/build-mac.sh --install    # and into your own plug-in folders; Apple's check of the AU runs, too
bash scripts/build-mac.sh --speed      # only measures how fast the window is drawn (it opens one for a few minutes)
```

The ZIP for other people is `build-mac/dist/PNORDE-Mac.zip`. No Mac? On GitHub: *Actions → Mac → Run workflow* does the same on one of
GitHub's Macs. More: [MAC.md](MAC.md).

## On Linux

```bash
bash scripts/build-linux.sh --packages    # once: what is needed (Ubuntu, Debian, Mint)
bash scripts/build-linux.sh               # VST3, LV2 and the program, and all tests
bash scripts/build-linux.sh --install     # and into your own folders
bash scripts/build-linux.sh --speed       # only measures how fast the window is drawn (it opens one for a few minutes)
```

The files for other people are in `build-linux/dist`. No Linux? On GitHub: *Actions → Linux → Run workflow*. More: [LINUX.md](LINUX.md).

**CLAP:** JUCE 9.0.4 cannot make it. **AAX** (Pro Tools) needs a contract with Avid.
