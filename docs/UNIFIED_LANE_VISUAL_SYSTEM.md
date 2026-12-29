# PNORDE Lane Visual System — v0.6.46

## Why this refactor was necessary

v0.6.45 had two parallel renderers: ordinary lanes used a final HPPD emission pass, while PROGRAM and CHORD used separate foreground text, cells, and rail lighting. On a light theme with a DARKNESS/HPPD dimmer, the *paper remained light* but the actual displayed surface became dark. The special lanes sometimes chose dark text because they looked only at `theme.paper`.

PROGRAM and CHORD pulse rails were also painted **after** leaving the original clip scope in `paintOverChildren`, so their glows could appear over the bottom toolbar.

## Contracts (all lane types)

1. **Theme hue** is the lane's own chosen theme colour, not a fixed RGB value. PROGRAM is lavender, CHORD is a cyan/mint mix, ordinary rows use `pnordeNormalLaneColours`.
2. **Header labels** use `PnordeLaneVisual::drawTitle` and `::title`, which evaluate BOTH inherent paper brightness AND effective HPPD dimmer strength. No extra per-lane text-contrast formulas.
3. **Step header numbers** use `PnordeLaneVisual::number` and brighten on the active playhead. Distinct lane hues are retained.
4. **Cell identity** uses accent-based ON/OFF colours, `--` outside active length, and full-width cell backlights behind all values. PROGRAM and CHORD use `::auxCell` for active/hover/filled state; ordinary parameter bars are still drawn to match their data type.
5. **After-dimmer restoration** uses `::reilluminate` for auxiliary cells; no full brightness overlay independent of the darkness setting. `PnordeVisualPolicy` supplies the numerical contrast/relight policy in a JUCE-free header with a regression test.
6. **Rail glows** share `PnordeLights`; auxiliary rails use `::rail` and must only be painted inside `ScopedSaveState + reduceClipRegion` for the working-area viewport.
7. **Z-order:** the work area ends at 91.8% of the editor height; the fixed footer is separate. All effects that belong to a lane (rail glow, cells, playhead, numbers, markers) stay clipped in the 11.0%–91.8% region. Never solve this by repainting opaque footer rectangles in `paintOverChildren`, which would conceal native toolbar buttons.
8. **Clocks:** existing `PnordeClockDial` objects remain the shared widget for all lane types; this release does not rewrite clock arithmetic or the audio thread.
9. **Hover:** `PnordeLaneVisual::laneBackdrop` uses the existing Bézier ease for all lanes.
10. **Save compatibility:** no processor or project schema changes. Pure rendering refactor.

## Regression matrix to verify inside Ableton

Test each of the **12 existing themes**, at HPPD/experimental darkness **off, 0%, 35%, 65%, 100%**, while stopped and playing. For each theme check ordinary / PROGRAM / CHORD: header text, step numbers, ON and OFF cells, `--`, active playhead, lane length box, clock dial, rail pulse, marker, hover glow. Scroll CHORD/PGRAM to the lower boundary and ensure no rail, glow, or marker draws over the footer. Also check long user-created optional lanes and 4/16/32 visible columns. A source-level test cannot prove actual host rendering.

## Changes intentionally excluded

MIDI scheduling, playback order, chord recording, probability, Quick Program changes, MIDI clock, preset/state serialisation, and undo/redo.
