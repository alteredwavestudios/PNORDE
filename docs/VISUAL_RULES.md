# PNORDE lane visual contract — v0.6.45

The 21 main lanes, PROGRAM, and CHORD obey the same display principles:
The conventional lanes now take their hues from a single `pnordeNormalLaneColours`
function shared by painting, labels, clock controls and animation layers.

1. Colour comes from the selected theme. PROGRAM uses lavender; CHORD uses
   theme cyan with a small sage tint so it is visually distinct.
2. The cell number shows the lane hue, becomes bright at the active beat,
   and remains dim beyond the current end marker.
3. OFF is a subdued tint of that lane colour. An out-of-range cell shows `--`.
4. Cell borders, running progress and lane rails animate only from that lane's
   own transport clock. The rail uses PnordeLights, like the standard 21 lanes.
5. The background/hover halo is drawn under the cell content, while luminous
   labels/rails are painted above experimental darkness.
6. HPPD is a presentation effect: it must not modify MIDI, saved data or clocks.
7. Popups must set their own text/tick/surface colours; never rely on default
   LookAndFeel contrasts, especially on pale themes.
8. Source code must be read as UTF-8 by MSVC. Use ASCII in crucial labels
   unless Unicode symbols are deliberately required.

PROGRAM and CHORD share `PnordeAuxLaneVisual`, which reuses `PnordeLights`
for their rails. Do not create another special-purpose animation code path.
