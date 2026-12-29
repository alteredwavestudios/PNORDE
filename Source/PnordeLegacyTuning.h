// ============================================================================
// PnordeLegacyTuning.h - songs from before v0.10.0 with scales that no longer exist
// ============================================================================
// WHAT IT DOES
//   Those versions had experimental scales with equal steps (numbers 34 to 46 and some of 47 to 94). bake() writes the notes such a song
//   really played into its PITCH lane, once, while it opens. Its scale becomes FREE (0.1). So it sounds as it did.
// WHO USES IT
//   Only PluginProcessor.cpp, while it opens a song.
// BE CAREFUL
//   Never change these tables and never use them for anything new. They are only here for old songs.
// ============================================================================
#pragma once
#include "PnordeTunings.h"
#include <array>
#include <cmath>

namespace PnordeLegacyTuning
{
struct Old { int index, divisions, size; std::array<int, 10> steps; };   // size 0 = every division
inline constexpr std::array<Old, 39> table {{
    { 34, 17, 7, {{0,3,4,7,10,12,14}} }, { 35, 17, 7, {{0,3,5,7,10,12,15}} }, { 36, 19, 7, {{0,3,5,8,11,13,16}} },
    { 37, 19, 7, {{0,3,6,8,11,14,17}} }, { 38, 22, 7, {{0,3,6,9,13,16,19}} }, { 39, 22, 7, {{0,4,7,9,13,16,18}} },
    { 40, 22, 7, {{0,3,6,9,13,15,18}} }, { 41, 24, 7, {{0,4,7,10,14,17,21}} }, { 42, 24, 7, {{0,3,7,10,14,17,21}} },
    { 43, 24, 7, {{0,3,8,10,14,17,20}} }, { 44, 31, 7, {{0,5,8,13,18,21,26}} }, { 45, 31, 7, {{0,5,10,13,18,23,25}} },
    { 46, 31, 7, {{0,5,9,13,18,22,27}} },
    { 61, 17, 0, {{}} }, { 62, 17, 7, {{0,3,6,7,10,13,16}} }, { 63, 17, 7, {{0,3,5,7,10,12,15}} },
    { 64, 19, 0, {{}} }, { 65, 19, 7, {{0,3,6,8,11,14,17}} }, { 66, 19, 7, {{0,3,5,8,11,13,16}} },
    { 67, 22, 0, {{}} }, { 68, 22, 7, {{0,4,8,9,13,17,21}} }, { 69, 22, 7, {{0,3,6,9,13,16,19}} },
    { 70, 22, 10, {{0,2,4,6,9,11,13,15,17,20}} }, { 71, 24, 0, {{}} },
    { 77, 31, 0, {{}} }, { 78, 31, 7, {{0,5,10,13,18,23,28}} }, { 79, 31, 7, {{0,5,8,13,18,21,26}} },
    { 80, 31, 7, {{0,5,10,13,18,23,25}} }, { 81, 31, 7, {{0,5,9,13,18,22,27}} }, { 82, 53, 0, {{}} },
    { 86, 10, 0, {{}} }, { 87, 11, 0, {{}} }, { 88, 13, 0, {{}} }, { 89, 15, 0, {{}} }, { 90, 16, 0, {{}} }, { 91, 23, 0, {{}} },
    { 92, 26, 0, {{}} }, { 93, 34, 0, {{}} }, { 94, 41, 0, {{}} }
}};

inline const Old* find(int index) noexcept
{
    for (const auto& o : table) if (o.index == index) return &o;
    return nullptr;
}
// The PITCH cell value (tenths of a semitone) FREE needs to play the note the
// old scale played for this cell. Ties go to the lower note, as playback did.
inline int bake(int storedTenths, int index) noexcept
{
    const Old* o = find(index);
    if (o == nullptr) return storedTenths;
    const int bounded = storedTenths < -120 ? -120 : storedTenths > 120 ? 120 : storedTenths;
    const double wanted = bounded / 10.0;
    double best = wanted, gap = 1.0e9;
    const int size = o->size == 0 ? o->divisions : o->size;
    for (int octave = -2; octave <= 2; ++octave)
        for (int d = 0; d < size; ++d)
        {
            const double c = 12.0 * octave + 12.0 * (o->size == 0 ? d : o->steps[static_cast<std::size_t>(d)]) / o->divisions;
            const double distance = std::abs(c - wanted);
            if (distance < gap - 1.0e-9 || (std::abs(distance - gap) <= 1.0e-9 && c < best)) { gap = distance; best = c; }
        }
    const int tenths = static_cast<int>(std::lround(best * 10.0));
    return tenths < -120 ? -120 : tenths > 120 ? 120 : tenths;
}
}
