// ============================================================================
// PnordeMeter.h - v0.9.8 time signatures (JUCE-free)
// ============================================================================
// WHAT IT DOES
// A meter says how long a bar is, which note value counts it, and how its
// beats group: 7/8 = 2+2+3 (ONE-two THREE-four FIVE-six-seven). Used by
// COMPOSITION (bar length, chord steps, melody rhythm, accents), the STRUM
// performer (accents follow the grouping) and DRAG MIDI (time signature).
// 4/4 is index 0 and behaves exactly as before.
//
// HOW TO ADD A TIME SIGNATURE
//   A name at the end of enum Index (before `count`), one line in get(): the bar length in
//   quarter notes, what is counted, how many of them, and how they group (7/8 = 2+2+3), and
//   its short name in shortName().
//
// WHO USES IT
//   COMPOSITION, PnordeStrum.h, PnordeRhythm.h, PnordeMidiExport.h.
// BE CAREFUL
//   Songs save the number of a time signature: new ones only at the end.
// ============================================================================
#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace PnordeMeter
{
enum Index { m44 = 0, m34, m68, m54, m78, m98, m128, count };

struct Meter
{
    const char* name;
    int numerator, denominator;
    double barBeats;        // quarter notes in one bar
    int unitDivision;       // PNORDE lane division of one counting unit (2 = 1/8, 3 = 1/4)
    double unitBeats;       // quarter notes in one unit
    int units;              // units in one bar
    std::array<int, 4> groups; // units per group (0 = unused)
    const char* feel;       // plain English
};

inline const Meter& get(int index) noexcept
{
    static const std::array<Meter, count> table {{
        { "4/4", 4, 4, 4.0, 3, 1.0, 4, {{ 2, 2, 0, 0 }}, "four beats: strong 1, medium 3" },
        { "3/4", 3, 4, 3.0, 3, 1.0, 3, {{ 3, 0, 0, 0 }}, "waltz: ONE-two-three" },
        { "6/8", 6, 8, 3.0, 2, 0.5, 6, {{ 3, 3, 0, 0 }}, "two big beats of three: ONE-two-three FOUR-five-six" },
        { "5/4 (3+2)", 5, 4, 5.0, 3, 1.0, 5, {{ 3, 2, 0, 0 }}, "five: ONE-two-three FOUR-five" },
        { "7/8 (2+2+3)", 7, 8, 3.5, 2, 0.5, 7, {{ 2, 2, 3, 0 }}, "seven: ONE-two THREE-four FIVE-six-seven" },
        { "9/8 aksak (2+2+2+3)", 9, 8, 4.5, 2, 0.5, 9, {{ 2, 2, 2, 3 }}, "the 'limping' aksak: three short groups and a long one" },
        { "12/8", 12, 8, 6.0, 2, 0.5, 12, {{ 3, 3, 3, 3 }}, "four big beats of three (slow blues, gospel, doo-wop)" },
    }};
    return table[static_cast<size_t>(std::clamp(index, 0, count - 1))];
}
inline int clampIndex(int index) noexcept { return std::clamp(index, 0, count - 1); }
// "7/8": the name without the grouping (v0.25.0).
inline const char* shortName(int index) noexcept
{
    static constexpr const char* names[count] { "4/4", "3/4", "6/8", "5/4", "7/8", "9/8", "12/8" };
    return names[static_cast<size_t>(clampIndex(index))];
}
inline double barBeats(int index) noexcept { return get(index).barBeats; }
// 1/16 steps in one bar (the melody grid).
inline int steps16(int index) noexcept { return static_cast<int>(std::lround(get(index).barBeats * 4.0)); }

// Where a moment sits in the bar: 2 = the downbeat, 1 = a group start, 0 = another
// unit, -1 = between units (off-beat). `inBar` is in quarter notes from the bar start.
inline int weight(int index, double inBar) noexcept
{
    const auto& m = get(index);
    if (inBar < 0.02 || m.barBeats - inBar < 0.02) return 2;
    const double u = inBar / m.unitBeats;
    const double nearest = std::round(u);
    if (std::abs(u - nearest) * m.unitBeats > 0.02) return -1;
    int start = 0;
    for (int g : m.groups)
    {
        if (g <= 0) break;
        if (static_cast<int>(nearest) == start) return 1;
        start += g;
    }
    return 0;
}
// Units at which a group starts (for accents written into lanes).
inline bool groupStart(int index, int unit) noexcept
{
    const auto& m = get(index);
    unit = ((unit % m.units) + m.units) % m.units;
    int start = 0;
    for (int g : m.groups)
    {
        if (g <= 0) break;
        if (unit == start) return true;
        start += g;
    }
    return false;
}
// A 1/16 step that starts a group (4/4: never - the old melody rhythms stay as they were).
inline bool groupStart16(int index, int pos16) noexcept
{
    if (index == m44) return false;
    const int unit16 = static_cast<int>(std::lround(get(index).unitBeats * 4.0));
    return unit16 > 0 && pos16 % unit16 == 0 && groupStart(index, pos16 / unit16);
}
// Does a pattern `lengthBeats` long fit this bar (the bar is a whole number of
// pattern repeats, or the pattern a whole number of bars)?
inline bool fits(int index, double lengthBeats) noexcept
{
    if (lengthBeats <= 0.0) return true;
    const double bar = barBeats(index);
    const double a = bar / lengthBeats, b = lengthBeats / bar;
    const auto whole = [](double x) { return x >= 0.999 && std::abs(x - std::round(x)) < 1.0e-6; };
    return whole(a) || whole(b);
}
}
