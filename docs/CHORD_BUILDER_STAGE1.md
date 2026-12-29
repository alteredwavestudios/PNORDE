# Chord Builder architecture — v0.7.0 Stage 1

## UX

The existing recorder remains untouched in its own RECORD MIDI tab. BUILD CHORD is a visual scaffold; Simple shows Type, Root, Voicing, and Advanced shows Type, Root, Extensions, Voicing. The mode only affects builder UI, stored computer-locally, not in DAW project state. Current notes remain unchanged when tabs/modes are switched. Switching away from an active MIDI capture explicitly finishes and saves that take. Closing retains the configurable v0.6.49 auto-save/cancel semantics.

## Next versions

- v0.7.1: implement chord recipe generation on the editor thread. Preview must be non-destructive, with explicit Apply Chord and Undo.
- v0.7.2: modular Add Column and ordering.
- v0.7.3: extensions, alterations, and key/scale filtering.
- v0.7.4: rootless A/B, shells, drop voicings and voice count.
- v0.7.5: Bass/Pedal optional column, retriggered; v0.7.6: sustaining pedal scheduling.

Do not alter the VST3 ID, parameters, note state schema or host-facing MIDI event scheduling for this release.
