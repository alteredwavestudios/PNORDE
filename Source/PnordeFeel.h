// ============================================================================
// PnordeFeel.h - HUMAN: how a real hand is a little early, late, loud or soft (v0.9.7)
// ============================================================================
// WHAT IT DOES
// PNORDE v0.9.7 HUMAN FEEL (pure C++17, no JUCE).
//
// HUMAN (one 0..100 amount) is split into six separate controls. Each one is
// -1 = AUTO: it follows HUMAN exactly as before (old songs play identically).
//   TIMING    how far each note wanders from the grid (hand delay + string jitter)
//   VELOCITY  accents by beat + note-to-note loudness variation
//   ROLL      how much each stroke's speed varies (no two strums alike)
//   SHAPE     stroke shape: the first strings struck land hardest, the end thins
//   CATCH     upstrokes catch fewer strings (0 = all, 100 = only the top 3)
//   LAY BACK  a steady 0..30 ms behind the beat (PNORDE plays live: never early)
//
// WHO USES IT
//   The FEEL window and COMPOSITION; PnordeStrum.h plays with the values.
// HOW TO CHANGE IT
//   A new preset: one line in presets, at the end.
// BE CAREFUL
//   -1 has to stay "AUTO": old songs have it everywhere.
// ============================================================================
#pragma once
#include <algorithm>
#include <array>
#include "PnordeGenreBook.h"

namespace PnordeFeel
{
enum Field { timing = 0, velocity, roll, shape, catchStrings, layBack, fieldCount };
using Values = std::array<int, fieldCount>;
inline constexpr Values automatic { -1, -1, -1, -1, -1, -1 };
inline const char* fieldName(int f) noexcept
{
    static constexpr const char* names[fieldCount] { "TIMING", "VELOCITY", "ROLL", "STROKE SHAPE", "UPSTROKE CATCH", "LAY BACK" };
    return names[std::clamp(f, 0, fieldCount - 1)];
}
inline int fieldMax(int f) noexcept { return f == layBack ? 30 : 100; }

struct Preset { const char* name; const char* about; Values values; };
inline constexpr int presetCount = 10;
// The presets, in the order of the menu.
inline const Preset& preset(int i) noexcept
{
    static constexpr std::array<Preset, presetCount> table {{
        { "AUTO (follow HUMAN)", "Every control follows the HUMAN amount (the v0.9.6 behaviour).", automatic },
        { "TIGHT STUDIO", "A session player on a click: small drift, even strokes, clear accents.", { 18, 30, 15, 35, 30, 0 } },
        { "RELAXED STRUMMER", "Folk / pop guitar: loose roll, bass strings ring first, light upstrokes.", { 45, 50, 45, 60, 55, 6 } },
        { "FLAMENCO FIRE", "Rasgueado attack: fast, hard first strings, sharp accents, on top of the beat.", { 25, 70, 35, 85, 40, 0 } },
        { "REGGAE SKANK", "Short, high off-beat chops: upstrokes catch only the top strings, laid back.", { 30, 45, 20, 50, 90, 14 } },
        { "FUNK CHOP", "Tight 16th scratch: precise timing, big accent contrast, small strums.", { 15, 75, 20, 55, 70, 0 } },
        { "LO-FI DRUNK", "Neo-soul / lo-fi keys: late, wandering, soft and uneven.", { 75, 55, 60, 30, 40, 22 } },
        { "CLASSICAL FINGERS", "Nylon fingerstyle: almost together, gentle bass, sung top voice.", { 25, 40, 25, 20, 10, 3 } },
        { "PIANO HANDS", "Keys: chords land almost together (slight bottom-up roll), dynamic accents.", { 30, 45, 15, 25, 0, 4 } },
        { "CAMPFIRE", "Big open strums: uneven speed, strings missed on the way up, behind the beat.", { 60, 60, 70, 70, 75, 10 } },
    }};
    return table[static_cast<size_t>(std::clamp(i, 0, presetCount - 1))];
}
inline int findPreset(const Values& v) noexcept
{
    for (int i = 0; i < presetCount; ++i) if (preset(i).values == v) return i;
    return -1;
}
inline Values clampValues(Values v) noexcept
{
    for (int f = 0; f < fieldCount; ++f) v[static_cast<size_t>(f)] = v[static_cast<size_t>(f)] < 0 ? -1 : std::min(v[static_cast<size_t>(f)], fieldMax(f));
    return v;
}
// COMPOSITION: each genre's players get a feel (PnordeBand genre order).
inline int presetFor(int genre, int performer) noexcept
{
    // genre: Funk JPop Metal HipHop Jazz EDM Techno House Math Classical Pop RnB Rock Soul Bossa Flamenco AfroCuban Highlife Orchestral Cinematic Blues Gospel
    //        + v0.9.9 JRock Disco ProgRock + v0.10.0 Ballad PostPunk Ska PsychRock
    static constexpr int guitar[29] { 5, 2, 1, 6, 7, 1, 1, 5, 2, 7, 2, 6, 9, 2, 7, 3, 2, 4, 7, 2, 9, 2, 1, 5, 2, 7, 1, 4, 2 };
    static constexpr int keys[29]   { 5, 8, 1, 6, 8, 1, 1, 8, 8, 8, 8, 6, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 1, 1, 8 };
    if (PnordeGenreBook::has(genre))                         // v0.12.0
    {
        if (performer == 1) return PnordeGenreBook::page(genre).guitarFeel;
        if (performer == 2 || performer == 9) return PnordeGenreBook::page(genre).keysFeel;
        if (performer == 3) return PnordeGenreBook::page(genre).keysFeel == 6 ? 6 : 1;
    }
    const int g = std::clamp(genre, 0, 28);
    if (performer == 1) return guitar[g];
    if (performer == 2 || performer == 9) return keys[g];   // keys, piano
    if (performer == 3) return g == 3 || g == 11 ? 6 : 1;   // synth: tight (lo-fi for hip hop / R&B)
    if (performer == 5) return g == 6 || g == 7 ? 4 : 9;    // v0.9.8 ukulele: campfire (skank in techno / house)
    if (performer == 6 || performer == 7) return 2;          // banjo, mandolin: relaxed strummer
    if (performer == 8) return g == 15 ? 3 : 7;              // oud: classical fingers (fire in flamenco)
    return 7;                                                // strings / harp
}
}
