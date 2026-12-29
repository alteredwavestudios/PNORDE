// ============================================================================
// PnordeGroove.h - GROOVE, DRIFT and VOICE BALANCE maths (PNORDE v0.9.5)
// ============================================================================
// WHAT IT DOES
//   Real players are not "random". Three things make a part feel played:
//
//   1. GROOVE (micro-timing + accents by position in the bar).
//      A template gives each of the 16 sixteenth positions of a bar a timing
//      offset (in % of a 16th note) and a velocity (in %). LAID BACK puts the
//      backbeat and the off-16ths a little late; DRUNK 16THS is the uneven,
//      "behind and early at once" hip hop pocket; SAMBA LILT and AFRO 12/8
//      pull the 16ths towards their own feels. Positions between 16ths (for
//      triplets) are interpolated. Offsets are always >= 0: PNORDE plays live
//      with no look-ahead, so a "pushed" note is made by laying the OTHER
//      notes back. They are capped at 45 ms so slow tempos never smear.
//
//   2. DRIFT (correlated humanise).
//      White noise (a new random number for every note) sounds like a
//      sloppy machine. Human timing and loudness wander: a player drifts a
//      little ahead for a bar, then settles. DRIFT is "1/f-like" noise:
//      smooth random curves at three time scales (1 beat, 1 bar, 4 bars),
//      added with equal weight. It is a pure function of song time + seed,
//      so the same song plays the same way and seeking never changes it.
//
//   3. VOICE BALANCE (velocity between the notes of one chord).
//      Pianists and arrangers voice the TOP note (the melody of the chords)
//      louder, keep the bass solid and tuck the inner voices under them.
//
//   This header is pure C++17, allocation-free and real-time safe.
//
// HOW TO ADD A GROOVE
//   A name before templateCount, and one entry in get() with two rows of 16 numbers, one per
//   sixteenth: how late it is (% of a sixteenth, never negative) and how loud (% of normal).
//
// WHO USES IT
//   PnordeStrum.h and PluginProcessor.cpp while playing, PnordeBand.h when it writes a melody.
// BE CAREFUL
//   Songs save the number of a groove: new ones only at the end.
// ============================================================================
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace PnordeGroove
{
struct Template
{
    const char* name;
    const char* shortName;
    const char* about;
    std::array<int, 16> timing;     // % of a 16th note late (>= 0)
    std::array<int, 16> velocity;   // % of the played velocity
};

enum : int { off = 0, backbeat, laidBack, drunk, pushed, swing16, samba, afro, oneDrop, templateCount };

// The table of all grooves.
inline const Template& get(int index) noexcept
{
    static const std::array<Template, templateCount> table {{
        { "OFF (on the grid)", "GRID",
          "Every note exactly on the grid; only HUMAN changes it.",
          {{ 0,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,0,0 }},
          {{ 100,100,100,100, 100,100,100,100, 100,100,100,100, 100,100,100,100 }} },
        { "BACKBEAT (pop / rock / funk)", "BACKBEAT",
          "On time; beats 2 and 4 hit hardest and sit a hair late, 16ths are lighter.",
          {{ 0,0,0,0, 4,0,0,0, 0,0,0,0, 4,0,0,0 }},
          {{ 108,78,90,78, 112,78,90,78, 100,78,90,78, 112,78,90,78 }} },
        { "LAID BACK (soul / R&B / jazz / blues)", "LAID BACK",
          "Behind the beat: backbeat +14%, off-8ths +16%, off-16ths +22% of a 16th.",
          {{ 6,22,16,22, 14,22,16,22, 6,22,16,22, 14,22,16,22 }},
          {{ 104,74,88,74, 108,74,88,74, 102,74,88,74, 108,74,88,74 }} },
        { "DRUNK 16THS (hip hop pocket)", "DRUNK",
          "Uneven 16ths: each one its own distance behind the grid, accents wander.",
          {{ 0,28,10,34, 12,30,6,36, 4,26,12,32, 14,30,8,38 }},
          {{ 100,72,86,80, 106,70,90,78, 98,74,84,82, 108,70,88,76 }} },
        { "PUSHED (rock / metal / punk drive)", "PUSHED",
          "Beats lie back 10% so the off-beats feel early: the band leans forward.",
          {{ 10,4,0,4, 10,4,0,4, 10,4,0,4, 10,4,0,4 }},
          {{ 110,82,96,82, 110,82,96,82, 110,82,96,82, 110,82,96,82 }} },
        { "16TH SWING 58% (house / garage)", "16 SWING",
          "Every second 16th lands 16% of a 16th late (58% swing), and softer.",
          {{ 0,16,0,16, 0,16,0,16, 0,16,0,16, 0,16,0,16 }},
          {{ 106,80,100,80, 106,80,100,80, 106,80,100,80, 106,80,100,80 }} },
        { "SAMBA LILT (bossa / samba)", "SAMBA",
          "In each beat the 1st and 3rd 16ths lie back, the 2nd and 4th lean in; the 4th is accented.",
          {{ 8,0,12,2, 8,0,12,2, 8,0,12,2, 8,0,12,2 }},
          {{ 100,78,86,92, 100,78,86,92, 100,78,86,92, 100,78,86,92 }} },
        { "AFRO 12/8 PULL (Afro-Cuban / highlife)", "AFRO 12/8",
          "16ths pulled towards triplets: the 2nd +30%, the 3rd +40%, the 4th +24% of a 16th.",
          {{ 0,30,40,24, 0,30,40,24, 0,30,40,24, 0,30,40,24 }},
          {{ 104,80,92,84, 104,80,92,84, 104,80,92,84, 104,80,92,84 }} },
        { "ONE DROP (reggae skank)", "ONE DROP",
          "The 'one' is dropped (soft), beat 3 is the accent, off-beat skanks sit lazily late.",
          {{ 0,0,12,0, 0,0,12,0, 0,0,12,0, 0,0,12,0 }},
          {{ 80,85,104,85, 90,85,104,85, 115,85,104,85, 90,85,104,85 }} },
    }};
    return table[static_cast<size_t>(std::clamp(index, 0, templateCount - 1))];
}

// Position in the bar (beats from the bar line, 4/4) -> 16th index + fraction.
inline void position(double inBarBeats, int& index, double& fraction) noexcept
{
    double p = std::fmod(std::max(0.0, inBarBeats), 4.0) / 0.25;
    if (p >= 16.0) p -= 16.0;
    index = std::clamp(static_cast<int>(std::floor(p + 1.0e-9)), 0, 15);
    fraction = std::clamp(p - index, 0.0, 1.0);
    if (fraction < 1.0e-6) fraction = 0.0;
}
// Timing offset in % of a 16th at a bar position (interpolated between 16ths).
inline double timingPercent(int t, double inBarBeats) noexcept
{
    int i = 0; double f = 0.0;
    position(inBarBeats, i, f);
    const auto& g = get(t);
    return g.timing[static_cast<size_t>(i)] * (1.0 - f) + g.timing[static_cast<size_t>((i + 1) % 16)] * f;
}
inline double velocityPercent(int t, double inBarBeats) noexcept
{
    int i = 0; double f = 0.0;
    position(inBarBeats, i, f);
    const auto& g = get(t);
    return g.velocity[static_cast<size_t>(i)] * (1.0 - f) + g.velocity[static_cast<size_t>((i + 1) % 16)] * f;
}
constexpr double maxOffsetMs = 45.0;
// Delay in beats: % of a 16th x depth, never more than 45 ms.
inline double offsetBeats(int t, double inBarBeats, int depth, double beatsPerMs) noexcept
{
    if (t <= off || depth <= 0) return 0.0;
    const double beats = timingPercent(t, inBarBeats) / 100.0 * 0.25 * std::clamp(depth, 0, 100) / 100.0;
    const double cap = beatsPerMs > 0.0 ? maxOffsetMs * beatsPerMs : beats;
    return std::clamp(beats, 0.0, cap);
}
// Velocity multiplier: 1 + (template% - 100%) x depth.
inline double velocityScale(int t, double inBarBeats, int depth) noexcept
{
    if (t <= off || depth <= 0) return 1.0;
    return 1.0 + (velocityPercent(t, inBarBeats) / 100.0 - 1.0) * std::clamp(depth, 0, 100) / 100.0;
}

// ---- DRIFT: smooth, correlated noise ----------------------------------------
inline double lattice(std::int64_t i, std::uint32_t seed) noexcept
{
    std::uint32_t h = static_cast<std::uint32_t>(i) * 2654435761u ^ (seed * 2246822519u + 0x9e3779b9u);
    h ^= h >> 15; h *= 2246822519u; h ^= h >> 13; h *= 3266489917u; h ^= h >> 16;
    return static_cast<double>(h & 0xffffu) / 32767.5 - 1.0;          // -1..1
}
// Value noise: random heights on whole numbers, smooth (C1) curves between.
inline double valueNoise(double x, std::uint32_t seed) noexcept
{
    const double fl = std::floor(x);
    const auto i = static_cast<std::int64_t>(fl);
    const double f = x - fl;
    const double s = f * f * (3.0 - 2.0 * f);
    return lattice(i, seed) * (1.0 - s) + lattice(i + 1, seed) * s;
}
// 1/f-like drift in -1..1: equal weight at 1 beat, 1 bar and 4 bars.
inline double drift(double beats, std::uint32_t seed) noexcept
{
    const double v = valueNoise(beats / 1.0, seed)
                   + valueNoise(beats / 4.0, seed + 101u)
                   + valueNoise(beats / 16.0, seed + 202u);
    return std::clamp(v / 3.0, -1.0, 1.0);
}

// ---- VOICE BALANCE ------------------------------------------------------------
// rank: 0 = lowest note of the chord, count - 1 = the top. amount 0..100.
inline double voiceBalance(int rank, int count, int amount) noexcept
{
    if (amount <= 0 || count < 3) return 1.0;
    const double a = std::clamp(amount, 0, 100) / 100.0;
    if (rank >= count - 1) return 1.0 + 0.14 * a;   // the top line sings
    if (rank <= 0) return 1.0 + 0.06 * a;           // a solid bass
    return 1.0 - 0.08 * a;                          // inner voices tucked under
}

// ---- MELODY velocity --------------------------------------------------------
// A sung / played line: metric accent + "higher = a little louder" +
// a phrase arc (grow to the peak, relax at the end) + slow drift.
//   pos16      16th position in the bar (0..15)
//   semisAbove semitones above the phrase's middle note
//   phrase     0..1 through the 4-bar phrase
//   driftValue -1..1 (from drift())
inline int melodyVelocity(int base, int pos16, double semisAbove, double phrase, double driftValue) noexcept
{
    const int metric = pos16 == 0 ? 22 : pos16 % 4 == 0 ? 12 : pos16 % 2 == 0 ? 4 : 0;
    const double contour = std::clamp(semisAbove * 0.6, -6.0, 6.0);
    const double arc = 6.0 * std::sin(3.14159265358979 * std::clamp(phrase, 0.0, 1.0)) - 3.0;
    const double wander = 5.0 * driftValue;
    return std::clamp(static_cast<int>(std::lround(base + metric + contour + arc + wander)), 25, 100);
}
}
