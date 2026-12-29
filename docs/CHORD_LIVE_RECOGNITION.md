# Live chord recognition: design and safety rules

- The input is the set of MIDI notes held in the atomic recording buffer. A note remains in the captured set after Note Off, until Stop or closing the editor.
- The recorder header is drawn inside PNORDE's topmost popup panel; the editor's HPPD foreground excludes that popup region.
- Ordinary named chords are derived on the message thread from their sounded MIDI pitches; no recognition algorithm runs on the audio thread.
- If the **lowest C** is part of C–D♭–E–G–B♭, the root C is strongly supported by the major third E, minor seventh B♭ and flat ninth D♭, so `C7♭9` should win.
- Without C, D♭–E–G–B♭ is also a symmetric diminished-seventh set; it could be a rootless C7♭9, E♭7♭9, G♭7♭9 or A7♭9 depending on harmony. PNORDE keeps the diminished label and displays a suggested rootless reading only as an alternative.
- Do not mistake a bass note for an absolute root: inversion/slash chords must remain possible.
- Name recognition is descriptive and non-destructive; no MIDI pitches or velocities are rewritten to fit a label.
- `MIC` continues to flag microtonal requested tuning, not fully independent microtonal chord playback.
- Closing an open chord recorder from CLOSE or the modal backdrop invokes the same safe finish/cancel operation prior to completing Undo and destroying the panel.
