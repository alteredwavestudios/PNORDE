> Replaced in v0.11.0 by the RHYTHM window (METHOD > EVEN SPREAD). Kept as history.

# PNORDE v0.6.30 — Euclidean generator candidate

This is **not** the planned Melody/Composition Engine 2.0 overhaul. The v0.6.29 generators remain unchanged in this isolated candidate.

## Musical behaviour

- Select **GENERATE**, then **EUCLIDEAN RHYTHM...**.
- **STEPS** controls the length of the rhythm's repeating cycle (1–128).
- **PULSES** controls the number of active steps in that cycle (0–STEPS).
- **ROTATION** moves those pulses around the cycle.
- **SET SEQ LENGTH TO STEPS** is off by default. With it off, the new Euclidean cycle repeats across the original SEQ lane length; with it on, the SEQ lane's length becomes STEPS.
- The pattern is **preview-only** until **APPLY**. The main SEQ row shows a coloured candidate overlay, but neither audio MIDI output nor stored steps are touched until APPLY. This keeps cancellation safe even while Ableton is playing or switching programs.
- **CANCEL**, clicking outside, or selecting a new panel closes the generator and discards the uncommitted preview.
- **APPLY** changes only the original SEQ lane's on/off steps and optionally its length; it leaves SEQ clock, lane rotation, start step, probabilities, PITCH and every other lane alone. APPLY is recorded as one undo action.
- **PANEL OPACITY** controls its painted background independently of MIDI. The overlay is contained inside PNORDE's own editor window. It does not open an external native window and is compatible with the host's plugin window management.
- The interface draws glows in the active theme's accent colours, brightening whichever control was just adjusted.
- A future **Toaster Mode** can disable transparency by calling `setTransparencySupported(false)` on the panel. The current candidate does not implement Toaster Mode itself.

## Technical safeguards

The rhythm generator is a JUCE-independent fixed-array function. It runs only from the editor on the message thread, never in the audio callback. There are no new MIDI messages, MIDI queues, timers or host automation parameters. Plugin code/manufacturer/bundle identity are unchanged. Saved-state schema is unchanged (build compatibility marker stays at 625).

The existing v0.6.29 **monophonic MIDI engine and all old generator recipes** are left in place. New tests check exact pulse counts, circular spacing, rotation and 128-step bounds.

The floating panel's preview doesn't change live engine state, by design. Audio uses the new rhythm only after APPLY.

## Acceptance tests in Ableton

1. Load v0.6.30 in a disposable Ableton set; confirm existing v0.6.29 projects open normally.
2. Open GENERATE → EUCLIDEAN RHYTHM; move all three sliders and inspect coloured candidate marks over SEQ.
3. Adjust panel opacity. Switch a light/dark PNORDE theme, reopen; verify legibility and theme colours.
4. Press CANCEL / click outside; verify MIDI and SEQ gates are unchanged.
5. Apply E(8,3), with SEQ length preserved, then undo and redo; verify unrelated pitch, velocity and clocks unchanged.
6. Enable SET SEQ LENGTH TO STEPS and apply E(13,5); verify SEQ length becomes 13.
7. Try E(16,0), E(16,16), E(128,55), and rotation beyond one page.
8. Check Program Changes, transport stop/reset, saved/loaded Quick Programs, and regression suite.
