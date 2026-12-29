# PNORDE v0.7.6 candidate validation

- Linux g++ -std=c++17 -Wall -Wextra -Werror: 42/42 available JUCE-independent tests passed.
- Linux clang++ -std=c++17 -Wall -Wextra -Werror: new v0.7.6 instrument/recipe test passed.
- Additional Windows-only `PnordeProgramStateTests` source checks builder metadata across Quick Programs and state serialization, missing legacy metadata, malformed values, CHORD copy and raw replacement. NOT executable here without JUCE and Windows.
- Full Windows MSVC/JUCE VST3 build and real Ableton rendering: NOT YET VERIFIED. Build-And-Test.ps1 requires success and SHA256 test-pass marker before install.
- Original VST3 identity remains unchanged. New optional state property defaults to zero; no MIDI-engine edits.

## v0.7.7 cybernetic GUI candidate (2026-12-20)
- Windows MSVC (Visual Studio 18 2026, x64 Release): VST3 + Standalone built with no warnings.
- Build-And-Test.ps1 -BuildFolder build-v077: all 35 test executables PASS; marker written (SHA256 5DDC1D0D938DBAE90C5F0E27A2047219B5C2412E2765B3DCDE27B3D57C123D1D).
- Standalone visually checked: Sakura Haze and Ghost Grid themes, settings panel, theme menu, popup menus, tooltips, lane hover.
- NOT yet checked: running-transport animations (beat brackets, laser) in Ableton; high Darkness/HPPD; small window sizes.
