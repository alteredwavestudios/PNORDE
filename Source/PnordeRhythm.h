// ============================================================================
// PnordeRhythm.h - v0.11.0 the rhythm engine (JUCE-free, editor thread only)
// ============================================================================
// WHAT IT DOES
// Replaces the Euclidean generator, the Groove generator and the old "random
// dice" with ONE engine that thinks in bars, beats and accents:
//
//   1. MAP      every step of the bar gets an importance (0..1). The map comes
//               from a style, an even spread, a clave / bell, cells of 2 and 3,
//               layers of pulses, syncopation, or chance (see Method).
//   2. CHOOSE   HITS says how many steps play: the most important ones win.
//               Many candidates are built and a critic keeps the one whose
//               measured syncopation is closest to the SYNCOPATION setting
//               while still sounding like the style.
//   3. PHRASE   VARIATION turns one bar into a phrase (A A' A B), FILL builds
//               up the last beats.
//   4. PLAY     every hit gets a strength, a length and maybe a note repeat.
//   5. SHAPE    each lane asks "how strong is the groove at MY clock's time?"
//               so lanes with other lengths and speeds still belong together.
//
// Syncopation is measured the way Longuet-Higgins and Lee proposed: a hit on a
// weak position followed by silence on a stronger one counts, by how much
// stronger the silence is. The same settings and seed always give the same
// result. Nothing here allocates on, or is called from, the audio thread.
//
// APPEND ONLY: styles, methods, timelines, shapes and motions are saved by number.
//
// HOW TO ADD A STYLE
//   One line at the end of its group in styles():
//     { nullptr, "NAME", 4, "9129 2192 9129 2193", "9008 0070 9008 0070", 50, 75, 0, 0, methodCells, 8, shapeArpUp }
//   4 = sixteenths (3 = triplets). First text: how important each step is, 9 = must play,
//   0 = never. Second text: how loud. Then swing, note length in %, ghost notes, repeats,
//   the way of building, a clave (8 = the ninth one in timeline()), the shape of the melody.
//   Styles are saved by number, so a new one must be the LAST line of the whole table.
//   v0.22.0, only when a style needs them: { ..., shapePedal, "0000 0000 0000 0034", PnordeLaneShape::wobble, PnordeLaneShape::oneBar }
//   = where it likes to roll and into how many hits, and how MACRO, MOD and EXPRESSION move while MOTION is AUTO.
//
// WHO USES IT
//   The RHYTHM window (PnordeRhythmPanel.inl), GENERATE in the bottom row, PnordeMess.h, PnordeWildRolls.h.
// ============================================================================
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>
#include <utility>
#include "PnordeCompositionEngine.h"
#include "PnordeEuclidean.h"
#include "PnordeLaneShape.h"
#include "PnordeMeter.h"

namespace PnordeRhythm
{
constexpr int maxSteps = 128;
using Values = std::array<int, maxSteps>;

// Dice with a memory: the same seed always rolls the same.
struct Rng
{
    std::uint32_t state;
    explicit Rng(std::uint32_t seed) noexcept : state(seed * 2654435761u ^ 0x9e3779b9u) { if (state == 0) state = 1; next(); next(); }
    std::uint32_t next() noexcept { state ^= state << 13; state ^= state >> 17; state ^= state << 5; return state; }
    float unit() noexcept { return static_cast<float>(next() >> 8) / 16777216.0f; }          // 0 <= x < 1
    float signedUnit() noexcept { return unit() * 2.0f - 1.0f; }
    int below(int n) noexcept { return n <= 1 ? 0 : static_cast<int>(next() % static_cast<std::uint32_t>(n)); }
};
// Two seeds into a new one.
inline std::uint32_t mix(std::uint32_t a, std::uint32_t b) noexcept
{
    a ^= b + 0x9e3779b9u + (a << 6) + (a >> 2);
    a *= 2246822519u; a ^= a >> 13;
    return a;
}

// ---- how a rhythm is built ---------------------------------------------------
enum Method { methodAuto = 0, methodStyle, methodEven, methodTimeline, methodPush, methodCells, methodLayers, methodChance, methodCount };
// How the important steps are found.
inline const char* methodName(int m) noexcept
{
    static const char* names[methodCount] { "AUTO (best for the style)", "STYLE MAP", "EVEN SPREAD (Euclidean)", "CLAVE / BELL",
        "PUSH (off the beat)", "CELLS (3+3+2 ...)", "LAYERS (3 against 4 ...)", "CHANCE (weighted dice)" };
    return names[std::clamp(m, 0, methodCount - 1)];
}

// Claves and bells, as the distance from each stroke to the next.
struct Timeline { const char* name; int stepsPerBeat; std::array<int, 8> gaps; int start; };   // start: rests before the first stroke
enum { timelineCount = 16 };
// The famous rhythms, as distances between hits. New ones only at the end.
inline const Timeline& timeline(int i) noexcept
{
    static const std::array<Timeline, timelineCount> table {{
        { "SON CLAVE 3-2",    4, {{ 3, 3, 4, 2, 4 }}, 0 },
        { "SON CLAVE 2-3",    4, {{ 2, 4, 3, 3, 4 }}, 2 },
        { "RUMBA CLAVE 3-2",  4, {{ 3, 4, 3, 2, 4 }}, 0 },
        { "RUMBA CLAVE 2-3",  4, {{ 2, 4, 3, 4, 3 }}, 2 },
        { "BOSSA",            4, {{ 3, 3, 4, 3, 3 }}, 0 },
        { "GAHU",             4, {{ 3, 3, 4, 4, 2 }}, 0 },
        { "SOUKOUS",          4, {{ 3, 3, 4, 1, 5 }}, 0 },
        { "SHIKO",            4, {{ 4, 2, 4, 2, 4 }}, 0 },
        { "TRESILLO",         4, {{ 3, 3, 2 }}, 0 },
        { "CINQUILLO",        4, {{ 2, 1, 2, 1, 2 }}, 0 },
        { "LOG DRUM",         4, {{ 3, 4, 3, 3, 3 }}, 0 },
        { "BEMBE BELL 12/8",  3, {{ 2, 2, 1, 2, 2, 2, 1 }}, 0 },
        { "SHORT BELL 12/8",  3, {{ 2, 2, 3, 2, 3 }}, 0 },
        { "AKSAK 2+2+2+3",    2, {{ 2, 2, 2, 3 }}, 0 },
        { "SEVEN 2+2+3",      2, {{ 2, 2, 3 }}, 0 },
        { "SAMBA",            4, {{ 2, 2, 1, 2, 2, 2, 2, 3 }}, 0 },
    }};
    return table[static_cast<size_t>(std::clamp(i, 0, timelineCount - 1))];
}

// ---- styles ------------------------------------------------------------------
// map: importance per step of one bar (0..9, spaces ignored). 7 and up = the
// style's signature rhythm, lower numbers join as HITS goes up.
struct Style
{
    const char* heading;      // starts a new group in the menu (nullptr = same group)
    const char* name;
    int stepsPerBeat;         // 4 = sixteenths, 3 = triplets
    const char* map;
    const char* accents;      // same length: how strongly each step is played
    int swing;                // 50 = straight
    int length;               // typical note length, % of the step
    int ghosts, repeats;      // 0..100
    int method;
    int timelineIndex;
    int pitchShape;           // see Shape
    const char* rolls = nullptr;                              // v0.22.0: steps that like to roll, 2..8 hits (nullptr = before strong beats)
    int moves = 0, movesSpeed = PnordeLaneShape::oneBar;      // v0.22.0: PnordeLaneShape for the controllers (0 = MOTION decides)
};
enum Shape { shapeAuto = 0, shapePedal, shapeBounce, shapeWalk, shapeArpUp, shapeArpDown, shapeWave, shapeCall, shapeLeaps, shapeCount };
// How the melody moves.
inline const char* shapeName(int s) noexcept
{
    static const char* names[shapeCount] { "AUTO", "ONE NOTE", "ROOT + FIFTH", "WALK", "ARPEGGIO UP", "ARPEGGIO DOWN", "WAVE", "CALL + ANSWER", "LEAPS" };
    return names[std::clamp(s, 0, shapeCount - 1)];
}
enum Motion { motionAuto = 0, motionAccents, motionRise, motionFall, motionSwell, motionSteps, motionCross, motionCount };
// How velocity and controllers move.
inline const char* motionName(int m) noexcept
{
    static const char* names[motionCount] { "AUTO", "FOLLOW THE HITS", "RISE", "FALL", "SWELL", "RANDOM STEPS", "3 AGAINST 4 WAVE" };
    return names[std::clamp(m, 0, motionCount - 1)];
}

// The table of styles.
inline const std::vector<Style>& styles()
{
    static const std::vector<Style> table {
        { "ESSENTIALS", "STRAIGHT 8THS",     4, "9171 8171 9171 8172", "9040 7040 8040 7050", 50, 70,  0,  0, methodStyle, 8, shapeWalk },
        { nullptr,      "FOUR ON THE FLOOR", 4, "9141 9141 9141 9152", "9030 8030 9030 8040", 50, 60,  0,  0, methodStyle, 8, shapePedal },
        { nullptr,      "OFF-BEAT",          4, "2193 2193 2193 2194", "3090 3080 3090 3080", 50, 55,  0,  0, methodStyle, 8, shapeBounce },
        { nullptr,      "GALLOP",            4, "9177 9177 9177 9178", "9055 8055 9055 8056", 50, 55,  0,  0, methodStyle, 8, shapePedal },
        { nullptr,      "3 + 3 + 2",         4, "9129 2192 9129 2193", "9008 0070 9008 0070", 50, 75,  0,  0, methodCells, 8, shapeArpUp },
        { "FUNK / HIP HOP", "FUNK",          4, "9238 1482 3177 1846", "9026 0071 0065 0834", 52, 50, 35,  5, methodStyle, 4, shapeBounce },
        { nullptr,      "BOOM BAP",          4, "9132 8127 4282 8135", "9020 8014 3170 8023", 58, 65, 30,  5, methodStyle, 4, shapeBounce },
        { nullptr,      "NEO SOUL",          4, "9127 3172 3714 7135", "9025 0062 0603 6024", 60, 75, 40,  5, methodStyle, 4, shapeWave },
        { nullptr,      "TRAP",              4, "9162 7173 8175 7276", "9050 6040 8050 6054", 50, 35, 10, 45, methodStyle, 8, shapePedal },
        { nullptr,      "DRILL",             4, "9128 1182 7128 1284", "9007 0080 6007 0062", 50, 45, 10, 30, methodCells, 8, shapeBounce },
        { "ELECTRONIC", "HOUSE",             4, "9128 1281 2832 8371", "9017 0070 0700 7060", 54, 50, 10,  0, methodStyle, 4, shapeArpUp },
        { nullptr,      "TECHNO",            4, "3197 3197 3197 3198", "2085 2075 2085 2076", 50, 45, 15,  5, methodStyle, 8, shapePedal },
        { nullptr,      "TRANCE",            4, "2888 2888 2888 2888", "2857 2847 2857 2848", 50, 60,  0,  0, methodStyle, 8, shapePedal },
        { nullptr,      "BIG ROOM",          4, "9128 1282 8128 1282", "9008 0070 9008 0070", 50, 80,  0,  0, methodCells, 8, shapeArpDown },
        { nullptr,      "UK GARAGE",         4, "9126 8137 1492 8157", "9014 8015 0082 8015", 62, 45, 30, 10, methodStyle, 4, shapeWave },
        { nullptr,      "DRUM + BASS",       4, "9171 8127 2482 8143", "9060 8015 0270 8012", 50, 45, 35, 10, methodStyle, 4, shapeBounce },
        { nullptr,      "DUBSTEP",           4, "9124 1172 8237 1163", "9002 0060 8014 0052", 50, 85, 10, 15, methodStyle, 8, shapePedal },
        { nullptr,      "FOOTWORK",          4, "9218 1287 2812 8178", "9007 0075 0800 7067", 50, 35, 15, 30, methodCells, 8, shapeLeaps },
        { nullptr,      "JERSEY CLUB",       4, "9112 8123 8129 2193", "9000 8000 8008 0080", 50, 45,  5, 10, methodStyle, 8, shapeBounce },
        { nullptr,      "ACID",              4, "9375 2783 6286 3758", "9034 0862 5083 0547", 50, 55, 20,  0, methodStyle, 8, shapeLeaps },
        { nullptr,      "GLITCH",            4, "9273 4753 4372 7464", "9052 3062 4052 3064", 50, 30, 30, 50, methodChance, 8, shapeLeaps },
        { nullptr,      "AMBIENT",           4, "9111 2171 7121 2141", "7010 2020 5020 2030", 50, 98,  0,  0, methodEven, 8, shapeWave },
        { "LATIN / CARIBBEAN", "SON CLAVE",  4, "9128 1182 1281 8132", "9008 0070 0800 8000", 50, 50,  0,  0, methodTimeline, 0, shapeBounce },
        { nullptr,      "RUMBA CLAVE",       4, "9128 1218 1281 8132", "9008 0007 0800 8000", 50, 50,  0,  0, methodTimeline, 2, shapeBounce },
        { nullptr,      "BOSSA NOVA",        4, "9128 1281 1281 2831", "8006 0060 0700 0600", 50, 65, 10,  0, methodTimeline, 4, shapeWave },
        { nullptr,      "SAMBA",             4, "9281 8272 8181 7284", "7050 8050 6050 8060", 53, 45, 25,  5, methodTimeline, 15, shapeWalk },
        { nullptr,      "REGGAETON",         4, "9129 4181 4129 4182", "9008 5070 7008 5070", 50, 50,  0,  5, methodStyle, 8, shapePedal },
        { nullptr,      "REGGAE",            4, "1152 9164 2152 9165", "2030 9040 2030 9040", 58, 40, 15,  0, methodStyle, 8, shapeBounce },
        { nullptr,      "CUMBIA",            4, "7197 7197 7197 7198", "4085 4075 4085 4076", 50, 45,  0,  0, methodStyle, 8, shapeWalk },
        { "AFRICAN",    "AFROBEATS",         4, "9128 1283 2181 8152", "9007 0072 0060 8030", 55, 50, 20,  0, methodStyle, 0, shapeWave },
        { nullptr,      "AMAPIANO",          4, "9128 1138 1281 2832", "8007 0009 0700 0801", 56, 70, 15, 10, methodTimeline, 10, shapeBounce },
        { nullptr,      "SOUKOUS",           4, "9128 1182 1288 1132", "9007 0070 0068 0000", 52, 45,  5,  0, methodTimeline, 6, shapeArpUp },
        { nullptr,      "GAHU",              4, "9128 1182 1281 1182", "9007 0070 0800 0060", 50, 45,  5,  0, methodTimeline, 5, shapeWalk },
        { nullptr,      "BEMBE 12/8",        3, "918 287 818 187",     "906 075 706 065",     50, 50, 10,  0, methodTimeline, 11, shapeWalk },
        { "ROCK / JAZZ", "ROCK RIFF",        4, "9172 3182 8173 2174", "9040 1070 8040 1050", 50, 60,  5,  0, methodStyle, 8, shapeBounce },
        { nullptr,      "METAL CHUG",        4, "9288 2882 9288 2787", "9066 0762 9066 0655", 50, 35,  0, 15, methodCells, 8, shapePedal },
        { nullptr,      "SWING RIDE",        3, "912 827 912 827",     "700 906 700 906",     50, 60, 15,  0, methodStyle, 11, shapeWalk },
        { nullptr,      "SHUFFLE",           3, "928 928 928 928",     "905 805 905 805",     50, 60, 10,  0, methodStyle, 11, shapeWalk },
        { nullptr,      "JAZZ COMPING",      3, "913 128 213 128",     "800 009 200 007",     50, 45, 20,  0, methodStyle, 11, shapeLeaps },
        { "EXPERIMENTAL", "3 AGAINST 4",     4, "9127 7171 7712 7127", "9006 0060 0600 6006", 50, 60,  0,  0, methodLayers, 8, shapeArpUp },
        { nullptr,      "EVEN SPREAD",       4, "9117 1171 1711 7112", "9030 7030 8030 7040", 50, 60,  0,  0, methodEven, 8, shapeWalk },
        { nullptr,      "ODD CELLS",         4, "9129 2192 9129 2193", "9008 0070 8008 0070", 50, 55, 10,  5, methodCells, 13, shapeCall },
        // v0.22.0
        { "BASS MUSIC / BREAKS", "NEURO ROLLING", 4, "9737 8277 3798 8267", "9236 7145 0593 8146", 50, 45, 35, 20, methodStyle, 8, shapePedal,
          "0000 0003 0000 0004", PnordeLaneShape::wobble, PnordeLaneShape::oneBar },
        { nullptr,      "NEURO STEPPING",    4, "9127 8113 2291 8152", "9006 9000 0280 9030", 50, 72, 10, 15, methodStyle, 8, shapeBounce,
          "0003 0003 0000 0040", PnordeLaneShape::sawDown, PnordeLaneShape::half },
        { nullptr,      "BREAKCORE",         4, "9384 8547 4795 8677", "9063 8437 3684 9576", 50, 32, 30, 70, methodStyle, 8, shapeLeaps,
          "0040 0308 0060 0438", PnordeLaneShape::random, PnordeLaneShape::eighth },
        { nullptr,      "JUNGLE",            4, "9284 9138 2784 9237", "9070 9024 0463 9035", 54, 42, 40, 20, methodStyle, 8, shapeWave,
          "0000 0003 0000 0024", PnordeLaneShape::kickSnare, PnordeLaneShape::oneBar },
        { nullptr,      "HALFTIME",          4, "9126 1163 9124 1275", "8004 0040 9002 0053", 50, 80, 15, 30, methodStyle, 8, shapePedal,
          "0003 0000 0000 0368", PnordeLaneShape::sine, PnordeLaneShape::half },
        // v0.23.0
        { nullptr,      "DIGITAL HARDCORE",  4, "9378 9486 9377 9688", "9064 8157 9075 8697", 50, 28, 15, 85, methodStyle, 8, shapePedal,
          "0004 0060 0034 0688", PnordeLaneShape::random, PnordeLaneShape::sixteenth },
    };
    return table;
}
inline int styleCount() { return static_cast<int>(styles().size()); }
inline const Style& style(int i) { return styles()[static_cast<size_t>(std::clamp(i, 0, styleCount() - 1))]; }

// ---- settings and results ----------------------------------------------------
struct Options
{
    int style = 5;
    int method = methodAuto;
    int timelineIndex = -1;       // -1 = the style's
    int hits = 45;                // % of the steps that play
    int syncopation = 35;         // 0..100, measured
    int accents = 60;             // how far loud and soft are apart
    int variation = 30;           // how much later bars differ
    int fill = 30;                // build-up at the end
    int ghosts = -1;              // -1 = the style's
    int repeats = -1;             // note repeats (ratchets), -1 = the style's
    int human = 20;               // small random differences in strength
    int noteLength = -1;          // -1 = the style's
    int hold = 0;                 // v0.23.1 NOTE LENGTH -100..100: shorter / longer than the style plays it, see balance()
    int alive = 0;                // weak hits get a CHANCE below 100 %
    int contrast = 0;             // v0.23.0 FIT TO GENRE: strong notes longer, weak ones shorter (PnordeGenreFit.h)
    int rotate = 0;               // start the pattern later, in steps
    int pitchShape = shapeAuto, pitchRange = 50, scale = 0;
    int swing = 50;               // SEQ's (v0.22.0: a lane shaped like a drum beat swings along)
    int motion = motionAuto;
    int meter = PnordeMeter::m44;
    int length = 16;              // steps of the SEQ lane
    double stepBeats = 0.25;      // quarter notes per step
    std::uint32_t seed = 0;       // 0 = the style's textbook rhythm
    int twist = 0;                // VARY pressed this many times
    bool keepGates = false;       // shape the other lanes around the existing SEQ
    std::array<bool, maxSteps> gates {};
    std::array<signed char, maxSteps> pins {};   // clicked steps: 1 = always plays, 2 = never, 0 = free
};
// One step of the result.
// length = as the style plays it. sounds = the same after NOTE LENGTH (v0.23.1); the GATE LENGTH lane gets this one.
struct Hit { float level = 0.0f; int repeat = 0; int chance = 100; float length = 0.6f; bool on = false, accent = false, ghost = false; float sounds = 0.6f; };
// A finished rhythm.
struct Result
{
    int length = 16, barSteps = 16, bars = 1, hits = 0, style = 0, method = methodStyle, meter = 0;
    double stepBeats = 0.25;
    float syncopation = 0.0f;                // measured, 0..100
    std::array<Hit, maxSteps> steps {};
    std::array<float, maxSteps> metric {};   // strength of each position (for drawing)
};

// ---- the bar -----------------------------------------------------------------
// Strength class of a position: 0 downbeat, -1 half bar / group, -2 beat,
// -3 half beat, -4 quarter of a beat, -5 finer.
inline int weightAt(int meter, double inBar) noexcept
{
    const auto& m = PnordeMeter::get(meter);
    while (inBar >= m.barBeats - 0.01) inBar -= m.barBeats;
    const int w = PnordeMeter::weight(meter, std::max(0.0, inBar));
    if (w == 2) return 0;
    if (w == 1) return -1;
    if (w == 0) return -2;
    const double units = inBar / m.unitBeats;
    const auto on = [&](double parts) { const double x = units * parts; return std::abs(x - std::round(x)) < 0.02; };
    return on(2.0) ? -3 : on(3.0) ? -3 : on(4.0) ? -4 : -5;
}
// An importance (0..9) as a number to calculate with.
inline float strength(int weight) noexcept
{
    static constexpr float table[6] { 1.0f, 0.80f, 0.62f, 0.34f, 0.16f, 0.06f };
    return table[std::clamp(-weight, 0, 5)];
}

namespace detail
{
constexpr int maxBar = maxSteps;
using Map = std::array<float, maxBar>;
using Gates = std::array<bool, maxBar>;

inline int digits(const char* text, std::array<int, 32>& out) noexcept
{
    int n = 0;
    for (const char* c = text; *c != 0 && n < 32; ++c) if (*c >= '0' && *c <= '9') out[static_cast<size_t>(n++)] = *c - '0';
    return n;
}
// The style's value at a moment of the bar, whatever the lane's step length:
// a coarse step takes the strongest moment inside it, a fine step between two
// style steps is unimportant.
inline float sample(const char* text, int stepsPerBeat, double beat, double stepBeats) noexcept
{
    std::array<int, 32> d {};
    const int n = digits(text, d);
    if (n == 0) return 0.0f;
    float best = 0.0f;
    const double from = beat * stepsPerBeat, to = (beat + stepBeats) * stepsPerBeat;
    for (int k = static_cast<int>(std::floor(from + 0.02)); k < to - 0.02; ++k)
    {
        const double late = k - from;                  // in style steps
        if (late < -0.35) continue;
        const float v = static_cast<float>(d[static_cast<size_t>(((k % n) + n) % n)]) / 9.0f;
        best = std::max(best, late > 0.35 ? v * 0.85f : v);
    }
    return best;
}

// Longuet-Higgins / Lee: a weak hit that is still sounding (or silent) on a
// stronger position. Returned as 0..100, where 100 = almost every hit is pushed.
inline float syncopation(const Gates& g, const std::array<int, maxBar>& weights, int steps, double beats) noexcept
{
    int hits = 0;
    for (int i = 0; i < steps; ++i) hits += g[static_cast<size_t>(i)] ? 1 : 0;
    if (hits == 0 || steps < 2) return 0.0f;
    float sum = 0.0f;
    for (int i = 0; i < steps; ++i)
    {
        if (!g[static_cast<size_t>(i)]) continue;
        const int own = weights[static_cast<size_t>(i)];
        int strongest = -9;
        for (int k = 1; k < steps && !g[static_cast<size_t>((i + k) % steps)]; ++k)
            strongest = std::max(strongest, weights[static_cast<size_t>((i + k) % steps)]);
        if (strongest > own) sum += static_cast<float>(strongest - own);
    }
    return std::clamp(100.0f * sum / static_cast<float>(std::max(1.0, 2.75 * beats)), 0.0f, 100.0f);
}

// HITS: the most important steps win.
inline Gates strongest(const Map& map, int steps, int count) noexcept
{
    std::array<int, maxBar> order {};
    for (int i = 0; i < steps; ++i) order[static_cast<size_t>(i)] = i;
    std::stable_sort(order.begin(), order.begin() + steps, [&](int a, int b) { return map[static_cast<size_t>(a)] > map[static_cast<size_t>(b)] + 1.0e-6f; });
    Gates g {};
    for (int i = 0; i < std::min(count, steps); ++i) g[static_cast<size_t>(order[static_cast<size_t>(i)])] = true;
    return g;
}
inline int count(const Gates& g, int steps) noexcept { int n = 0; for (int i = 0; i < steps; ++i) n += g[static_cast<size_t>(i)] ? 1 : 0; return n; }

// Moves, adds or removes `moves` hits. The first downbeat and the backbone (a
// style's strongest steps, a clave's strokes) stay: variations decorate them.
inline void nudge(Gates& g, const Map& map, int steps, int moves, bool keepFirst, Rng& rng) noexcept
{
    for (int m = 0; m < moves; ++m)
    {
        const int kind = rng.below(4);
        std::array<int, maxBar> on {}, off {}; int nOn = 0, nOff = 0;
        for (int i = 0; i < steps; ++i)
        {
            if (g[static_cast<size_t>(i)]) { if ((i > 0 || !keepFirst) && map[static_cast<size_t>(i)] < 0.9f) on[static_cast<size_t>(nOn++)] = i; }
            else off[static_cast<size_t>(nOff++)] = i;
        }
        const auto pickWeak = [&] { int best = on[static_cast<size_t>(rng.below(nOn))];
            for (int t = 0; t < 2; ++t) { const int c = on[static_cast<size_t>(rng.below(nOn))]; if (map[static_cast<size_t>(c)] < map[static_cast<size_t>(best)]) best = c; } return best; };
        const auto pickStrong = [&] { int best = off[static_cast<size_t>(rng.below(nOff))];
            for (int t = 0; t < 3; ++t) { const int c = off[static_cast<size_t>(rng.below(nOff))]; if (map[static_cast<size_t>(c)] > map[static_cast<size_t>(best)]) best = c; } return best; };
        if (kind == 0 && nOff > 0) g[static_cast<size_t>(pickStrong())] = true;
        else if (kind == 1 && nOn > 0 && nOn + nOff < steps + (nOn > 1 ? 1 : 0)) g[static_cast<size_t>(pickWeak())] = false;
        else if (nOn > 0 && nOff > 0)
        {
            const int from = pickWeak();
            const int near = ((from + (rng.below(2) == 0 ? 1 : -1)) % steps + steps) % steps;
            g[static_cast<size_t>(from)] = false;
            g[static_cast<size_t>(g[static_cast<size_t>(near)] ? pickStrong() : near)] = true;
        }
        else if (nOff > 0) g[static_cast<size_t>(pickStrong())] = true;
    }
}
}

// Steps in one bar of this meter.
inline int barStepsOf(const Options& o) noexcept
{
    const double steps = PnordeMeter::barBeats(o.meter) / std::max(1.0e-6, o.stepBeats);
    const int whole = static_cast<int>(std::lround(steps));
    // A lane whose steps don't divide the bar (or are longer than it) is its own cycle.
    if (whole < 3 || std::abs(steps - whole) > 0.02) return std::clamp(o.length, 1, maxSteps);
    return std::clamp(whole, 1, std::max(1, std::min(o.length, maxSteps)));
}
inline int resolvedMethod(const Options& o) { return o.method == methodAuto ? style(o.style).method : std::clamp(o.method, 1, methodCount - 1); }
inline int resolvedTimeline(const Options& o) { return o.timelineIndex >= 0 ? std::min(o.timelineIndex, timelineCount - 1) : style(o.style).timelineIndex; }

namespace detail
{
// 1. MAP: how important is every step of the bar?
inline Map buildMap(const Options& o, int method, int steps, int wanted, Rng& rng)
{
    const auto& s = style(o.style);
    Map map {}, metric {};
    const double barBeats = PnordeMeter::barBeats(o.meter);
    for (int i = 0; i < steps; ++i) metric[static_cast<size_t>(i)] = strength(weightAt(o.meter, i * o.stepBeats));
    const auto metricAt = [&](int i) { return metric[static_cast<size_t>(i)]; };
    if (method == methodStyle)
        for (int i = 0; i < steps; ++i) map[static_cast<size_t>(i)] = sample(s.map, s.stepsPerBeat, i * o.stepBeats, o.stepBeats) + metricAt(i) * 0.02f;
    else if (method == methodEven)
    {
        const auto even = PnordeEuclidean::generate(steps, wanted, 0, steps);
        for (int i = 0; i < steps; ++i) map[static_cast<size_t>(i)] = (even[static_cast<size_t>(i)] ? 1.0f : 0.0f) + metricAt(i) * 0.1f;
    }
    else if (method == methodTimeline)
    {
        const auto& t = timeline(resolvedTimeline(o));
        for (int i = 0; i < steps; ++i)
            map[static_cast<size_t>(i)] = 0.10f + 0.30f * metricAt(i) + 0.15f * sample(s.map, s.stepsPerBeat, i * o.stepBeats, o.stepBeats);
        double at = static_cast<double>(t.start) / t.stepsPerBeat;
        for (int guard = 0, k = 0; guard < 64 && at < barBeats - 0.01; ++guard)
        {
            const int step = static_cast<int>(std::lround(at / o.stepBeats));
            if (step < steps) map[static_cast<size_t>(step)] = std::max(map[static_cast<size_t>(step)], 0.92f + (k == 0 ? 0.08f : 0.0f));
            const int gap = t.gaps[static_cast<size_t>(k)];
            at += static_cast<double>(gap) / t.stepsPerBeat;
            k = k + 1 < 8 && t.gaps[static_cast<size_t>(k + 1)] > 0 ? k + 1 : 0;
        }
    }
    else if (method == methodPush)
        for (int i = 0; i < steps; ++i)
        {   // strong beats arrive early: the step just before one is what plays
            const float next = metricAt((i + 1) % steps), own = metricAt(i);
            const float earlier = metricAt((i + 2) % steps);
            map[static_cast<size_t>(i)] = i == 0 ? 0.95f : std::clamp(0.75f * std::max(next - own, 0.0f) + 0.55f * std::max(earlier - own, 0.0f) + 0.25f * own, 0.0f, 1.0f);
        }
    else if (method == methodCells)
    {   // the bar as a row of short cells: 3+3+2, 2+3+3, 3+3+3+3+2+2 ...
        const float average = static_cast<float>(steps) / static_cast<float>(std::max(1, wanted));
        int at = 0, k = 0;
        for (int i = 0; i < steps; ++i) map[static_cast<size_t>(i)] = 0.30f * metricAt(i);
        while (at < steps)
        {
            map[static_cast<size_t>(at)] = 1.0f - 0.004f * static_cast<float>(k);
            const int left = steps - at;
            int cell = 3;
            if (average < 1.7f) cell = rng.below(3) == 0 ? 2 : 1;
            else if (average < 2.45f) cell = o.seed == 0 ? (k % 2 == 0 ? 3 : 2) : 2 + (rng.below(3) == 0 ? 1 : 0);
            else if (average < 3.6f) cell = o.seed == 0 ? 3 : (rng.below(4) == 0 ? 2 : rng.below(5) == 0 ? 4 : 3);
            else cell = std::max(3, static_cast<int>(std::lround(average)) + (o.seed == 0 ? 0 : rng.below(3) - 1));
            if (left - cell == 1) cell = left >= 4 ? cell - 1 : left;       // no lonely single step at the end
            if (left == 4 && cell == 3) cell = 2;                            // ... 2+2 rounds the bar off
            at += std::max(1, std::min(cell, left)); ++k;
        }
    }
    else if (method == methodLayers)
    {   // two pulses at once; where they meet is an accent. Runs across the bar line.
        static constexpr int slow[] { 4, 4, 6, 4, 8, 6 }, fast[] { 3, 6, 5, 7, 3, 4 };
        const int pick = o.seed == 0 ? 0 : rng.below(6);
        for (int i = 0; i < steps; ++i)
            map[static_cast<size_t>(i)] = (i % slow[pick] == 0 ? 0.55f : 0.0f) + (i % fast[pick] == 0 ? 0.60f : 0.0f) + 0.12f * metricAt(i);
    }
    else
        for (int i = 0; i < steps; ++i)
            map[static_cast<size_t>(i)] = 0.35f * metricAt(i) + 0.30f * sample(s.map, s.stepsPerBeat, i * o.stepBeats, o.stepBeats) + 0.55f * rng.unit();
    return map;
}
}

// HITS that reproduce the style's own signature (its 7s, 8s and 9s).
inline int naturalHits(int styleIndex) noexcept
{
    const auto& s = style(styleIndex);
    std::array<int, 32> d {};
    const int n = detail::digits(s.map, d);
    int strong = 0;
    for (int i = 0; i < n; ++i) strong += d[static_cast<size_t>(i)] >= 7 ? 1 : 0;
    if (s.method == methodTimeline)
    {
        const auto& t = timeline(s.timelineIndex);
        int sum = 0, strokes = 0;
        for (int gap : t.gaps) if (gap > 0) { sum += gap; ++strokes; }
        return static_cast<int>(std::lround(100.0 * strokes / std::max(1, sum)));
    }
    return n == 0 ? 40 : static_cast<int>(std::lround(100.0 * strong / n));
}
// The syncopation of that signature rhythm, measured.
inline int naturalSyncopation(int styleIndex, int meter = PnordeMeter::m44);

// ---- v0.23.1 NOTE LENGTH: longer or shorter, but still the same groove ------------------
// Fills Hit::sounds. hold = 0 is exactly the style; the further away, the more:
//   longer   every note grows into the room it has left. Notes before a rest grow the most, notes in a run keep a
//            little air, one right before a loud note keeps more (that gap is the groove). Styles with short notes
//            (REGGAE, FUNK) stay springier than styles that ring.
//   shorter  runs get dry first, loud notes and notes before a rest keep more of their body.
//   ghosts   hardly change: a long ghost note is not a ghost note any more.
// The small differences between notes come from the seed, so the same rhythm always sounds the same.
inline void balance(Result& r, const Options& o)
{
    const float t = static_cast<float>(std::clamp(o.hold, -100, 100)) / 100.0f, much = std::abs(t);
    Rng touch(mix(o.seed + 4241u, static_cast<std::uint32_t>(o.style + 1)));
    const float ringing = std::clamp((static_cast<float>(style(o.style).length) - 25.0f) / 45.0f, 0.0f, 1.0f);      // 0 = a dry style, 1 = one that rings
    for (int i = 0; i < r.length; ++i)
    {
        auto& hit = r.steps[static_cast<size_t>(i)];
        const float dice = touch.signedUnit();
        hit.sounds = hit.length;
        if (!hit.on || o.hold == 0) continue;
        int gap = 1;
        while (gap < r.length && !r.steps[static_cast<size_t>((i + gap) % r.length)].on) ++gap;
        const bool leads = gap == 1 && !hit.accent && r.steps[static_cast<size_t>((i + 1) % r.length)].accent;
        if (t > 0.0f)
        {
            const float room = hit.ghost ? 0.45f : leads ? 0.86f : gap == 1 ? 0.95f : 1.0f;
            const float part = hit.ghost ? 0.25f : (gap >= 3 ? 1.0f : hit.accent ? 0.95f : gap == 2 ? 0.90f : 0.80f) * (0.80f + 0.20f * ringing);
            hit.sounds = hit.length + std::max(0.0f, room - hit.length) * part * t;
        }
        else hit.sounds = hit.length * (1.0f - much * (hit.ghost ? 0.25f : hit.accent || gap >= 3 ? 0.60f : 0.75f));
        if (!hit.ghost) hit.sounds *= 1.0f + dice * 0.05f * much * std::min(1.0f, (1.0f - hit.sounds) * 5.0f);      // a note that rings fully has no room to differ
        hit.sounds = std::clamp(hit.sounds, std::min(hit.length, 0.06f), 1.0f);
    }
}

// ---- the engine ----------------------------------------------------------------
inline Result generate(const Options& given)
{
    using namespace detail;
    Options o = given;
    o.length = std::clamp(o.length, 1, maxSteps);
    o.stepBeats = std::isfinite(o.stepBeats) ? std::clamp(o.stepBeats, 1.0 / 64.0, 256.0) : 0.25;
    o.meter = PnordeMeter::clampIndex(o.meter);
    o.style = std::clamp(o.style, 0, styleCount() - 1);
    const auto& s = style(o.style);
    Result r;
    r.style = o.style; r.meter = o.meter; r.length = o.length; r.stepBeats = o.stepBeats;
    r.method = resolvedMethod(o);
    const int bar = r.barSteps = barStepsOf(o);
    r.bars = (o.length + bar - 1) / bar;
    const double barBeats = bar * o.stepBeats;
    std::array<int, maxBar> weights {};
    for (int i = 0; i < bar; ++i) weights[static_cast<size_t>(i)] = weightAt(o.meter, i * o.stepBeats);
    for (int i = 0; i < o.length; ++i) r.metric[static_cast<size_t>(i)] = strength(weights[static_cast<size_t>(i % bar)]);
    const int ghosts = std::clamp(o.ghosts < 0 ? s.ghosts : o.ghosts, 0, 100);
    const int repeats = std::clamp(o.repeats < 0 ? s.repeats : o.repeats, 0, 100);
    const int noteLength = std::clamp(o.noteLength < 0 ? s.length : o.noteLength, 1, 100);
    const int wanted = o.hits <= 0 ? 0 : std::clamp(static_cast<int>(std::lround(bar * std::min(o.hits, 100) / 100.0)), 1, bar);

    Gates all {};
    Map importance {};
    if (o.keepGates)
    {
        all = o.gates;
        for (int i = 0; i < bar; ++i) importance[static_cast<size_t>(i)] = strength(weights[static_cast<size_t>(i)]);
    }
    else
    {
        // 2. CHOOSE: many candidates, one critic. Seed 0 leaves the map untouched.
        const float target = static_cast<float>(std::clamp(o.syncopation, 0, 100));
        Gates best {}; float bestCost = 1.0e9f;
        Rng rng(mix(o.seed, static_cast<std::uint32_t>(o.style * 131 + r.method)));
        const int candidates = r.method == methodEven ? 1 + bar : 96;
        // These maps hold no dice, so all candidates share one.
        const bool fixedMap = r.method == methodStyle || r.method == methodTimeline || r.method == methodPush;
        const Map shared = fixedMap ? buildMap(o, r.method, bar, wanted, rng) : Map {};
        // How far, and which way, the setting is from the style's own feel.
        const float away = std::clamp((target - static_cast<float>(naturalSyncopation(o.style))) / 100.0f, -1.0f, 1.0f);
        Gates textbook {};
        if (o.seed != 0)
        {
            Options plain = o; plain.seed = 0;
            Rng still(1);
            textbook = strongest(buildMap(plain, r.method, bar, wanted, still), bar, wanted);
        }
        for (int c = 0; c < candidates; ++c)
        {
            // A new roll may play a hit more or less, so even a clave or a shuffle
            // (whose backbone must stay) answers REROLL with something new.
            static constexpr int more[] { 0, 1, 0, -1, 1 }, around[] { 0, 1, 1, 2, 1 };
            const int play = o.seed == 0 || wanted == 0 || o.hits >= 100 ? wanted
                : std::clamp(wanted + (r.method == methodTimeline ? around : more)[rng.below(5)], 1, bar);
            Map map = fixedMap ? shared : buildMap(o, r.method, bar, play, rng);
            const Map pure = map;
            const float wander = o.seed == 0 ? 0.0f : 0.60f * rng.unit();
            // Two dice: always in this order. (Until v0.21.0 both stood in one sum, where the compiler picks the
            // order, so a new version could have turned a saved rhythm into another one. tests/RhythmList.h)
            const float sway = c == 0 ? 0.0f : rng.signedUnit(), lean = c == 0 ? 0.0f : rng.unit();
            const float push = (0.5f + 0.7f * std::abs(away)) * sway + 1.4f * away * lean;
            Gates g {};
            if (r.method == methodEven)
            {   // an even rhythm changes character by where it starts
                const auto even = PnordeEuclidean::generate(bar, play, c, bar);
                for (int i = 0; i < bar; ++i) g[static_cast<size_t>(i)] = even[static_cast<size_t>(i)];
                if (c == bar) continue;
            }
            else
            {
                for (int i = 0; i < bar; ++i)
                {
                    const float weak = 1.0f - strength(weights[static_cast<size_t>(i)]);
                    map[static_cast<size_t>(i)] += wander * rng.signedUnit() + push * (weak - 0.5f) * 0.8f;
                }
                if (r.method == methodTimeline)       // a clave keeps its strokes unless SYNCOPATION pulls it away
                    for (int i = 0; i < bar; ++i) if (pure[static_cast<size_t>(i)] >= 0.9f) map[static_cast<size_t>(i)] += 1.6f * (1.0f - std::min(1.0f, 2.0f * std::abs(away)));
                if (target < 70.0f && pure[0] > 0.7f) map[0] += 0.6f;   // the ONE stays unless asked to go
                g = strongest(map, bar, play);
            }
            float kept = 0.0f, possible = 0.0f;
            const Gates ideal = strongest(pure, bar, play);
            for (int i = 0; i < bar; ++i)
            {
                if (g[static_cast<size_t>(i)]) kept += pure[static_cast<size_t>(i)];
                if (ideal[static_cast<size_t>(i)]) possible += pure[static_cast<size_t>(i)];
            }
            const float loss = possible > 0.0f ? 1.0f - kept / possible : 0.0f;
            // Long silences and long unbroken runs both sound like mistakes.
            int run = 0, longest = 0;
            for (int i = 0; i < bar * 2; ++i) { run = g[static_cast<size_t>(i % bar)] ? run + 1 : 0; longest = std::max(longest, run); }
            const float even = static_cast<float>(play) / static_cast<float>(bar);
            const float runCost = longest > 4 && even < 0.75f ? 0.06f * static_cast<float>(longest - 4) : 0.0f;
            const float off = std::max(0.0f, std::abs(syncopation(g, weights, bar, barBeats) - target) - (o.seed == 0 ? 11.0f : 8.0f));
            float cost = off / 30.0f + loss * (r.method == methodEven ? 0.0f : o.seed == 0 ? 1.6f : 0.7f) + runCost;
            if (o.seed != 0)
            {   // a new roll should be a new idea, not the textbook again
                // (one ticket per pattern, however often it comes up)
                std::uint32_t ticket = o.seed;
                for (int i = 0; i < bar; ++i) if (g[static_cast<size_t>(i)]) ticket = mix(ticket, static_cast<std::uint32_t>(i + 1));
                cost += 0.45f * Rng(ticket).unit();
                if (g == textbook) cost += 0.45f;
            }
            if (cost < bestCost) { bestCost = cost; best = g; importance = pure; }
        }
        // 3. PHRASE: A A' A B - the later the bar, the more it may differ.
        const auto barForm = [&](int b) -> int
        {
            if (b == 0 || o.variation <= 0) return 0;
            const bool last = b == r.bars - 1;
            const bool turn = b % 4 == 3 || last;
            if (o.variation < 25) return turn ? 1 : 0;
            if (o.variation < 60) return turn ? 2 : b % 2 == 1 ? 1 : 0;
            return turn ? 3 : 1 + b % 2;
        };
        for (int b = 0; b < r.bars; ++b)
        {
            Gates g = best;
            if (const int level = barForm(b); level > 0)
            {   // bars with the same role vary the same way (A' is A' everywhere)
                Rng phrase(mix(o.seed + 17u, static_cast<std::uint32_t>(level * 7 + (o.variation >= 60 ? b : 0))));
                const int moves = std::max(1, static_cast<int>(std::lround(wanted * level * (0.05 + o.variation / 100.0 * 0.12))));
                for (int again = 0; again < 8 && g == best; ++again)      // a move can undo the one before it
                    nudge(g, importance, bar, moves, true, phrase);
            }
            for (int i = 0; i < bar && b * bar + i < o.length; ++i) all[static_cast<size_t>(b * bar + i)] = g[static_cast<size_t>(i)];
        }
    }
    // VARY: small steps away from where we are; each press adds one.
    for (int t = 0; t < std::clamp(o.twist, 0, 64); ++t)
    {
        Rng rng(mix(o.seed + 1001u, static_cast<std::uint32_t>(t)));
        Map whole {};
        for (int i = 0; i < o.length; ++i) whole[static_cast<size_t>(i)] = importance[static_cast<size_t>(i % bar)];
        nudge(all, whole, o.length, std::max(1, count(all, o.length) / 8), true, rng);
    }
    // FILL: the last beats of the phrase get busier and louder.
    std::array<float, maxSteps> build {};
    if (o.fill > 0 && o.length >= 4)
    {
        const double beats = std::min(o.length * o.stepBeats * 0.5, o.fill > 66 ? 2.0 : 1.0);
        const int region = std::clamp(static_cast<int>(std::lround(beats / o.stepBeats)), 1, o.length / 2);
        Rng rng(mix(o.seed + 555u, static_cast<std::uint32_t>(o.style)));
        for (int i = 0; i < region; ++i)
        {
            const auto at = static_cast<size_t>(o.length - region + i);
            const float along = static_cast<float>(i + 1) / static_cast<float>(region);
            build[at] = along * static_cast<float>(o.fill) / 100.0f;
            if (!o.keepGates && !all[at] && o.seed + static_cast<std::uint32_t>(o.fill) > 30u && o.fill >= 35
                && rng.unit() < static_cast<float>(o.fill) / 100.0f * (0.35f + 0.5f * along)) all[at] = true;
        }
    }
    if (o.rotate != 0 && !o.keepGates)
    {
        const Gates before = all; const auto tail = build;
        for (int i = 0; i < o.length; ++i)
        {
            const auto to = static_cast<size_t>((((i + o.rotate) % o.length) + o.length) % o.length);
            all[to] = before[static_cast<size_t>(i)]; build[to] = tail[static_cast<size_t>(i)];
        }
    }
    if (!o.keepGates)
        for (int i = 0; i < o.length; ++i)
            if (const int pin = o.pins[static_cast<size_t>(i)]; pin == 1 || pin == 2) all[static_cast<size_t>(i)] = pin == 1;
    // 4. PLAY: strength, length, ghosts, repeats and chance of every hit.
    Rng touch(mix(o.seed + 99u, static_cast<std::uint32_t>(o.style + 1)));
    const double accentRange = std::clamp(o.accents, 0, 100) / 100.0;
    double syncSum = 0.0;
    for (int b = 0; b < r.bars; ++b)
    {
        Gates g {};
        for (int i = 0; i < bar; ++i) g[static_cast<size_t>(i)] = all[static_cast<size_t>((b * bar + i) % o.length)];
        syncSum += syncopation(g, weights, bar, barBeats);
    }
    r.syncopation = static_cast<float>(syncSum / std::max(1, r.bars));
    for (int i = 0; i < o.length; ++i)
    {
        const auto at = static_cast<size_t>(i);
        auto& hit = r.steps[at];
        const float dice = touch.unit(), human = touch.signedUnit(), ghostDice = touch.unit(), repeatDice = touch.unit(), kindDice = touch.unit();
        if (!all[at]) { hit.level = 0.0f; continue; }
        hit.on = true; ++r.hits;
        const int pos = i % bar, own = weights[static_cast<size_t>(pos)];
        const float metric = strength(own);
        int gap = 1; bool pushed = false;
        while (gap < o.length && !all[static_cast<size_t>((i + gap) % o.length)])
        { if (weights[static_cast<size_t>((pos + gap) % bar)] > own + 1) pushed = true; ++gap; }
        const float style01 = sample(s.accents, s.stepsPerBeat, pos * o.stepBeats, o.stepBeats);
        float level = 0.42f * style01 + 0.30f * metric + (pushed ? 0.24f : 0.0f) + 0.10f;
        if (o.keepGates) level = 0.55f * metric + (pushed ? 0.32f : 0.0f) + 0.15f;
        const float worth = std::clamp(importance[static_cast<size_t>(pos)], 0.0f, 1.0f);
        hit.ghost = own <= -3 && !pushed && worth < 0.80f && ghostDice * 100.0f < static_cast<float>(ghosts) * (1.45f - worth);
        if (hit.ghost) level *= 0.35f;
        level = std::max(level, 0.15f + 0.95f * build[at]);
        hit.accent = level >= 0.62f && !hit.ghost;
        level += human * static_cast<float>(o.human) / 100.0f * 0.22f;
        hit.level = std::clamp(static_cast<float>(0.66 + (level - 0.52) * accentRange * 0.95), 0.05f, 1.0f);
        // Before a rest a note may ring; in a run it is shorter.
        const float ring = gap >= 3 ? 1.20f : gap == 1 ? 0.88f : 1.0f;
        hit.length = std::clamp(static_cast<float>(noteLength) / 100.0f * ring * (hit.ghost ? 0.6f : hit.accent ? 1.08f : 1.0f), 0.05f, 1.0f);
        if (o.contrast > 0)
        {   // v0.23.0: long ones ring, the little ones between are short
            const float lean = gap >= 3 ? 0.55f : hit.accent ? 0.30f : gap == 1 || hit.ghost ? -0.45f : 0.0f;
            hit.length = std::clamp(hit.length * (1.0f + lean * static_cast<float>(std::min(o.contrast, 100)) / 100.0f), 0.05f, 1.0f);
        }
        // Rolls lead INTO something: a strong beat, the end of a bar, a fill.
        const float lead = strength(weights[static_cast<size_t>((pos + 1) % bar)]);
        const int roll = s.rolls == nullptr || o.keepGates ? 0 : static_cast<int>(std::lround(9.0f * sample(s.rolls, s.stepsPerBeat, pos * o.stepBeats, o.stepBeats)));
        if (roll > 1)
        {   // the style likes a roll exactly here
            if (!hit.ghost && repeatDice * 100.0f < static_cast<float>(repeats) * 2.2f) hit.repeat = kindDice < 0.7f ? roll : kindDice < 0.85f ? 3 : 4;
        }
        else if (!hit.ghost && repeatDice * 100.0f < static_cast<float>(repeats) * (0.25f + 0.75f * lead + build[at]) * (s.rolls != nullptr ? 0.35f : 1.0f))
            hit.repeat = kindDice < 0.45f ? 2 : kindDice < 0.75f ? 3 : kindDice < 0.93f || o.stepBeats < 0.24 ? 4 : 6;
        if (o.alive > 0 && pos != 0)
        {
            const float weak = hit.ghost ? 1.0f : std::clamp(0.9f - worth * 0.7f - metric * 0.35f, 0.0f, 1.0f);
            hit.chance = std::clamp(static_cast<int>(std::lround(100.0f - static_cast<float>(o.alive) * weak * (0.65f + 0.3f * dice))), 10, 100);
        }
    }
    balance(r, o);
    return r;
}

// How syncopated a style is when nobody asks for more or less.
inline int naturalSyncopation(int styleIndex, int meter)
{
    static std::vector<int> cache(static_cast<size_t>(styleCount()), -1);   // editor thread only
    auto& known = cache[static_cast<size_t>(std::clamp(styleIndex, 0, styleCount() - 1))];
    if (known >= 0 && meter == PnordeMeter::m44) return known;
    const auto& s = style(styleIndex);
    const int steps = 4 * s.stepsPerBeat;
    Options o; o.style = styleIndex; o.length = steps; o.stepBeats = 1.0 / s.stepsPerBeat; o.meter = meter;
    Rng rng(1);
    const int wanted = std::clamp(static_cast<int>(std::lround(steps * naturalHits(styleIndex) / 100.0)), 1, steps);
    const auto g = detail::strongest(detail::buildMap(o, s.method == methodChance ? int(methodStyle) : s.method, steps, wanted, rng), steps, wanted);
    std::array<int, maxSteps> weights {};
    for (int i = 0; i < steps; ++i) weights[static_cast<size_t>(i)] = weightAt(meter, i * o.stepBeats);
    const int value = static_cast<int>(std::lround(detail::syncopation(g, weights, steps, 4.0)));
    if (meter == PnordeMeter::m44) known = value;
    return value;
}

// ---- 5. SHAPE: the groove, in every lane's own language and at its own clock ----
enum Role { roleGate = 0, rolePitch, roleVelocity, roleLength, roleOctave, roleSlide, rolePressure, roleControl, rolePan, roleVibrato, roleSustain, roleRepeat };
// One PNORDE lane that should follow the rhythm.
struct Lane
{
    int row = 0, role = roleGate, low = 0, high = 100;
    int length = 16, division = 1, timing = 0, swing = 50;
    double stepBeats = 0.25;
    bool selected = true, hasSecond = false;
    bool ratchet = false;                 // v0.22.0: a roll fills the CELL (an older NOTE REPEAT: the SEQ step)
    PnordeLaneShape::Wish move;           // v0.22.0: a shape of its own
    std::array<bool, maxSteps> gates {};
    Values values {}, second {}, chance {};
    int begin = 0;                        // v0.23.0: so many steps stand before the BEGINNING marker. They are not in the lane here
    std::array<std::int64_t, maxSteps> rolls {};      // v0.23.0: the wishes of RATCHET cells (PnordeRatchet::packOwn)
    int setting = 0;                      // v0.24.1: of the RATCHET lane itself (PnordeRatchet::pack): UNLOCK and its other choices
    Values rounds {}, nudge {};           // v0.25.0: only every 2nd, 3rd ... time (PnordeRounds.h); early or late (PnordeNudge.h, only SEQ)
    // One cell with everything it has becomes a copy of another one.
    void copyCell(size_t to, const Lane& from, size_t source) noexcept
    {
        gates[to] = from.gates[source]; values[to] = from.values[source]; second[to] = from.second[source]; chance[to] = from.chance[source];
        rolls[to] = from.rolls[source]; rounds[to] = from.rounds[source]; nudge[to] = from.nudge[source];
    }
};
inline double stepBeatsOf(int division, int timing) noexcept
{
    static constexpr double beats[] { 0.125, 0.25, 0.5, 1.0, 2.0, 4.0, 8.0, 16.0, 32.0, 64.0, 128.0 }, feel[] { 1.0, 2.0 / 3.0, 1.5 };
    return beats[std::clamp(division, 0, 10)] * feel[std::clamp(timing, 0, 2)];
}
// The SEQ step that sounds at a lane's step (the last hit, held).
inline int soundingAt(const Result& r, double beat) noexcept
{
    int step = static_cast<int>(std::floor(beat / r.stepBeats + 1.0e-6)) % r.length;
    for (int k = 0; k < r.length; ++k) { const int at = (step - k + r.length) % r.length; if (r.steps[static_cast<size_t>(at)].on) return at; }
    return -1;
}

// v0.22.0: may this lane have a shape of its own? (SEQ is on or off; PITCH has MELODY.)
inline bool canMove(int role) noexcept { return role != roleGate && role != rolePitch; }
// Writes a shape (PnordeLaneShape.h) into a lane.
inline Lane writeShape(const Options& o, Lane lane, const PnordeLaneShape::Wish& wish, int amount)
{
    const double barBeats = PnordeMeter::barBeats(o.meter), depth = wish.depth / 100.0, part = std::clamp(amount, 0, 100) / 100.0;
    const auto seed = o.seed == 0 && o.twist == 0 ? (wish.kind == PnordeLaneShape::random ? static_cast<std::uint32_t>(lane.row + 1) : 0u) : mix(o.seed + 37u * static_cast<std::uint32_t>(o.twist), static_cast<std::uint32_t>(lane.row + 1)) | 1u;
    Rng rng(mix(o.seed + 7919u * static_cast<std::uint32_t>(lane.row + 1), static_cast<std::uint32_t>(o.twist)));
    for (int i = 0; i < std::min(lane.length, maxSteps); ++i)
    {
        const auto at = static_cast<size_t>(i);
        const double from = PnordeSwing::boundaryAt(i, 0.0, lane.stepBeats, lane.swing), until = PnordeSwing::boundaryAt(i + 1, 0.0, lane.stepBeats, lane.swing);
        const double wave = std::clamp(PnordeLaneShape::valueAt(wish, from, until, barBeats, o.swing, seed), 0.0, 1.0);
        const double centred = 0.5 + (wave - 0.5) * depth;                         // around the middle ...
        double v = lane.low + (lane.high - lane.low) * centred;
        bool whole = false;
        switch (lane.role)
        {
            case roleVelocity: case roleLength: v = 15.0 + 85.0 * (1.0 - depth * (1.0 - wave)); break;      // ... or down from full
            case roleSlide: case rolePressure: case roleVibrato: v = 100.0 * depth * wave; break;           // ... or up from nothing
            case roleOctave:  v = std::lround((wave - 0.5) * (depth > 0.75 ? 4.0 : 2.0) * (depth > 0.0 ? 1.0 : 0.0)); whole = true; break;
            case roleSustain: v = wave > 0.5 && depth > 0.0 ? 100.0 : 0.0; whole = true; break;
            case roleRepeat:  v = std::lround(8.0 * depth * wave); if (v < 2.0) v = 0.0; whole = true; break;
            default: break;
        }
        const int before = lane.values[at];
        const bool take = rng.unit() < part;
        v = part >= 0.999 ? v : whole ? (take ? v : before) : before + (v - before) * part;
        lane.values[at] = std::clamp(static_cast<int>(std::lround(v)), lane.low, lane.high);
        if (lane.hasSecond && lane.second[at] >= 0 && lane.second[at] <= 100)
            lane.second[at] = std::clamp(static_cast<int>(std::lround(lane.second[at] + ((PnordeLaneShape::smooth(wish.kind) ? 80 : 5) - lane.second[at]) * part)), 0, 100);
    }
    return lane;
}

// Fills one lane so it fits the rhythm: accents louder, ghosts softer ...
inline Lane shape(const Options& o, const Result& r, Lane lane, int amount = 100)
{
    if (!lane.selected || amount <= 0) return lane;
    const auto& s = style(o.style);
    const float part = static_cast<float>(std::clamp(amount, 0, 100)) / 100.0f;
    Rng rng(mix(o.seed + 7919u * static_cast<std::uint32_t>(lane.row + 1), static_cast<std::uint32_t>(o.twist)));
    if (lane.role == roleGate)
    {
        lane.length = r.length;
        for (int i = 0; i < r.length; ++i)
        {
            const auto at = static_cast<size_t>(i);
            const bool take = part >= 0.999f || rng.unit() < part;
            if (take && !o.keepGates) { lane.gates[at] = r.steps[at].on; lane.rounds[at] = lane.nudge[at] = 0; }      // v0.25.0: a new note plays every time, on the beat
            if (o.alive > 0) lane.chance[at] = r.steps[at].on ? r.steps[at].chance : 100;
        }
        return lane;
    }
    if (part >= 0.999f) std::fill_n(lane.rounds.begin(), std::clamp(lane.length, 0, maxSteps), 0);      // v0.25.0: new values count every time. What is only blended in keeps its rounds
    if (lane.move.on() && canMove(lane.role)) return writeShape(o, lane, PnordeLaneShape::clean(lane.move), amount);
    if (lane.role == roleControl && o.motion == motionAuto && s.moves != 0)      // two controllers never do the same thing
        return writeShape(o, lane, PnordeLaneShape::clean({ s.moves, s.movesSpeed, 70, std::max(0, lane.row - 7) * 25 % 100 }), amount);
    // Hits numbered through the bar: melodies and bounces count notes, not steps.
    std::array<int, maxSteps> number {}; int perBar = 0, running = 0;
    for (int i = 0; i < r.length; ++i)
    {
        if (i % r.barSteps == 0) running = 0;
        number[static_cast<size_t>(i)] = running;
        if (r.steps[static_cast<size_t>(i)].on) ++running;
        if (i < r.barSteps) perBar = std::max(perBar, running);
    }
    const double barBeats = r.barSteps * r.stepBeats;
    const int pitchShape = o.pitchShape == shapeAuto ? s.pitchShape : o.pitchShape;
    int motif[16] {};
    if (lane.role == rolePitch)
    {
        const int span = 2 + static_cast<int>(std::lround(o.pitchRange / 100.0 * 5.0));   // degrees
        int walk = 0;
        for (int n = 0; n < 16; ++n)
        {
            static constexpr int chord[] { 0, 2, 4, 7, 9 };
            int d = 0;
            const int tones = std::clamp(span / 2 + 1, 2, 5);
            switch (pitchShape)
            {
                case shapePedal:   d = o.seed != 0 && n > 2 && rng.below(5) == 0 ? chord[1 + rng.below(tones - 1)] : 0; break;
                case shapeBounce:  d = n % 2 == 0 ? 0 : (rng.below(3) == 0 && span > 4 ? 7 : 4); break;
                case shapeWalk:    d = walk; walk += rng.below(4) == 0 ? -1 : 1; if (walk > span) walk = span - 2; if (walk < -1) walk = 1; break;
                case shapeArpUp:   d = chord[n % tones]; break;
                case shapeArpDown: d = chord[tones - 1 - n % tones]; break;
                case shapeWave:    d = static_cast<int>(std::lround(span * 0.5 * (1.0 - std::cos(n * 2.0 * 3.14159265358979 / std::max(3, perBar))))); break;
                case shapeCall:    d = n % 4 == 0 ? 0 : n % 4 == 1 ? 2 : n % 4 == 2 ? (n % 8 < 4 ? 4 : 1) : (n % 8 < 4 ? 3 : 0); break;
                default:           if (rng.below(3) == 0) d = 0; else { const int way = rng.below(3) == 0 ? -1 : 1; d = way * rng.below(span + 1); } break;      // the way first
            }
            motif[n] = d;
        }
    }
    const int motion = o.motion == motionAuto ? 1 + (lane.row * 5 + static_cast<int>(o.seed % 6u)) % (motionCount - 1) : o.motion;
    int held = 50;
    for (int i = 0; i < std::min(lane.length, maxSteps); ++i)
    {
        const auto at = static_cast<size_t>(i);
        const double beat = i * lane.stepBeats;
        const int step = soundingAt(r, beat);
        const Hit hit = step >= 0 ? r.steps[static_cast<size_t>(step)] : Hit {};
        const int seqStep = static_cast<int>(std::floor(beat / r.stepBeats + 1.0e-6)) % r.length;
        const bool here = r.steps[static_cast<size_t>(seqStep)].on;
        const double inBar = std::fmod(beat, std::max(0.01, barBeats));
        const float dice = rng.unit(), wobble = rng.signedUnit();
        const int range = lane.high - lane.low;
        double v = lane.values[at];
        double second = lane.second[at];
        switch (lane.role)
        {
            case roleVelocity: v = 100.0 * (step >= 0 ? hit.level : 0.7f); break;
            case roleLength:   v = 100.0 * (step >= 0 ? hit.sounds : s.length / 100.0f); break;
            case rolePitch:
            {
                const int n = step >= 0 ? number[static_cast<size_t>(step)] : 0;
                const int barIndex = step >= 0 ? step / r.barSteps : 0;
                int degree = motif[n % 16];
                // Later bars answer: the same line, moved a little.
                if (barIndex % 4 == 3 && o.variation >= 25 && n >= 2 && pitchShape != shapePedal) degree += n % 2 == 0 ? 1 : -1;
                else if (barIndex % 2 == 1 && o.variation >= 60 && n >= 2 && pitchShape != shapePedal) degree += 2;
                if (step >= 0 && step % r.barSteps == 0) degree = 0;
                v = std::lround(PnordeCompositionEngine::degreeSemis(o.scale, degree) * 10.0);
                while (v > lane.high) v -= 120.0;
                while (v < lane.low) v += 120.0;
                break;
            }
            case roleOctave:
                v = 0.0;
                if (here && hit.accent && dice < 0.18f + 0.30f * static_cast<float>(o.accents) / 100.0f && seqStep % r.barSteps != 0) v = 1.0;
                else if (here && hit.ghost && dice < 0.20f) v = -1.0;
                break;
            case roleSlide:
            {   // slides connect neighbours; a note after a rest starts clean
                const bool before = r.steps[static_cast<size_t>((seqStep + r.length - 1) % r.length)].on;
                v = here && before && dice < 0.45f ? 35.0 + 45.0 * hit.level : 0.0;
                break;
            }
            case rolePressure: v = here ? 18.0 + 62.0 * hit.level * (hit.length > 0.7f ? 1.0f : 0.7f) : held * 0.6; held = static_cast<int>(v); second = hit.accent ? 20 : 60; break;
            case rolePan:
            {
                const int n = step >= 0 ? number[static_cast<size_t>(step)] : 0;
                const double width = (hit.ghost ? 0.85 : hit.accent ? 0.25 : 0.55) * (0.4 + 0.6 * o.accents / 100.0);
                v = 63.5 + (n % 2 == 0 ? -1.0 : 1.0) * width * 60.0 + wobble * 5.0; second = 15; break;
            }
            case roleVibrato: v = here && hit.length > 0.65f ? 25.0 + 45.0 * hit.level : 8.0; second = here && hit.accent ? 55 : 20; break;
            case roleSustain: v = std::fmod(beat, std::max(0.5, barBeats / 2.0)) < std::max(lane.stepBeats, 0.25) * 0.99 ? 0.0 : (s.length >= 70 ? 100.0 : 0.0); break;
            case roleRepeat:
                v = here ? hit.repeat : 0.0;
                if (lane.ratchet && lane.stepBeats > r.stepBeats * 1.01)
                {   // a slower lane: the first roll inside the cell, as fast as it was meant
                    v = 0.0;
                    for (int k = 0; k < static_cast<int>(std::lround(lane.stepBeats / r.stepBeats)) && v < 2.0; ++k)
                        v = r.steps[static_cast<size_t>((seqStep + k) % r.length)].repeat;
                    v = std::min(16.0, v * std::lround(lane.stepBeats / r.stepBeats));
                }
                break;
            default:
            {
                const double x = inBar / std::max(0.01, barBeats);
                double wave = 0.5;
                if (motion == motionAccents) wave = step >= 0 && here ? 0.25 + 0.75 * hit.level : 0.25;
                else if (motion == motionRise) wave = 0.15 + 0.75 * std::fmod(beat, barBeats * std::max(1, std::min(2, r.bars))) / (barBeats * std::max(1, std::min(2, r.bars)));
                else if (motion == motionFall) wave = 0.90 - 0.75 * x;
                else if (motion == motionSwell) wave = 0.20 + 0.70 * (0.5 - 0.5 * std::cos(x * 2.0 * 3.14159265358979));
                else if (motion == motionSteps) { if (here || i == 0) held = static_cast<int>(dice * 100.0f); wave = 0.10 + 0.85 * held / 100.0; }
                else wave = 0.50 + 0.38 * std::sin(beat / 3.0 * 2.0 * 3.14159265358979);
                v = lane.low + range * std::clamp(wave + wobble * o.human / 100.0 * 0.12, 0.0, 1.0);
                second = motion == motionAccents ? 15 : motion == motionSteps ? 5 : 80;
                break;
            }
        }
        const int before = lane.values[at];
        if (lane.role == rolePitch || lane.role == roleOctave || lane.role == roleRepeat || lane.role == roleSustain)
            v = part >= 0.999f || rng.unit() < part ? v : before;      // whole steps: take or leave
        else v = before + (v - before) * part;
        lane.values[at] = std::clamp(static_cast<int>(std::lround(v)), lane.low, lane.high);
        if (lane.hasSecond && lane.second[at] >= 0 && lane.second[at] <= 100)
            lane.second[at] = std::clamp(static_cast<int>(std::lround(lane.second[at] + (second - lane.second[at]) * part)), 0, 100);
    }
    return lane;
}

// A longer lane repeats its pattern instead of showing old, unrelated steps.
inline void setLength(Lane& lane, int length) noexcept
{
    const int from = std::clamp(lane.length, 1, maxSteps), to = std::clamp(length, 1, maxSteps);
    for (int i = from; i < to; ++i)
    {
        lane.copyCell(static_cast<size_t>(i), lane, static_cast<size_t>(i % from));
    }
    lane.length = to;
}

// VARY WHAT I HAVE: no style, no generator - a relative of the user's own lane.
inline Lane vary(Lane lane, int amount, int meter, std::uint32_t seed)
{
    if (!lane.selected || amount <= 0) return lane;
    Rng rng(mix(seed, static_cast<std::uint32_t>(lane.row * 31 + 7)));
    const int steps = std::clamp(lane.length, 1, maxSteps);
    const float part = static_cast<float>(std::min(amount, 100)) / 100.0f;
    if (lane.role == roleGate)
    {
        detail::Map map {}; detail::Gates g {};
        const double bar = PnordeMeter::barBeats(meter);
        for (int i = 0; i < steps; ++i)
        {
            map[static_cast<size_t>(i)] = strength(weightAt(meter, std::fmod(i * lane.stepBeats, bar))) + 0.2f * rng.unit();
            g[static_cast<size_t>(i)] = lane.gates[static_cast<size_t>(i)];
        }
        const auto before = g;
        const int moves = std::max(1, static_cast<int>(std::lround(detail::count(g, steps) * part * 0.6f)));
        for (int again = 0; again < 8 && g == before; ++again) detail::nudge(g, map, steps, moves, g[0], rng);
        for (int i = 0; i < steps; ++i) lane.gates[static_cast<size_t>(i)] = g[static_cast<size_t>(i)];
        return lane;
    }
    const auto before = lane.values;
    const bool whole = lane.role == rolePitch || lane.role == roleOctave || lane.role == roleRepeat || lane.role == roleSustain;
    for (int again = 0; again < 8 && lane.values == before; ++again)
        for (int i = 0; i < steps; ++i)
        {
            const auto at = static_cast<size_t>(i);
            const float dice = rng.unit(), size = rng.signedUnit();
            if (whole)
            {   // borrow a value the lane already uses: a melody keeps its notes
                if (dice < part * 0.7f) lane.values[at] = before[static_cast<size_t>(rng.below(steps))];
            }
            else lane.values[at] = std::clamp(before[at] + static_cast<int>(std::lround(size * part * 0.6f * static_cast<float>(lane.high - lane.low))), lane.low, lane.high);
            if (lane.high == lane.low) return lane;
        }
    return lane;
}

// The host only tells us the top number of its time signature.
inline int meterForNumerator(int numerator) noexcept
{
    switch (numerator)
    {
        case 3: return PnordeMeter::m34;
        case 5: return PnordeMeter::m54;
        case 6: return PnordeMeter::m68;
        case 7: return PnordeMeter::m78;
        case 9: return PnordeMeter::m98;
        case 12: return PnordeMeter::m128;
        default: return PnordeMeter::m44;
    }
}

// SURPRISE ME: a random style, near its own feel so it always sounds meant.
inline Options surprise(Options o, std::uint32_t seed)
{
    Rng rng(mix(seed, 4242u));
    o.seed = seed | 1u; o.twist = 0; o.rotate = 0; o.pins = {};
    o.style = rng.below(styleCount());
    o.method = rng.below(4) == 0 ? 1 + rng.below(methodCount - 1) : methodAuto;
    o.timelineIndex = o.method == methodTimeline ? rng.below(11) : -1;
    o.hits = std::clamp(naturalHits(o.style) + rng.below(25) - 10, 12, 70);
    o.syncopation = std::clamp(naturalSyncopation(o.style) + rng.below(31) - 12, 0, 100);
    o.accents = 45 + rng.below(45); o.variation = 20 + rng.below(50); o.fill = rng.below(3) == 0 ? 0 : 25 + rng.below(60);
    o.ghosts = -1; o.repeats = -1; o.noteLength = -1; o.human = 10 + rng.below(25);
    o.pitchShape = rng.below(3) == 0 ? 1 + rng.below(shapeCount - 1) : shapeAuto; o.pitchRange = 30 + rng.below(50);
    o.motion = motionAuto;
    return o;
}

// ---- clocks ------------------------------------------------------------------------
// New lengths and speeds that still make musical sense together.
enum ClockIdea { clocksTogether = 0, clocksLengths, clocksHalfDouble, clocksCross, clocksWild, clockIdeaCount };
struct Clock { int division = 1, timing = 0, length = 16; };
// A length and a speed that sound good against SEQ.
inline Clock clockFor(int idea, int row, const Clock& seq, int lengthNow, std::uint32_t seed) noexcept
{
    Clock c = seq;
    if (row == 0 || idea == clocksTogether) return c;
    Rng rng(mix(seed + 31u, static_cast<std::uint32_t>(row)));
    static constexpr int odd[] { 3, 5, 6, 7, 9, 10, 11, 12, 13, 14, 15, 12, 6, 7 };
    c.length = lengthNow;
    if (idea == clocksLengths) c.length = odd[rng.below(14)];
    else if (idea == clocksHalfDouble) c.division = std::clamp(seq.division + rng.below(4) - 1, 0, 5);
    else if (idea == clocksCross) { c.division = std::clamp(seq.division + rng.below(3), 0, 5); c.timing = seq.timing == 0 ? 1 + rng.below(2) : 0; }
    else if (idea == clocksWild) { c.division = rng.below(8); c.timing = rng.below(3); c.length = 3 + rng.below(30); }
    return c;
}

// ---- the whole job: every ticked lane gets its clock, length and values ------------
enum Speed { speedAuto = 1, speedKeep, speedEighths, speedSixteenths, speedThirtySeconds, speedEighthTriplets, speedSixteenthTriplets, speedDottedEighths };
enum LaneClocks { lanesSmart = 1, lanesLikeSeq, lanesKeep, lanesLengths, lanesHalfDouble, lanesCross, lanesWild };
// Everything the RHYTHM window can ask for.
struct Plan { Options options; int speed = speedAuto, bars = 0, clocks = lanesSmart, swing = 50, amount = 100; };   // bars 0 = keep the length
struct Arrangement { Result rhythm; std::vector<Lane> lanes; Options options; };
// from[0] must be SEQ. Lane::selected says which lanes may change.
inline Arrangement arrange(const Plan& plan, const std::vector<Lane>& from)
{
    Arrangement a;
    a.options = plan.options;
    if (from.empty()) return a;
    auto& o = a.options;
    const auto& seq = from.front();
    o.keepGates = !seq.selected; o.gates = seq.gates;
    Clock clock { seq.division, seq.timing, std::clamp(seq.length, 1, maxSteps) };
    if (seq.selected)
    {
        static constexpr int table[][2] { { 2, 0 }, { 1, 0 }, { 0, 0 }, { 2, 1 }, { 1, 1 }, { 2, 2 } };
        const int perBeat = style(o.style).stepsPerBeat;
        if (plan.speed >= speedEighths && plan.speed <= speedDottedEighths) { clock.division = table[plan.speed - 3][0]; clock.timing = table[plan.speed - 3][1]; }
        // AUTO: a funk rhythm needs 16ths, a shuffle needs triplets. A lane that is
        // already that fine (or finer) keeps its speed.
        else if (plan.speed == speedAuto && perBeat == 3 && (seq.timing != 1 || seq.division > 2)) { clock.division = 2; clock.timing = 1; }
        else if (plan.speed == speedAuto && perBeat == 4 && (seq.timing != 0 || seq.division > 1)) { clock.division = 1; clock.timing = 0; }
        const double stepBeats = stepBeatsOf(clock.division, clock.timing), bar = PnordeMeter::barBeats(o.meter);
        if (plan.bars > 0 || clock.division != seq.division || clock.timing != seq.timing)
        {
            double beats = plan.bars > 0 ? plan.bars * bar : seq.length * seq.stepBeats;
            while (beats / stepBeats > maxSteps + 0.01 && beats > bar * 1.01) beats -= bar;      // the most whole bars that fit
            clock.length = std::clamp(static_cast<int>(std::lround(beats / stepBeats)), 1, maxSteps);
        }
    }
    o.length = clock.length; o.stepBeats = stepBeatsOf(clock.division, clock.timing); o.swing = seq.selected ? plan.swing : seq.swing;
    a.rhythm = generate(o);
    for (size_t i = 0; i < from.size(); ++i)
    {
        Lane out = from[i];
        if (out.selected)
        {
            Clock own { out.division, out.timing, out.length };
            const bool twin = out.length == seq.length && out.division == seq.division && out.timing == seq.timing;
            if (i == 0 || plan.clocks == lanesLikeSeq || (plan.clocks == lanesSmart && twin)) own = clock;
            else if (plan.clocks == lanesSmart && out.role == roleLength && o.hold != 0) own = clock;      // v0.23.1: every note gets the length that is meant for it
            else if (plan.clocks >= lanesLengths) own = clockFor(plan.clocks - lanesLengths + clocksLengths, out.row, clock, twin ? clock.length : out.length, o.seed + 5u);
            out.division = own.division; out.timing = own.timing; out.stepBeats = stepBeatsOf(own.division, own.timing);
            setLength(out, own.length);
            out.swing = plan.swing;
            out = shape(o, a.rhythm, out, plan.amount);
        }
        a.lanes.push_back(std::move(out));
    }
    if (seq.selected && plan.amount < 100)       // show the blend that will really play
        for (int i = 0; i < a.rhythm.length; ++i)
        {
            auto& hit = a.rhythm.steps[static_cast<size_t>(i)];
            const bool on = a.lanes.front().gates[static_cast<size_t>(i)];
            if (on && !hit.on) { hit.level = 0.6f; hit.length = hit.sounds = 0.6f; }
            hit.on = on;
        }
    a.rhythm.hits = 0;
    for (int i = 0; i < a.rhythm.length; ++i) a.rhythm.hits += a.rhythm.steps[static_cast<size_t>(i)].on ? 1 : 0;
    return a;
}

// ---- v0.23.1: notes you moved with the mouse ------------------------------------------
// A list of swaps, in the order they were made. A note that lands on another one changes places with it, so
// none gets lost. Everything that belongs to a NOTE goes along (pitch, loudness, length, octave, slide, roll,
// chance); what moves on its own (controllers, aftertouch) stays where it is.
using Moves = std::vector<std::pair<int, int>>;
constexpr int mostMoves = 256;
inline bool noteLane(int role) noexcept
{ return role == roleGate || role == rolePitch || role == roleVelocity || role == roleLength || role == roleOctave || role == roleSlide || role == roleRepeat; }
// Which step of the generated rhythm stands at `step` now?
inline int sourceOf(const Moves& moves, int length, int step) noexcept
{
    for (size_t k = moves.size(); k-- > 0;)
    {
        const auto [a, b] = moves[k];
        if (a < 0 || b < 0 || a >= length || b >= length) continue;
        if (step == a) step = b; else if (step == b) step = a;
    }
    return step;
}
// A note goes to another step, and takes its values in the other lanes along.
inline void moveNotes(Result& r, std::vector<Lane>& lanes, const Moves& moves)
{
    if (lanes.empty() || !lanes.front().selected) return;
    bool any = false;
    for (int i = 0; i < r.length && !any; ++i) any = sourceOf(moves, r.length, i) != i;
    if (!any) return;
    const auto& seq = lanes.front();
    // 1. A shorter lane is written out as long as SEQ, so that every note has values of its own.
    for (auto& l : lanes)
    {
        if (!l.selected || !noteLane(l.role) || (l.length == r.length && l.division == seq.division && l.timing == seq.timing)) continue;
        if (l.stepBeats < seq.stepBeats - 1.0e-6 || (l.role == roleRepeat && l.stepBeats > seq.stepBeats + 1.0e-6)) continue;      // several values in one note, or one roll over several notes
        const auto was = l;
        for (int i = 0; i < r.length; ++i)
        {
            const auto to = static_cast<size_t>(i), from = static_cast<size_t>(static_cast<int>(std::floor(i * seq.stepBeats / was.stepBeats + 1.0e-6)) % std::max(1, was.length));
            l.copyCell(to, was, from);
        }
        l.length = r.length; l.division = seq.division; l.timing = seq.timing; l.stepBeats = seq.stepBeats;
    }
    // 2. The notes.
    const auto steps = r.steps; const auto before = lanes;
    for (int i = 0; i < r.length; ++i)
    {
        const auto to = static_cast<size_t>(i), from = static_cast<size_t>(sourceOf(moves, r.length, i));
        r.steps[to] = steps[from];
        for (size_t n = 0; n < lanes.size(); ++n)
        {
            auto& l = lanes[n]; const auto& was = before[n];
            if (!l.selected || !noteLane(l.role) || l.length != r.length || l.division != seq.division || l.timing != seq.timing) continue;
            l.copyCell(to, was, from);
        }
    }
    // 3. How syncopated it is now.
    const int bar = std::clamp(r.barSteps, 1, detail::maxBar); double sum = 0.0;
    std::array<int, detail::maxBar> weights {};
    for (int i = 0; i < bar; ++i) weights[static_cast<size_t>(i)] = weightAt(r.meter, i * r.stepBeats);
    for (int b = 0; b < r.bars; ++b)
    {
        detail::Gates g {};
        for (int i = 0; i < bar; ++i) g[static_cast<size_t>(i)] = r.steps[static_cast<size_t>((b * bar + i) % r.length)].on;
        sum += detail::syncopation(g, weights, bar, PnordeMeter::barBeats(r.meter));
    }
    r.syncopation = static_cast<float>(sum / std::max(1, r.bars));
}
}
