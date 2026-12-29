# PNORDE v0.8.2 - HPPD Light (candidate)

Experimental build. Folder: `PNORDE_v0.8.2_HPPD_LIGHT_CANDIDATE`, build `build-v082`.
Previous version kept untouched in `PNORDE_v0.8.1_HPPD_LIFE_CANDIDATE`.

## Why SYMMETRY was slow
Every symmetry fold used to re-draw every line and glowing point of the shape.
SYMMETRY 12 meant 12x the line drawing - about 3x the whole frame cost
(FUNGAL HALL went from ~4.7 ms to ~17.5 ms per frame on the UI thread).

## What changed
* **Stamped symmetry.** With more than 3 folds the lines are drawn once into a
  layer, then that finished picture is stamped round the centre. 12 folds now
  cost about the same as 4. PRISM reuses the same layer (tinted, nudged copies)
  instead of stroking every line twice more.
* **Cheaper lines.** Bevelled joins / flat ends instead of rounded ones
  (looks the same at these widths, less work).
* **QUALITY (HPPD panel, top right):** AUTO (default) / HIGH / BALANCED / LIGHT.
  AUTO watches how much of the DAW's UI thread PNORDE uses and steps down to
  BALANCED (80% resolution, shapes every 2nd frame) or LIGHT (60% resolution,
  every 3rd frame, no extra glow, at most 6 folds) when it's busy, and back up
  when there's room.
* **SHAPES: EVERY FRAME / 2ND / 3RD / 4TH.** Rebuilds the complex geometry less
  often while feedback, bloom, prism, sparks and colour keep moving every
  frame - your idea, and the biggest single saving when you want it.
* **Hidden window = idle.** When Ableton hides the plug-in window (switching
  apps or Live Sets) or it's minimised, PNORDE stops drawing and ticks at 4 Hz.
* **Smaller paint work.** Per-lane drawing loops skip lanes outside the area
  being repainted.
* Both settings are saved with the project (older projects load as AUTO /
  every frame) and the random variations never change them.

## Measured (this PC, renderer only, ms per frame)
| Shape | v0.8.1 default | v0.8.1 sym 12 | v0.8.2 default | v0.8.2 sym 12 |
|---|---|---|---|---|
| NODAL WEB | 1.57 | 5.21 | 1.73 | 2.94 |
| MOSQUE HALLS | 2.87 | 7.88 | 3.05 | 3.75 |
| FUNGAL HALL | 4.67 | 14.44 | 4.72 | 4.74 |
| MACHINE CORE | 2.48 | 8.30 | 2.65 | 3.40 |

Inside a real plug-in host (all of PNORDE's UI, while playing): FUNGAL HALL +
SYMMETRY 12 went from 17.5 ms to 5.6 ms per HPPD frame.

## FXAA?
Not added: the lines are already anti-aliased and the image is smoothly scaled
up, so FXAA would cost CPU on every pixel for almost no visible change.

## The pause when quitting / switching Live Sets
Ableton's own log (`...\Ableton\Live 12.4.17\Preferences\Log.txt`) shows the
pause is its "ExchangeDocument" step (8.4 s in your last session) - the time
Live spends tearing down every device in the set. PNORDE's own steps measured
~0 ms each, but that session's PNORDE log was overwritten, so this version
makes the log useful for proving it either way:
* `%TEMP%\PNORDE_shutdown.log` now keeps history (rolls over at 256 KB) and
  each line has the real clock time - it lines up with Ableton's log.
* Saving/loading PNORDE's state, prepareToPlay, releaseResources and opening
  the editor are logged with how long they took.

## Tests
80 PASS (new: `PnordeV0802HppdTests` - quality and shape-rate settings save,
load, clamp and survive variations). Host lifecycle hang test PASS (9 rounds).
