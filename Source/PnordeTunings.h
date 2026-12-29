// ============================================================================
// PnordeTunings.h -- the SCALE catalogue (scale indices 47..94)
// ============================================================================
// WHAT IT DOES
// Two kinds of scale live here:
//   * extra jazz / chromatic scales that use the ordinary 12 piano keys;
//   * CULTURAL tunings whose notes fall between the keys: Arabic maqamat,
//     Turkish makamlar, a slendro-like and a Thai-like scale. Each is written
//     on the fine grid its own theory uses (Arabic quarter tones = 24 steps per
//     octave, Turkish commas = 53). Real players' intonation varies by region
//     and by phrase: these are notation maps, not recordings.
//
// v0.10.0: the experimental equal-division scales were removed from PNORDE.
// Scale numbers are saved in projects and automated by hosts, so the numbers
// they used stay RESERVED: such a number simply means FREE (0.1). Old projects
// keep their sound because PnordeLegacyTuning.h writes the notes they really
// played into the PITCH lane when they load.
//
// HOW TO ADD A SCALE (read this first, it is not one line)
//   Every place in this list is taken. The `reserved` places belong to songs made before
//   v0.10.0: using one again would change how those songs sound. So a new scale needs
//     1. a new line at the END of the list, and catalogueCount raised by one,
//     2. a new host parameter at the very end of createParameterLayout() in PluginProcessor.cpp,
//        made like pn_scale_cat2 (the old two may never get a bigger range),
//     3. getScale() and setScale() in the processor, which choose between those parameters.
//   A line is: name, steps per octave (12 = piano keys, 24 = quarter tones), how many notes,
//   and which steps: { "My Scale", 12, 7, {{0,2,3,5,7,8,11}} }.
//
// WHO USES IT
//   getScale() and the note maths in PluginProcessor.cpp, PnordeScales.h, the SCALE menu.
// ============================================================================
#pragma once
#include <array>
#include <cmath>
#include <cstdint>

namespace PnordeTunings
{
constexpr int freeScale = 13;             // Free (0.1)
constexpr int firstReserved = 34;         // 34..46: reserved (old experimental scales)
constexpr int reservedCount = 13;
constexpr int catalogueFirst = firstReserved + reservedCount;   // 47, never change
constexpr int catalogueCount = 48;
// Host parameters: pn_scale_cat covers the first 39 entries, pn_scale_cat2 the
// other 9. Their ranges must never change (saved automation is normalised).
constexpr int catalogueParamCount = 39;
constexpr int catalogue2First = catalogueFirst + catalogueParamCount;   // 86
constexpr int catalogue2Count = catalogueCount - catalogueParamCount;   // 9

// divisions = grid steps per octave (12 = the piano keys), steps = which are used.
// size 0 = a reserved number.
struct Tuning { const char* name; int divisions; int size; std::array<std::uint8_t, 10> steps; };
constexpr Tuning reserved { "Free (0.1)", 12, 0, {{}} };
constexpr std::array<Tuning, catalogueCount> catalogue {{
    // 0..11: jazz / chromatic, piano keys
    { "Bebop Major", 12, 8, {{0,2,4,5,7,8,9,11}} },
    { "Bebop Dorian", 12, 8, {{0,2,3,4,5,7,9,10}} },
    { "Bebop Melodic Minor", 12, 8, {{0,2,3,5,7,8,9,11}} },
    { "Jazz Blues (9 notes)", 12, 9, {{0,2,3,4,5,6,7,9,10}} },
    { "Dorian b2 (Phrygian #6)", 12, 7, {{0,1,3,5,7,9,10}} },
    { "Lydian Augmented", 12, 7, {{0,2,4,6,8,9,11}} },
    { "Locrian #2 (Half-Diminished)", 12, 7, {{0,2,3,5,6,8,10}} },
    { "Harmonic Major", 12, 7, {{0,2,4,5,7,8,11}} },
    { "Hungarian Minor", 12, 7, {{0,2,3,6,7,8,11}} },
    { "Neapolitan Minor", 12, 7, {{0,1,3,5,7,8,11}} },
    { "Augmented (Hexatonic)", 12, 6, {{0,3,4,7,8,11}} },
    { "Prometheus", 12, 6, {{0,2,4,6,9,10}} },
    // 12, 13: Southeast Asian near-equal tunings
    { "Slendro-like (5 even steps)", 5, 5, {{0,1,2,3,4}} },
    { "Thai classical-like (7 even steps)", 7, 7, {{0,1,2,3,4,5,6}} },
    reserved, reserved, reserved, reserved, reserved, reserved,   // 14..19
    reserved, reserved, reserved, reserved, reserved,             // 20..24
    // 25..29: Arabic maqamat, quarter-tone notation
    { "Maqam Rast", 24, 7, {{0,4,7,10,14,18,21}} },
    { "Maqam Bayati", 24, 7, {{0,3,6,10,14,16,20}} },
    { "Maqam Saba", 24, 7, {{0,3,6,8,14,16,20}} },
    { "Maqam Sikah", 24, 7, {{0,3,7,11,14,17,21}} },
    { "Maqam Hijaz", 24, 7, {{0,2,8,10,14,16,20}} },
    reserved, reserved, reserved, reserved, reserved, reserved,   // 30..35
    // 36..38: Turkish makamlar in commas (Arel-Ezgi-Uzdilek theory)
    { "Makam Rast (Turkish)", 53, 7, {{0,9,17,22,31,40,48}} },
    { "Makam Ussak (Turkish)", 53, 7, {{0,8,13,22,31,35,44}} },
    { "Makam Hicaz (Turkish)", 53, 7, {{0,5,17,22,31,39,44}} },
    reserved, reserved, reserved, reserved, reserved,             // 39..43
    reserved, reserved, reserved, reserved                        // 44..47
}};

constexpr bool isCatalogue(int index) noexcept
{ return index >= catalogueFirst && index < catalogueFirst + catalogueCount; }
constexpr const Tuning& tuning(int index) noexcept
{ return isCatalogue(index) ? catalogue[static_cast<std::size_t>(index - catalogueFirst)] : reserved; }
// A scale defined in this file (not a reserved number, not an older scale).
constexpr bool isTuned(int index) noexcept { return isCatalogue(index) && tuning(index).size > 0; }
// A number an old project or host automation may still hold, which now means FREE.
constexpr bool isReserved(int index) noexcept
{ return (index >= firstReserved && index < catalogueFirst) || (isCatalogue(index) && tuning(index).size == 0); }
// The scale PNORDE really uses for a stored number.
constexpr int effective(int index) noexcept { return isReserved(index) ? freeScale : index; }
// Rast (32) and Bayati (33) exist twice: the older, coarser copies are not
// offered in menus and move onto the maqam entries when a project loads.
constexpr bool isRetired(int index) noexcept { return index == 32 || index == 33; }
constexpr int replacementFor(int index) noexcept
{ return index == 32 ? catalogueFirst + 25 : index == 33 ? catalogueFirst + 26 : effective(index); }

constexpr int divisionsOf(int index) noexcept { return isTuned(index) ? tuning(index).divisions : 12; }
constexpr int sizeOf(int index) noexcept { return tuning(index).size; }
constexpr int stepOf(int index, int d) noexcept
{
    const auto& t = tuning(index);
    return t.size > 0 ? t.steps[static_cast<std::size_t>(((d % t.size) + t.size) % t.size)] : 0;
}
// Semitones above the key for scale degree d (any octave).
constexpr double degreeSemitones(int index, int d) noexcept
{
    const int n = sizeOf(index);
    if (n <= 0) return 0.0;
    const int oct = d >= 0 ? d / n : (d - n + 1) / n;
    return 12.0 * oct + 12.0 * stepOf(index, d - oct * n) / divisionsOf(index);
}
// True when the scale needs pitch bend (its notes fall between the piano keys).
constexpr bool isMicrotonal(int index) noexcept { return isTuned(index) && divisionsOf(index) != 12; }

// Nearest scale note for a PITCH cell (tenths of a semitone from C4 + octave),
// exact, inside the lane's +/-12 semitones and the MIDI range.
inline double quantiseSemitones(int valueTenths, int octave, int keyPc, int scaleIndex) noexcept
{
    if (!isTuned(scaleIndex)) return valueTenths / 10.0;
    const auto clamp = [](int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; };
    valueTenths = clamp(valueTenths, -120, 120);
    octave = clamp(octave, -4, 4);
    keyPc = clamp(keyPc, 0, 11);
    const double base = 60.0 + octave * 12.0, target = base + valueTenths / 10.0;
    const int around = static_cast<int>(std::floor((target - keyPc) / 12.0));
    double best = target, smallest = 1.0e12;
    for (int o = around - 2; o <= around + 2; ++o)
        for (int d = 0; d < sizeOf(scaleIndex); ++d)
        {
            const double candidate = 12.0 * o + keyPc + degreeSemitones(scaleIndex, d);
            if (candidate < 0.0 || candidate > 127.0 || candidate < base - 12.0 || candidate > base + 12.0) continue;
            const double error = std::abs(candidate - target);
            if (error < smallest) { smallest = error; best = candidate; }
        }
    return smallest == 1.0e12 ? valueTenths / 10.0 : best - base;
}
inline int quantiseTenths(int valueTenths, int octave, int keyPc, int scaleIndex) noexcept
{
    const int snapped = static_cast<int>(std::lround(10.0 * quantiseSemitones(valueTenths, octave, keyPc, scaleIndex)));
    return snapped < -120 ? -120 : snapped > 120 ? 120 : snapped;
}
}
