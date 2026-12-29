// ============================================================================
// PnordeEuclidLanes.h - v0.12.0 the EUCLIDEAN tab of the RHYTHM window (maths)
// ============================================================================
// WHAT IT DOES
//   A Euclidean rhythm spreads HITS over STEPS as evenly as possible:
//   3 hits in 8 steps = x..x..x.  Every PNORDE lane can have its own ring:
//     * SEQ      - a hit is a step that plays,
//     * PITCH    - every hit moves the melody on, the gaps hold the note,
//     * the rest - a hit gets the HIGH value, the gaps get the LOW value.
//   Rings of different lengths (say 5 against 16) drift apart and meet again:
//   that is a polymeter.
//
// HOW IT IS BUILT
//   Ring     = the settings of one lane (what the sliders show).
//   apply()  = your lane + a Ring -> the new lane. Nothing is written here:
//              the window hands the result to the editor, which writes it.
//   famous() = rhythms from around the world that ARE Euclidean, by name.
//
// HOW TO CHANGE IT
//   * another famous rhythm: add a line to famous(). Write it as x and dots; the
//     steps, hits and rotation are worked out from the picture.
//   * another melody line for PITCH: add it to Line, lineName() and noteOf().
//
// No JUCE, no MIDI, never used by the audio thread. PnordeEuclidean.h has the one
// formula that decides which step is a hit.
// ============================================================================
#pragma once
#include "PnordeEuclidean.h"
#include "PnordeRhythm.h"
#include "PnordeCompositionEngine.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <vector>

namespace PnordeEuclidLanes
{
using PnordeRhythm::Lane;
constexpr int maxSteps = PnordeEuclidean::maxSteps;

// How the ring meets what is already in the lane.
enum Mode { replaceAll = 0, hitsOnly, mixIn, modeCount };
// What a ring does to its lane.
inline const char* modeName(int m) noexcept
{
    static constexpr const char* names[] { "REPLACE THE LANE", "ONLY TOUCH THE HITS", "MIX WITH MY VALUES" };
    return names[std::clamp(m, 0, modeCount - 1)];
}
// The path a melody takes, one note further on every hit.
enum Line { climb = 0, fall, wave, motif, lineCount };
// How values between hits move.
inline const char* lineName(int l) noexcept
{
    static constexpr const char* names[] { "CLIMB", "FALL", "UP AND DOWN", "LITTLE TUNE" };
    return names[std::clamp(l, 0, lineCount - 1)];
}

// The settings of one lane. Numbers are kept in range by clean().
struct Ring
{
    bool on = false;          // off = the lane is left alone
    int steps = 16;           // 1..128: the length of the ring
    int hits = 5;             // 0..steps
    int rotate = 0;           // 0..steps-1: turn the ring to the right
    bool flip = false;        // swap hits and gaps
    bool laneLength = false;  // true: the lane becomes as long as the ring (polymeter)
    int mode = replaceAll;
    int mix = 50;             // for MIX: 0 = my values, 100 = the ring
    int high = 95, low = 35;  // the values of a hit and of a gap (other lanes)
    int line = climb, start = 0, span = 5;   // PITCH: path, first scale step, how many scale steps
};
// A ring that makes sense for this lane.
inline Ring clean(Ring r, const Lane& lane) noexcept
{
    r.steps = std::clamp(r.steps, 1, maxSteps);
    r.hits = std::clamp(r.hits, 0, r.steps);
    r.rotate = ((r.rotate % r.steps) + r.steps) % r.steps;
    r.mode = std::clamp(r.mode, 0, modeCount - 1);
    r.mix = std::clamp(r.mix, 0, 100);
    r.high = std::clamp(r.high, lane.low, lane.high); r.low = std::clamp(r.low, lane.low, lane.high);
    r.line = std::clamp(r.line, 0, lineCount - 1);
    r.start = std::clamp(r.start, -7, 7); r.span = std::clamp(r.span, 1, 8);
    return r;
}
// A sensible ring for a lane that has none yet.
inline Ring ringFor(const Lane& lane) noexcept
{
    Ring r;
    r.steps = std::clamp(lane.length, 1, maxSteps);
    if (r.steps > 32) r.steps = 16;
    r.hits = std::max(1, (r.steps * 5 + 8) / 16);
    const int range = lane.high - lane.low;
    r.high = lane.role == PnordeRhythm::roleOctave ? 1 : lane.role == PnordeRhythm::roleRepeat ? 3 : lane.low + (range * 95 + 50) / 100;
    r.low = lane.role == PnordeRhythm::roleOctave ? 0 : lane.role == PnordeRhythm::roleRepeat ? 0 : lane.low + (range * 45 + 50) / 100;
    return clean(r, lane);
}
// Is this step a hit?
inline bool hitAt(const Ring& r, int step) noexcept
{
    return PnordeEuclidean::pulseAt(((step % r.steps) + r.steps) % r.steps, r.steps, r.hits, r.rotate) != r.flip;
}
// The ring as text: x..x..x.
inline std::string picture(const Ring& r)
{
    std::string s;
    for (int i = 0; i < r.steps; ++i) s += hitAt(r, i) ? 'x' : '.';
    return s;
}

// ---- rhythms you already know ---------------------------------------------------
// The patterns and their names are the ones in G. T. Toussaint, "The Euclidean
// Algorithm Generates Traditional Musical Rhythms" (see docs/ for the link).
struct Famous { const char* name; const char* picture; };
// Rhythms from around the world that are Euclidean.
inline const std::vector<Famous>& famous()
{
    static const std::vector<Famous> list {
        { "FOUR ON THE FLOOR   4 in 16", "x...x...x...x..." },
        { "TRESILLO  (Cuba)   3 in 8", "x..x..x." },
        { "CINQUILLO  (Cuba)   5 in 8", "x.xx.xx." },
        { "BOSSA NOVA  (Brazil)   5 in 16", "x..x..x...x..x.." },
        { "SAMBA  (Brazil)   7 in 16", "x.x..x.x.x..x.x." },
        { "BELL PATTERN  (West Africa)   7 in 12", "x.xx.x.xx.x." },
        { "CLAPPING SONG  (Venda, South Africa)   5 in 12", "x..x.x..x.x." },
        { "FANDANGO CLAPS  (Spain)   4 in 12", "x..x..x..x.." },
        { "AKSAK  (Turkey)   4 in 9", "x.x.x.x.." },
        { "RUCHENITZA  (Bulgaria)   4 in 7", "x.x.x.x" },
        { "FRAME DRUM  (Libya)   7 in 8", "x.xxxxxx" },
        { "NINE IN SIXTEEN  (Central Africa)", "x.xx.x.x.xx.x.x." } };
    return list;
}
// Steps, hits and rotation from a picture. False = it is not an even spread.
inline bool fromPicture(const std::string& text, Ring& r) noexcept
{
    const int n = static_cast<int>(text.size());
    if (n < 1 || n > maxSteps) return false;
    const int hits = static_cast<int>(std::count(text.begin(), text.end(), 'x'));
    for (int turn = 0; turn < n; ++turn)
    {
        bool same = true;
        for (int i = 0; i < n && same; ++i) same = PnordeEuclidean::pulseAt(i, n, hits, turn) == (text[static_cast<size_t>(i)] == 'x');
        if (!same) continue;
        r.steps = n; r.hits = hits; r.rotate = turn; r.flip = false;
        return true;
    }
    return false;
}
// The name of what the ring plays now, "" if it is nobody's.
inline std::string nameOf(const Ring& r)
{
    const auto now = picture(r);
    for (const auto& f : famous()) if (now == f.picture) return std::string(f.name).substr(0, std::string(f.name).find("   "));
    return {};
}

// ---- your lane + a ring ------------------------------------------------------------
namespace detail
{
// The scale step of the n-th hit.
inline int noteOf(const Ring& r, int hit) noexcept
{
    static constexpr int tune[8] { 0, 2, 4, 2, 1, 3, 2, 0 };
    switch (r.line)
    {
        case fall:  return r.start - hit % r.span;
        case wave:  { const int turn = std::max(1, 2 * (r.span - 1)), at = hit % turn; return r.start + (at < r.span ? at : turn - at); }
        case motif: return r.start + tune[hit % 8] % r.span;
        default:    return r.start + hit % r.span;
    }
}
// AMOUNT: between the old value and the new one.
inline int blend(int mine, int wanted, const Ring& r) noexcept
{
    return r.mode != mixIn ? wanted : mine + static_cast<int>(std::lround((wanted - mine) * r.mix / 100.0));
}
}
// Writes the ring into a lane.
inline Lane apply(Ring r, Lane lane, int scale)
{
    if (!r.on) return lane;
    r = clean(r, lane);
    // A ring that is longer than its lane would lose hits: the lane grows with it.
    if (r.laneLength || r.steps > lane.length) PnordeRhythm::setLength(lane, r.steps);
    scale = PnordeTunings::effective(std::clamp(scale, 0, PnordeScales::count - 1));
    // PITCH cells hold tenths of a semitone above the key; the key itself is added
    // while playing, so it must never be added here.
    const auto pitch = [&](int hit)
    { return std::clamp(static_cast<int>(std::lround(PnordeCompositionEngine::degreeSemis(scale, detail::noteOf(r, hit)) * 10.0)), lane.low, lane.high); };
    int played = 0;
    for (int i = 0; i < std::clamp(lane.length, 1, maxSteps); ++i)
    {
        const auto at = static_cast<size_t>(i);
        const bool hit = hitAt(r, i);
        if (r.mode == replaceAll) lane.rounds[at] = lane.nudge[at] = 0;          // v0.25.0: a new value counts every time, on the beat
        if (lane.role == PnordeRhythm::roleGate)
        {   // a step is on or off: there is no half way to mix
            lane.gates[at] = r.mode == replaceAll ? hit : hit || lane.gates[at];
            continue;
        }
        if (lane.role == PnordeRhythm::rolePitch)
        {
            if (hit) ++played;
            if (!hit && r.mode == hitsOnly) continue;
            lane.values[at] = std::clamp(detail::blend(lane.values[at], pitch(std::max(0, played - 1)), r), lane.low, lane.high);
            continue;
        }
        if (!hit && r.mode == hitsOnly) continue;
        lane.values[at] = std::clamp(detail::blend(lane.values[at], hit ? r.high : r.low, r), lane.low, lane.high);
    }
    return lane;
}

// ---- memory: one short word per lane ("2:1:16:5:3:0:0:0:50:95:35:0:0:5") -----------
inline std::string pack(int row, const Ring& r)
{
    std::string s;
    for (int v : { row, int(r.on), r.steps, r.hits, r.rotate, int(r.flip), int(r.laneLength), r.mode, r.mix, r.high, r.low, r.line, r.start, r.span })
        s += (s.empty() ? "" : ":") + std::to_string(v);
    return s;
}
// Reads one ring from a saved song.
inline bool unpack(const std::string& text, int& row, Ring& r) noexcept
{
    std::array<int, 14> v {};
    size_t n = 0;
    const char* c = text.c_str();
    while (n < v.size())
    {
        const bool minus = *c == '-';
        if (minus) ++c;
        if (*c < '0' || *c > '9') return false;
        int x = 0;
        while (*c >= '0' && *c <= '9') x = std::min(100000, x * 10 + (*c++ - '0'));
        v[n++] = minus ? -x : x;
        if (*c == ':') { ++c; continue; }
        break;
    }
    if (n != v.size() || *c != 0) return false;
    row = v[0]; r.on = v[1] != 0; r.steps = v[2]; r.hits = v[3]; r.rotate = v[4]; r.flip = v[5] != 0; r.laneLength = v[6] != 0;
    r.mode = v[7]; r.mix = v[8]; r.high = v[9]; r.low = v[10]; r.line = v[11]; r.start = v[12]; r.span = v[13];
    return true;
}
}
