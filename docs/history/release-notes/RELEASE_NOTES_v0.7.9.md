# PNORDE v0.7.9 — HPPD Nodal (candidate)

Built on v0.7.8 (its notes: `RELEASE_NOTES_v0.7.8.md`).
**No MIDI engine, scheduling, chord or musical-data changes.** No new automation
parameters. Projects gain one extra saved text field (`PnordeHppdConfig`). Older
projects load with the starter patch.

## Footer: a grouped two-row grid
The footer uses the same layout maths at every window size:

| Rule | Value |
|---|---|
| Row height | bh = clamp(3% of window height, 23, 30) px |
| Row gap | bh / 4 (5–8 px); the two rows are centred in the footer band |
| Gap inside a group | 5 px |
| Gap between groups | G = clamp(1.25% of width, 10, 24) px (wider than in-group gaps, so groups read as groups) |
| Credit width | clamp(15% of width, 130, 240) px, right margin |
| Action cluster | centred in the free space between the left group and the credit |

- **Left group:** MIDI OUT selector and R button on row 1. The darkness meter sits
  under them with the same left and right edges. The R button now uses the same
  colours as the other buttons.
- **Actions:** SAVE / LOAD / PRESET DIR, then GENERATE / PAUSE / RESET. They
  form one centred row when there is room and stack 3 × 2 when there isn't.
- **Utility column:** zoom toolbar and settings on row 1, the new **HPPD** button
  under them (same width).
- **Zoom toolbar:** the `<` / `>` arrows and the step readout are sized from the
  toolbar's real width, so the `>` is no longer cut off.
- **Credit lockup:** "DESIGNED BY" sits directly above "LДNTERNS", right-aligned
  to it. The label is 0.382 × the wordmark size (golden-ratio type scale). The
  lockup spans both rows, so the two lines read as one unit.
- `test_v0708_layout` now also checks, at 558 window sizes:
  - the meter is under MIDI OUT and R;
  - HPPD is under zoom and settings;
  - the credit spans both rows;
  - the action cluster is centred.

## HPPD v2: nodal, sacred-geometry and 4D visuals
The old HPPD effects are retired (`Source/PnordeVibes_v1_retired.txt`, not compiled).
The HPPD controls left Settings. They now live on the footer **HPPD** button:
- click its light to switch HPPD on or off;
- click the rest of it to open the panel (movable, like the other popups).

### Modes
| Mode | What it draws | How it follows the sequencer |
|---|---|---|
| NODAL WEB | Each lane is a node on its own orbit | Orbit speed follows each lane's own rate, so polyrhythms become visible orbits. Lanes that fire together get a glowing link. |
| TESSERACT | 4D hypercube (16 vertices, 32 edges), rotated in 4D and projected | Lanes own edges. Hits rotate the XW / YW / ZW planes. |
| HYPERCRYSTAL | 24-cell (24 vertices, 96 edges) | Same as TESSERACT, on a denser crystal. |
| METATRON | Metatron's Cube (13 nodes, 78 lines) over Flower-of-Life circles | Each lane lights its own circle. |
| CLIFFORD KNOT | A (p, q) torus knot on the 3-sphere | p and q come from your lane lengths (forced coprime), so changing a lane length changes the knot. Lane beads ride along it. |

### Effects (EFFECTS and COLOUR tabs)
- **Motion:** SPEED.
- **Feedback:** FEEDBACK, FB ZOOM, FB SPIN. The last frame is fed back into the
  next one, so the geometry leaves psychedelic trails and tunnels.
- **Wriggle:** WRIGGLE and WRIGGLE RATE (8 beats down to 1/16). Sine waves burst
  through the lines on tempo: each burst peaks exactly on the beat or bar, then decays.
- **New effects:**
  - **SYMMETRY:** kaleidoscope folds, 1–12.
  - **PRISM:** chromatic red/cyan split.
  - **SPARKS:** particles thrown off by hits.
  - **BEAT BLOOM:** soft radial light on each beat, capped so it never floods the screen.
  - **4D DEPTH:** how strong the 4D perspective is.
  - **LIGHT RADIUS:** the size of the lane lights.
- **Colour:**
  - separate hues for nodes, links, feedback and sparks, plus saturation;
  - "Follow theme colours";
  - "Lane lights": each lane lights in its own lane colour.

### Lane patching: see which lanes are firing, and when
- **LANE PATCH:** 8 patch slots. Each is *source → target × depth*.
  - Sources: any of the 21 lanes, CHORD, BEAT, BAR or RANDOM.
  - Aspects: VALUE, HIT, PHASE or GLIDE.
  - Depth: −100% to +100%.
- **Live feedback:** each slot has a meter. Each knob shows a modulation ring in
  the colour of the lane that's driving it right now.
- **XY PADS:** 2 slots that take one signal for X and another for Y. Examples:
  - glide amount × vibrato depth;
  - SLIDE × AFTERTOUCH;
  - BEAT phase × BAR phase.

  Each slot moves ORBIT CENTRE, FEEDBACK DRIFT, PRISM ANGLE or 4D TILT, with
  smoothing. A scope draws the XY trail, so the repeating figures your
  polyrhythms make are visible.
- **STARTER PATCH** restores the default patch:
  - SEQ hits → feedback;
  - VELOCITY → sparks;
  - PITCH → link hue;
  - OCTAVE hits → wriggle;
  - SLIDE × AFTERTOUCH → orbit;
  - BEAT × BAR → drift.

### Performance, memory and the GPU
- On Windows, JUCE 9 draws with Direct2D, so every image and stroke is GPU-drawn.
- The feedback effect uses two frames at about one third of the editor size
  (at most 640 × 416, about 1 MB each), swapped back and forth.
  - Feedback is done as a GPU image transform.
  - No pixels are read back to the CPU, and nothing is allocated per frame.
- Lines are grouped by light and brightness (lane × 4 levels), so a frame needs
  a few dozen stroke calls, not hundreds.
- Sparks come from a fixed pool of 128.
- The RATE slider (1–60 fps) still limits the frame rate. When HPPD is off,
  nothing renders. While the panel is open, only the signals are tracked, so the
  meters still move.

### Previews
`docs/screenshots/hppd_v2/` has one render per mode, made by a developer tool
(`tools/hppd_preview.cpp`, off by default: `-DPNORDE_BUILD_HPPD_PREVIEW=ON`).
The tool drives the real renderer with a simulated 120 BPM polyrhythm.

## Tests
- New `tests/test_v0709_hppd.cpp`:
  - tesseract 16 / 32 and 24-cell 24 / 96 (every vertex has degree 8);
  - 4D rotations keep length; the knot stays on the 3-sphere;
  - knot windings are always coprime;
  - lane-value normalising;
  - modulation clamps, and hues wrap;
  - XY maths;
  - wriggle bursts peak on boundaries;
  - the save format round-trips and tolerates junk.
- Footer tests updated for the new grid.
- `Build-And-Test.ps1 -BuildFolder build-v079`: 74 PASS, 0 warnings.
