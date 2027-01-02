# Parts of PNORDE made by others

PNORDE itself is under the GNU AGPL, version 3 ([LICENSE](LICENSE), [NOTICE.md](NOTICE.md)). These parts keep their own licences.
The installer and the release ZIP bring all these texts along.

## JUCE

The framework PNORDE is built with: <https://github.com/juce-framework/JUCE>, version **9.0.4**.
PNORDE uses its modules under the **GNU AGPL, version 3** (JUCE can also be had under a commercial licence).
JUCE is not in the source code of PNORDE. It comes as a Git submodule, or with `scripts/Get-JUCE.ps1`.

JUCE contains small libraries of its own. The full list is in `JUCE.spdx.json` in the JUCE folder. The ones that matter most here:

| Library | What for | Licence |
|---|---|---|
| VST 3 SDK, Copyright (c) 2025, Steinberg Media Technologies GmbH | the VST3 plug-in | MIT |
| LV2, Copyright 2006-2012 Steve Harris, David Robillard, and others | the LV2 plug-in | ISC |
| HarfBuzz, SheenBidi, zlib, libpng, lunasvg | text and pictures | permissive, texts in the JUCE folder |

VST is a registered trademark of Steinberg Media Technologies GmbH.

## Windows MIDI Services

`Windows.Devices.Midi2.dll` and `.pri`, Copyright (c) Microsoft Corporation, **MIT** licence (`third_party_licenses/Windows-MIDI-Services-MIT.txt`):
<https://github.com/microsoft/MIDI>, package Windows.Devices.Midi2 0.99.107-preview.15, unchanged. Only in the Windows version, for the MIDI port of
the PNORDE MIDI CABLE. It is a separate file beside PNORDE, and it is loaded only when you have switched the cable on in the settings. It can also set up MIDI over a network, so it
contains network functions. PNORDE does not use them. It is a preview of Microsoft, for Windows 11 25H2 and newer. Once Windows has this file itself,
PNORDE uses that one, and the installer leaves ours out.

## Fonts

All three are under the **SIL Open Font License 1.1**. They are built into PNORDE, unchanged and under their own names.

| Font | By | Licence text |
|---|---|---|
| Audiowide (`Source/AudiowideEmbedded.h`) | Copyright (c) 2012, Brian J. Bonislawsky DBA Astigmatic, with Reserved Font Name "Audiowide" | `third_party_licenses/Audiowide-OFL.txt` |
| Chakra Petch (`Source/PnordeFontChakraPetch.h`) | Copyright 2018 The Chakra Petch Project Authors | `third_party/fonts/ChakraPetch/OFL.txt` |
| JetBrains Mono (`Source/PnordeFontJetBrainsMono.h`) | Copyright 2020 The JetBrains Mono Project Authors | `third_party/fonts/JetBrainsMono/OFL.txt` |

`scripts/embed_fonts.py` made the last two from the TTF files in `third_party/fonts`.

## Names of other products

Ableton Live, FL Studio, REAPER, Bitwig Studio, Cubase, Studio One, Pro Tools, Logic Pro, Max for Live and Windows belong to their
owners. PNORDE is not connected with them.
