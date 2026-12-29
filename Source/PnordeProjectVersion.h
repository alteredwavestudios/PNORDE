// ============================================================================
// PnordeProjectVersion.h - version numbers
// ============================================================================
// WHAT IT DOES
//   The version text (`displayVersion`) is what people see. `build` and `schema` say how a song is
//   stored.
// WHO USES IT
//   the About page, the footer of the panels, saving and loading.
// HOW TO CHANGE IT
//   change displayVersion and release for every release, and add one line to the history below.
// BE CAREFUL
//   leave `build` and `schema` alone unless the saved format really changes.
// Words and the big picture: docs/SOURCE_GUIDE.md
// ============================================================================

#pragma once
// Saved in the host's plugin state (and exported .pnorde presets), not in
// per-machine mutable storage. This header has no JUCE or audio-thread dependencies.
namespace PnordeProjectVersion
{
constexpr int schema = 3;
constexpr int appBuild = 706; // Not shown since v0.25.3 and not raised any more: old tests look at it.
constexpr int build = 625;  // Keep saved-state compatibility marker: NO schema change in v0.6.26
// Human-visible version. The About window and HPPD settings footer share
// this exact value so they cannot accidentally claim different releases.
// Do not confuse it with `build` (saved-project compatibility metadata).
// 0.7.6 adds instrument voicings and optional per-step builder recipe recall.
// 0.7.8 is a layout foundation: shared margins, compact header, movable
// shadowed popups, footer darkness meter and theme-aware text contrast.
// 0.7.9 replaces HPPD with nodal / 4D geometry, lane-patchable effects and a
// footer HPPD panel; the footer is rebuilt on a grouped two-row grid.
// 0.8.0 HPPD v3: morphing shape tour, cinematic camera, mosque halls, LFOs,
// note feel, per-line weights and 20 cycling variations.
// 0.8.1 Ableton-exit fix (fonts released with the last window, MIDI thread
// only when used, shutdown log), FUNGAL HALL / STAR FLEET / MACHINE CORE,
// ten camera moves, shape tour off by default, host lifecycle test.
// 0.8.2 HPPD light: UI-thread cost meter, automatic quality, cheaper
// symmetry, slower geometry option.
// 0.9.0 STRUM: strum / picking / arpeggio patterns under CHORD (LINKED or
// FREE), NOTE REPEAT lane type (ratchets, never shorter than 1/64).
// 0.9.1 PLAYERS: 78 researched patterns on real note values locked to the
// bar, swing, real guitar chord shapes for extensions, KEYS THRU, chord input
// monitor, distinct lane colours, traditional Japanese theme palettes.
// 0.9.2 BAND: genre composer (18 genres) writing chord progressions, mixed
// strum performances (main / variation / fill) and a chord-aware melody;
// CHORD can play on its own clock so chords and melody sound together.
// 0.9.3 COMPOSITION: BAND + COMPOSITION merged; chords OR melody (chord/note
// priority) by default; functional harmony grammar, modal re-spelling,
// whole-progression voice leading, Orchestral / Cinematic / Blues / Gospel;
// HUMAN strum feel, guitar slides, sustain / CC1 / CC11 / aftertouch lanes;
// 39 new scales (jazz 12-TET + experimental equal divisions) on the
// append-only pn_scale_cat parameter; microtonal melodies; KEYS THRU strum opt-in.
// 0.9.4 TUNING: footer OUT (STANDARD / POLY AT / MPE / KEYMAP) + EXPRESS
// (depth, spread, motion, rate, detune, timbre) translated per mode; microtonal
// chords tuned per note (MPE bend / KEYMAP steps + .scl/.kbm export); old
// mood scales retired (exact twins migrate); 9 more equal divisions on
// pn_scale_cat2; MOVE WITH OCTAVE per chord; STRUM EDITOR + MY PATTERNS.
// 0.9.5 CONTROL: COMPOSITION takes YOUR CHORDS (names or Roman numerals,
// FROM LANE) as EXACT / COLOUR / REHARMONISE; VOICING per player (style
// pick, a new one each REROLL, or any that suits the instrument); STRUM
// GROOVE templates (micro-timing + accents per 16th), correlated DRIFT
// humanise, VOICE BALANCE, phrased melody velocities. State-only settings.
// 0.9.6 DRAG: YOUR CHORDS slots (drag from the key's palette, the preview,
// a .mid file); DRAG MIDI out (strum-rendered chords, melody); 8 section
// progressions more per genre; each genre's players get a register + note
// count; MY PATTERNS hardened (NaN / slot clashes between instances);
// strum editor velocity lollipops.
// 0.9.7 FEEL: HUMAN FEEL (timing / velocity / roll / stroke shape / upstroke
// catch / lay back, each AUTO = follows HUMAN); strum editor edits a STRUM
// cell in place, presets become THIS SONG copies (per instance, saved with
// the project); rolls drawn where they sound; COMPOSITION remembers.
// 0.9.8 FLOW: each COMPOSITION player uses its own instrument's strums
// (+ UKULELE, BANJO, MANDOLIN, OUD players; OUD and bowed STRINGS families),
// genre instrumentation data, variations / fills kept close in density,
// meters (3/4 6/8 5/4 7/8 9/8 12/8), 48 new strum patterns (pattern numbers
// now 8-bit: 128.. after MY PATTERNS / THIS SONG), strum-editor hand offsets,
// copy / paste STRUM cells, DRAG MIDI with bends / pressure / pedal / meter.
// 0.9.9 RENDER: DRAG SEQUENCE renders every lane ahead (bars + beats) into
// one MIDI clip (no program changes, no CHANNEL lane); J-Rock, Disco and
// Progressive Rock genres; experimental tuned harmony.
// Old songs without PITCH masks retain all PITCH cells enabled.
// Saved-project schema and host-facing VST3 identity are unchanged.
// 0.10.0 PIANO: PIANO player (two hands) and reworked KEYS; hand-aware voicing
// maths; chord and strum builders drawn as fretboards, keyboards and strum
// arrows; the CHORD lane is opt-in; experimental equal divisions removed (old
// projects open in FREE with their melody pitches kept).
// 0.11.0 RHYTHM: one RHYTHM engine and window instead of the Euclidean, Groove
// and random generators; string tunings and capo; CHORDS | MELODY | BOTH switch
// and a menu button on every lane; copy / paste lanes; cheaper drawing, saving.
// 0.12.0 PROGRESSION: COMPOSITION builds progressions from chord blocks instead of
// typed text (add, move, copy, generate), VOICES joins voices with rope so they
// slide, LEARN shows cadences and shapes, RHYTHM gets a EUCLIDEAN tab back.
// 0.13.0 GUIDE: easier to understand. PLAY in COMPOSITION plays the real strum, also while
// the host stands still (PnordeHearLoop.h); every strum pattern is chosen from pictures
// (STRUM page, or for one chord); small chord pictures get big under the mouse; VOICES
// explains itself and shows every shape and inversion of a chord; MY KEY shows only the
// chords that fit; GUIDE and SHOW ME AROUND explain the windows; EXPRESS appears with a
// CHORD lane (or KEYS), has 12 movements as pictures, HEAR IT, and can move a controller
// too. New host parameters at the end of the list: pn_ex_more, pn_ex_restart, pn_ex_cc.
// Fixed: about one song in 85 was saved but refused when it was opened (PnordeStateLimits.h,
// headerBytes). This version opens those songs, too.
// 0.13.1 SAFE SONGS: short strums no longer sound chopped: NOTE LENGTH (PnordeStrum.h), a slider in
// COMPOSITION and a menu of the STRUM lane. It is saved with the song (PnordeStrumNoteLength); songs
// without it sound as they always did. PLAY and DRAG CHORDS go through the chords exactly as the song
// does (PnordeMidiExport.h). And a song PNORDE cannot read is never lost. The unread data is kept and goes
// back into the song when it is saved (PnordeSongRescue.h), and the window says so and what to do
// now (PnordeNotice.inl). Presets, Quick Programs, UNDO and DRAG say it as well when they cannot
// read something. Saved songs and host parameters are unchanged.
// 0.14.0 STRUM CHOICE: CHORD and STRUM run forwards, backwards, ping pong or random and go along with
// REVERSE; "Play patterns backwards" turns the strums themselves round, too (PnordePlayback.h,
// Performer::backwards in PnordeStrum.h). Arrows on a chord move it a half step, a step in the scale or
// an octave, with voice leading (PnordeChordArrows.h; the strip: PnordeChordStrip.inl; in the CHORD lane:
// PnordeLaneArrows.inl). A click on a chord opens its list of strums with stars, tags and filters
// (PnordeRhythmPicker.inl, PnordeStrumGuide.h). NEW PERFORMANCE plays other strums (PnordeFlow::perform),
// keeps takes and leaves locked chords alone. 143 new strums. Older songs open and sound as before: the
// new settings are only saved when they are used, and an older PNORDE plays a similar strum instead of a
// new one (PnordeStrum::standIn). Host parameters are unchanged.
// 0.14.1 BACK TO NORMAL: METER, the length of DRAG, the tuning of an instrument and the strums of a song
// stay as they are when they are set back to normal in a song that was opened. Until now the old value
// came back the next time (captureCurrentProgram in PluginProcessor.cpp, "onlyWhenUsed"). Nothing else
// changed; songs of all earlier versions open as before.
// 0.15.0 MELODY: a page of its own for a melody on top of the chords. Every note has a job (chord note,
// passing, suspension with its preparation and solution ...), made from the movement of the chords
// (PnordeMelody.h, PnordeComposerMelody.inl). COMPOSITION opens with YOUR CHORDS, the exact shapes of your
// progression (PnordeComposerYours.inl), LEARN with YOUR SONG, and every page keeps its rarer tools behind
// MORE TOOLS. LIKE REAL SONGS writes chords from counted songs (PnordeSongBook.h). When the DAW stops, the
// lanes go back to their first step (STOP: RESET / STAY in the footer). Host parameters are unchanged;
// older songs keep their chords and their melody.
// 0.16.0 BLOCK FIRST: a new song in COMPOSITION starts with BLOCK chords, struck once and held until the
// next chord (PnordeBand::blockStrike). One switch, STRUM PATTERNS, turns the strums on for PLAY, APPLY, LIVE
// and DRAG together (switchStrums() in PnordeComposerStrum.inl); it replaces WITH RHYTHM. The pages are now
// CHORDS, VOICES, STRUM, MELODY, LEARN; their saved numbers are the old ones. LEARN shows how to play the strum
// on your instrument, moving in time (PnordeComposerMyStrum.inl). Songs from before have no "strums" in
// their COMPOSITION memory: that means on, so they stay as they are. Host parameters are unchanged.
// 0.17.0 BASS: a bass line under the CHORD lane that follows its chords. A BASS cell says which part to play
// (root, fifth, third, a step towards the next chord ...), never a fixed note (PnordeBass.h); 21 ideas write
// such lines (PnordeBassLines.h). The BASS tab of RHYTHM (PnordeBassPanel.inl) and a strip under the CHORD lane
// (PnordeBassStrip.inl) show it. A song without a bass is saved exactly as before.
// VARY never gives a pattern that was heard before (PnordeRhythmPanel.inl). MELODY ONLY no longer writes a
// sentence across the chords of COMPOSITION. And SAFETY: no internet library is linked any more
// (PnordeNoInternet.cpp), every loaded value has one place that says how far it may go (PnordeLimits.h,
// PnordeSongGate.h), wrong values are put right instead of losing the song. Host parameters are unchanged.
// 0.18.0 STRUM CARDS: page 3 of COMPOSITION shows one card for every chord (PnordeComposerCards.inl) instead of
// MAIN / VARIATION / FILL and a row of chords; SHOW switches between strokes, tab and shapes. WHOLE SONG moves
// everything by a half step, a scale step or an octave on every page, and PNORDE's lanes go along when they
// still hold the song (PnordeComposerShift.inl, shiftBand() in PluginEditor.cpp). Nothing new is saved in a song;
// what SHOW shows is remembered in the settings of PNORDE (strumCardView). Host parameters are unchanged.
// 0.19.0 FINISHING: your DAW is told when steps, chords or strums were changed, so it asks before it closes an
// unsaved song (PnordeUnsaved.h). INTERFACE SIZE 75 to 150 % (PnordeInterfaceSize.h) and LEFT-HANDED pictures
// (PnordeHandedness.h) are preferences of the computer, never part of a song. PRACTICE in LEARN, YOUR STRUM counts
// you in and gets faster every round (PnordePractice.h). LOAD PRESET has twelve starter songs with chords, strum
// and bass (PnordeStarterSongs.h). A double-click installer (tools/installer). Songs are saved exactly as before.
// 0.20.0 SCORE: with BOTH, the CHORD lane has a VOLUME slider (PnordeChordFader.h). It never changes a stored strum:
// the velocities are scaled on the way out, like an audio fader (PnordeChordVolume.h). Saved per Quick Program, and
// only when it is not 100 %. SHEET MUSIC instead of diagrams (PnordeSheetMusic.h) is a preference of the computer.
// Ukulele, banjo and mandolin are always drawn on their own neck: a chord that fits no hand shows the nearest shape
// (PnordeVoiceLeading.h), and the CHORD lane knows who plays (laneInstrument()). Host parameters are unchanged.
// 0.21.0 LINE: a bass line is a low melody. It lives in SEQ + PITCH like every other line (PnordeBand.h lineKind,
// PnordeRhythmLine.h); the BASS lane of v0.17.0 still loads and plays, but new songs do not get one. Melodies have a
// colour and a way to move (PnordeMelody.h); a song without these settings keeps its melody, note for note. LEARN shows
// string, fret and finger (PnordeFingering.h, PnordeComposerLine.inl). MIDI clips have no gaps in their time any more
// (PnordeMidiExport.h). Host parameters are unchanged.
// 0.22.0 RATCHET: a RATCHET lane splits its own steps (PnordeRatchet.h, drawn by paintRatchetHits()). Its choices are one
// number, saved only when there is such a lane; without that number the lane is the NOTE REPEAT of v0.9.0 and plays by the
// old code. Lanes can get a shape in RHYTHM > STYLES (PnordeLaneShape.h), and there are five new styles with their own
// rolls. In PnordeRhythm.h the dice are thrown in a fixed order, so saved rhythms stay the same with every compiler.
// 0.23.0 COLOUR: chord cells have the colour of their distance from the home chord (PnordeChordColour.h). A lane has a
// BEGINNING marker as well as an end (PnordeLaneMarkers.inl), and can be cropped. A RATCHET cell can have settings of its
// own and up to 128 hits (PnordeRatchet.h Own, PnordeRatchetCell.inl). LEARN sends a CC for your synth (PnordeLearn.h).
// FIT TO GENRE (PnordeGenreFit.h) and FCK MY SH*T UP (PnordeMess.h). All of it is saved only when it is used, so an older
// song is saved letter by letter as before. Host parameters are unchanged.
// 0.23.1 NOTE LENGTH: RHYTHM can play longer or shorter notes (balance()) and its notes can be moved by hand (moveNotes()).
// The name of a chord follows its notes on VOICES (PnordeChordArrows::reread). ACCESSIBILITY (PnordeAccess.h): preferences
// of the computer, never part of a song. No new saved program values; host parameters are unchanged.
// The MACRO lanes of a new PNORDE start at CC 102 (PnordeSafeCC.h); a song keeps the numbers it was saved with.
// 0.24.0 SMOOTH: windows, pages and highlights glide (PnordeMotion.h, PnordeMovement.inl), in step with the screen. While
// music plays the page is kept in layers on the graphics card, and only what changed is drawn (PnordeLayers.h). The theme
// of a song is changed in the footer; SETTINGS sets the one of a new PNORDE. HPPD is hidden until it is switched on in
// SETTINGS (PnordeSecrets.h, a preference of the computer) or a song uses it. Songs and host parameters are unchanged.
// 0.24.1 WILD RATCHET: DIGITAL HARDCORE offers an unlocked RATCHET lane full of machine gun rolls (PnordeWildRolls.h). The
// cog of a ratchet cell sits inside the cell and spins, and the hits shine through the dimmer. Only the text in which RHYTHM
// remembers its window has a new word ("wild="). Songs and host parameters are unchanged.
// 0.25.0 EVOLVE: a cell can play only every 2nd to 8th time around (PnordeRounds.h) and a step of SEQ a little early or late
// (PnordeNudge.h). Every lane has an M to silence it. The MUTATE lane changes other lanes little by little and never touches
// what you wrote (PnordeMutate.h). KEYS: MOVE plays the sequence from the key you press (PnordeKeysMove.h). Chords as Roman
// numerals (PnordeNumerals.h, a preference of the computer). 33 strums in 5/4, 7/8 and 9/8 at the end of the library.
// 24 host parameters are new, at the end of the list: 23 mutes and the LOCK of MUTATE. In a song all of it is saved only when
// it is used, so an older song is saved letter by letter as before. An older PNORDE opens such a song, plays it without the
// new things, and leaves them in it.
// 0.25.1 FOLLOW: PNORDE can play without the DAW, or only while a key is held (PnordeTransport.h). MATCH KEY: all chords of the
// CHORD lane go along with KEY and SCALE, step by step of the scale, so major and minor turn into each other and back
// (PnordeChordFollow.h). The names in the lane always say what you hear, also while a key moves the sequence, and RESTORE
// brings back what is written (PnordeChordHeader.inl). The bottom row has groups, icons and colours (PnordeFooter.inl).
// No new host parameters. In a song the new things are saved only when they are used.
// 0.25.2 CLEAR: COMPOSITION changes one chord at a time, and the next chord makes room when one gets longer
// (PnordeComposerChange.inl). UNDO and REDO cover every setting there, and RHYTHM has both. CHORD and STRUM have CHANCE and
// EVERY Nth TIME (rows 22 and 23 of the cells). Every lane can be moved except GATE ON (PnordeStripPlaces). LEARN has STEADY
// SPEED and a picture that keeps still (PnordeComposerPractice.inl). No new host parameters. In a song the new things are saved
// only when they are used.
// 0.25.3 PRACTICE: LEARN has a tab PRACTICE: the whole song or one change, chord by chord, with BLOCK chords, too
// (PnordeComposerPracticeSong.inl). The power button of a PITCH cell shows only under the mouse. A full audit:
// docs/audit/AUDIT_v0.25.3.md. No new host parameters.
// 1.0.0 BETA: open source (GNU AGPL 3, LICENSE and NOTICE.md). PNORDE also runs without a DAW (PnordeStandalone.h), and as LV2.
// The About window has the credit and the licence. No new host parameters, nothing new in a song.
constexpr const char* displayVersion = "1.0.0";
constexpr const char* stage = " beta";          // shown behind the number. The finished version has ""
constexpr const char* release = "1.0.0-beta";
constexpr int legacyFreeScale = 13;
constexpr int newInstanceMajorScale = 1;
// Previously saved states have no PnordeStateSchema/PnordeSavedBuild pair.
// Their scale is intentionally mapped to Free (0.1), leaving their sequence
// and all other validated parameters unchanged.
constexpr int restoredScale(bool hasVersion, int savedScale) noexcept
{
    return hasVersion ? savedScale : legacyFreeScale;
}
}
