# PNORDE v0.7.7 — Cybernetic HUD GUI (candidate)

Visual-only release built on v0.7.6 (its notes: `RELEASE_NOTES_v0.7.6.md`).
**No MIDI engine, scheduling, chord or saved-musical-data changes.**
Screenshots: `docs/screenshots/`.

## What changed
- **New `Source/PnordeStyle.h`**: one home for design tokens (cell/panel radii,
  chamfer sizes) and HUD helpers: chamfered panels, corner brackets, ruler ticks,
  glass panels, cached scanline / dot-matrix tiles, playhead "laser".
- **Editor-wide HUD LookAndFeel** (`PnordeThemeLookAndFeel`). Before, it only
  styled the theme picker. Now every button, dropdown, popup menu, toggle,
  horizontal slider, scrollbar and tooltip shares cut-corner shapes, hairline edges,
  a glass top-sheen, hover "target-lock" brackets, LED-square tick boxes, segmented
  meter sliders with diamond thumbs, and HUD tooltips with an accent rail.
  Per-control colours from `applyTheme()` are still used. The process-default
  LookAndFeel is also set (and cleared only if still ours) so free-standing popup
  menus match.
- **Header**: glass gradient band, fine scanlines, hairline base with coral data
  segments and ruler ticks, corner brackets around the identity block.
  **Audiowide logo and Bahnschrift UI fonts unchanged.**
- **Lanes**: chamfered HUD panels with a permanent lane-hue hairline and index notch;
  hover keeps its eased fade and now slides corner brackets in to "lock on".
- **Cells**: tighter 3px radius (strips 2px); lighting helpers in `PnordeLights.h`
  use the same token so glows still line up with the cells.
- **Playhead**: the active step keeps its outline/LED pulse and adds corner brackets
  that kick outward on each beat attack, plus a scanning laser line with a fading
  tail at the beat's leading edge (only when animations are enabled).
- **Work area**: faint dot-matrix "circuit" texture (tiles rebuilt only on theme change).
- **Four new themes** appended as IDs 12–15: *Ghost Grid*, *Phosphor*, *Chrome Dusk*,
  *Ice Circuit*. Stored via a new **append-only** automation parameter
  `pn_theme_cyber` (0 = off, 1–4); `pn_theme` and `pn_theme_extension` ranges are
  untouched, so existing Ableton automation and saved themes 0–11 behave as before.
  The theme menu previews each palette with lane-colour chips.

### Typography (cybernetic fonts)

- All UI text now uses **Chakra Petch**, an angular face whose cut corners
  match the chamfered panels. This covers lane headers, buttons, menus,
  tooltips, settings, chord names, dials and JUCE's default Labels/toggles
  (via `PnordeThemeLookAndFeel::getTypefaceForFont`). It replaces Bahnschrift,
  plus Orbitron, which was requested but never installed.
- Lane cell values, step numbers, the MIDI flight recorder and
  `PnordeStyle::numeric()` use **JetBrains Mono**. Its fixed-width digits stop
  values jittering while they animate.
- The Audiowide logo is unchanged and is now loaded once, through `PnordeFonts::audiowide()`.
- Both fonts are embedded in the binary through `Source/PnordeFonts.{h,cpp}`,
  so the look is identical in every DAW and on every PC. Regenerate the
  headers with `python scripts/embed_fonts.py`.
- Glyphs the fonts lack (♭ ♯ and the Д in LДNTERNS) fall back to
  Bahnschrift / Segoe UI Symbol automatically.
- Licences: see THIRD_PARTY_NOTICES.md and `third_party/fonts/*/OFL.txt`.
- Screenshots: `docs/screenshots/after_v077_fonts_light.jpg` and `after_v077_fonts_dark.jpg`.

## Verified
- Windows MSVC build of Standalone and VST3; Build-And-Test.ps1 results in `VALIDATION.md`.
- Standalone screenshots on Sakura Haze (light) and Ghost Grid (dark), including the
  settings panel, theme menu, hover brackets and tooltips.

## Not yet verified
- Animated states while the transport runs (beat brackets, laser, LED trails):
  the Standalone shows HOST STOPPED, so test these in Ableton.
- Darkness/HPPD interaction with the new header and lane panels at high settings.
- Very small editor sizes.
- The in-app version label still reads v0.7.6 (`PnordeProjectVersion.h` untouched on
  purpose, since it also carries state-compatibility numbers).

## Ideas for the next GUI stage (from the audit)
- Split `PluginEditor.cpp` (10k lines) into per-area components.
- Cache static lane layers; attach an OpenGL context for 60 Hz glow compositing.
- Pre-rendered glow sprites instead of stacked rounded-rect blooms.
