// ============================================================================
// PnordePractice.h - PRACTICE: a strum that starts slowly and gets faster (v0.19.0)
// ============================================================================
// WHAT IT DOES
//   Makes one long tape for the tape machine (PnordeHearLoop.h): one bar that only counts, then the same
//   strum round after round, every round a little faster. The last round goes on for as long as you like.
//   And it says, for every place on that tape, where the strum is then: the picture needs to know.
// WHO USES IT
//   PnordeComposerPractice.inl (LEARN, YOUR STRUM), PnordeComposerLine.inl (LEARN, YOUR LINE, v0.21.0) and
//   PnordeComposerPracticeSong.inl (LEARN, PRACTICE, v0.25.3).
// HOW IT WORKS
//   The tape machine counts in beats of your song. A round at 50 % is the same music with twice as many
//   beats between its notes. `rounds` keeps where each round begins and how fast it is.
// HOW TO CHANGE IT
//   how fast each round is     `steps` (part of the speed you chose; the last one must be 1)
//   how long a round is        `shortest` bars
// BE CAREFUL
//   The round that repeats must begin with nothing ringing. closeAll() makes sure of it.
//   No JUCE here, so tests/test_v1900_finishing.cpp can check every strum.
// ============================================================================
#pragma once
#include "PnordeHearLoop.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <map>
#include <utility>
#include <vector>

namespace PnordePractice
{
inline constexpr std::array<double, 6> steps { 0.5, 0.6, 0.7, 0.8, 0.9, 1.0 };
constexpr int shortest = 4;

struct Round { double start = 0.0, length = 0.0, speed = 1.0; };         // beats of the tape; 1.0 = as fast as the song
struct Plan
{
    PnordeHearLoop::Loop tape;
    std::vector<Round> rounds;
    double count = 0.0;                                                  // the counting bar, in beats of the tape
    int counts = 0;                                                      // how many times it counts
    int first = 0;                                                       // the step the first round has (v0.21.0: you can begin at 80 %)
    bool empty() const noexcept { return tape.empty() || rounds.empty(); }
};
// A place on the tape.
struct Place
{
    int counting = 0;                                                    // 1, 2, 3 ...: it still counts. 0 = it plays
    int round = 0;                                                       // 0 is the first one
    double beat = 0.0, speed = 1.0;                                      // where the strum is, in beats of the song, and how fast
};
// Where are we on the tape: counting in, or in which round, at which beat, how fast?
inline Place where(const Plan& plan, double beat) noexcept
{
    Place p;
    if (plan.rounds.empty()) return p;
    p.speed = plan.rounds.front().speed;
    if (beat < plan.count - 1.0e-6)
    {
        p.counting = std::clamp(static_cast<int>(std::floor(beat / plan.count * plan.counts + 1.0e-6)) + 1, 1, std::max(1, plan.counts));
        return p;
    }
    for (int i = 0; i < static_cast<int>(plan.rounds.size()); ++i) if (plan.rounds[static_cast<size_t>(i)].start <= beat + 1.0e-6) p.round = i;
    const auto& r = plan.rounds[static_cast<size_t>(p.round)];
    p.speed = r.speed;
    p.beat = std::max(0.0, beat - r.start) * r.speed;
    return p;
}

// Whatever still sounds at this moment of the tape stops here.
inline void closeAll(PnordeHearLoop::Loop& tape, double at)
{
    using namespace PnordeHearLoop;
    std::map<std::pair<int, int>, bool> on;
    bool bent = false, pedal = false;
    std::map<int, bool> sliding;
    auto ordered = tape; ordered.tidy();
    for (const auto& e : ordered.events)
    {
        if (e.code < 128) on[{ e.part, e.code }] = e.on;
        else if (e.code == bendCode) bent = e.value != 8192;
        else if (e.code == pedalCode) pedal = e.value > 0;
        else if (e.code >= slideCode && e.code < slideCode + 128) sliding[e.code] = e.value != 8192;
    }
    for (const auto& [note, sounds] : on) if (sounds) tape.add(at, false, note.second, 0, note.first);
    for (const auto& [code, slides] : sliding) if (slides) tape.add(at, true, code, 8192);
    if (bent) tape.add(at, true, bendCode, 8192);
    if (pedal) tape.add(at, true, pedalCode, 0);
}

// A piece out of a tape, from this beat to that one (v0.25.3). What already sounds when it begins is struck there, and
// what still sounds at its end is let go, so the piece can go round by itself.
inline PnordeHearLoop::Loop cut(const PnordeHearLoop::Loop& whole, double from, double to)
{
    using namespace PnordeHearLoop;
    Loop piece;
    piece.chords = whole.chords; piece.barBeats = whole.barBeats; piece.length = std::max(0.0, to - from);
    auto ordered = whole; ordered.tidy();
    std::map<std::pair<int, int>, Event> held;                           // notes that sound when the piece begins
    std::map<int, Event> set;                                            // where the bends and the pedal stand then, and which chord it is
    std::vector<Event> inside;
    for (auto e : ordered.events)
    {
        if (e.beat < from - 1.0e-6)
        {
            if (e.code >= pressureCode && e.code < bendCode) continue;   // the pressure of single notes starts anew
            if (e.code >= 128) set[e.code] = e;
            else if (e.on) held[{ e.part, e.code }] = e;
            else held.erase({ e.part, e.code });
            continue;
        }
        if (e.beat > to - 1.0e-6) continue;
        e.beat = std::max(0.0, e.beat - from); inside.push_back(e);
    }
    const auto comes = [&inside](int part, int code, bool on)      // does the piece itself say so at its very beginning?
    { return std::any_of(inside.begin(), inside.end(), [&](const Event& e) { return e.beat < 0.05 && e.part == part && e.code == code && e.on == on; }); };
    for (auto& [code, e] : set) if (!comes(e.part, code, true)) { e.beat = 0.0; piece.events.push_back(e); }
    for (auto& [note, e] : held) if (!comes(note.first, note.second, true) && !comes(note.first, note.second, false)) { e.beat = 0.0; piece.events.push_back(e); }
    piece.events.insert(piece.events.end(), inside.begin(), inside.end());
    closeAll(piece, piece.length);
    return piece;
}

// once(speed)  the strum on its chord, `bars` bars of it, at this speed: a tape whose beats are already stretched
// chosen       the speed you chose for HEAR IT, 1.0 = as fast as the song
// click        the note that counts
// first        begin with this step instead of the slowest one: it counts you in at that speed, too (v0.21.0)
inline Plan make(const std::function<PnordeHearLoop::Loop(double)>& once, double chosen, int bars, double barBeats, int counts, int click, int first = 0)
{
    Plan plan;
    plan.counts = std::max(1, counts); plan.first = std::clamp(first, 0, static_cast<int>(steps.size()) - 1);
    const int again = std::max(1, (shortest + std::max(1, bars) - 1) / std::max(1, bars));         // so many times makes one round
    double at = 0.0;
    for (size_t step = static_cast<size_t>(plan.first); step < steps.size(); ++step)
    {
        const double speed = chosen * steps[step];
        const auto piece = once(speed);
        if (piece.empty()) return {};
        if (plan.rounds.empty())
        {
            plan.count = barBeats / speed;
            const double each = plan.count / plan.counts;
            for (int i = 0; i < plan.counts; ++i)
            {
                plan.tape.add(i * each, true, click, i == 0 ? 112 : 78);
                plan.tape.add(i * each + std::min(0.12, each * 0.4), false, click, 0);
            }
            plan.tape.barBeats = piece.barBeats;
            at = plan.count;
        }
        const double start = at;
        for (int n = 0; n < again; ++n)
        {
            const int chords = static_cast<int>(plan.tape.chords.size());
            plan.tape.chords.insert(plan.tape.chords.end(), piece.chords.begin(), piece.chords.end());
            for (auto e : piece.events)
            {
                e.beat = at + std::min(e.beat, piece.length);
                if (e.code == PnordeHearLoop::chordCode) e.value += chords;
                plan.tape.events.push_back(e);
            }
            at += piece.length;
            closeAll(plan.tape, at);
        }
        plan.rounds.push_back({ start, at - start, speed });
    }
    plan.tape.length = at;
    plan.tape.loopStart = plan.rounds.back().start;
    plan.tape.ownTime = true;
    return plan;
}
}
