# PNORDE v0.7.6 — Code & Design Audit

*Audited 2026-12-20 against `PNORDE_v0.7.6_VOICING_LIBRARY_RECALL_CANDIDATE` (Windows build + tests marker present).*

## TL;DR

| Area | Verdict |
|---|---|
| Real-time MIDI engine | **Solid.** No locks or allocations in `processBlock`, active chord notes tracked for note-offs, program switching off the audio thread. Leave it alone. |
| State / presets | **Solid but boxed in.** Validation is careful; the 27-bit packed builder recipe has **no room to grow** (see C-1). |
| Chord builder → naming | **Incoherent.** Three separate chord "vocabularies" disagree. Measured: **37 % of builder chords show as `4N/5N/6N` on the grid**, 80 % show a different name than the builder printed. |
| Voicings | **Built on the wrong foundation.** Voicings operate on a "root-position + tensions stacked an octave up" list, not on a close-position chord, so Drop 2 / Rootless / Cluster give unidiomatic results. No voice leading between steps. |
| GUI | **Functional and characterful, structurally heavy.** 10 k-line editor, full-window software repaint at 24–60 Hz, no cached layers. Very achievable to make it "cybernetic" without losing the animation language. |

---

## 1. Measured chord coherence (harness)

`docs/audit/chord_coherence_harness.cpp` enumerates **every** valid (quality × extension mask × root) the builder allows, then runs the result through the same `PnordeChordNaming::detect()` the grid uses. Full output in `chord_coherence_output.txt`.

```
Builder chords (inversion 0):        2304
  grid shows 'N' fallback:            852   (37%)
  grid name != builder name:         1836   (80%, some is spelling only)
Advanced voicings evaluated:        31560 valid, 2640 invalid
  unnamed on grid:                  10381   (33%)
  grid root != chosen root:         11910   (38%)
```

Representative root-C disagreements (builder → what the grid cell shows):

| Builder says | Grid says | Why |
|---|---|---|
| `CΔ7(♯11)` | `5N` | No Lydian pattern in the detector |
| `C13(♯11)` | `7N` | No 13♯11 pattern |
| `C7♭5` | `C7♯11` | Builder & detector disagree on ♭5 vs ♯11 |
| `C7♯5` | `C7♭13` | Same issue for ♯5 vs ♭13 |
| `CΔ13` | `Am9/C` | Bass-root bonus only applies when 3rd+7th match pattern exactly |
| `Cm11` (7+11, no 9) | `F9sus4/C` | Builder says "highest subsumes", detector needs exact set |
| `C6/9` (6 + 13 only!) | `C6` | **Builder bug**: label `6/9` printed with no 9 (see B-2) |
| `Csus2` + 9/11/13 | `G9sus4/C` | **Builder bug**: sus qualities ignore extensions in label |
| `C7sus4(♭9)` | `A♯m6/9/C` | Phrygian-dominant shape not in detector |

**Root cause:** there are three independent harmony vocabularies:

1. `PnordeChordBuilder::recipes` + `PnordeChordExtensions` (generator, flat spellings, builder labels)
2. `PnordeChordNaming::patterns` (detector, sharp/flat by bass, 48 hand-listed masks)
3. `PnordeCompositionEngine::Chord` / `CompositionV2::jazzTarget` (melody generator's hard-coded ii-V-I, blues, etc. — unaware of the CHORD lane)

### Recommendation C-0 — one harmony core

Create `PnordeHarmony.h` (pure C++17, testable) with a single **chord-formula table**: `{intervals mask, required tones, optional tones, canonical symbol, aliases, family}`. Then:

- The builder *generates from* the table.
- The detector *matches against* the same table (exact, then "optional-tone omitted", then "added tension" scoring), so anything the builder can make, the grid can name. Make the harness above a CTest that **requires 0 `N` fallbacks for builder output**.
- When a step has a valid builder recipe, show the **recipe symbol** on the grid; use detection only for recorded/legacy chords.
- Composition generators read harmony from the CHORD lane (or a shared progression) instead of private ii-V-I tables.

---

## 2. Chord builder bugs (concrete, cheap to fix)

| ID | File | Issue |
|---|---|---|
| B-1 | `PnordeChordBuilderState.h` | Packed int: quality 4 bits (15 of 16 used), voicing 5 bits (21 of 32), extensions 9 bits (9 of 9). **You cannot add one more extension, and only one more quality,** without a format change. See C-1. |
| B-2 | `PnordeChordExtensions.h:139` | `Major6`/`Minor6` with *any* of 9/11/13 is labelled `6/9`/`m6/9` — e.g. C6 + 13 → "C6/9" with no D. |
| B-3 | same | `Major`/`Minor` + 9 + 13 → `add13`, hiding the 9 ("add" chords don't subsume). |
| B-4 | same | `Sus2` / `Sus4` + extensions keep plain `sus2`/`sus4` label. |
| B-5 | same | `Flat5` + `Sharp11` both allowed (same pitch class, different octave) while `Sharp5` + `Flat13` is blocked — inconsistent. Same for `Sus4`+`11`, `Sus2`+`9`, `6`+`13` (pitch-class duplicates). |
| B-6 | `PnordeAdvancedVoicings.h` `addBass` | Strips at the *first* `/`: `C6/9/E` + bass D → **`C6/D`**. And if bass == root on an inversion, the old slash survives: `C/E` + bass C → **`C/E`**. |
| B-7 | `PnordeChordExtensions.h` | Diminished, half-diminished and augmented get **no** extensions (no ø9/ø11, °Δ7, +Δ7, 7♯5♯9 via aug). Missing qualities: Δ7♯5, 7♭5 as a quality, power chord, add♯11/Lydian triads, m7♭9 (Phrygian), quartal-by-design. |
| B-8 | `PnordeChordBuilder.h` | Roots always spelled with fixed flats/sharps (`D♭ E♭ F♯ A♭ B♭`); detector uses a different rule. Neither is key-aware (e.g. F♯ major in key of D♭). |
| B-9 | Editor `createPreviewChord` | Bass octave hard-coded to `2`; inversion is forced to 0 whenever an advanced voicing is chosen (can't do "Drop 2 of 1st inversion"). |
| B-10 | `PnordeCompositionV2.h:340` | Bebop: `(current+next)/2` averages *pitch classes* (11 and 0 → 5), producing an unrelated passing note. |

### C-1 — Recipe storage v2

Replace the single packed `int` with a small versioned `ValueTree` child per step (or a 64-bit value with a version nibble):

```
<ChordRecipe v="2" q="Dominant7" root="7" voicing="Drop2" inv="1"
             ext="9,13" bass="none" bassOct="2" spread="0" topNote="-1"/>
```

Keep reading the v1 `int` for back-compat; write v2 going forward. Store names, not indices, so reordering lists can never corrupt saves.

---

## 3. Voicings — why they "don't fully cohere"

### 3.1 Wrong starting shape
`PnordeChordExtensions::generate` builds: **root-position 7th chord in octave 3 + tensions at +13…+21 semitones**. Every advanced voicing then reshapes *that*. Examples from the harness:

```
G13 "close":   55 59 62 65 69 76      (G B D F | A E)  ← tensions an octave up
G13 Drop 2:    55 57 59 62 65 76      (G A B D F E)    ← G-A-B cluster in the bass
G13 Rootless A:59 62 65 69 76  span 17                 ← real Rootless A spans ≤ 9–10
E major guitar:56 59 64               (G♯ B E, 3 strings) ← should be 6-string open E
```

Drop-2/Drop-3/Drop-2+4 are defined on **4-note close voicings**. Rootless A/B are defined as specific 4-note shapes (3-5-7-9 / 7-9-3-5, with 13 replacing 5 on dominants). Applying the textbook rule to a 6-note spread produces muddy or impractical results.

**Fix:** introduce a canonical step: `choose voice set (which tones, by priority) → close position under a target top note → apply voicing transform → place in register`. Tone priority per family: 3 & 7 > altered tensions > 9/13 > root > 5.

### 3.2 Guitar/ukulele search
- Forbids repeated pitch classes, so idiomatic shapes (open E: E B E G♯ B E, barre chords) are impossible.
- Doesn't reward the root in the bass, nor penalise inner muted strings (strings 1-3-5 is "fine").
- Window loop allows open strings in any window — OK, but no preference for CAGED-type grips.

**Fix:** allow doublings (cap at 2 per pitch class), score `+bass is root (or chosen inversion)`, `-inner mutes`, `-span`, `+contiguous strings`, and keep a small hand-authored shape table (E/A/C/G/D CAGED forms, drop-2 string sets 1-4/2-5/3-6) as candidates before the brute-force search.

### 3.3 No voice leading between steps
Each CHORD step is voiced in isolation. The single most "advanced" upgrade is a **voice-leading pass**: for step *n*, pick the inversion/voicing (from the allowed family) that minimises total semitone movement from step *n−1*, with a top-note-smoothness term and register bounds. Offer it as a per-lane toggle `VOICE LEAD: off / smooth / top-line`. Pure function → easy to test.

### 3.4 Scale-follow mangles chords
`PnordeChordTransform::pitch` quantises **each chord note independently** to the current scale. A Cmaj7 recorded in C followed into a different mode can collapse or change quality, and duplicates are silently dropped. Prefer **diatonic transposition by scale degree** (move each voice by the same number of scale steps), falling back to quantise only for non-diatonic tones.

### 3.5 "Stored patterns": there is no progression layer
The CHORD lane stores per-step note lists; there's no progression vocabulary. Suggested additions (all GUI-thread, writes ordinary chord steps):

- **Progression library** in Roman numerals, key-relative: I–V–vi–IV, ii–V–I (major/minor), i–♭VI–♭III–♭VII, Andalusian, Royal Road (IV–V–iii–vi), backdoor, Coltrane cycle, modal vamps (Dorian i–IV, Mixolydian I–♭VII), Lo-fi Δ9 chains, trance i–♭VI–♭VII–i.
- **Functional substitutions** menu on a step: tritone sub, relative/parallel swap, secondary dominant, sus-resolution, modal interchange.
- **Generator**: Markov/weighted graph over functions (T/PD/D) with genre profiles that already exist in `GenreProfile`.
- Composition V2 melody generator then reads its targets from these chords.

---

## 4. GUI audit & "cybernetic" modernisation plan

### 4.1 Current state
- `PluginEditor.cpp` is **10,056 lines** with ~10 inline component classes (`PnordeChordRecorderPanel` alone is ~1,000 lines). Hard to restyle consistently.
- Full-window software painting; timer at 24/30 Hz, up to 60 Hz with HPPD. Lane backgrounds, step strips and grid are redrawn every frame; there's dirty-row tracking only when lights are off.
- No `OpenGLContext`, no `setBufferedToImage`, no cached static layers.
- Colours flow from `ThemeDefinition` + `pnordeNormalLaneColours` (good single source), but geometry is all magic fractions of `h` (`h * 0.105f`, `h * 0.018f` …) scattered through paint code.
- Two separate `static` Audiowide typeface loads (lines ~4857 and ~5935); body text uses default sans; chord symbols use Segoe UI Symbol.
- Palettes are pastel/Japanese-print themed; half are light themes.

### 4.2 Keep
Audiowide logo/identity font; the Lights model (fast attack, exponential release, lane-coloured bloom); per-lane clocks driving animation; HPPD/Vibes; theme IDs (saved in presets).

### 4.3 Proposed direction — "HUD / cybernetic"

**Design tokens (new `PnordeStyle.h`)**
- Spacing scale (4/8/12/16/24), radii (2 for cells, 6 for panels — cyber UIs use *tight* radii or chamfers), stroke widths (1 px hairlines, 1.5 px active).
- Replace `h * 0.0xx` constants with a layout grid computed once in `resized()`.

**Typography**
- Keep Audiowide for logo, section headers, lane names.
- Add one embedded monospace/technical face (OFL licensed, e.g. *JetBrains Mono*, *Share Tech Mono* or *Rajdhani*) for numbers, step indices, BPM and readouts — tabular figures stop jitter while values animate.

**Surfaces**
- Chamfered (45° cut-corner) panels via a `Path` helper, 1 px outer hairline + faint inner hairline.
- HUD corner brackets on the active lane and on popups instead of full outlines.
- Subtle scanline / dot-matrix texture baked once into a cached image per theme (not per frame).
- Glass panels: darkened backdrop + 1 px top highlight; no heavy drop shadows.

**Light language (evolve, don't replace)**
- Keep the attack/release envelope, but render bloom from a **pre-rendered glow sprite** (one radial-gradient image per lane colour, cached) instead of stacked `fillRoundedRectangle` calls — cheaper and softer.
- Playhead: thin vertical "laser" with a short trailing gradient tail.
- Step trigger: cell edge flash + 2-frame chromatic offset (RGB split) at high darkness only.
- Readouts: number "ticker" interpolation when values change.

**Themes**
- Add 3–4 cyber themes appended after ID 11 (so saved IDs stay valid): e.g. *Ghost Grid* (near-black, cyan/magenta), *Phosphor* (green CRT), *Chrome Dusk* (graphite + amber), *Ice Circuit* (deep blue + white). Light themes stay for users who want them.

**Performance foundation (do this first)**
1. Split the editor into components: `HeaderBar`, `LaneView` (one per lane), `ChordLaneView`, `FooterBar`, `ChordBuilderPanel`, each its own `.cpp`.
2. Static layer per lane (backdrop, grid strips, labels) cached in an `Image`, invalidated only on theme/size/data change; animated layer paints on top.
3. Attach a `juce::OpenGLContext` to the editor (Windows) — compositing glow sprites at 60 Hz becomes cheap.
4. Repaint only lanes whose clock ticked.

### 4.4 Chord builder panel UI
- Show a **mini keyboard / staff** preview of the actual notes (with omitted/added tones coloured) — this alone will expose the coherence issues above.
- Show the voicing's note count and span; grey reasons ("needs a 7th", "> 6 strings").
- Audition button (send preview notes to output while held).
- Guitar/uke: a small fretboard diagram of the chosen shape.

---

## 5. Engine / plumbing notes (low priority)

- `setChordNotes` writes per-voice atomics with a zero-count guard. The audio thread can, in rare timing, read a chord mid-update; invalid `-1` voices are skipped and note-offs use the *sent* list, so no stuck notes — acceptable. A double-buffered chord slot with a sequence counter would make it airtight.
- All chord voices fire at the same sample with one velocity: a **strum/spread (ms) + velocity curve** per chord step would add realism (pairs naturally with the guitar voicings).
- Bass "pedal" retriggers with every chord (documented); a true held pedal still needs note-off design.
- Test suite is large and good; add the coherence harness as a CTest with thresholds that tighten as C-0 lands.

---

## 6. Suggested order of work

1. **Quick fixes** B-2, B-3, B-4, B-6, B-10 + show recipe symbol on grid for built chords. (small, safe)
2. **Recipe storage v2** (C-1) — unblocks everything else.
3. **Unified harmony table** (C-0) + detector rewrite; harness → CTest at 0 `N` fallbacks.
4. **Close-position voicing pipeline** + correct Drop/Rootless definitions; inversion × voicing combinations.
5. **Voice leading** between steps; diatonic scale-follow.
6. **Progression library & substitutions**; composition reads CHORD lane.
7. **GUI split + cached layers + OpenGL**, then the cybernetic restyle and new themes.
8. Guitar shape table + fretboard preview, strum lane.
