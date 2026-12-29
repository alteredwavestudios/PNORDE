// ============================================================================
// PnordeLaneShape.h - v0.22.0 a lane that moves like a wave, stairs or a drum beat (JUCE-free)
// ============================================================================
// WHAT IT DOES
//   RHYTHM > STYLES can give a lane a shape. It only WRITES VALUES into the cells, like the
//   rest of the generator: nothing new plays, and you can change every cell afterwards.
//   Usually a lane has no shape (likeStyle): then the style decides, as it always did.
//     SHAPE   sine, triangle, saw up, saw down, square, stairs, random, kick + snare, pump, wobble
//     SPEED   how long one round takes, from 1/16 to 4 bars
//     DEPTH   how far it goes up and down, 0..100
//     START   where in the round it begins, 0..100 % of a round
//
// WHO USES IT
//   PnordeRhythm.h shape() (writes the lane), PnordeRhythmShapes.inl (the page in the window).
//
// HOW IT WORKS
//   valueAt() gives 0..1 for the time between two cells. The caller passes the time at which
//   the cell REALLY plays, so a lane with swing still draws a clean wave. The drum beat has
//   soft notes on weak sixteenths; those are late when SEQ swings.
//
// HOW TO CHANGE IT
//   a new shape: a name in Kind (before kindCount), kindName(), usual(), one case in valueAt().
//
// BE CAREFUL
//   APPEND ONLY: kinds and speeds are saved by number in the song.
// ============================================================================
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include "PnordeSwing.h"

namespace PnordeLaneShape
{
enum Kind { likeStyle = 0, sine, triangle, sawUp, sawDown, square, stairs, random, kickSnare, pump, wobble, kindCount };
inline const char* kindName(int k) noexcept
{
    static const char* names[kindCount] { "LIKE THE STYLE", "SINE WAVE", "TRIANGLE", "SAW UP", "SAW DOWN", "SQUARE", "STAIRS", "RANDOM", "KICK + SNARE", "PUMP", "WOBBLE" };
    return names[std::clamp(k, 0, kindCount - 1)];
}
// How long one round is. The last three are bars, whatever the meter.
enum Speed { sixteenth = 0, eighthTriplet, eighth, quarterTriplet, quarter, quarterDotted, half, oneBar, twoBars, fourBars, speedCount };
inline const char* speedName(int s) noexcept
{
    static const char* names[speedCount] { "1/16", "1/8 triplet", "1/8", "1/4 triplet", "1/4", "1/4 dotted", "1/2", "1 bar", "2 bars", "4 bars" };
    return names[std::clamp(s, 0, speedCount - 1)];
}
inline double roundBeats(int speed, double barBeats) noexcept
{
    static constexpr double beats[speedCount] { 0.25, 1.0 / 3.0, 0.5, 2.0 / 3.0, 1.0, 1.5, 2.0, 1.0, 2.0, 4.0 };
    speed = std::clamp(speed, 0, speedCount - 1);
    return beats[speed] * (speed >= oneBar ? std::max(0.25, barBeats) : 1.0);
}

// What you chose for one lane.
struct Wish
{
    int kind = likeStyle, speed = oneBar, depth = 75, start = 0;
    bool on() const noexcept { return kind != likeStyle; }
    bool operator==(const Wish& o) const noexcept { return kind == o.kind && speed == o.speed && depth == o.depth && start == o.start; }
};
inline Wish clean(Wish w) noexcept
{
    return { w.kind < 0 || w.kind >= kindCount ? int(likeStyle) : w.kind, std::clamp(w.speed, 0, speedCount - 1), std::clamp(w.depth, 0, 100), std::clamp(w.start, 0, 99) };
}
// A shape at the speed it is known for.
inline Wish usual(int kind) noexcept
{
    static constexpr int speeds[kindCount] { oneBar, oneBar, oneBar, oneBar, half, quarter, oneBar, quarter, oneBar, quarter, oneBar };
    return clean({ kind, speeds[std::clamp(kind, 0, kindCount - 1)], 75, 0 });
}
// These glide from cell to cell; the others jump.
inline bool smooth(int kind) noexcept { return kind == sine || kind == triangle || kind == sawUp || kind == sawDown || kind == wobble; }

// A fixed random number, 0..1.
inline double dice(std::uint32_t seed, std::int64_t n) noexcept
{
    auto a = seed * 2654435761u ^ static_cast<std::uint32_t>(n) * 2246822519u ^ 0x9e3779b9u;
    a ^= a >> 15; a *= 2246822519u; a ^= a >> 13; a *= 3266489917u; a ^= a >> 16;
    return static_cast<double>(a >> 8) / 16777216.0;
}

// KICK + SNARE: kick on 1 and just before 4, snare on 2 and 4, two soft notes between.
// The loudest hit inside from..until wins, otherwise the last one is still fading.
inline double drums(double from, double until, double barBeats, double stretch, int swing) noexcept
{
    const double bar = std::max(1.0, barBeats);
    double best = 0.0;
    const auto hit = [&](double beat, double loud)
    {
        const auto tick = static_cast<std::int64_t>(std::llround(beat * 4.0));
        beat = PnordeSwing::boundaryAt(tick, 0.0, 0.25, swing);
        const double first = std::floor((until - beat) / bar - 1.0e-9) * bar + beat;               // the last time it played before `until`
        const double late = std::max(0.0, from - first);
        best = std::max(best, loud * std::exp(-late * stretch / 0.32));
    };
    hit(0.0, 1.0);
    for (double beat = 1.0; beat < bar - 0.01; beat += 2.0) hit(beat, 0.8);
    if (bar >= 3.99) { hit(2.5, 0.95); hit(1.75, 0.42); hit(2.25, 0.36); }
    return best;
}

// The shape, 0..1, for a cell that sounds from `from` until `until` (in beats).
inline double valueAt(const Wish& w, double from, double until, double barBeats, int seqSwing, std::uint32_t seed) noexcept
{
    const double round = roundBeats(w.speed, barBeats), begin = w.start / 100.0;
    const double turns = from / round + begin + 1.0e-7;
    const auto n = static_cast<std::int64_t>(std::floor(turns));
    const double x = std::max(0.0, turns - std::floor(turns) - 1.0e-7);
    constexpr double twoPi = 6.28318530717958647692;
    switch (w.kind)
    {
        case sine:      return 0.5 - 0.5 * std::cos(x * twoPi);
        case triangle:  return x < 0.5 ? 2.0 * x : 2.0 - 2.0 * x;
        case sawUp:     { const double cell = std::min(0.5, (until - from) / round); return std::min(1.0, x / (1.0 - cell)); }       // the last cell reaches the top
        case sawDown:   { const double cell = std::min(0.5, (until - from) / round); return 1.0 - std::min(1.0, x / (1.0 - cell)); }
        case square:    return x < 0.5 - 1.0e-6 ? 1.0 : 0.0;
        case stairs:    return std::min(3.0, std::floor(x * 4.0 + 1.0e-6)) / 3.0;
        case random:    return dice(seed, n);
        case kickSnare:
        {   // one round = one bar of drums, played faster or slower
            const double bar = std::max(1.0, barBeats), scale = bar / round;
            return drums(from * scale + begin * bar, until * scale + begin * bar, bar, 1.0 / scale, seqSwing);
        }
        case pump:      return std::sqrt(x);
        case wobble:
        {   // every quarter of the round wobbles at its own rate, but never faster than the cells can show
            const int part = std::min(3, static_cast<int>(x * 4.0 + 1.0e-6));
            static constexpr double rates[] { 1.0, 2.0, 3.0, 4.0, 2.0 };
            static constexpr int first[] { 1, 0, 1, 3 };
            const double most = std::max(0.5, round / 4.0 / std::max(1.0e-3, until - from) * 0.5 + 0.01);
            const int pick = seed == 0 ? first[part] : std::min(4, static_cast<int>(dice(seed, (n % 4) * 4 + part) * 5.0));
            return 0.5 - 0.5 * std::cos(std::max(0.0, x * 4.0 - part) * std::floor(std::max(1.0, std::min(rates[pick], most))) * twoPi);
        }
        default:        return 0.5;
    }
}
// Can cells of this length show the shape at all? A wave needs two of them for one round, a wobble eight.
inline bool fits(const Wish& w, double cellBeats, double barBeats) noexcept
{
    const double cells = roundBeats(w.speed, barBeats) / std::max(1.0e-3, cellBeats);
    return cells >= (w.kind == random ? 0.99 : w.kind == wobble ? 7.99 : w.kind == stairs || w.kind == kickSnare ? 3.99 : 1.99);
}
}
