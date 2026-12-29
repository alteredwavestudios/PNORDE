// ============================================================================
// PnordeRhythmLine.h - v0.21.0 notes for a rhythm: a melody or a bass line on the hits of RHYTHM
// ============================================================================
// WHAT IT DOES
//   RHYTHM decides WHEN something plays. This file decides WHICH note every hit plays, and writes it into the
//   PITCH and OCTAVE lanes. The hits themselves are never touched.
//
// WHO USES IT
//   PnordeRhythmPanel.inl: "PITCH PLAYS A: MELODY | BASS LINE", when PITCH is ticked.
//
// HOW IT WORKS
//   * The chords come from the CHORD lane. Without chords it is the home chord of your KEY.
//   * MELODY: PnordeMelody::make() with the hits as its rhythm (Wishes::given), in one of its colours.
//     "LIKE THE STYLE" is not made here: that is the line PnordeRhythm.h has always written.
//   * BASS LINE: PnordeBassLines writes the idea in its own rhythm; every hit takes the note that idea plays
//     at that moment. The first hit of a new chord gets the root.
//   * A SEQ of one bar under four bars of chords: PITCH and OCTAVE become longer than SEQ, so that every
//     round of the hits gets the notes of its own chord.
//
// BE CAREFUL
//   No JUCE; editor thread only. It never leaves your SCALE, because it does not change the SCALE.
// ============================================================================
#pragma once
#include "PnordeRhythm.h"
#include "PnordeBand.h"
#include <vector>
#include <utility>

namespace PnordeRhythmLine
{
struct Wish
{
    int kind = PnordeBand::melodyLine;
    int colour = -1;                    // PnordeMelody::Colour, -1 = LIKE THE STYLE (not made here)
    int idea = PnordeBassLines::rootFive;
    int range = 50, lowest = 28;
    std::uint32_t seed = 1;
    bool active() const noexcept { return kind == PnordeBand::bassLine || colour >= 0; }
};
// `song` = the chords (PnordeBassLines::Song), `scale` = PNORDE's scale number, `up` = octaves that a bass line has
// to be written higher to sound where it should (GLOBAL OCTAVE, start of the PITCH lane). false: nothing was written.
inline bool write(std::vector<PnordeRhythm::Lane>& lanes, const Wish& wish, PnordeBassLines::Song song, int scale, int up)
{
    using PnordeRhythm::Lane;
    Lane *seq = nullptr, *pitch = nullptr, *octave = nullptr;
    for (auto& l : lanes) { if (l.row == 0) seq = &l; else if (l.row == 1) pitch = &l; else if (l.row == 4) octave = &l; }
    if (!wish.active() || seq == nullptr || pitch == nullptr || !(seq->stepBeats > 0.0)) return false;
    const double step = seq->stepBeats;
    const int n = std::clamp(seq->length, 1, PnordeRhythm::maxSteps), key = song.tonality.key;
    const double bar = PnordeMeter::barBeats(song.meter);
    const int barSteps = std::abs(bar / step - std::round(bar / step)) < 0.01 ? std::max(1, static_cast<int>(std::lround(bar / step))) : n;
    if (song.chords.empty()) song.chords.push_back({ 0.0, std::max(bar, n * step), PnordeBass::harmonyOf(key, 0, song.tonality.scale) });
    // 1. How long until hits and chords are back at the start together?
    int total = n;
    while (total * step < song.beats() - 1.0e-6 && total + n <= PnordeRhythm::maxSteps) total += n;
    std::vector<int> hits;
    for (int i = 0; i < total; ++i) if (seq->gates[static_cast<size_t>(i % n)]) hits.push_back(i);
    if (hits.empty()) return false;
    std::vector<int> tenths;                                            // one pitch per hit
    if (wish.kind == PnordeBand::melodyLine)
    {
        std::vector<PnordeMelody::ChordIn> under;
        for (double round = 0.0; round < total * step - 1.0e-6; round += std::max(step, song.beats()))
            for (const auto& c : song.chords)
            {
                PnordeMelody::ChordIn in;
                in.start = static_cast<int>(std::lround((round + c.start) / step)); in.length = std::max(1, static_cast<int>(std::lround(c.beats / step)));
                if (in.start >= total) break;
                in.length = std::min(in.length, total - in.start); in.root = std::max(0, c.harmony.root);
                for (int part : { 0, c.harmony.third, c.harmony.fifth }) in.notes |= 1 << ((in.root + part) % 12);
                in.top = 60 + (in.root + c.harmony.fifth) % 12;
                if (!under.empty() && under.back().start == in.start) under.back() = in; else under.push_back(in);
            }
        PnordeMelody::Wishes w;
        w.key = key; w.scale = PnordeBand::detail::melodyScale(scale, key, under); w.borrow = false;
        w.colour = wish.colour; w.reach = wish.range; w.seed = wish.seed; w.length = total; w.barSteps = barSteps; w.grid = 1; w.chordNotes = 76;
        w.beats.clear();
        const int quarter = std::max(1, static_cast<int>(std::lround(1.0 / step)));
        for (int at = 0; at < barSteps; at += quarter) w.beats.push_back(std::min(quarter, barSteps - at));
        for (size_t i = 0; i < hits.size(); ++i) w.given.push_back({ hits[i], (i + 1 < hits.size() ? hits[i + 1] : total) - hits[i] });
        for (const auto& note : PnordeMelody::make(under, w).notes) tenths.push_back(note.pitch);
        if (tenths.size() != hits.size()) return false;
    }
    else
    {
        if (wish.idea == PnordeBassLines::likeTheStrum)
        {
            song.hits.assign(static_cast<size_t>(std::max(1, static_cast<int>(std::lround(total * step * 4.0)))), 0);
            for (int h : hits) if (const auto at = static_cast<size_t>(std::lround(h * step * 4.0)); at < song.hits.size()) song.hits[at] = 100;
        }
        PnordeBassLines::Wish idea; idea.idea = wish.idea; idea.seed = wish.seed <= 1 ? 0 : wish.seed; idea.lowest = wish.lowest;
        auto lane = PnordeBassLines::write(song, idea).lane;
        lane.swing = PnordeSwing::straight;
        struct Heard { double start; int note; };
        std::vector<Heard> heard;
        PnordeBass::listen(lane, song.tonality, 0.0, total * step, [&](double at) { return song.at(at); }, [&](double at) { return song.after(at); },
                           [&](double start, double, int note, int) { heard.push_back({ start, note }); });
        double chordStart = -1.0;
        for (int h : hits)
        {
            const double t = h * step, round = std::floor((t + 1.0e-6) / song.beats()) * song.beats();
            double begins = round;
            for (const auto& c : song.chords) if (round + c.start <= t + 1.0e-6) begins = round + c.start;
            const auto harmony = song.at(t);
            const int root = harmony.bass >= 0 ? harmony.bass : std::max(0, harmony.root);
            int note = wish.lowest + PnordeBass::pc(root - wish.lowest);
            if (std::abs(begins - chordStart) < 1.0e-6) for (const auto& x : heard) if (x.start <= t + 1.0e-6 && x.start >= begins - 1.0e-6) note = x.note;      // else: the first hit of a new chord is its root
            chordStart = begins;
            if (song.tonality.scale != 0xfff) { note = PnordeBand::detail::insideScale(note, song.tonality.scale); if (note < wish.lowest) note += 12; }
            tenths.push_back(note * 10);
        }
    }
    // 2. Into the lanes. Steps without a hit keep the note before them.
    for (auto* l : { pitch, octave }) if (l != nullptr) { l->length = total; l->division = seq->division; l->timing = seq->timing; l->swing = seq->swing; l->stepBeats = step; }
    int low = 9, high = -9;
    std::vector<std::pair<int, int>> cells;
    for (int t : tenths)
    {
        int value = 0, oct = 0;
        PnordeCompositionEngine::encodePitch(t / 10.0 - 60.0 - key, key, value, oct);
        if (wish.kind == PnordeBand::bassLine) oct += up;
        low = std::min(low, oct); high = std::max(high, oct);
        cells.push_back({ value, oct });
    }
    const int fit = low < -4 ? -4 - low : high > 4 ? 4 - high : 0;      // the whole line moves, never one note alone
    size_t next = 0;
    for (int i = 0; i < total; ++i)
    {
        while (next + 1 < hits.size() && hits[next + 1] <= i) ++next;
        pitch->values[static_cast<size_t>(i)] = cells[next].first;
        if (octave != nullptr) octave->values[static_cast<size_t>(i)] = std::clamp(cells[next].second + fit, -4, 4);
    }
    return true;
}
}
