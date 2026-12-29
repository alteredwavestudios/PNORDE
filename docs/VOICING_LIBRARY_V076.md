# New v0.7.6 voicing architecture

The generator operates entirely on the GUI thread, outside `processBlock`.

* `PnordeAdvancedVoicings.h` contains the named recipe index (append-only), row descriptions and pure arrangers.
* Some recipes reshape *all* voices (Drop 2+4, cluster, organ octave), while others intentionally omit tones (guide tones, shell, string instruments, quartal chain).
* Guitar/ukulele use searches over a bounded fretboard. They cannot represent two notes on the same string, exceed their number of strings, or use stretches greater than a four-fret fretted span. An open string may sound outside that span. The resulting MIDI pitches are not a guitar tablature or a promised fingering chart. Instrument articulation requires later strum/pick scheduling.
* The modal So What recipe is the five-note sequence of intervals [2,7,12,17,21] from the root; it can introduce notes beyond the explicit selected extensions.
* When hiding an optional column, do not erase its value. When a builder is applied, `PnordeChordBuilderState.h` packs the choices into one validated per-step integer; actual note pitches remain separate. 0 denotes no saved recipe.
* This optional property is stored with musical project and per-program state. New raw recordings clear it; copy, duplicate and restore write it after MIDI notes have been published.
* The `ListBoxModel` voicing descriptions use `getTooltipForRow`, not an independent custom mouse tracker. Quartal hints are contextual.

**Future:** explicit guitar tuning/range menus; fingerboard diagrams and voicing ranking; ukulele low-G tuning; organ drawbar registration; proper strum/pick articulation; user-made voicing recipes. None are implied by these first fixed profiles.
