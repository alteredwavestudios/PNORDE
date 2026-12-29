// ============================================================================
// PnordeMidiExport.h - a COMPOSITION as a MIDI clip, and as something to listen to (v0.9.6)
// ============================================================================
// WHAT IT DOES
// PNORDE v0.9.6 DRAG MIDI OUT (pure C++17, no JUCE).
//
// Renders a COMPOSITION result into notes exactly the way PNORDE would play
// it - every chord goes through the same STRUM Performer (pattern, groove,
// HUMAN drift, voice balance) - and writes them as a Standard MIDI File
// (format 0, 480 ticks per quarter) to drag into the DAW.
//
// v0.13.0: the same performance can also be put on a tape for PLAY (PnordeHearLoop.h).
//   performChords()   the one place that plays a progression through the strum engine
//     -> renderChords()   as notes for a .mid file
//     -> hearLoop()       as a tape you can listen to while the DAW stands still
//   plainLoop()       chords without a rhythm, one after the other
//   patternLoop()     one strum pattern on one chord (choosing a rhythm by ear)
// If you change how a progression is played, change performChords(): then what you hear,
// what you drag out and what APPLY writes stay the same music.
//
// WHO USES IT
//   COMPOSITION: DRAG, PLAY and HEAR IT; the DRAG buttons in RHYTHM.
// BE CAREFUL
//   A MIDI file from outside can be damaged. chordsFromFile() checks every length before it reads.
// ============================================================================
#pragma once
#include "PnordeBand.h"
#include "PnordeHearLoop.h"
#include "PnordeStrum.h"
#include "PnordeChordVolume.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <string>
#include <vector>
#include <initializer_list>

// Turns a composition into MIDI: files, clips to drag, and the tape for PLAY.
namespace PnordeMidiExport
{
// One note of a MIDI file. Times are in quarter notes.
struct Note { double start = 0, length = 0; int note = 60, velocity = 100; };
// v0.9.8: everything else a clip carries - pitch bend (guitar / oud slides),
// channel pressure (AFTERTOUCH lane), sustain pedal, CC1 / CC11 dynamics.
struct Control { double at = 0; int status = 0xB0; int data1 = 0, data2 = 0; };
constexpr int slideRangeSemitones = 2;   // the MIDI default bend range (written as RPN 0 too)

// VELOCITY lane 1..100 -> MIDI 1..127 (the lane's own mapping).
inline int laneToMidi(int lane) noexcept { return std::clamp(static_cast<int>(std::lround(lane * 1.27)), 1, 127); }

// Who listens: a .mid file bends two semitones, your synth may bend further or note by note.
struct Playing
{
    PnordeFeel::Values feel = PnordeFeel::automatic;   // your own FEEL, for songs that keep it
    int bendRange = slideRangeSemitones;               // semitones of one channel bend; 0 = no bends at all
    bool noteBends = false;                            // MPE: every note slides by itself
    bool notePressure = false;                         // MPE / POLY AT: the player's swell on every note
    float strumSpeed = 1.0f;                           // v0.13.1: STRUM FEEL of the song (how spread each strum is)
    bool lockToStep = false;                           // v0.13.1: LOCK of the STRUM lane. false = the pattern runs on from bar 1, true = it starts again on every step
    bool songLoudness = false;                         // v0.13.1: chords beside a melody have one loudness in the song (CHORD VELOCITY). false: each its own, for .mid files
    int chordVolume = PnordeChordVolume::asBefore;     // v0.20.0: the VOLUME slider of the CHORD lane. It counts beside a melody only, as in the song
};
// How long one slot (the smallest piece of the chord list) lasts, in quarter notes.
inline double slotBeatsOf(const PnordeBand::Result& r) noexcept { return PnordeMeter::barBeats(r.meter) / std::max(1, r.perBar); }

// Plays the chord part through the STRUM engine, step by step, exactly as the song does after APPLY
// (v0.13.1; see "CHORD PLAY: OWN CLOCK" in PluginProcessor.cpp). That means:
//   - the rhythm runs on from bar 1 and does not start again with every chord,
//   - the same chord on the next step is held, and its rhythm flows on,
//   - HUMAN throws the same dice as the first time round in the song.
//   begin(slot, start, notes, count)   a new chord starts (slot = its place in r.chords)
//   emit(at, on, code, value)          one event of the performer; code 0..127 is a note,
//                                      above that see "Extra events" in PnordeStrum.h
// BE CAREFUL: PLAY, DRAG CHORDS and the song must stay the same. tests/test_v1310_strums.cpp compares them.
template <typename Begin, typename Emit>
void performChords(const PnordeBand::Result& r, double bpm, const Playing& how, Begin&& begin, Emit&& send)
{
    if (!r.valid || r.chords.empty()) return;
    const bool alone = r.mode == PnordeBand::chordsOnly;        // no melody: SEQ strikes the chords
    const int volume = alone || !how.songLoudness ? PnordeChordVolume::asBefore : how.chordVolume;
    const auto emit = [&send, volume](double at, bool on, int note, int value)
    {   // v0.20.0 VOLUME, the same step as in PluginProcessor.cpp (CHORD PLAY: OWN CLOCK)
        if ((on && note < 128) || (note >= PnordeStrum::Performer::polyPressureCode && note < PnordeStrum::Performer::pitchBendCode))
            if ((value = PnordeChordVolume::apply(value, volume)) <= 0) return;
        send(at, on, note, value);
    };
    const int units = std::max(1, r.stepsPerSlot);
    const double step = slotBeatsOf(r) / units;                 // one CHORD step, as APPLY writes them (v0.9.8: any meter)
    PnordeStrum::Performer performer;
    const auto playUntil = [&](double end)
    {
        for (int guard = 0; guard < 4096; ++guard)
        {
            const double t = performer.nextTime();
            if (!(t < end - 1.0e-9)) break;
            performer.fire(t, emit);
        }
    };
    for (size_t s = 0; s < r.chords.size(); ++s)
    {
        const auto& c = r.chords[s];
        int notes[12] {}, slideFrom[12] {};
        int n = 0;
        for (int v = 0; v < c.count && v < 12; ++v)
            if (c.notes[static_cast<size_t>(v)] >= 0) { slideFrom[n] = c.slideFrom[static_cast<size_t>(v)]; notes[n++] = c.notes[static_cast<size_t>(v)]; }
        const int pattern = PnordeStrum::patternOf(c.strumPacked);
        const int g = PnordeStrum::gridOf(c.strumPacked);
        const auto& p = PnordeStrum::pattern(pattern);
        const double grid = PnordeStrum::gridBeats(g > 0 ? g : p.grid), swing = r.swing > 0 ? r.swing / 100.0 : p.swing;
        for (int u = 0; u < units; ++u)
        {
            const double start = (static_cast<double>(s) * units + u) * step, end = start + step, origin = how.lockToStep ? start : 0.0;
            playUntil(start);
            if (n == 0) { performer.stop(start, emit); continue; }
            if (performer.active() && performer.sameChord(notes, n))
            {   // the chord goes on
                if (u == 0 && !c.held) begin(s, start, notes, n);
                performer.extend(end);
                performer.retarget(pattern, grid, swing, origin, end, start, pattern != 0 || PnordeStrum::hasOwnGrid(PnordeBand::strumCell(r, c, u)));      // v0.16.0: BLOCK strikes once per chord
                performer.fire(start, emit);
                continue;
            }
            performer.stop(start, emit);
            PnordeStrum::Performer::Setup setup;
            setup.notes = notes; setup.count = n;
            // Chords alone take their loudness and GATE (100 %) from the lanes of SEQ, one value per chord.
            // Chords beside a melody run on their own clock: one loudness for all, and a GATE of 90 %.
            setup.velocity = (alone || !how.songLoudness) && s < r.slotVelocity.size() ? laneToMidi(r.slotVelocity[s]) : std::clamp(r.chordVelocity, 1, 127);
            setup.gate = alone ? 1.0f : 0.9f;
            setup.patternIndex = pattern; setup.grid = grid; setup.swing = swing; setup.origin = origin;
            setup.slideFrom = slideFrom; setup.bendRange = how.bendRange;
            setup.noteBends = how.noteBends; setup.polyPressure = how.notePressure && r.humanise > 0;
            setup.stepEnd = end; setup.start = start; setup.end = end;
            setup.strumBeatsPerMs = std::clamp(bpm, 20.0, 400.0) / 60000.0;
            setup.strumSpeed = how.strumSpeed;
            setup.humanise = r.humanise;
            setup.seed = static_cast<std::uint32_t>(static_cast<std::int64_t>(std::llround(start * 96.0)));
            setup.groove = r.groove; setup.grooveDepth = r.grooveDepth; setup.balance = r.balance;
            setup.noteLength = r.noteLength;                                                // v0.13.1
            setup.feel = r.keepFeel ? how.feel : PnordeFeel::preset(r.feelPreset).values;   // v0.9.7
            setup.driftSeed = 0x50d0u;
            setup.meter = r.meter;
            setup.slideRange = r.slides ? how.bendRange : 0;
            begin(s, start, notes, n);
            performer.begin(setup);
            performer.fire(start, emit);
        }
    }
    const double total = static_cast<double>(r.chords.size()) * slotBeatsOf(r);
    playUntil(total);
    performer.stop(total, emit);
}

// The chord part as notes for a .mid file.
inline std::vector<Note> renderChords(const PnordeBand::Result& r, double bpm = 120.0,
                                      const PnordeFeel::Values& feelOverride = PnordeFeel::automatic,
                                      std::vector<Control>* controls = nullptr, float strumSpeed = 1.0f, bool lockToStep = false)
{
    std::vector<Note> out;
    if (!r.valid || r.chords.empty()) return out;
    std::map<int, std::pair<double, int>> ringing;     // note -> (start, velocity)
    const auto emit = [&](double at, bool on, int note, int value)
    {
        if (note == PnordeStrum::Performer::pitchBendCode)
        {   // v0.9.8: slides ride along in the clip
            if (controls != nullptr) controls->push_back({ at, 0xE0, std::clamp(value, 0, 16383) & 0x7F, (std::clamp(value, 0, 16383) >> 7) & 0x7F });
            return;
        }
        if (note < 0 || note > 127) return;              // poly pressure codes (the clip uses channel pressure)
        auto it = ringing.find(note);
        if (it != ringing.end())
        {
            if (at > it->second.first + 1.0e-6) out.push_back({ it->second.first, at - it->second.first, note, it->second.second });
            ringing.erase(it);
        }
        if (on && value > 0) ringing[note] = { at, std::clamp(value, 1, 127) };
    };
    const auto begin = [&](size_t s, double start, const int*, int)
    {
        if (controls == nullptr) return;
        const int pressure = s < r.slotPressure.size() ? r.slotPressure[s] : 0;
        if (pressure > 0 || s == 0) controls->push_back({ start, 0xD0, std::clamp(static_cast<int>(std::lround(pressure * 1.27)), 0, 127), 0 });
        if (r.pedal)
        {   // legato pedalling: lift at the chord change, press again a 16th later
            controls->push_back({ start, 0xB0, 64, 0 });
            controls->push_back({ start + 0.25, 0xB0, 64, 127 });
        }
    };
    Playing how; how.feel = feelOverride; how.strumSpeed = strumSpeed; how.lockToStep = lockToStep;
    performChords(r, bpm, how, begin, emit);
    const double total = static_cast<double>(r.chords.size()) * slotBeatsOf(r);
    if (controls != nullptr)
    {
        // CC1 / CC11 per beat (orchestral dynamics), then everything back to rest at the end.
        // (v0.21.0: only as long as the song. In 3/4 they went on behind it, and the clip became longer than its bars.)
        for (size_t b = 0; b < r.dynamics.size() && static_cast<double>(b) < total; ++b)
            controls->push_back({ static_cast<double>(b), 0xB0, 1, std::clamp(static_cast<int>(std::lround(r.dynamics[b] * 1.27)), 0, 127) });
        for (size_t b = 0; b < r.expression.size() && static_cast<double>(b) < total; ++b)
            controls->push_back({ static_cast<double>(b), 0xB0, 11, std::clamp(static_cast<int>(std::lround(r.expression[b] * 1.27)), 0, 127) });
        if (r.slides) controls->push_back({ total, 0xE0, 0, 64 });
        if (r.pedal) controls->push_back({ total, 0xB0, 64, 0 });
        controls->push_back({ total, 0xD0, 0, 0 });
        std::stable_sort(controls->begin(), controls->end(), [](const Control& a, const Control& b) { return a.at < b.at; });
    }
    for (const auto& [note, held] : ringing)
        if (total > held.first) out.push_back({ held.first, total - held.first, note, held.second });
    std::sort(out.begin(), out.end(), [](const Note& a, const Note& b) { return a.start < b.start || (a.start == b.start && a.note < b.note); });
    return out;
}

// v0.15.0: how many steps the note that starts at step i lasts. A step with the same pitch, a full gate
// before it and a SLIDE is not struck again by PNORDE, it goes on (long notes and suspensions). 0 = step i
// itself only goes on. `length` = steps in the melody.
inline int melodyRun(const PnordeCompositionEngine::Phrase& m, int i, int length) noexcept
{
    const auto goesOn = [&](int k)
    {
        const auto a = static_cast<size_t>(k - 1), b = static_cast<size_t>(k);
        return k > 0 && k < length && PnordeMelody::carriesOn(m.gates[a], 120 * m.octave[a] + m.pitch[a], m.duration[a], m.gates[b], 120 * m.octave[b] + m.pitch[b], m.slide[b]);
    };
    if (goesOn(i)) return 0;
    int steps = 1;
    while (goesOn(i + steps)) ++steps;
    return steps;
}
// When step i starts and how long the note there sounds, in quarter notes, swing included.
struct MelodyTime { double at = 0.0, length = 0.0; };
inline MelodyTime melodyTime(const PnordeBand::Result& r, int i, int run, int gate) noexcept
{
    const double step = r.melodyDivision == 2 ? 0.5 : 0.25, late = ((r.swing > 0 ? r.swing / 100.0 : 0.5) - 0.5) * 2.0 * step;
    const auto startOf = [&](int k) { return k * step + (k % 2 == 1 ? late : 0.0); };      // swing delays every second step
    // v0.21.0: a step that swing makes late is shorter, as in the song. Before, its note ran into the next one.
    run = std::max(1, run);
    const double last = startOf(i + run - 1);
    return { startOf(i), last + (startOf(i + run) - last) * std::clamp(gate, 10, 100) / 100.0 - startOf(i) };
}

// The melody: PITCH cells are offsets from the KEY (60 = middle C at octave 0),
// rounded to the nearest MIDI note (microtonal melodies lose their micro-steps).
inline std::vector<Note> renderMelody(const PnordeBand::Result& r)
{
    std::vector<Note> out;
    if (!r.valid || !r.hasMelody) return out;
    const auto& m = r.melody;
    const int length = std::clamp(m.length, 0, static_cast<int>(m.gates.size()));
    for (int i = 0; i < length; ++i)
    {
        const auto k = static_cast<size_t>(i);
        if (!m.gates[k]) continue;
        const int run = melodyRun(m, i, length);
        if (run == 0) continue;
        const auto when = melodyTime(r, i, run, m.duration[k + static_cast<size_t>(run - 1)]);
        const int note = std::clamp(static_cast<int>(std::lround(60.0 + r.key + m.octave[k] * 12.0 + m.pitch[k] / 10.0)), 0, 127);
        out.push_back({ when.at, when.length, note, std::clamp(m.velocity[k] > 0 ? laneToMidi(m.velocity[k]) : 90, 1, 127) });
    }
    return out;
}

// ---- v0.13.0: the same music on a tape, to listen to -----------------------------
// Everything the chords do: strum, groove, human feel, slides, sustain pedal; and the melody.
inline PnordeHearLoop::Loop hearLoop(const PnordeBand::Result& r, double bpm, const Playing& how, bool chords = true, bool melody = true)
{
    PnordeHearLoop::Loop loop;
    if (!r.valid) return loop;
    loop.barBeats = PnordeMeter::barBeats(r.meter);
    loop.length = static_cast<double>(r.chords.size()) * slotBeatsOf(r);
    chords = chords && !r.chords.empty();
    melody = melody && r.hasMelody;
    if (chords)
    {
        const auto begin = [&](size_t, double start, const int* notes, int count)
        {
            PnordeHearLoop::ChordNotes c;
            c.count = std::clamp(count, 0, 12);
            for (int i = 0; i < c.count; ++i) c.notes[static_cast<size_t>(i)] = notes[i];
            loop.chords.push_back(c);
            if (r.pedal) loop.add(start, true, PnordeHearLoop::pedalCode, 0);
            loop.add(start, true, PnordeHearLoop::chordCode, static_cast<int>(loop.chords.size()) - 1);
            if (r.pedal) loop.add(start + 0.25, true, PnordeHearLoop::pedalCode, 127);
        };
        performChords(r, bpm, how, begin, [&](double at, bool on, int code, int value) { loop.add(at, on, code, value); });
    }
    if (melody)
    {
        const auto& m = r.melody;
        const double step = r.melodyDivision == 2 ? 0.5 : 0.25;
        const int length = std::clamp(m.length, 0, static_cast<int>(m.gates.size()));
        if (!chords || loop.length < 0.05) loop.length = std::max(loop.length, length * step);
        // A melody shorter than the chords starts again, as its lane does.
        for (int i = 0; length > 0 && i * step < loop.length - 0.01; ++i)
        {
            const auto k = static_cast<size_t>(i % length);
            if (!m.gates[k]) continue;
            const int run = melodyRun(m, i % length, length);
            if (run == 0) continue;
            const auto when = melodyTime(r, i, run, m.duration[k + static_cast<size_t>(run - 1)]);
            const double at = when.at;
            if (at >= loop.length - 0.01) break;
            const double exact = 60.0 + r.key + m.octave[k] * 12.0 + m.pitch[k] / 10.0;
            const int note = std::clamp(static_cast<int>(std::lround(exact)), 0, 127);
            const float cents = static_cast<float>((exact - std::lround(exact)) * 100.0);
            // One channel, one bend: the melody may use it when no chord is in the way.
            if (!how.noteBends && how.bendRange > 0 && !chords)
                loop.add(at, true, PnordeHearLoop::bendCode, std::clamp(8192 + static_cast<int>(std::lround(cents * 81.91 / how.bendRange)), 0, 16383));
            loop.add(at, true, note, std::clamp(m.velocity[k] > 0 ? laneToMidi(m.velocity[k]) : 90, 1, 127), PnordeHearLoop::melodyPart, cents);
            loop.add(std::min(loop.length, at + when.length), false, note, 0, PnordeHearLoop::melodyPart);
        }
    }
    loop.tidy();
    return loop;
}
// Chords without a rhythm: each one is held until the next.
struct Held { std::array<int, 12> notes {}; int count = 0; double beats = 4.0; };
// The chords one after the other, without a strum, for LEARN.
inline PnordeHearLoop::Loop plainLoop(const std::vector<Held>& chords, double barBeats, bool again, int velocity = 84)
{
    PnordeHearLoop::Loop loop;
    loop.barBeats = barBeats; loop.again = again;
    for (const auto& c : chords)
    {
        PnordeHearLoop::ChordNotes made;
        for (int i = 0; i < c.count && i < 12; ++i)
            if (const int n = c.notes[static_cast<size_t>(i)]; n >= 0 && n < 128) made.notes[static_cast<size_t>(made.count++)] = n;
        loop.chords.push_back(made);
        loop.add(loop.length, true, PnordeHearLoop::chordCode, static_cast<int>(loop.chords.size()) - 1);
        const double end = loop.length + std::max(0.1, c.beats);
        for (int i = 0; i < made.count; ++i)
        {
            loop.add(loop.length, true, made.notes[static_cast<size_t>(i)], velocity);
            loop.add(end - std::min(0.06, c.beats * 0.1), false, made.notes[static_cast<size_t>(i)], 0);
        }
        loop.length = end;
    }
    loop.tidy();
    return loop;
}
// One pattern on one chord, for `bars` bars (PnordeFlow::barAlone) - to choose a rhythm by ear.
inline PnordeHearLoop::Loop patternLoop(const PnordeBand::Result& like, const int* notes, int count, int packedPattern, int bars, double bpm, const Playing& how)
{
    auto r = like;
    if (count <= 0) return {};
    const int bar = PnordeFlow::barAlone(PnordeStrum::patternOf(packedPattern), like.meter, how.lockToStep);      // v0.25.0: a strum in another time signature has its own bars
    r.meter = bar;
    PnordeBand::ChordSlot slot;
    slot.count = std::clamp(count, 0, 12);
    for (int i = 0; i < slot.count; ++i) slot.notes[static_cast<size_t>(i)] = notes[i];
    slot.strumPacked = packedPattern;
    const double step = slotBeatsOf(like) / std::max(1, like.stepsPerSlot);      // a single stroke comes once per CHORD step, as in the song
    // (With bars of its own one step is one bar. Otherwise a step could end in the middle of a stroke, and cut off its last strings.)
    r.stepsPerSlot = bar != like.meter ? 1 : std::max(1, static_cast<int>(std::lround(PnordeMeter::barBeats(bar) / std::max(0.05, step))));
    r.valid = true; r.perBar = 1; r.user = false; r.hasMelody = false; r.pedal = false; r.strums = true;
    r.chords.assign(static_cast<size_t>(std::clamp(bars, 1, 8)), slot);
    for (size_t i = 1; i < r.chords.size(); ++i) r.chords[i].held = true;
    r.slotVelocity.assign(r.chords.size(), 80); r.chordVelocity = laneToMidi(80);
    r.slotPressure.clear();
    return hearLoop(r, bpm, how, true, false);
}

// ---- Standard MIDI File (format 0) -------------------------------------------
constexpr int ticksPerQuarter = 480;
// A MIDI file writes lengths with 7 bits per byte. This does that.
inline void varLen(std::vector<std::uint8_t>& b, std::uint32_t v)
{
    std::uint8_t buf[5]; int n = 0;
    buf[n++] = static_cast<std::uint8_t>(v & 0x7F);
    while ((v >>= 7) != 0) buf[n++] = static_cast<std::uint8_t>((v & 0x7F) | 0x80);
    while (n > 0) b.push_back(buf[--n]);
}
// Four bytes, the big one first, as MIDI files want it.
inline void be32(std::vector<std::uint8_t>& b, std::uint32_t v) { for (int s = 24; s >= 0; s -= 8) b.push_back(static_cast<std::uint8_t>(v >> s)); }
// The whole MIDI file as bytes. `lengthBeats` is where the clip ends (0 = with its last event), so that a line that
// stops before the last bar line still makes a clip of whole bars.
inline std::vector<std::uint8_t> writeFile(const std::vector<Note>& notes, double bpm, const std::string& name, int channel = 0,
                                           const std::vector<Control>& controls = {}, int meter = 0, double lengthBeats = 0.0)
{
    struct Ev { std::uint32_t tick; int order; std::uint8_t a, b, c; };
    std::vector<Ev> ev;
    const auto tick = [](double beats) { return static_cast<std::uint32_t>(std::max(0.0, std::lround(beats * ticksPerQuarter) * 1.0)); };
    const auto ch = static_cast<std::uint8_t>(std::clamp(channel, 0, 15));
    for (const auto& n : notes)
    {
        const auto on = tick(n.start);
        const auto off = std::max(on + 1, tick(n.start + n.length));
        const auto key = static_cast<std::uint8_t>(std::clamp(n.note, 0, 127));
        ev.push_back({ on, 1, static_cast<std::uint8_t>(0x90 | ch), key, static_cast<std::uint8_t>(std::clamp(n.velocity, 1, 127)) });
        ev.push_back({ off, 0, static_cast<std::uint8_t>(0x80 | ch), key, 64 });
    }
    // v0.9.8 controls: before the notes on the same tick (a pedal / bend set before the note sounds).
    bool bends = false;
    for (const auto& c : controls)
    {
        const int type = c.status & 0xF0;
        if (type != 0xB0 && type != 0xD0 && type != 0xE0) continue;
        bends |= type == 0xE0;
        ev.push_back({ tick(c.at), -1, static_cast<std::uint8_t>(type | ch), static_cast<std::uint8_t>(c.data1 & 0x7F),
                       static_cast<std::uint8_t>(c.data2 & 0x7F) });
    }
    if (bends)
    {   // RPN 0 (pitch-bend range) = slideRangeSemitones, so the slides land on the right notes
        for (const auto& cc : std::initializer_list<std::array<int, 2>> { { 101, 0 }, { 100, 0 }, { 6, slideRangeSemitones }, { 38, 0 }, { 101, 127 }, { 100, 127 } })
            ev.push_back({ 0, -2, static_cast<std::uint8_t>(0xB0 | ch), static_cast<std::uint8_t>(cc[0]), static_cast<std::uint8_t>(cc[1]) });
    }
    // Note-offs before note-ons on the same tick (a re-struck note stays struck).
    std::stable_sort(ev.begin(), ev.end(), [](const Ev& x, const Ev& y) { return x.tick < y.tick || (x.tick == y.tick && x.order < y.order); });
    std::vector<std::uint8_t> track;
    const auto put = [](std::vector<std::uint8_t>& to, std::initializer_list<int> list) { for (int x : list) to.push_back(static_cast<std::uint8_t>(x)); };
    const std::string title = name.substr(0, 64);
    track.push_back(0); track.push_back(0xFF); track.push_back(0x03); varLen(track, static_cast<std::uint32_t>(title.size()));
    track.insert(track.end(), title.begin(), title.end());
    const auto usPerQuarter = static_cast<std::uint32_t>(std::lround(60000000.0 / std::clamp(bpm, 20.0, 400.0)));
    put(track, { 0, 0xFF, 0x51, 0x03 });
    for (int s = 16; s >= 0; s -= 8) track.push_back(static_cast<std::uint8_t>(usPerQuarter >> s));
    {   // v0.9.8: the clip's own time signature
        const auto& m = PnordeMeter::get(meter);
        const int denominatorPower = m.denominator == 8 ? 3 : 2;
        put(track, { 0, 0xFF, 0x58, 0x04, m.numerator, denominatorPower, m.denominator == 8 ? 36 : 24, 8 });
    }
    std::uint32_t last = 0;
    for (const auto& e : ev)
    {
        varLen(track, e.tick - last);
        last = e.tick;
        track.push_back(e.a); track.push_back(e.b);
        // v0.21.0: pressure (0xD0) and program change (0xC0) have ONE data byte. Until v0.20.0 a second one was written; the
        // DAW read it as a pause of 12.8 beats, and the whole clip came in late.
        const int type = e.a & 0xF0;
        if (type != 0xC0 && type != 0xD0) track.push_back(e.c);
    }
    varLen(track, std::max(last, tick(lengthBeats)) - last);      // the end of the clip
    put(track, { 0xFF, 0x2F, 0x00 });
    std::vector<std::uint8_t> file { 'M', 'T', 'h', 'd' };
    be32(file, 6);
    put(file, { 0, 0, 0, 1 });          // format 0, one track
    file.push_back(static_cast<std::uint8_t>(ticksPerQuarter >> 8)); file.push_back(static_cast<std::uint8_t>(ticksPerQuarter & 0xFF));
    for (char c : std::string("MTrk")) file.push_back(static_cast<std::uint8_t>(c));
    be32(file, static_cast<std::uint32_t>(track.size()));
    file.insert(file.end(), track.begin(), track.end());
    return file;
}

// ---- v0.9.8: the parts of a dropped file (track + channel), to choose one ------
struct Part { int key = 0, track = 0, channel = 0, notes = 0; std::string name; };
// Which tracks and channels of a MIDI file have notes.
inline std::vector<Part> parts(const std::vector<std::uint8_t>& data)
{
    std::vector<Part> out;
    if (data.size() < 14 || data[0] != 'M' || data[1] != 'T' || data[2] != 'h' || data[3] != 'd') return out;
    auto u32 = [&](size_t i) { return static_cast<std::uint32_t>(data[i]) << 24 | static_cast<std::uint32_t>(data[i + 1]) << 16 | static_cast<std::uint32_t>(data[i + 2]) << 8 | data[i + 3]; };
    const int tracks = static_cast<int>(data[10] << 8 | data[11]);
    size_t pos = 8 + u32(4);
    for (int tr = 0; tr < tracks && tr < 64 && pos + 8 <= data.size(); ++tr)
    {
        if (data[pos] != 'M' || data[pos + 1] != 'T' || data[pos + 2] != 'r' || data[pos + 3] != 'k') break;
        const size_t end = std::min(data.size(), pos + 8 + u32(pos + 4));
        size_t i = pos + 8;
        std::uint8_t status = 0;
        std::string trackName;
        std::array<int, 16> notes {};
        int guard = 0;
        while (i < end && ++guard < 2000000)
        {
            for (int k = 0; k < 4 && i < end; ++k) { const auto c = data[i++]; if ((c & 0x80) == 0) break; }
            if (i >= end) break;
            if (data[i] & 0x80) { status = data[i]; ++i; }
            if (status == 0xFF || status == 0xF0 || status == 0xF7)
            {
                int meta = -1;
                if (status == 0xFF && i < end) meta = data[i++];
                std::uint32_t len = 0;
                for (int k = 0; k < 4 && i < end; ++k) { const auto b = data[i++]; len = (len << 7) | (b & 0x7F); if ((b & 0x80) == 0) break; }
                if (meta == 0x03 && trackName.empty())
                    for (std::uint32_t k = 0; k < len && k < 40 && i + k < end; ++k)
                    {
                        const auto ch = data[i + k];
                        trackName += (ch >= 32 && ch < 127) ? static_cast<char>(ch) : ' ';
                    }
                i += len;
                status = 0;
                continue;
            }
            const int type = status & 0xF0;
            const int bytes = (type == 0xC0 || type == 0xD0) ? 1 : 2;
            if (type < 0x80 || i + static_cast<size_t>(bytes) > end) break;
            if (type == 0x90 && (data[i + 1] & 0x7F) > 0) ++notes[static_cast<size_t>(status & 0x0F)];
            i += static_cast<size_t>(bytes);
        }
        for (int ch = 0; ch < 16; ++ch)
            if (notes[static_cast<size_t>(ch)] > 0)
                out.push_back({ tr * 16 + ch, tr, ch, notes[static_cast<size_t>(ch)], trackName });
        pos = end;
    }
    return out;
}

// ---- reading a dropped .mid file back into chords (YOUR CHORDS) ---------------
// Collects every note-on, groups notes sounding in each half bar (4/4) and
// returns the pitch-class sets per half bar (empty = nothing played).
// v0.9.8: `part` = track * 16 + channel to read just that part; -1 = every part except drums (channel 10).
inline std::vector<std::vector<int>> chordsFromFile(const std::vector<std::uint8_t>& data, int maxHalfBars = 16, int part = -1)
{
    std::vector<std::vector<int>> halves;
    auto u16 = [&](size_t i) { return static_cast<int>(data[i] << 8 | data[i + 1]); };
    auto u32 = [&](size_t i) { return static_cast<std::uint32_t>(data[i]) << 24 | static_cast<std::uint32_t>(data[i + 1]) << 16 | static_cast<std::uint32_t>(data[i + 2]) << 8 | data[i + 3]; };
    if (data.size() < 14 || data[0] != 'M' || data[1] != 'T' || data[2] != 'h' || data[3] != 'd') return halves;
    const int tracks = u16(10), division = u16(12);
    if (division <= 0 || (division & 0x8000) != 0) return halves;     // SMPTE time: not supported
    const double halfBar = division * 2.0;
    std::vector<std::array<int, 128>> weight;                          // per half bar, ticks each note sounds
    std::array<std::int64_t, 128> started {};
    started.fill(-1);
    const auto add = [&](std::int64_t from, std::int64_t to, int note)
    {
        for (std::int64_t t = from; t < to;)
        {
            const auto h = static_cast<size_t>(t / static_cast<std::int64_t>(halfBar));
            if (h >= static_cast<size_t>(maxHalfBars)) return;
            if (weight.size() <= h) weight.resize(h + 1, std::array<int, 128> {});
            const std::int64_t edge = static_cast<std::int64_t>((h + 1) * halfBar);
            auto& sounds = weight[h][static_cast<size_t>(note)];
            sounds = static_cast<int>(std::min<std::int64_t>(100000000, sounds + std::min(to, edge) - t));      // v0.17.0: a file with millions of notes cannot make it overflow
            t = edge;
        }
    };
    size_t pos = 8 + u32(4);
    for (int tr = 0; tr < tracks && tr < 64 && pos + 8 <= data.size(); ++tr)
    {
        if (data[pos] != 'M' || data[pos + 1] != 'T' || data[pos + 2] != 'r' || data[pos + 3] != 'k') break;
        const size_t end = std::min(data.size(), pos + 8 + u32(pos + 4));
        size_t i = pos + 8;
        std::int64_t now = 0;
        std::uint8_t status = 0;
        int guard = 0;
        while (i < end && ++guard < 2000000)
        {
            std::uint32_t delta = 0;
            for (int k = 0; k < 4 && i < end; ++k) { const auto c = data[i++]; delta = (delta << 7) | (c & 0x7F); if ((c & 0x80) == 0) break; }
            now += delta;
            if (i >= end) break;
            std::uint8_t c = data[i];
            if (c & 0x80) { status = c; ++i; }
            if (status == 0xFF || status == 0xF0 || status == 0xF7)
            {
                if (status == 0xFF && i < end) ++i;            // meta type
                std::uint32_t len = 0;
                for (int k = 0; k < 4 && i < end; ++k) { const auto b = data[i++]; len = (len << 7) | (b & 0x7F); if ((b & 0x80) == 0) break; }
                i += len;
                status = 0;                                     // no running status after meta / sysex
                continue;
            }
            const int type = status & 0xF0;
            const int bytes = (type == 0xC0 || type == 0xD0) ? 1 : 2;
            if (type < 0x80 || i + static_cast<size_t>(bytes) > end) break;
            const int a = data[i] & 0x7F, b = bytes > 1 ? (data[i + 1] & 0x7F) : 0;
            i += static_cast<size_t>(bytes);
            const int channel = status & 0x0F;
            if (part >= 0 ? tr * 16 + channel != part : channel == 9) continue;   // v0.9.8: one part / no drums
            if (type == 0x90 && b > 0) { if (started[static_cast<size_t>(a)] < 0) started[static_cast<size_t>(a)] = now; }
            else if (type == 0x80 || (type == 0x90 && b == 0))
            {
                if (started[static_cast<size_t>(a)] >= 0) add(started[static_cast<size_t>(a)], now, a);
                started[static_cast<size_t>(a)] = -1;
            }
        }
        pos = end;
    }
    for (auto& w : weight)
    {
        std::vector<int> pcs;
        int lowest = -1, total = 0, maxWeight = 0;
        for (int n = 0; n < 128; ++n) { total += w[static_cast<size_t>(n)]; maxWeight = std::max(maxWeight, w[static_cast<size_t>(n)]); }
        // Notes sounding at least a quarter of the loudest note's time count (no passing notes).
        for (int n = 0; n < 128; ++n)
            if (w[static_cast<size_t>(n)] > 0 && w[static_cast<size_t>(n)] * 4 >= maxWeight)
            {
                if (lowest < 0) lowest = n;
                const int pc = n % 12;
                if (std::find(pcs.begin(), pcs.end(), pc) == pcs.end()) pcs.push_back(pc);
            }
        // The bass (lowest note) first: it names the root / slash bass.
        if (lowest >= 0) { const int b = lowest % 12; pcs.erase(std::find(pcs.begin(), pcs.end(), b)); pcs.insert(pcs.begin(), b); }
        (void) total;
        halves.push_back(pcs);
    }
    return halves;
}
}
