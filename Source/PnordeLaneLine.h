// ============================================================================
// PnordeLaneLine.h - what SEQ + PITCH play, as a list of notes (v0.21.0)
// ============================================================================
// WHAT IT DOES
//   Reads the lanes once around, the way the player reads them, and says which note sounds when: start, length, key.
//
// WHO USES IT
//   PluginEditor.cpp, readLanes(): it fills in Lanes from the processor.
//   PnordeComposerLine.inl (COMPOSITION > LEARN > YOUR LINE) draws and plays the notes.
//
// HOW IT WORKS
//   Every lane has its own length, note value, swing, direction, start and SHIFT. cellAt() answers the question "which
//   stored step does this lane read now?" with the same helpers as the player (stepAt in PluginProcessor.cpp). SEQ says
//   when something sounds, the other lanes are asked at that moment.
//   The round ends where SEQ, PITCH, OCTAVE and the chords begin again together, on a bar line. If they never meet
//   within eight bars, it is eight bars.
//
// HOW TO CHANGE IT
//   If the player learns something new that changes notes, it has to be told here, too: read().
//   tests/test_v2100_line.cpp (group i) and tests/test_v2200_ratchet.cpp compare the two with hundreds of random lanes.
//
// BE CAREFUL
//   No JUCE. A step with a chance below 100 % is in the list, because it can sound; with 0 % it never does. The same for a
//   step that only plays every 2nd, 3rd ... time (v0.25.0). EARLY / LATE is a feeling, notes are written on the beat.
//   SLIDE onto the same key: the note goes on, one long note. Onto another key the player bends the note that sounds.
//   Here that is a note of its own (glides = true), because a finger has to go there.
// ============================================================================
#pragma once
#include "PnordePitchPriority.h"
#include "PnordePlayback.h"
#include "PnordeRatchet.h"
#include "PnordeRotation.h"
#include "PnordeStrum.h"
#include "PnordeSwing.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <vector>

namespace PnordeLaneLine
{
constexpr int maxSteps = 128;
constexpr double usualBars = 8.0, mostBars = 64.0;

// One lane, as the player sees it.
struct Row
{
    int number = 0;                                          // its number in the player (RANDOM mixes it in)
    int length = 16, direction = 0, start = 0, shift = 0, swing = 50, begin = 0;      // begin: the BEGINNING marker (v0.23.0)
    double step = 0.25;                                      // one step in beats, CLOCK included
    std::array<int, maxSteps> values {};
    std::array<bool, maxSteps> sounds {};                    // its chance is more than 0 %
    int steps() const noexcept { const int n = length - begin; return direction == PnordePlayback::pingPong && n > 1 ? 2 * (n - 1) : n; }      // there and back
    double round() const noexcept { return steps() * step; }
};
struct Lanes
{
    Row seq, pitch, velocity, gate, octave, slide, repeat;
    std::array<bool, maxSteps> on {}, pitchOn {};            // SEQ steps that are on; PITCH steps that are on (off = the last note again)
    bool repeats = false, reverse = false;                   // is there a RATCHET (or NOTE REPEAT) lane? REVERSE of the whole PNORDE
    PnordeRatchet::Setting ratchet;                          // v0.22.0. ratchet.on = false: the old NOTE REPEAT
    std::array<PnordeRatchet::Own, maxSteps> own {};         // v0.23.0: what single cells of the RATCHET lane wish for
    int scale = 0xfff;                                       // the notes of the scale (a roll may climb), one bit per pitch class
    int repeatTiming = 0;                                    // that lane is 0 straight, 1 triplet, 2 dotted
    double shortest = 0.0;                                   // the smallest gap between two hits in beats (depends on the tempo)
    double home = 60.0;                                      // the key of PITCH 0, OCTAVE 0
    int bend = 2;                                            // a SLIDE can bend so many half steps; below 0: never
    double chordRound = 0.0;                                 // beats of the CHORD lane once around, 0 = no chords
    bool chordFirst = false;                                 // CHORD wins where both have something
    std::function<double(int)> semitones;                    // a PITCH value -> half steps above home (KEY and SCALE)
    std::function<bool(double)> chord;                       // is there a chord at this beat that SEQ would play? Empty = chords have their own clock
};
struct Note { double start = 0.0, length = 0.5; int note = 60, velocity = 90; double written = 0.0; bool glides = false; };      // written: without swing. glides: the synth bends another key up to it
struct Line
{
    std::vector<Note> notes;
    double length = 4.0;                                     // beats
    int meter = 0;                                           // PnordeMeter
    bool chords = false;                                     // does the CHORD lane play?
    std::vector<double> changes;                             // where a new chord begins
};

// The stored step that a lane reads at this tick of its own clock.
inline int cellAt(const Row& r, std::int64_t tick, bool reverse) noexcept
{ return PnordeRotation::sourceFrom(PnordePlayback::indexFrom(reverse ? -tick : tick, r.begin, r.length, r.direction, r.start, r.number), r.begin, r.length, r.shift); }

// How long the round is, in beats.
inline double roundOf(const Lanes& l, double bar) noexcept
{
    const double once = l.seq.round(), longest = std::max({ once, usualBars * bar, l.chordRound });
    const auto fits = [](double beats, double part) { const double k = beats / std::max(1.0e-6, part); return std::abs(k - std::round(k)) < 1.0e-3; };
    double length = once; int steps = l.seq.steps();
    const auto whole = [&]
    {
        return fits(length, bar) && fits(length, l.pitch.round()) && fits(length, l.octave.round()) && (l.chordRound <= 0.0 || fits(length, l.chordRound))
            && (l.seq.swing <= PnordeSwing::straight || steps % 2 == 0);                  // swing moves every second step
    };
    while (!whole() && length + once <= longest + 1.0e-6) { length += once; steps += l.seq.steps(); }
    if (!whole()) length = std::ceil(std::max(once, usualBars * bar) / bar - 1.0e-6) * bar;
    return std::min(length, mostBars * bar);
}

inline void read(const Lanes& l, double bar, Line& out)
{
    out.notes.clear();
    out.length = roundOf(l, bar);
    // Which stored step does this lane stand on at this beat? A step with 0 % leaves it on the step before.
    std::array<int, 6> kept { l.pitch.start, l.octave.start, l.velocity.start, l.gate.start, l.slide.start, l.repeat.start };
    std::array<std::int64_t, 6> walked { -l.pitch.steps(), -l.octave.steps(), -l.velocity.steps(), -l.gate.steps(), -l.slide.steps(), -l.repeat.steps() };      // it comes from the round before
    const auto ask = [&](const Row& r, size_t which, double beat)
    {
        for (const auto now = PnordeSwing::tickAt(beat, 0.0, r.step, r.swing); walked[which] <= now; ++walked[which])
            if (const int c = cellAt(r, walked[which], l.reverse); r.sounds[static_cast<size_t>(c)]) kept[which] = c;
        return static_cast<size_t>(kept[which]);
    };
    double pitch = 0.0, off = -1.0;                           // the last pitch, and when the note that sounds is let go
    int struck = -1; bool known = false;
    if (l.repeats && l.ratchet.on)
    {
        // v0.22.0 RATCHET: the same Roller as in the player, moment by moment.
        struct Step { bool single = false, pitchOn = true, chord = false; double pitch = 0.0, gate = 1.0, slide = 0.0, from = 0.0, span = 0.0, written = 0.0; int key = 60, base = 60, strength = 90; };      // base: the note without the climbing of its roll
        PnordeRatchet::Clock clock, paper;
        clock.step = paper.step = l.repeat.step; clock.seqStep = paper.seqStep = l.seq.step; clock.swing = l.repeat.swing; clock.seqSwing = l.seq.swing;
        const auto cellOn = [&](const PnordeRatchet::Clock& c, std::int64_t tick, double shortest)
        {
            const int cell = cellAt(l.repeat, tick, l.reverse);
            return PnordeRatchet::cellOf(c, tick, l.ratchet, l.own[static_cast<size_t>(cell)], l.repeat.sounds[static_cast<size_t>(cell)] ? l.repeat.values[static_cast<size_t>(cell)] : 0, l.repeatTiming, cell - l.repeat.begin, shortest);
        };
        const auto cell = [&](std::int64_t tick) { return cellOn(clock, tick, l.shortest); };
        PnordeRatchet::Roller roller; roller.begin(0.0, clock, cell);
        Step now, next;                                       // what is repeated, and what waits for the next hit
        double rings = 0.0;
        const auto end = [&](double at, const PnordeRatchet::Answer& a) { const double own = at + (a.until - at) * std::max(0.01, a.gate > 0 ? a.gate / 100.0 : now.gate); return a.rolled && a.rings ? std::max(own, rings) : own; };
        const auto written = [&](double usual)                // where this hit stands without swing
        {
            const auto& c = roller.cell();
            if (!c.rolls() || !roller.lastWasHit()) return usual;
            const auto p = cellOn(paper, c.tick, 0.0);         // it may have more hits than are played (too fast ones are halved)
            return p.at[static_cast<size_t>(std::min(p.count, roller.hitIndex() * p.count / c.count))];
        };
        const auto play = [&](const Step& s, double at, const PnordeRatchet::Answer& a)
        {
            // PITCH off = the note before it, and that is the last one that really played.
            now = s;
            const auto who = PnordePitchPriority::choose(now.pitchOn, now.chord, l.chordFirst, known);
            now.single = who != PnordePitchPriority::Trigger::chord && who != PnordePitchPriority::Trigger::silence;
            if (!out.notes.empty() && now.single && out.notes.back().start + out.notes.back().length > at) out.notes.back().length = at - out.notes.back().start;
            if (!now.single) { off = -1.0; return; }
            if (now.pitchOn) pitch = now.pitch; else now.pitch = pitch;
            known = true;
            now.base = std::clamp(static_cast<int>(std::lround(now.pitch)), 0, 127);
            now.key = std::clamp(now.base + a.shiftFrom(now.base, l.scale), 0, 127);
            rings = a.rolled ? now.from + now.span * now.gate : at + (a.until - at) * now.gate;
            const bool bends = !a.rolled && at <= now.from + 1.0e-6 && off >= at - 1.0e-6 && now.slide > 0.0 && std::abs(now.pitch - struck) <= l.bend;
            if (!bends) struck = now.key;
            const double until = a.rolled ? end(at, a) : rings;
            const int strength = std::clamp(static_cast<int>(std::lround(now.strength * a.level)), 1, 127);
            if (bends && !out.notes.empty() && out.notes.back().note == now.key) out.notes.back().length = until - out.notes.back().start;
            else out.notes.push_back({ at, until - at, now.key, strength, a.rolled ? written(now.written) : at > now.from + 1.0e-6 ? cellOn(paper, roller.cell().tick, 0.0).start : now.written, bends });
            off = until;
        };
        std::int64_t tick = 0;
        for (int guard = 0; guard < 1 << 20; ++guard)
        {
            const double step = PnordeSwing::boundaryAt(tick, 0.0, l.seq.step, l.seq.swing), at = std::min(step, roller.nextTime());
            if (at >= out.length - 1.0e-6) break;
            if (roller.changesAt() <= at + PnordeRatchet::same)
            {
                const double when = roller.changesAt();
                if (const auto a = roller.change(cell); a.what == PnordeRatchet::Answer::play) play(next, when, a);
                continue;
            }
            if (step <= at + PnordeRatchet::same)
            {
                const auto here = static_cast<size_t>(cellAt(l.seq, tick, l.reverse));
                if (!l.on[here] || !l.seq.sounds[here]) { if (roller.rest(step).what == PnordeRatchet::Answer::stop) off = std::min(off, step); ++tick; continue; }
                Step s; s.from = step; s.span = PnordeSwing::stepSpan(tick, 0.0, l.seq.step, l.seq.swing); s.written = static_cast<double>(tick) * l.seq.step;
                const auto pitchCell = ask(l.pitch, 0, step);
                s.pitchOn = l.pitchOn[pitchCell]; s.chord = l.chord && l.chord(step);
                s.pitch = std::clamp(l.home + 12.0 * l.octave.values[ask(l.octave, 1, step)] + (l.semitones ? l.semitones(l.pitch.values[pitchCell]) : l.pitch.values[pitchCell] / 10.0), 0.0, 127.0);
                s.strength = std::clamp(static_cast<int>(std::lround(l.velocity.values[ask(l.velocity, 2, step)] * 1.27)), 1, 127);
                s.gate = l.gate.values[ask(l.gate, 3, step)] / 100.0; s.slide = l.slide.values[ask(l.slide, 4, step)];
                auto a = roller.note(step, s.span, true, cell);
                if (!a.rolled) a.until = step + s.span;
                if (a.what == PnordeRatchet::Answer::wait) next = s; else play(s, step, a);
                ++tick; continue;
            }
            const auto a = roller.hit(cell);
            if (a.what == PnordeRatchet::Answer::play) play(next, at, a);
            else if (a.what == PnordeRatchet::Answer::again && now.single)
            {
                off = end(at, a);
                if (const int key = std::clamp(now.base + a.shiftFrom(now.base, l.scale), 0, 127); key != now.key) struck = now.key = key;      // it climbs or falls
                if (!out.notes.empty() && out.notes.back().start + out.notes.back().length > at) out.notes.back().length = at - out.notes.back().start;
                out.notes.push_back({ at, off - at, now.key, std::clamp(static_cast<int>(std::lround(now.strength * a.level)), 1, 127), written(at), struck != now.key });
            }
        }
        return;
    }
    for (std::int64_t tick = 0;; ++tick)
    {
        const double at = PnordeSwing::boundaryAt(tick, 0.0, l.seq.step, l.seq.swing);
        if (at >= out.length - 1.0e-6) break;
        const auto here = static_cast<size_t>(cellAt(l.seq, tick, l.reverse));
        if (!l.on[here] || !l.seq.sounds[here]) continue;
        const auto pitchCell = ask(l.pitch, 0, at);
        const auto who = PnordePitchPriority::choose(l.pitchOn[pitchCell], l.chord && l.chord(at), l.chordFirst, known);
        if (who == PnordePitchPriority::Trigger::chord || who == PnordePitchPriority::Trigger::silence) { off = -1.0; continue; }
        if (l.pitchOn[pitchCell])
            pitch = std::clamp(l.home + 12.0 * l.octave.values[ask(l.octave, 1, at)] + (l.semitones ? l.semitones(l.pitch.values[pitchCell]) : l.pitch.values[pitchCell] / 10.0), 0.0, 127.0);
        known = true;
        const int key = std::clamp(static_cast<int>(std::lround(pitch)), 0, 127), strength = std::clamp(static_cast<int>(std::lround(l.velocity.values[ask(l.velocity, 2, at)] * 1.27)), 1, 127);
        const double span = PnordeSwing::stepSpan(tick, 0.0, l.seq.step, l.seq.swing), gate = l.gate.values[ask(l.gate, 3, at)] / 100.0;
        const bool bends = off >= at - 1.0e-6 && l.slide.values[ask(l.slide, 4, at)] > 0 && std::abs(pitch - struck) <= l.bend;
        if (!bends) struck = key;
        // NOTE REPEAT: the same note several times inside this step
        const int hits = l.repeats ? std::max(1, PnordeStrum::repeatHits(l.repeat.values[ask(l.repeat, 5, at)], span)) : 1;
        const double each = span / hits, sounds = each * gate, paper = static_cast<double>(tick) * l.seq.step;
        if (bends && !out.notes.empty() && out.notes.back().note == key) out.notes.back().length = at + sounds - out.notes.back().start;
        else out.notes.push_back({ at, sounds, key, strength, paper, bends });
        for (int h = 1; h < hits; ++h) out.notes.push_back({ at + h * each, sounds, key, strength, paper + h * l.seq.step / hits, bends });
        off = at + (hits - 1) * each + sounds;
    }
}
}
