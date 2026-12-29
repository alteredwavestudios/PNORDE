# PNORDE v0.8.1 - HPPD LIFE (candidate)

## Ableton won't quit / freezes on exit
- Fonts are now released when the last PNORDE window closes. Before, they were
  freed by Windows at the very end of unloading, after JUCE had shut down.
  That can deadlock a host.
- The external MIDI OUT worker thread only starts once you pick a MIDI OUT
  port. Before, every PNORDE instance started one, even when unused.
- The editor closes in a safe order: stop the timer, close any open menus,
  cancel any file dialog, then detach the look-and-feel.
- Shutdown log: every load and close writes steps to `%TEMP%\PNORDE_shutdown.log`.
  If a host ever freezes, the last line shows where it stopped.
- New `scripts\Test-HostLifecycle.ps1` acts like a DAW. It loads PNORDE, plays,
  opens and closes the window on every HPPD shape, deletes the plug-in, then
  runs three instances at once, twice. It fails on a hang, a slow close, or
  memory, thread or GDI growth.
  v0.8.1 result: PASS (no hang, -1.5 MB between the two three-instance passes).

## HPPD
- Three new shapes (nine in total), shown as two rows of buttons:
  - FUNGAL HALL: an endless breathing cave. Fractal mushrooms, unfurling ferns
    and golden-angle flowers sprout as you walk. The walls carry living vein tiles.
  - STAR FLEET: a low-poly space battle. Each lane is a ship. Hits fire lasers
    and shockwaves. A planet and a dreadnought sit in the backdrop.
  - MACHINE CORE: meshing cogs that ratchet with SEQ, over a circuit board.
    Data pulses run along the traces when lanes play.
- The shape tour is now OFF by default (MORPH = OFF). Melody no longer changes
  the shape unless you tick "Melody changes shape" on the LOOK tab. NOTE FEEL
  still colours and moves the current shape.
- New CAMERA MOVE knob with ten styles: AUTO (picks a new move each shot),
  DRIFT, ORBIT, DOLLY, CRANE, HANDHELD, FLY THROUGH, SPIRAL, VERTIGO and WHIP PAN.
- New DENSITY knob: how many plants, ships, cogs and traces.
- LOOK tab now has 30 knobs. The LFO rate read-out no longer sits under its slider.
- Variations now include the new shapes. Only ETERNAL RETURN tours shapes.

## Code
- Plain-English comments for newcomers in the HPPD files, the shutdown path
  and the new tools.
- Tests: 78 PASS (new PnordeV0801HppdTests) plus the host lifecycle test.
