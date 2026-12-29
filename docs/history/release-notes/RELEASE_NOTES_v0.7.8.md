# PNORDE v0.7.8 — Layout Foundation (candidate)

GUI-only release built on v0.7.7 (its notes: `RELEASE_NOTES_v0.7.7.md`).
**No MIDI engine, scheduling, chord or saved-musical-data changes.**
Parameters and saved-project schema are unchanged.

## Layout system
- New `Source/PnordeLayoutGeometry.h` (JUCE-free) owns header, lane and footer
  geometry. One outer margin, M = clamp(2% of width, 20, 40) px, is shared by
  the header, the lane panel and the footer, so nothing runs to the window edges.
- The lane panel is centred between the margins for every page size (8–32 steps).
- Minimum window is now 960 × 760. Below about 1250 px wide the header switches
  to a compact two-row layout with inline captions (OCT / KEY / SCALE / CLOCK,
  BEND / BPM), and the footer stacks into two rows. Controls never overlap.
- `tests/test_v0708_layout.cpp` checks this at 558 window sizes
  (960–2800 wide, 760–1620 tall): no overlaps, shared margins, captions inside
  the header band.

## Lanes
- CHORD and PROGRAM lanes now match the standard lanes: same backdrop (outline on
  hover only), same length box, same chamfered page buttons, same step-number
  font and same column strips.
- Cell values shrink to fit their cell rather than overflowing (PITCH `-12.0`).
- The PITCH/OCTAVE zero line no longer strikes through the value text.

## Light / dark text rules
- New WCAG contrast helper `PnordeStyle::readableOn()`. Button text, combo-box
  text, page-button glyphs, cell values, toggle labels and the BPM box pick a
  colour that stays readable on the actual surface behind them.
- This fixes the CHORD window mode buttons (RECORD/BUILD, SIMPLE/ADVANCED) that
  changed font weight and colour between light and dark themes.

## Popups
- Every popup window (CHORD, Euclidean, Groove, Composition, Settings…) can be
  moved by dragging its top strip; double-click the strip to re-centre.
- Soft two-layer drop shadow and hairline frame; the background is no longer dimmed.
- Darkness is no longer lifted behind an open popup. Only the panel itself is
  excluded, so the background looks the same with or without a popup open.

## Darkness meter
- Compact moon + 12-segment meter in the footer (right side). Click or drag to
  set, mouse wheel ±3 %, double-click resets to 0. It tracks the Settings
  slider and is active while Dark mode lighting is on.
