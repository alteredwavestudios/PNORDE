# PNORDE v0.7.6 — Voicing Library & Builder Recipe Recall (candidate)

## New Advanced voicings
- Guide tones (third and seventh), Drop 2+4, quartal chain, quintal chain, So What modal chord, compact pitch-class cluster, organ block/octave doubling.
- String-aware **Guitar Comp**, **Guitar Shell** and **Ukulele** generators. Guitar uses standard E2-A2-D3-G3-B3-E4 tuning (at most six separate string voices); ukulele uses common re-entrant G4-C4-E4-A4 (at most four). Searches semitone-fret patterns within a four-fret *fretted* span, 0–12 frets, with optional open strings and muted strings. If the selected chord cannot produce a suitable fingering, its voicing is unavailable. String voicings may omit chord tones or extensions when six/four strings cannot contain them; they do **not** reproduce strumming or picking articulations yet.
- The 12-note CHORD storage ceiling remains unchanged; keyboard voicings can still use 5–12 notes. Voice-reduction recipes explicitly omit notes; octave doubling explicitly adds notes.
- Every voicing row has a hover tooltip. Quartal tooltips provide context-sensitive extension suggestions for minor, dominant and other harmonies. Standard `juce::ListBoxModel::getTooltipForRow` and a high-contrast tooltip window are used.

## Stored builder settings
- After **Apply Chord**, a bounded numeric metadata value records the intended quality, root, voicing, extension mask and optional bass on that CHORD step. Existing octave/semitone/follow settings were already stored in musical state and are reused.
- Opening a generated chord now restores the builder selections. This survives preset/host state, Quick Programs, Undo/Redo and CHORD cell copy or pattern doubling.
- A new raw recording, CLEAR or replacing the note data invalidates the old builder recipe. **No guessing:** legacy chords without metadata display a clear 'recorded/legacy' status and keep their notes intact.
- A column being hidden does not remove a previously selected additional bass from the next generated preview. The user must explicitly choose NONE to remove it.
- The serialized field `PnordeChordBuilderRecipes` is optional, fixed-width/bounded, validated before changes are applied, and defaults to zero for older saves. VST3 identity, original MIDI notes and real-time scheduler remain unchanged.

## Deliberate limitations
- Guitar/ukulele arrangements are **playable pitch/string combinations**, not named finger shapes with finger numbers, tablature, pick patterns or verified ergonomic fingering for every hand. An accurate strum/pick lane is a future stage.
- 'So What' introduces its characteristic 9/13 tones even when those tensions were not explicitly selected; the tooltip makes that explicit.
- Quartal/quintal stacks take their tones from selected chord/extension pitches, and can be unavailable until suitable tensions are added.
- Exact builder recipe restoration only works for chords applied with v0.7.6 onwards, not already-saved v0.7.5-generated chords.

## Validation
- 42 JUCE-independent tests passed under g++ with `-Wall -Wextra -Werror`, including v0.7.6's new recipe/voicing tests.
- New v0.7.6 tests also passed under clang++ with strict warnings; check string count, pitch legality, fret assignment and maximum span.
- Windows/JUCE integration tests have been extended for copy, Quick Program save/restore, raw-recording invalidation, malformed state and legacy defaults. **These Windows tests and the full VST3 build have not been run in this environment.**
