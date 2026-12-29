// ============================================================================
// PnordeHands.h - v0.10.0: two hands, close and rough intervals, voice motion
// ============================================================================
// WHAT IT DOES
//   * splitHands: which notes of a chord the left hand takes. The strum engine,
//     the PIANO voicings and the keyboard diagram all use this one rule.
//   * roughness: how muddy or harsh a chord sounds, from how close its
//     partials beat (Plomp & Levelt's curve). Close intervals low down are
//     rough, the same intervals higher up are not - so "keep the bass open and
//     the top close" comes out of the maths instead of a table of rules.
//   * motion: how far the voices really travel between two chords when every
//     voice gets a partner (the best assignment, not just "nearest note").
// Pure C++17, no allocation, no locks: splitHands is safe on the audio thread.
//
// WHO USES IT
//   PnordeStrum.h (left and right hand), PnordePiano.h, PnordeChordDiagram.h, PnordeVoiceLeading.h.
// ============================================================================
#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace PnordeHands
{
constexpr int maxNotes = 24;
constexpr int comfortableSpan = 12, widestSpan = 16;   // an octave / a tenth (semitones)
constexpr int fingers = 5;

// How many of the lowest notes belong to the left hand (0 = one hand plays it all).
inline int splitHands(const int* sorted, int count) noexcept
{
    if (sorted == nullptr || count <= 0) return 0;
    count = std::min(count, maxNotes);
    if (sorted[0] >= 48 && sorted[count - 1] - sorted[0] <= 14 && count <= fingers) return 0;
    int best = 0;
    double bestCost = 1.0e18;
    for (int left = 0; left <= count; ++left)
    {
        // (a left hand opens to a 10th more readily than a right hand holding a chord)
        const auto hand = [&](int from, int to, int comfortable) {
            if (to <= from) return 0.0;
            const int span = sorted[to - 1] - sorted[from];
            return 1.5 * std::max(0, span - comfortable) + 12.0 * std::max(0, span - widestSpan)
                 + 25.0 * std::max(0, to - from - fingers);
        };
        double cost = hand(0, left, comfortableSpan + 2) + hand(left, count, comfortableSpan);
        for (int i = 0; i < left; ++i) cost += std::max(0, sorted[i] - 59);            // LH stays below middle C
        for (int i = left; i < count; ++i) cost += std::max(0, 53 - sorted[i]);        // RH stays above F3
        if (left > 0 && left < count) cost -= 0.35 * std::min(24, sorted[left] - sorted[left - 1]);
        if (cost < bestCost - 1.0e-9) { bestCost = cost; best = left; }
    }
    return best;
}
// Can two hands reach every note at once?
inline bool playable(const int* sorted, int count) noexcept
{
    if (count <= 0) return false;
    const int left = splitHands(sorted, count);
    const auto fits = [&](int from, int to) { return to <= from || (to - from <= fingers && sorted[to - 1] - sorted[from] <= widestSpan); };
    return fits(0, left) && fits(left, count);
}

// v0.11.0: which finger on which key (1 = thumb ... 5 = little finger), for one
// hand holding these notes together. Counted outwards from the thumb, the way the
// usual chord fingerings go (1-3-5, first inversion 1-2-5, octave 1-5).
// All zero when one hand cannot hold it. A suggestion: hands differ.
inline std::array<int, 5> handFingers(const int* sorted, int count, bool leftHand) noexcept
{
    std::array<int, 5> out {};
    if (count < 1 || count > fingers || sorted[count - 1] - sorted[0] > widestSpan) return out;
    std::array<int, 5> gap {};   // gap[i] = semitones between note i and i + 1, seen from the thumb
    for (int i = 0; i + 1 < count; ++i)
        gap[static_cast<size_t>(i)] = leftHand ? sorted[count - 1 - i] - sorted[count - 2 - i] : sorted[i + 1] - sorted[i];
    std::array<int, 5> f { 1, 2, 3, 4, 5 };
    if (count == 1) f[0] = leftHand ? 5 : 1;
    else if (count == 2) f[1] = gap[0] <= 2 ? 2 : gap[0] <= 4 ? 3 : gap[0] <= 6 ? 4 : 5;
    else if (count == 3) { f[1] = gap[1] >= 5 || gap[0] <= 2 ? 2 : gap[1] <= 2 ? 4 : 3; f[2] = 5; }
    else if (count == 4) { f[2] = gap[2] <= 2 ? 4 : 3; f[3] = 5; }
    for (int i = 0; i < count; ++i) out[static_cast<size_t>(leftHand ? count - 1 - i : i)] = f[static_cast<size_t>(i)];
    return out;
}

// ---- roughness -----------------------------------------------------------------
namespace detail
{
constexpr int lowestNote = 21, noteSpan = 88, intervalSpan = 49;
// How rough two pure tones sound together.
inline double partials(double f, double g) noexcept
{
    const double low = std::min(f, g), x = 0.24 / (0.0207 * low + 18.96) * std::abs(f - g);
    return std::exp(-3.5 * x) - std::exp(-5.75 * x);
}
struct Table
{
    std::array<std::array<float, intervalSpan>, noteSpan> pair {};
    Table()
    {
        // Two notes with five partials each, every partial 0.8 of the one below.
        for (int n = 0; n < noteSpan; ++n)
            for (int k = 1; k < intervalSpan; ++k)
            {
                const double a = 440.0 * std::pow(2.0, (lowestNote + n - 69) / 12.0), b = a * std::pow(2.0, k / 12.0);
                double sum = 0.0;
                for (int i = 1; i <= 5; ++i)
                    for (int j = 1; j <= 5; ++j)
                        sum += std::pow(0.8, i + j - 2) * partials(a * i, b * j);
                pair[static_cast<size_t>(n)][static_cast<size_t>(k)] = static_cast<float>(sum);
            }
    }
};
}
// The same for two piano notes.
inline double pairRoughness(int low, int high) noexcept
{
    static const detail::Table table;
    const int interval = high - low;
    if (interval <= 0 || interval >= detail::intervalSpan) return 0.0;
    return table.pair[static_cast<size_t>(std::clamp(low - detail::lowestNote, 0, detail::noteSpan - 1))][static_cast<size_t>(interval)];
}
// The same for a whole chord. Low and close notes are the worst.
inline double roughness(const int* sorted, int count) noexcept
{
    double sum = 0.0;
    for (int i = 0; i < count; ++i)
        for (int j = i + 1; j < count; ++j) sum += pairRoughness(sorted[i], sorted[j]);
    return sum;
}

// ---- voice motion ----------------------------------------------------------------
// Mean semitones per voice for the best way to connect chord a to chord b
// (both sorted). Voices never cross and every note has a partner, so a voice
// that has nowhere to go is counted too - in both directions.
inline double motion(const int* a, int na, const int* b, int nb) noexcept
{
    na = std::min(na, maxNotes); nb = std::min(nb, maxNotes);
    if (na <= 0 || nb <= 0) return 0.0;
    std::array<double, maxNotes + 1> row {}, last {};
    constexpr double far = 1.0e9;
    last.fill(far);
    last[0] = 0.0;
    for (int i = 1; i <= na; ++i)
    {
        row.fill(far);
        for (int j = 1; j <= nb; ++j)
        {
            const double here = std::abs(a[i - 1] - b[j - 1]);
            const size_t k = static_cast<size_t>(j);
            row[k] = here + std::min({ last[k - 1], last[k], row[k - 1] });
        }
        last = row;
    }
    return last[static_cast<size_t>(nb)] / std::max(na, nb);
}
}
