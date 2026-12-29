# PNORDE advanced voicings — v0.7.5 foundation

## Important: voices do not stop at four!

PNORDE stores **up to twelve distinct simultaneous MIDI notes** in one CHORD step. A base major triad starts with three; a seventh starts with four; adding ninths, elevenths, thirteenths, octave doublings and an independent bass may produce five, six, seven or more distinct MIDI notes. Never truncate an extended chord to four. The MIDI sequencer itself is unchanged; the GUI emits the same bounded chord-note list.

## What v0.7.5 implements now

- Advanced list expands ordinary inversions with jazz shell, rootless A, rootless B, Drop 2, Drop 3, Wide / Spread and Octave Doubling.
- Full-voiced extended chords are preserved under the voicing transforms, except for deliberately reduced forms (shell, rootless) and range/duplicate constraints.
- Optional draggable **BASS** column is hidden by default; `+ COLUMN` shows it. Choose NONE or a pitch class; the app adds one low note to the generated chord and derives the slash-name if appropriate.
- The v0.7.5 Bass column **retriggers with every chord**. A true continuous sustained pedal is postponed until its note-off / transport behaviour can be implemented and validated.
- Saved MIDI chords are unchanged until APPLY; the original recorder is still intact.
- Old four-column computer preferences are migrated by appending the optional hidden fifth BASS column; the new column does not change saved preset schema.
- Simple Mode remains a short list of ordinary inversions. Advanced Mode reveals the longer list; incompatible options are greyed out.

## Instrument-specific voicings — planned, not in this build

Guitar: standard E2 A2 D3 G3 B3 E4 has six strings; a realistic shape needs one note per sounding string, optional mutes, a fret span limit and controlled string ordering. A guitarist often omits chord tones; a seven-note chord **cannot be played as seven separate voices on an ordinary six-string guitar**.

Ukulele: common re-entrant gCEA tuning (G4 C4 E4 A4) typically has four strings with the G string high; invertible jazz keyboard voicings are not necessarily feasible. Four or fewer distinct simultaneous string pitches; chord shapes require fingering/string constraints.

Organ: separate manual/hand registers can produce broad full chords; optional octave doublings may suit drawbar organ presets, but do not automatically treat organ as a guitar shape.

Future voice-leading and strum/pick lanes should use voicing metadata (instrument profile, strings, chord formula, note ordering). They should not infer string order solely from sorted MIDI pitches. Saved MIDI playback should remain instrument-neutral.

## Testing commitments

- Strict C++17 JUCE-free tests cover every legal chord quality, root, compatible tension mask and voicing family; validate unique pitches and [0,127] range.
- Specific cases: G13 six-note full voicing, five-note rootless G13, seven-note G13 doubled, seven-note G13/C pedal.
- Windows must still compile the full VST3 and run the JUCE integration test before installation.
