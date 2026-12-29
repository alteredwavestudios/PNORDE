# PNORDE — v0.6.48 chord-name display policy

This is a **read-only naming system**. MIDI chords and saved voice arrays never change because of a label.

## Detection pipeline

1. Retrieve stored MIDI pitches (up to 12), per-cell semitone/octave offsets, key and scale-follow settings.
2. Use the same `PnordeChordTransform::pitch` function as playback. Deduplicate notes that scale quantisation merges. Drop out-of-range voices, as playback does.
3. If follow-scale requests fractional microtonal tuning for any note, show `MIC` (a *mode indicator*, **not a claim of true per-note microtonal playback**: current chord output rounds to integer MIDI note numbers).
4. Analyse pitch-class interval masks against conservative triad/7th/6th/add/sus/9th/11th/13th/alteration templates. Prefer plausible bass-root matches, and permit omitted perfect fifths in extended voicings.
5. Show a compact symbol in the cell (`C`, `Cm`, `CΔ7`, `Cø7`, `G13`, `C7♭9`, `C/E`, etc.) and the original/playback symbol together in the editor.
6. When interpretation is genuinely uncertain, display `nN` (note count) rather than a false confident chord name. Pitches remain playable. Future: editable overrides for rootless voicings / intentional upper structures.

## Typography

UTF-8 source strings (`/utf-8` on MSVC). Use Segoe UI Symbol on Windows, Helvetica Neue on macOS and DejaVu Sans on Linux to support Δ ° ø ♭ ♯. Slightly reduce point size for long names, and fit to one row. `G13` is preferred over `G13(9,11)` when the harmonic information permits the shorter symbol. Display output depends on what the **transformed** chord plays, not the original record alone.

## Tests and limitations

Native C++17 test cases verify common and altered chords, slash basses, ambiguous fallback, scale-follow and non-destructive transforms. The GUI name cache only recomputes when sounding notes change. No third-party dependency at runtime. The existing MIDI engine is left untouched. Verify Windows JUCE glyph rendering and HPPD halo visually before shipping. In general, automated chord naming cannot infer intended root/harmonic function from MIDI pitch classes alone, especially for rootless jazz voicings.
