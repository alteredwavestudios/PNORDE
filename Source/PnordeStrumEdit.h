// ============================================================================
// PnordeStrumEdit.h - the STRUM EDITOR's model (PNORDE v0.9.4), JUCE-free
// ============================================================================
// WHAT IT DOES
//   The editor shows a strum pattern like a DAW piano roll that is "folded"
//   to the chord: one row per chord voice (1 = lowest note ... 9, and O = the
//   bass an octave lower), one column per slot of the pattern's grid (1/8,
//   1/16 ...). Each note has a velocity and a length; each column has a
//   stroke direction (together, strum up the strings, strum down, or STOP).
//
//   fromPattern() reads ANY pattern (a preset or yours) into this model,
//   so every preset can be opened and studied; toScore() writes the model
//   back as a score (see PnordeStrum.h) for MY PATTERNS.
//
// WHO USES IT
//   The strum editor in PluginEditor.cpp, and the pictures of strums.
// BE CAREFUL
//   A pattern that is opened and saved again must be the same pattern. PnordeV0904 and PnordeV1400 tests check that.
// ============================================================================
#pragma once
#include "PnordeStrum.h"
#include <algorithm>
#include <string>
#include <vector>
#include <type_traits>

namespace PnordeStrumEdit
{
constexpr int rowCount = 10;          // row 0 = O (octave below), rows 1..9 = voices 1..9
constexpr int maxColumns = 64;
enum Direction { together = 0, strumUp, strumDown, stopAll, directionCount };
struct Note
{
    int column = 0;
    int row = 1;
    int velocity = 100;   // % of the VELOCITY lane, 1..150
    int length = 100;     // hundredths of a slot, 10..6400
    int offset = 0;       // v0.9.8: hundredths of a slot late, 0..95 (hand placement)
};
struct Model
{
    std::string name = "MY PATTERN";
    int family = PnordeStrum::guitar;
    int grid = PnordeStrum::g16;
    float swing = 0.5f;
    float strumMs = 14.0f;
    int columns = 16;
    std::vector<int> direction = std::vector<int>(16, together);
    std::vector<Note> notes;

    void setColumns(int n)
    {
        columns = std::clamp(n, 1, maxColumns);
        direction.resize(static_cast<size_t>(columns), together);
        notes.erase(std::remove_if(notes.begin(), notes.end(), [this](const Note& x) { return x.column >= columns; }), notes.end());
    }
    int find(int column, int row) const noexcept
    {
        for (size_t i = 0; i < notes.size(); ++i)
            if (notes[i].column == column && notes[i].row == row) return static_cast<int>(i);
        return -1;
    }
    int notesIn(int column) const noexcept
    {
        int n = 0;
        for (const auto& x : notes) n += x.column == column ? 1 : 0;
        return n;
    }
};

inline char rowToken(int row) noexcept { return row <= 0 ? 'O' : static_cast<char>('0' + std::clamp(row, 1, 9)); }

// Model -> score words. Empty columns are '.', STOP columns '-'.
inline std::string toScore(const Model& m)
{
    std::string out;
    for (int c = 0; c < m.columns; ++c)
    {
        if (c > 0) out += ' ';
        const int dir = c < static_cast<int>(m.direction.size()) ? m.direction[static_cast<size_t>(c)] : together;
        if (dir == stopAll) { out += '-'; continue; }
        std::vector<Note> in;
        for (const auto& n : m.notes) if (n.column == c) in.push_back(n);
        if (in.empty()) { out += '.'; continue; }
        std::sort(in.begin(), in.end(), [](const Note& a, const Note& b) { return a.row < b.row; });
        std::string word;
        if (dir == strumUp) word = "s";
        else if (dir == strumDown) word = "z";
        for (const auto& n : in)
        {
            if (!word.empty()) word += '+';
            word += rowToken(n.row);
            word += ':' + std::to_string(std::clamp(n.velocity, 1, 150)) + ':' + std::to_string(std::clamp(n.length, 10, 6400));
            if (n.offset > 0) word += ':' + std::to_string(std::clamp(n.offset, 0, 95));   // v0.9.8
        }
        out += word;
    }
    return out.empty() ? std::string(".") : out;
}

// Any pattern -> model, for a chord of `count` notes (sorted low to high).
// Voices the grid cannot show (banjo drone, boogie walking bass, voices
// above 9) are counted in *lost.
// noteLength (v0.13.1) = the NOTE LENGTH of the song: a preset is drawn as long as it sounds,
// so your copy of it sounds the same (your own strums do not follow NOTE LENGTH any more).
inline Model fromPattern(const PnordeStrum::Pattern& p, const int* sortedChord, int count, int* lost = nullptr, int noteLength = 0)
{
    using namespace PnordeStrum;
    Model m;
    m.name = p.name;
    m.family = p.family;
    m.grid = std::clamp(p.grid, 1, static_cast<int>(gridCount) - 1);
    m.swing = p.swing;
    m.strumMs = p.strumMs;
    const int n = std::clamp(count, 1, maxVoices);
    const int length = p.oneShot ? 1 : std::clamp(scoreLength(p.score, n), 1, maxColumns);
    m.columns = length;
    m.direction.assign(static_cast<size_t>(length), together);
    int dropped = 0;
    std::vector<int> ringing;   // indices into m.notes still to be given a length
    for (int s = 0; s < length; ++s)
    {
        const Hit h = hitAt(p.score, s, n, sortedChord);
        if (h.kind == Hit::stop)
        {
            m.direction[static_cast<size_t>(s)] = stopAll;
            continue;
        }
        if (h.kind != Hit::strike) continue;
        if (h.spreadScale >= 0.75f) m.direction[static_cast<size_t>(s)] = h.descending ? strumDown : strumUp;
        for (int i = 0; i < h.voiceCount; ++i)
        {
            const int v = h.voices[static_cast<size_t>(i)];
            const int row = v == voiceOctaveBelow ? 0 : (v >= 0 && v < 9 ? v + 1 : -1);
            if (row < 0) { ++dropped; continue; }
            Note note;
            note.column = s;
            note.row = row;
            note.velocity = std::clamp(static_cast<int>(std::lround(h.velocity * h.velocityOf(v) * 100.0f)), 1, 150);
            const float own = h.lengthOf(v) > 0.0f ? h.lengthOf(v) : h.lengthSlots;
            if (own > 0.0f) note.length = std::clamp(static_cast<int>(std::lround(own * 100.0f)), 10, 6400);
            else if (p.letRing) { note.length = 0; ringing.push_back(static_cast<int>(m.notes.size())); }
            else note.length = 92;
            if (noteLength > 0 && note.length > 0 && !p.oneShot)
            {
                const double slot = gridBeats(m.grid);
                note.length = std::clamp(static_cast<int>(std::lround(100.0 / slot * strokeBeats(slot * note.length / 100.0, slot * slotsToNext(p.score, s, n), h.muted, noteLength))), 10, 6400);
            }
            note.offset = std::clamp(static_cast<int>(std::lround(h.offsetOf(v) * 100.0f)), 0, 95);
            if (m.find(s, row) < 0) m.notes.push_back(note);
        }
    }
    // Let-ring notes sound until the same string is struck again, a STOP, or the end.
    for (int index : ringing)
    {
        auto& note = m.notes[static_cast<size_t>(index)];
        int until = length;
        for (int c = note.column + 1; c < length; ++c)
            if (m.direction[static_cast<size_t>(c)] == stopAll || m.find(c, note.row) >= 0) { until = c; break; }
        if (p.oneShot) until = 4;   // a single stroke rings on: show one bar of it
        note.length = std::clamp((until - note.column) * 100, 10, 6400);
    }
    if (lost != nullptr) *lost = dropped;
    return m;
}

// Counting names for the columns ("1 e & a" ...), by grid.
inline std::string countName(int grid, int column)
{
    using namespace PnordeStrum;
    const double beats = gridBeats(grid);
    const double at = beats * column;
    const int beat = static_cast<int>(std::floor(at + 1.0e-6));
    const double frac = at - beat;
    const std::string number = std::to_string(beat % 4 + 1);
    if (frac < 1.0e-6) return number;
    if (std::abs(frac - 0.5) < 1.0e-6) return "&";
    if (std::abs(frac - 0.25) < 1.0e-6) return "e";
    if (std::abs(frac - 0.75) < 1.0e-6) return "a";
    if (std::abs(frac - 1.0 / 3.0) < 1.0e-4) return "trip";
    if (std::abs(frac - 2.0 / 3.0) < 1.0e-4) return "let";
    return "";
}

// v0.25.0: the same in another time signature (a PnordeMeter::Index). 5/4 counts to five; 6/8, 7/8, 9/8 and 12/8 count
// their eighth notes ("1 2 3 4 5 6 7"). strong = a group begins here: in 7/8 = 2+2+3 that is 1, 3 and 5.
inline std::string countIn(int meter, int grid, int column, bool& strong)
{
    const auto& m = PnordeMeter::get(meter);
    const double units = std::max(0.0, std::fmod(PnordeStrum::gridBeats(grid) * column + 1.0e-6, m.barBeats) - 1.0e-6) / m.unitBeats;
    const int whole = static_cast<int>(units + 1.0e-4);
    const double rest = units - whole;
    const auto is = [rest](double x) { return std::abs(rest - x) < 1.0e-3; };
    strong = is(0.0) && (m.denominator != 8 || PnordeMeter::groupStart(meter, whole));
    return is(0.0) ? std::to_string(whole + 1) : is(0.5) ? "&" : is(0.25) ? "e" : is(0.75) ? "a" : is(1.0 / 3.0) ? "trip" : is(2.0 / 3.0) ? "let" : "";
}

// The words of a score (or the single generator word).
inline std::vector<std::string> words(const char* score)
{
    std::vector<std::string> out;
    if (score == nullptr) return out;
    std::string w;
    for (const char* p = score; ; ++p)
    {
        if (*p == ' ' || *p == 0) { if (!w.empty()) out.push_back(w); w.clear(); if (*p == 0) break; }
        else w += *p;
    }
    return out;
}

}
