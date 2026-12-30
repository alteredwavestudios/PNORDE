// ============================================================================
// PnordeHppdModel.h — HPPD v3 model (v0.8.1)
// ============================================================================
// WHAT IT DOES
//   HPPD is PNORDE's music visualiser. This file holds the *rules and numbers*
//   behind it - no drawing happens here. It answers questions like "what does
//   the CAMERA knob mean?", "which shape comes next?" or "where is shot 12?".
//   Because it has no JUCE (no graphics, no plug-in code) it can be tested on
//   its own: tests/test_v0709_hppd.cpp, test_v0800_hppd.cpp, test_v0801_hppd.cpp.
//   The drawing itself lives in PnordeVibes.h; the knobs live in PnordeHppdPanel.h.
//
// Contents:
//   * effect parameters, defaults and names (append-only: old saves load);
//   * the modulation matrix (lane / LFO / clock / NOTE -> parameter) and XY;
//   * four tempo-syncable LFOs (sine, triangle, saw, ramp, square, S&H, noise);
//   * the shape tour: one effect that can morph between its nine shapes
//     (OFF by default since v0.8.1 - each shape stays until you change it);
//   * the cinematic camera: ten camera moves (orbit, dolly, crane, handheld,
//     fly-through, spiral, vertigo, whip pan...) timed to the tempo;
//   * NOTE FEEL: every scale degree has a character (colour, tension, motion);
//   * 20 curated random variations that can cycle with the music;
//   * 4D polytopes (with faces), the Clifford knot and the mosque-hall patterns;
//   * v0.8.1 geometry: the fungal hall's cave arch and living vein pattern,
//     the star fleet's low-poly ships, and the machine core's gears and
//     circuit-board traces;
//   * a compact text format for saving all of it in the plugin state.
// WHO USES IT: PnordeVibes.h, PnordeHppdPanel.h and PluginProcessor.h, which saves the settings.
// Nothing here touches the audio thread.
//
// HOW TO CHANGE IT
//   * a new variation: one line at the end of recipe(), and raise variationCount.
//   * what a knob is called and what its tooltip says: info().
//   * a new shape needs a name in modeName() here and its drawing in PnordeVibes.h.
// ============================================================================
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

namespace PnordeHppd
{
constexpr float pi = 3.14159265358979f;
constexpr float tau = 6.28318530717959f;

inline float smootherstep(float x) noexcept
{
    x = std::clamp(x, 0.0f, 1.0f);
    return x * x * x * (x * (x * 6.0f - 15.0f) + 10.0f);
}
inline long long floorToLong(double v) noexcept { return static_cast<long long>(std::floor(v)); }
inline int wrapIndex(long long i, int n) noexcept
{ return n <= 0 ? 0 : static_cast<int>(((i % n) + n) % n); }
// Deterministic 0..1 hash (same on every machine, used by S&H, noise and shots).
inline float hash01(long long n) noexcept
{
    auto x = static_cast<std::uint64_t>(n) * 0x9E3779B97F4A7C15ull + 0x632BE59BD9B4E019ull;
    x ^= x >> 31; x *= 0xBF58476D1CE4E5B9ull; x ^= x >> 29; x *= 0x94D049BB133111EBull; x ^= x >> 32;
    return static_cast<float>(x & 0xFFFFFF) / 16777215.0f;
}

// ---- Shapes ----------------------------------------------------------------
// A "shape" is one complete scene. The number is what gets saved, so the old
// numbers never change: 0..4 are from v0.7.9, 5 from v0.8.0, 6..8 from v0.8.1.
constexpr int modeCount = 9;
constexpr int shapeMosque = 5;
constexpr int shapeGarden = 6;    // FUNGAL HALL
constexpr int shapeFleet = 7;     // STAR FLEET
constexpr int shapeMachine = 8;   // MACHINE CORE
// "Hall" shapes put the camera inside a corridor that you walk through.
inline bool isHallShape(int shape) noexcept { return shape == shapeMosque || shape == shapeGarden; }
inline const char* modeName(int mode) noexcept
{
    static const char* names[] { "NODAL WEB", "TESSERACT", "HYPERCRYSTAL",
                                 "METATRON", "CLIFFORD KNOT", "MOSQUE HALLS",
                                 "FUNGAL HALL", "STAR FLEET", "MACHINE CORE" };
    return names[std::clamp(mode, 0, modeCount - 1)];
}
// One line about each shape, for the list.
inline const char* modeBlurb(int mode) noexcept
{
    static const char* text[] {
        "lanes become nodes in layered orbits; links flare when lanes fire together",
        "4D hypercube rotating through the W axis",
        "24-cell polytope; every lane owns its own vertices",
        "flower of life / Metatron's cube breathing in 4D",
        "polyrhythm torus knot: lane lengths set the winding",
        "endless tiled iwan corridors, muqarnas vaults and a girih star dome",
        "an endless living hall: fractal mushrooms, ferns and spiral flowers sprout as you walk",
        "low-poly space battle: every lane is a ship, every hit fires a laser",
        "meshing cogs turned by the lanes over a glowing circuit board" };
    return text[std::clamp(mode, 0, modeCount - 1)];
}

// ---- Parameters (append-only) -----------------------------------------------
enum Param : int
{
    speed = 0, feedback, feedbackZoom, feedbackSpin, wriggle, wriggleRate,
    symmetry, prism, sparks, bloom, depth4d, lightRadius,
    hueNodes, hueLinks, hueFeedback, hueSparks, saturation,
    // v0.8.0
    morph, morphRate, twist, lineWeight, weightResponse, solids, noteFeel,
    camera, cameraRate, focus, camPunch,
    // v0.8.1
    camMove, density,
    paramCount
};

struct ParamInfo { const char* name; const char* group; float def; const char* tip; };
// The table of all knobs: name, group, starting value, tip. New ones only at the end.
inline const ParamInfo& info(int p) noexcept
{
    static const ParamInfo table[paramCount] {
        { "SPEED",        "MOTION",  0.35f, "Rotation, travel and drift speed of the geometry." },
        { "FEEDBACK",     "FEEDBACK",0.45f, "Re-draws the last frame under the new one: psychedelic trails." },
        { "FB ZOOM",      "FEEDBACK",0.55f, "Feedback tunnel: <50% pulls inward, >50% blooms outward." },
        { "FB SPIN",      "FEEDBACK",0.55f, "Feedback rotation: <50% left, >50% right." },
        { "WRIGGLE",      "MOTION",  0.25f, "Sine waves burst through the lines on the beat." },
        { "WRIGGLE RATE", "MOTION",  0.50f, "Burst rate, locked to tempo: 2 bars ... 1/16." },
        { "SYMMETRY",     "SPACE",   0.10f, "Kaleidoscope folds (1 - 12)." },
        { "PRISM",        "LIGHT",   0.20f, "Chromatic split: red / cyan ghost strokes." },
        { "SPARKS",       "LIGHT",   0.45f, "Particles thrown from a lane's light when it fires." },
        { "BEAT BLOOM",   "LIGHT",   0.30f, "Soft radial light on each beat (gentle, capped)." },
        { "4D DEPTH",     "SPACE",   0.55f, "Perspective through the 4th dimension." },
        { "LIGHT RADIUS", "LIGHT",   0.50f, "How far each lane's light reaches across the geometry." },
        { "NODE HUE",     "COLOUR",  0.92f, "Colour of nodes / vertices." },
        { "LINK HUE",     "COLOUR",  0.52f, "Colour of edges / links (also shifts the mosque tiles)." },
        { "FEEDBACK HUE", "COLOUR",  0.76f, "Tint of the feedback trails." },
        { "SPARK HUE",    "COLOUR",  0.12f, "Colour of sparks." },
        { "SATURATION",   "COLOUR",  0.75f, "Colour strength. 0 = monochrome light." },
        { "MORPH",        "SHAPE",   0.00f, "Shape tour (off by default): 0 = stay on the chosen shape; turn up to morph through more of the nine shapes over time." },
        { "MORPH RATE",   "SHAPE",   0.40f, "How long each shape holds before it folds into the next, locked to tempo: 16 bars ... 1/2 bar." },
        { "TWIST",        "SHAPE",   0.30f, "Impossible-space bend: a slow vortex through every shape; spirals the mosque halls like an Escher print." },
        { "LINE WEIGHT",  "LINES",   0.40f, "Base thickness of every line." },
        { "LINE RESPONSE","LINES",   0.60f, "How much each line thickens with its own lanes: hits, values, lanes firing together, nearness to the camera." },
        { "SOLIDS",       "LINES",   0.55f, "Low-poly faces: glassy facets on the shapes, glazed tiles in the mosque halls." },
        { "NOTE FEEL",    "MUSIC",   0.70f, "Melody: each note's interval from the key has a feeling (colour, tension, motion). Big leaps make big shifts." },
        { "CAMERA",       "CAMERA",  0.50f, "How much the camera moves: 0 = locked off, 100 = big cinematic moves." },
        { "CAMERA RATE",  "CAMERA",  0.40f, "Shot length, locked to tempo: 8 bars ... 1 beat." },
        { "RACK FOCUS",   "CAMERA",  0.30f, "Depth of field: focus pulls between near and far; soft lines bloom into bokeh." },
        { "CAM PUNCH",    "CAMERA",  0.35f, "Camera push-in on SEQ and CHORD hits and on melodic leaps." },
        { "CAMERA MOVE",  "CAMERA",  0.00f, "Which camera move: AUTO (a new move every shot), DRIFT, ORBIT, DOLLY, CRANE, HANDHELD, FLY THROUGH, SPIRAL, VERTIGO or WHIP PAN." },
        { "DENSITY",      "SHAPE",   0.55f, "How full the scene is: mushrooms and ferns in the fungal hall, ships in the fleet, cogs and traces in the machine." },
    };
    return table[std::clamp(p, 0, paramCount - 1)];
}
inline bool isHue(int p) noexcept { return p >= hueNodes && p <= hueSparks; }
inline bool isColourParam(int p) noexcept { return isHue(p) || p == saturation; }

// ---- Signals ---------------------------------------------------------------
// 0..20 lanes, 21 CHORD, 22..24 clocks, 25..28 LFOs, 29 NOTE (melody feeling).
constexpr int laneSources = 22;
constexpr int sourceBeat = 22, sourceBar = 23, sourceRandom = 24;
constexpr int lfoCount = 4;
constexpr int sourceLfo = 25;
constexpr int sourceNote = sourceLfo + lfoCount;
constexpr int sourceCount = sourceNote + 1;
enum Aspect : int { value = 0, hit, phase, glide, aspectCount };
inline const char* aspectName(int a) noexcept
{
    static const char* n[] { "VALUE", "HIT", "PHASE", "GLIDE" };
    return n[std::clamp(a, 0, aspectCount - 1)];
}

struct Signals
{
    // All 0..1. hit decays after a lane fires; phase ramps through each step.
    std::array<float, sourceCount> value {}, hit {}, phase {}, glide {};
    std::array<bool, sourceCount> active {};
    float get(int source, int aspect) const noexcept
    {
        if (source < 0 || source >= sourceCount) return 0.0f;
        const auto s = static_cast<size_t>(source);
        switch (aspect)
        {
            case Aspect::hit:   return hit[s];
            case Aspect::phase: return phase[s];
            case Aspect::glide: return glide[s];
            default:    return value[s];
        }
    }
};

// row 1 PITCH -120..120 (tenths), row 4 OCTAVE -4..4, rows 2-3 1..100,
// rows >= 5 0..100, optional type 4 (PAN) 0..127, type 6 (CHANNEL) 0..16.
inline float normaliseLaneValue(int row, int optionalType, int raw) noexcept
{
    float lo = 0.0f, hi = 100.0f;
    if (row == 1) { lo = -120.0f; hi = 120.0f; }
    else if (row == 4) { lo = -4.0f; hi = 4.0f; }
    else if (row == 2 || row == 3) { lo = 1.0f; hi = 100.0f; }
    else if (row >= 7 && optionalType == 4) { lo = 0.0f; hi = 127.0f; }
    else if (row >= 7 && optionalType == 6) { lo = 0.0f; hi = 16.0f; }
    return std::clamp((static_cast<float>(raw) - lo) / (hi - lo), 0.0f, 1.0f);
}

// ---- LFOs ------------------------------------------------------------------
enum Wave : int { sine = 0, triangle, saw, ramp, square, sampleHold, noise, waveCount };
inline const char* waveName(int w) noexcept
{
    static const char* n[] { "SINE", "TRIANGLE", "SAW", "RAMP", "SQUARE", "S&H", "NOISE" };
    return n[std::clamp(w, 0, waveCount - 1)];
}
constexpr int lfoSyncSteps = 11;
inline double lfoSyncBeats(float rate) noexcept
{
    static constexpr double beats[lfoSyncSteps] { 32.0, 16.0, 8.0, 4.0, 2.0, 1.0, 2.0 / 3.0, 0.5, 1.0 / 3.0, 0.25, 0.125 };
    return beats[std::clamp(static_cast<int>(std::lround(rate * (lfoSyncSteps - 1))), 0, lfoSyncSteps - 1)];
}
inline const char* lfoSyncName(float rate) noexcept
{
    static const char* n[lfoSyncSteps] { "8 BARS", "4 BARS", "2 BARS", "1 BAR", "1/2", "1/4", "1/4T", "1/8", "1/8T", "1/16", "1/32" };
    return n[std::clamp(static_cast<int>(std::lround(rate * (lfoSyncSteps - 1))), 0, lfoSyncSteps - 1)];
}
inline float lfoFreeHz(float rate) noexcept { return 0.02f * std::pow(500.0f, std::clamp(rate, 0.0f, 1.0f)); }

// cycles = total phase in cycles (continuous). Output 0..1.
inline float lfoValue(int wave, double cycles) noexcept
{
    const double n = std::floor(cycles);
    const float f = static_cast<float>(cycles - n);
    const auto i = static_cast<long long>(n);
    switch (wave)
    {
        case triangle:   return f < 0.5f ? f * 2.0f : 2.0f - f * 2.0f;
        case saw:        return f;
        case ramp:       return 1.0f - f;
        case square:     return f < 0.5f ? 1.0f : 0.0f;
        case sampleHold: return hash01(i * 7919 + 13);
        case noise:
        {
            const float a = hash01(i * 7919 + 13), b = hash01((i + 1) * 7919 + 13);
            const float s = f * f * (3.0f - 2.0f * f);
            return a + (b - a) * s;
        }
        default:         return 0.5f + 0.5f * std::sin(tau * f);
    }
}

struct Lfo
{
    int wave = sine;
    bool sync = true;
    float rate = 0.3f;     // sync: division index / 10; free: 0.02 .. 10 Hz
    float offset = 0.0f;   // phase offset, cycles
    bool operator==(const Lfo& o) const noexcept
    { return wave == o.wave && sync == o.sync && std::abs(rate - o.rate) < 1.0e-4f
          && std::abs(offset - o.offset) < 1.0e-4f; }
};

// ---- Patching --------------------------------------------------------------
constexpr int modSlots = 8;
struct ModSlot
{
    int source = -1;        // -1 = empty
    int aspect = hit;
    int target = feedback;
    float depth = 0.5f;     // -1..1
    bool operator==(const ModSlot& o) const noexcept
    { return source == o.source && aspect == o.aspect && target == o.target
          && std::abs(depth - o.depth) < 1.0e-4f; }
};

enum XYTarget : int { xyOrbit = 0, xyDrift, xyPrism, xyLens, xyCamera, xyTargetCount };
inline const char* xyTargetName(int t) noexcept
{
    static const char* n[] { "ORBIT CENTRE", "FEEDBACK DRIFT", "PRISM ANGLE", "4D TILT", "CAMERA AIM" };
    return n[std::clamp(t, 0, xyTargetCount - 1)];
}
constexpr int xySlots = 2;
struct XYSlot
{
    int xSource = -1, xAspect = value;
    int ySource = -1, yAspect = glide;
    int target = xyOrbit;
    float depth = 0.5f;     // 0..1
    float smooth = 0.6f;    // 0..1 one-pole smoothing (lovely slow orbits)
    bool operator==(const XYSlot& o) const noexcept
    { return xSource == o.xSource && xAspect == o.xAspect && ySource == o.ySource
          && yAspect == o.yAspect && target == o.target
          && std::abs(depth - o.depth) < 1.0e-4f && std::abs(smooth - o.smooth) < 1.0e-4f; }
};

// Random-variation cycling: 0 = off, else bars per variation.
constexpr int cycleChoiceCount = 6;
inline int cycleBarsChoice(int i) noexcept
{
    static constexpr int bars[cycleChoiceCount] { 0, 1, 2, 4, 8, 16 };
    return bars[std::clamp(i, 0, cycleChoiceCount - 1)];
}
constexpr int variationCount = 20;

struct Config
{
    std::array<float, paramCount> base {};
    std::array<ModSlot, modSlots> mods {};
    std::array<XYSlot, xySlots> xy {};
    std::array<Lfo, lfoCount> lfos {};
    bool themeColours = true;   // follow the PNORDE theme instead of the hue sliders
    bool laneLights = true;     // each lane is a coloured light source
    int cycleBars = 0;          // 0 = off; else bars per random variation
    int variation = -1;         // last variation applied (-1 = none / edited)
    // v0.8.1: big melodic leaps may jump to the next shape - but only if the
    // user ticks this. Off by default, so each shape stays put to be enjoyed.
    bool melodyShapes = false;
    // v0.8.2 performance: quality 0 AUTO, 1 HIGH, 2 BALANCED, 3 LIGHT, and how
    // often the shapes are rebuilt (1 = every frame ... 4 = every 4th frame).
    int quality = 0;
    int shapeEvery = 1;

    Config()
    {
        for (int p = 0; p < paramCount; ++p) base[static_cast<size_t>(p)] = info(p).def;
        // Musical starter patch.
        mods[0] = { 0, hit, feedback, 0.35f };            // SEQ hits push feedback
        mods[1] = { 2, value, sparks, 0.40f };            // VELOCITY drives sparks
        mods[2] = { 1, value, hueLinks, 0.20f };          // PITCH tilts link colour
        mods[3] = { 4, hit, wriggle, 0.45f };             // OCTAVE adds wriggle
        mods[4] = { sourceLfo + 1, value, twist, 0.25f }; // LFO 2 breathes the twist
        mods[5] = { sourceNote, hit, prism, 0.35f };      // melody flashes the prism
        xy[0] = { 5, value, 6, value, xyOrbit, 0.45f, 0.65f };   // SLIDE x AFTERTOUCH
        xy[1] = { sourceBeat, phase, sourceBar, phase, xyDrift, 0.25f, 0.5f };
        lfos[0] = { sine, true, 0.3f, 0.0f };             // 1 bar
        lfos[1] = { triangle, true, 0.2f, 0.0f };         // 2 bars
        lfos[2] = { sampleHold, true, 0.5f, 0.0f };       // 1/4
        lfos[3] = { noise, false, 0.42f, 0.0f };          // ~0.27 Hz, free
    }

    bool operator==(const Config& o) const noexcept
    {
        for (int p = 0; p < paramCount; ++p)
            if (std::abs(base[static_cast<size_t>(p)] - o.base[static_cast<size_t>(p)]) > 1.0e-4f)
                return false;
        return mods == o.mods && xy == o.xy && lfos == o.lfos && themeColours == o.themeColours
            && laneLights == o.laneLights && cycleBars == o.cycleBars && variation == o.variation
            && melodyShapes == o.melodyShapes
            && quality == o.quality && shapeEvery == o.shapeEvery;
    }
    bool operator!=(const Config& o) const noexcept { return !(*this == o); }

    // "v3;p=...;m=src:aspect:target:depth|...;x=...;f=theme,lights,melody;l=wave:sync:rate:offset|...;c=bars:variation"
    std::string serialise() const
    {
        std::string s = "v3;p=";
        char buf[96];
        for (int p = 0; p < paramCount; ++p)
        {
            std::snprintf(buf, sizeof buf, "%s%.4f", p ? "," : "", base[static_cast<size_t>(p)]);
            s += buf;
        }
        s += ";m=";
        for (int i = 0; i < modSlots; ++i)
        {
            const auto& m = mods[static_cast<size_t>(i)];
            std::snprintf(buf, sizeof buf, "%s%d:%d:%d:%.4f", i ? "|" : "",
                          m.source, m.aspect, m.target, m.depth);
            s += buf;
        }
        s += ";x=";
        for (int i = 0; i < xySlots; ++i)
        {
            const auto& x = xy[static_cast<size_t>(i)];
            std::snprintf(buf, sizeof buf, "%s%d:%d:%d:%d:%d:%.4f:%.4f", i ? "|" : "",
                          x.xSource, x.xAspect, x.ySource, x.yAspect, x.target, x.depth, x.smooth);
            s += buf;
        }
        s += ";f=";
        s += themeColours ? "1" : "0";
        s += laneLights ? ",1" : ",0";
        s += melodyShapes ? ",1" : ",0";
        s += "," + std::to_string(quality) + "," + std::to_string(shapeEvery);
        s += ";l=";
        for (int i = 0; i < lfoCount; ++i)
        {
            const auto& l = lfos[static_cast<size_t>(i)];
            std::snprintf(buf, sizeof buf, "%s%d:%d:%.4f:%.4f", i ? "|" : "",
                          l.wave, l.sync ? 1 : 0, l.rate, l.offset);
            s += buf;
        }
        std::snprintf(buf, sizeof buf, ";c=%d:%d", cycleBars, variation);
        s += buf;
        return s;
    }

    // Tolerant: v2 and v3; unknown, missing or malformed fields keep defaults.
    static Config parse(const std::string& text)
    {
        Config c;
        if (text.rfind("v2;", 0) != 0 && text.rfind("v3;", 0) != 0) return c;
        auto field = [&text](const char* key) -> std::string
        {
            const std::string k = std::string(";") + key + "=";
            const auto at = text.find(k);
            if (at == std::string::npos) return {};
            const auto from = at + k.size();
            const auto to = text.find(';', from);
            return text.substr(from, to == std::string::npos ? std::string::npos : to - from);
        };
        auto split = [](const std::string& s, char sep)
        {
            std::vector<std::string> out;
            size_t a = 0;
            while (a <= s.size())
            {
                const auto b = s.find(sep, a);
                out.push_back(s.substr(a, b == std::string::npos ? std::string::npos : b - a));
                if (b == std::string::npos) break;
                a = b + 1;
            }
            return out;
        };
        auto f01 = [](const std::string& s, float lo, float hi, float fallback)
        {
            if (s.empty()) return fallback;
            char* end = nullptr;
            const float v = std::strtof(s.c_str(), &end);
            if (end == s.c_str() || !std::isfinite(v)) return fallback;
            return std::clamp(v, lo, hi);
        };
        auto i32 = [](const std::string& s, int lo, int hi, int fallback)
        {
            if (s.empty()) return fallback;
            char* end = nullptr;
            const long v = std::strtol(s.c_str(), &end, 10);
            if (end == s.c_str()) return fallback;
            return static_cast<int>(std::clamp<long>(v, lo, hi));
        };
        const auto p = split(field("p"), ',');
        for (int i = 0; i < paramCount && i < static_cast<int>(p.size()); ++i)
            c.base[static_cast<size_t>(i)] = f01(p[static_cast<size_t>(i)], 0.0f, 1.0f,
                                                 c.base[static_cast<size_t>(i)]);
        const auto m = split(field("m"), '|');
        for (int i = 0; i < modSlots && i < static_cast<int>(m.size()); ++i)
        {
            const auto parts = split(m[static_cast<size_t>(i)], ':');
            if (parts.size() < 4) continue;
            auto& slot = c.mods[static_cast<size_t>(i)];
            slot.source = i32(parts[0], -1, sourceCount - 1, -1);
            slot.aspect = i32(parts[1], 0, aspectCount - 1, hit);
            slot.target = i32(parts[2], 0, paramCount - 1, feedback);
            slot.depth = f01(parts[3], -1.0f, 1.0f, 0.5f);
        }
        const auto x = split(field("x"), '|');
        for (int i = 0; i < xySlots && i < static_cast<int>(x.size()); ++i)
        {
            const auto parts = split(x[static_cast<size_t>(i)], ':');
            if (parts.size() < 7) continue;
            auto& slot = c.xy[static_cast<size_t>(i)];
            slot.xSource = i32(parts[0], -1, sourceCount - 1, -1);
            slot.xAspect = i32(parts[1], 0, aspectCount - 1, value);
            slot.ySource = i32(parts[2], -1, sourceCount - 1, -1);
            slot.yAspect = i32(parts[3], 0, aspectCount - 1, value);
            slot.target = i32(parts[4], 0, xyTargetCount - 1, xyOrbit);
            slot.depth = f01(parts[5], 0.0f, 1.0f, 0.5f);
            slot.smooth = f01(parts[6], 0.0f, 1.0f, 0.6f);
        }
        const auto flags = split(field("f"), ',');
        if (!flags.empty() && !flags[0].empty()) c.themeColours = flags[0] != "0";
        if (flags.size() > 1 && !flags[1].empty()) c.laneLights = flags[1] != "0";
        if (flags.size() > 2 && !flags[2].empty()) c.melodyShapes = flags[2] != "0";
        if (flags.size() > 3 && !flags[3].empty()) c.quality = std::clamp(std::atoi(flags[3].c_str()), 0, 3);
        if (flags.size() > 4 && !flags[4].empty()) c.shapeEvery = std::clamp(std::atoi(flags[4].c_str()), 1, 4);
        const auto l = split(field("l"), '|');
        for (int i = 0; i < lfoCount && i < static_cast<int>(l.size()); ++i)
        {
            const auto parts = split(l[static_cast<size_t>(i)], ':');
            if (parts.size() < 4) continue;
            auto& lfo = c.lfos[static_cast<size_t>(i)];
            lfo.wave = i32(parts[0], 0, waveCount - 1, sine);
            lfo.sync = i32(parts[1], 0, 1, 1) != 0;
            lfo.rate = f01(parts[2], 0.0f, 1.0f, 0.3f);
            lfo.offset = f01(parts[3], 0.0f, 1.0f, 0.0f);
        }
        const auto cyc = split(field("c"), ':');
        if (!cyc.empty())
        {
            const int bars = i32(cyc[0], 0, 16, 0);
            for (int i = 0; i < cycleChoiceCount; ++i)
                if (cycleBarsChoice(i) == bars) c.cycleBars = bars;
            if (cyc.size() > 1) c.variation = i32(cyc[1], -1, variationCount - 1, -1);
        }
        return c;
    }
};

// Base value plus every patched slot, clamped to 0..1. Hue parameters wrap.
inline float modulatedFrom(const Config& c, const std::array<float, paramCount>& base,
                           const Signals& s, int p) noexcept
{
    float v = base[static_cast<size_t>(std::clamp(p, 0, paramCount - 1))];
    for (const auto& m : c.mods)
        if (m.source >= 0 && m.target == p)
            v += m.depth * s.get(m.source, m.aspect);
    if (isHue(p)) return v - std::floor(v);
    return std::clamp(v, 0.0f, 1.0f);
}
inline float modulated(const Config& c, const Signals& s, int p) noexcept
{ return modulatedFrom(c, c.base, s, p); }

inline float modulationAmount(const Config& c, const Signals& s, int p) noexcept
{
    float a = 0.0f;
    for (const auto& m : c.mods)
        if (m.source >= 0 && m.target == p)
            a += std::abs(m.depth * s.get(m.source, m.aspect));
    return std::min(1.0f, a);
}

inline std::pair<float, float> xyRaw(const XYSlot& x, const Signals& s) noexcept
{
    const float xv = x.xSource >= 0 ? s.get(x.xSource, x.xAspect) * 2.0f - 1.0f : 0.0f;
    const float yv = x.ySource >= 0 ? s.get(x.ySource, x.yAspect) * 2.0f - 1.0f : 0.0f;
    return { xv * x.depth, yv * x.depth };
}

// ---- Tempo ----------------------------------------------------------------
inline double wriggleBeats(float rate) noexcept
{
    static constexpr double lengths[] { 8.0, 4.0, 2.0, 1.0, 0.5, 0.25 };
    return lengths[std::clamp(static_cast<int>(std::lround(rate * 5.0f)), 0, 5)];
}
inline const char* wriggleRateName(float rate) noexcept
{
    static const char* n[] { "2 BARS", "1 BAR", "1/2", "1/4", "1/8", "1/16" };
    return n[std::clamp(static_cast<int>(std::lround(rate * 5.0f)), 0, 5)];
}
inline float wriggleBurst(double ppq, float rate) noexcept
{
    const double len = wriggleBeats(rate);
    const double f = ppq / len - std::floor(ppq / len);
    return static_cast<float>(std::exp(-5.0 * f));
}
inline int symmetryFolds(float s) noexcept
{ return std::clamp(1 + static_cast<int>(std::lround(s * 11.0f)), 1, 12); }

// ---- Shape tour (one effect, six shapes) -----------------------------------
inline double morphBeats(float rate) noexcept
{
    static constexpr double beats[] { 64.0, 32.0, 16.0, 8.0, 4.0, 2.0 };
    return beats[std::clamp(static_cast<int>(std::lround(rate * 5.0f)), 0, 5)];
}
inline const char* morphRateName(float rate) noexcept
{
    static const char* n[] { "16 BARS", "8 BARS", "4 BARS", "2 BARS", "1 BAR", "1/2 BAR" };
    return n[std::clamp(static_cast<int>(std::lround(rate * 5.0f)), 0, 5)];
}
// MORPH 0 -> 1 shape (hold); MORPH 1 -> all nine shapes.
inline int tourLength(float morphAmount) noexcept
{ return std::clamp(1 + static_cast<int>(std::lround(morphAmount * static_cast<float>(modeCount - 1))), 1, modeCount); }

struct MorphState { int a = 0, b = 0; float t = 0.0f; };
// Holds each shape for the first 45% of its slot, then folds into the next.
inline MorphState morphAt(double beats, int home, float morphAmount, float rate, int tourOffset = 0) noexcept
{
    home = std::clamp(home, 0, modeCount - 1);
    const int n = tourLength(morphAmount);
    // Holding still. tourOffset only moves if the user allowed melodic leaps
    // to change shape; then each leap steps to the next of all nine shapes.
    if (n <= 1) { const int s = wrapIndex(home + tourOffset, modeCount); return { s, s, 0.0f }; }
    const double pos = beats / morphBeats(rate);
    const long long i = floorToLong(pos) + tourOffset;
    const float f = static_cast<float>(pos - std::floor(pos));
    const int k = wrapIndex(i, n);
    MorphState m;
    m.a = (home + k) % modeCount;
    m.b = (home + (k + 1) % n) % modeCount;
    constexpr float hold = 0.45f;
    m.t = f < hold ? 0.0f : smootherstep((f - hold) / (1.0f - hold));
    return m;
}

// ---- Cinematic camera ------------------------------------------------------
inline double cameraBeats(float rate) noexcept
{
    static constexpr double beats[] { 32.0, 16.0, 8.0, 4.0, 2.0, 1.0 };
    return beats[std::clamp(static_cast<int>(std::lround(rate * 5.0f)), 0, 5)];
}
inline const char* cameraRateName(float rate) noexcept
{
    static const char* n[] { "8 BARS", "4 BARS", "2 BARS", "1 BAR", "1/2 BAR", "1 BEAT" };
    return n[std::clamp(static_cast<int>(std::lround(rate * 5.0f)), 0, 5)];
}
// A Shot is where the camera is at one moment. Every field is small and
// bounded; the renderer scales them (see cameraFor() in PnordeVibes.h).
struct Shot
{
    float yaw = 0, pitch = 0, roll = 0;   // -1..1 turn left/right, tilt, lean
    float dolly = 0;                      // -1 (push in) .. 1 (pull back)
    float crane = 0;                      // -1..1 vertical move
    float focus = 0.5f;                   // 0 near .. 1 far
    float orbit = 0;                      // angle around the subject, -pi..pi
    float zoom = 1;                       // lens: <1 wide, >1 long (vertigo)
    float surge = 0;                      // 0..1 extra forward speed (fly-through)
};
// Shot n: a framing chosen from a deterministic hash, so the same bar always
// gets the same move (repeatable across playbacks).
inline Shot shot(long long n) noexcept
{
    auto h = [n](int k) { return hash01(n * 97 + k * 131 + 7); };
    Shot s;
    s.yaw = h(1) * 2.0f - 1.0f;
    s.pitch = h(2) * 2.0f - 1.0f;
    s.roll = (h(3) * 2.0f - 1.0f) * (h(6) > 0.6f ? 1.0f : 0.35f);
    s.dolly = h(4) * 2.0f - 1.0f;
    s.crane = h(5) * 2.0f - 1.0f;
    s.focus = h(7);
    return s;
}

// The ten camera moves (the CAMERA MOVE knob).
enum CameraMove : int
{
    moveAuto = 0,   // a different move every shot, blended into each other
    moveDrift,      // glide between random framings (the v0.8.0 camera)
    moveOrbit,      // circle around the subject
    moveDolly,      // push in, pull back
    moveCrane,      // rise up and look down, sink and look up
    moveHandheld,   // gentle human shake
    moveFly,        // fly forwards, banking through turns
    moveSpiral,     // corkscrew: orbit + roll + push
    moveVertigo,    // dolly zoom: the subject stays put, the space stretches
    moveWhip,       // hold a framing, then whip-pan to the next
    cameraMoveCount
};
inline int cameraMoveIndex(float knob) noexcept
{ return std::clamp(static_cast<int>(std::lround(knob * (cameraMoveCount - 1))), 0, cameraMoveCount - 1); }
inline const char* cameraMoveName(int move) noexcept
{
    static const char* n[cameraMoveCount] { "AUTO", "DRIFT", "ORBIT", "DOLLY", "CRANE", "HANDHELD",
                                            "FLY THROUGH", "SPIRAL", "VERTIGO", "WHIP PAN" };
    return n[std::clamp(move, 0, cameraMoveCount - 1)];
}
inline float wrapAngle(float a) noexcept
{
    a = std::fmod(a + pi, tau);
    if (a < 0.0f) a += tau;
    return a - pi;
}
// Smooth wobble, -1..1, continuous in x (handheld shake, fly-through banking).
inline float wobble(double x, int salt) noexcept
{
    const double n = std::floor(x);
    const float f = static_cast<float>(x - n);
    const auto i = static_cast<long long>(n);
    const float a = hash01(i * 7919 + salt * 104729) * 2.0f - 1.0f;
    const float b = hash01((i + 1) * 7919 + salt * 104729) * 2.0f - 1.0f;
    return a + (b - a) * (f * f * (3.0f - 2.0f * f));
}

// One camera move at song position 'pos' (measured in shots). Every move is a
// continuous function of pos, so the picture never jumps.
inline Shot moveShot(int move, double pos) noexcept
{
    const long long i = floorToLong(pos);
    const float f = static_cast<float>(pos - std::floor(pos));
    const double turns = pos - 4096.0 * std::floor(pos / 4096.0);   // keeps sin() precise
    const float p = static_cast<float>(turns);
    Shot s;
    switch (move)
    {
        case moveOrbit:
            s.orbit = wrapAngle(tau * 0.25f * p);          // a quarter turn per shot
            s.pitch = 0.35f * std::sin(p * 0.7f);
            s.dolly = 0.15f * std::sin(p * 0.5f);
            break;
        case moveDolly:
            s.dolly = 0.85f * std::cos(p * pi);            // in on one shot, out on the next
            s.focus = 0.5f + 0.4f * std::cos(p * pi);
            s.pitch = 0.15f * std::sin(p * 0.3f);
            break;
        case moveCrane:
        {
            const float c = std::sin(p * pi * 0.5f);
            s.crane = 0.9f * c;
            s.pitch = -0.55f * c;                           // rise and look down
            s.yaw = 0.3f * std::sin(p * 0.25f);
            break;
        }
        case moveHandheld:
            s.yaw = 0.10f * wobble(pos * 4.0, 1);
            s.pitch = 0.08f * wobble(pos * 4.3, 2);
            s.roll = 0.10f * wobble(pos * 3.1, 3);
            s.dolly = 0.15f * wobble(pos * 1.3, 4);
            s.crane = 0.08f * wobble(pos * 3.7, 5);
            s.focus = 0.5f + 0.2f * wobble(pos, 6);
            break;
        case moveFly:
            s.surge = 0.8f;
            s.dolly = -0.55f;
            s.roll = 0.45f * wobble(pos * 0.7, 7);           // banking through turns
            s.yaw = 0.25f * wobble(pos * 0.7 + 0.3, 8);
            s.crane = 0.2f * wobble(pos * 0.9, 9);
            break;
        case moveSpiral:
            s.orbit = wrapAngle(tau * 0.5f * p);
            s.roll = 0.6f * std::sin(p * pi);
            s.dolly = 0.6f * std::sin(p * pi * 0.5f);
            s.pitch = 0.3f * std::cos(p * pi * 0.5f);
            break;
        case moveVertigo:
        {
            const float d = std::sin(p * pi);
            s.dolly = 0.9f * d;
            s.zoom = 1.0f + 0.315f * d;                     // matches the dolly: subject holds size
            break;
        }
        case moveWhip:
        {
            const Shot a = shot(i), b = shot(i + 1);
            const float w = f < 0.8f ? 0.0f : smootherstep((f - 0.8f) / 0.2f);
            s.yaw = a.yaw + (b.yaw - a.yaw) * w;
            s.pitch = 0.5f * (a.pitch + (b.pitch - a.pitch) * w);
            s.roll = 0.3f * (a.roll + (b.roll - a.roll) * w);
            s.orbit = wrapAngle((static_cast<float>(i - 4096 * floorToLong(static_cast<double>(i) / 4096.0)) + w) * pi * 0.5f);
            s.focus = 0.5f;
            break;
        }
        default:   // DRIFT: eased from framing i to framing i+1
        {
            const float t = smootherstep(f);
            const Shot a = shot(i), b = shot(i + 1);
            auto mix = [t](float x, float y) { return x + (y - x) * t; };
            s.yaw = mix(a.yaw, b.yaw); s.pitch = mix(a.pitch, b.pitch); s.roll = mix(a.roll, b.roll);
            s.dolly = mix(a.dolly, b.dolly); s.crane = mix(a.crane, b.crane); s.focus = mix(a.focus, b.focus);
            break;
        }
    }
    return s;
}
inline Shot mixShots(const Shot& a, const Shot& b, float t) noexcept
{
    auto mix = [t](float x, float y) { return x + (y - x) * t; };
    Shot s;
    s.yaw = mix(a.yaw, b.yaw); s.pitch = mix(a.pitch, b.pitch); s.roll = mix(a.roll, b.roll);
    s.dolly = mix(a.dolly, b.dolly); s.crane = mix(a.crane, b.crane); s.focus = mix(a.focus, b.focus);
    s.orbit = wrapAngle(a.orbit + wrapAngle(b.orbit - a.orbit) * t);   // the short way round
    s.zoom = mix(a.zoom, b.zoom); s.surge = std::clamp(mix(a.surge, b.surge), 0.0f, 1.0f);
    return s;
}
// AUTO picks a move per shot (never AUTO itself) from the same hash as the
// framings, so a song always gets the same edit.
inline int autoMoveFor(long long shotIndex) noexcept
{ return 1 + std::clamp(static_cast<int>(hash01(shotIndex * 61 + 3) * (cameraMoveCount - 1)), 0, cameraMoveCount - 2); }

// Where the camera is at 'beats' (song position). rate = CAMERA RATE knob.
inline Shot cameraAt(double beats, float rate, int move = moveDrift) noexcept
{
    const double pos = beats / cameraBeats(rate);
    if (move != moveAuto) return moveShot(move, pos);
    const long long i = floorToLong(pos);
    const float f = static_cast<float>(pos - std::floor(pos));
    const Shot here = moveShot(autoMoveFor(i), pos);
    if (f < 0.7f) return here;
    // Last 30% of each shot: blend into the next shot's move.
    return mixShots(here, moveShot(autoMoveFor(i + 1), pos), smootherstep((f - 0.7f) / 0.3f));
}

// ---- NOTE FEEL ---------------------------------------------------------------
struct NoteFeel { const char* name; float hue, tension, lift, spin; };
inline const NoteFeel& noteFeelFor(int degree) noexcept
{
    // Interval above the key: hue, tension 0..1, lift (-1 sink .. 1 rise), spin.
    static const NoteFeel table[12] {
        { "HOME",       0.12f, 0.00f,  0.0f,  0.0f },
        { "DREAD",      0.95f, 0.95f, -0.6f,  1.0f },
        { "YEARNING",   0.46f, 0.35f,  0.4f,  0.3f },
        { "MELANCHOLY", 0.62f, 0.45f, -0.5f, -0.4f },
        { "JOY",        0.10f, 0.15f,  0.7f,  0.2f },
        { "SUSPENSE",   0.30f, 0.40f,  0.3f, -0.2f },
        { "UNCANNY",    0.82f, 1.00f,  0.0f,  1.0f },
        { "POWER",      0.53f, 0.10f,  0.5f,  0.0f },
        { "LONGING",    0.97f, 0.60f, -0.3f, -0.5f },
        { "TENDER",     0.04f, 0.25f,  0.2f,  0.1f },
        { "COOL",       0.68f, 0.55f, -0.2f, -0.3f },
        { "SHIMMER",    0.76f, 0.70f,  0.6f,  0.6f },
    };
    return table[std::clamp(degree, 0, 11)];
}
inline int pitchClass(double semitones) noexcept
{ return wrapIndex(static_cast<long long>(std::lround(semitones)), 12); }
// 0 for a repeated note .. 1 for an octave leap or more.
inline float leapSize(double fromSemitones, double toSemitones) noexcept
{ return std::clamp(static_cast<float>(std::abs(toSemitones - fromSemitones) / 12.0), 0.0f, 1.0f); }

// ---- Random variations --------------------------------------------------------
// A recipe fixes the character of one variation (its shape and key knobs);
// everything else is filled in by a seeded random generator, so variation 7
// is always the same patch on every computer.
// MORPH is 0 in all but ETERNAL RETURN: each variation shows its shape.
struct Recipe { const char* name; int shape; float speed, feedback, morph, twist, camera, symmetry, solids, prism; };
// The ready-made variations.
inline const Recipe& recipe(int i) noexcept
{
    static const Recipe r[variationCount] {
        { "TEMPLE DAWN",     5, 0.25f, 0.35f, 0.00f, 0.20f, 0.45f, 0.00f, 0.75f, 0.10f },
        { "NEON SUFI",       0, 0.55f, 0.55f, 0.00f, 0.45f, 0.55f, 0.27f, 0.35f, 0.25f },
        { "HYPERCUBE RAVE",  1, 0.80f, 0.70f, 0.00f, 0.25f, 0.75f, 0.18f, 0.45f, 0.45f },
        { "LAPIS DREAM",     5, 0.20f, 0.50f, 0.00f, 0.35f, 0.35f, 0.00f, 0.85f, 0.05f },
        { "KNOT THEORY",     4, 0.40f, 0.45f, 0.00f, 0.15f, 0.50f, 0.09f, 0.00f, 0.20f },
        { "METATRON BLOOM",  3, 0.35f, 0.60f, 0.00f, 0.30f, 0.45f, 0.55f, 0.40f, 0.30f },
        { "CRYSTAL CAVE",    2, 0.30f, 0.40f, 0.00f, 0.20f, 0.60f, 0.09f, 0.65f, 0.35f },
        { "ESCHER STAIRS",   5, 0.45f, 0.40f, 0.00f, 0.90f, 0.60f, 0.00f, 0.70f, 0.15f },
        { "ACID GARDEN",     6, 0.55f, 0.70f, 0.00f, 0.60f, 0.50f, 0.00f, 0.60f, 0.50f },
        { "SPORE CATHEDRAL", 6, 0.25f, 0.45f, 0.00f, 0.30f, 0.40f, 0.00f, 0.80f, 0.15f },
        { "CIRCUIT SHRINE",  8, 0.40f, 0.40f, 0.00f, 0.20f, 0.60f, 0.00f, 0.70f, 0.20f },
        { "NEBULA SKIRMISH", 7, 0.50f, 0.55f, 0.00f, 0.15f, 0.65f, 0.00f, 0.55f, 0.35f },
        { "GIRIH STORM",     5, 0.70f, 0.60f, 0.00f, 0.55f, 0.70f, 0.36f, 0.55f, 0.35f },
        { "CLOCKWORK HEART", 8, 0.55f, 0.50f, 0.00f, 0.35f, 0.55f, 0.18f, 0.75f, 0.25f },
        { "MYCELIUM DREAM",  6, 0.35f, 0.75f, 0.00f, 0.50f, 0.55f, 0.00f, 0.65f, 0.40f },
        { "SOLAR ROSETTE",   3, 0.50f, 0.50f, 0.00f, 0.35f, 0.50f, 0.73f, 0.50f, 0.20f },
        { "GLASS LABYRINTH", 5, 0.35f, 0.30f, 0.00f, 0.75f, 0.55f, 0.00f, 0.90f, 0.45f },
        { "LAST ARMADA",     7, 0.65f, 0.60f, 0.00f, 0.20f, 0.80f, 0.00f, 0.65f, 0.30f },
        { "FRACTAL MIRAGE",  2, 0.45f, 0.70f, 0.00f, 0.60f, 0.60f, 0.45f, 0.50f, 0.55f },
        { "ETERNAL RETURN",  0, 0.25f, 0.60f, 1.00f, 0.40f, 0.50f, 0.18f, 0.45f, 0.25f },
    };
    return r[std::clamp(i, 0, variationCount - 1)];
}
inline const char* variationName(int i) noexcept { return recipe(i).name; }
inline int variationShape(int i) noexcept { return recipe(i).shape; }

struct Rng
{
    std::uint32_t s;
    explicit Rng(std::uint32_t seed) : s(seed * 2654435761u + 0x9E3779B9u) {}
    float next() noexcept { s = s * 1664525u + 1013904223u; return static_cast<float>(s >> 8) / 16777215.0f; }
    float range(float lo, float hi) noexcept { return lo + (hi - lo) * next(); }
    int pick(int n) noexcept { return std::clamp(static_cast<int>(next() * static_cast<float>(n)), 0, n - 1); }
};

// A curated random patch. Keeps the user's colour flags and cycle setting.
inline Config makeVariation(int index, const Config& keep)
{
    index = std::clamp(index, 0, variationCount - 1);
    const auto& r = recipe(index);
    Rng rng(static_cast<std::uint32_t>(index + 1) * 7919u);
    Config c;
    for (int p = 0; p < paramCount; ++p)
    {
        const float def = info(p).def;
        c.base[static_cast<size_t>(p)] = isHue(p) ? rng.next()
            : std::clamp(def + rng.range(-0.22f, 0.22f), 0.0f, 1.0f);
    }
    auto& b = c.base;
    b[speed] = r.speed; b[feedback] = r.feedback; b[morph] = r.morph; b[twist] = r.twist;
    b[camera] = r.camera; b[symmetry] = r.symmetry; b[solids] = r.solids; b[prism] = r.prism;
    b[saturation] = rng.range(0.55f, 0.95f);
    b[noteFeel] = rng.range(0.55f, 0.95f);
    b[camMove] = static_cast<float>(rng.pick(cameraMoveCount)) / static_cast<float>(cameraMoveCount - 1);
    b[density] = rng.range(0.4f, 0.85f);
    b[bloom] = std::min(b[bloom], 0.45f);   // photosensitivity: blooms stay gentle
    static constexpr int sourcePool[] { 0, 0, 1, 2, 3, 4, 5, 6, 21, sourceBeat, sourceBar,
                                        sourceLfo, sourceLfo + 1, sourceLfo + 2, sourceLfo + 3, sourceNote };
    static constexpr int targetPool[] { feedback, sparks, wriggle, prism, bloom, hueLinks, hueNodes,
                                        twist, camera, focus, lineWeight, feedbackZoom, feedbackSpin,
                                        depth4d, solids, camPunch, hueFeedback };
    const int used = 4 + rng.pick(4);
    for (int i = 0; i < modSlots; ++i)
    {
        auto& m = c.mods[static_cast<size_t>(i)];
        if (i >= used) { m = {}; continue; }
        m.source = sourcePool[rng.pick(static_cast<int>(std::size(sourcePool)))];
        m.target = targetPool[rng.pick(static_cast<int>(std::size(targetPool)))];
        const bool lane = m.source < laneSources;
        m.aspect = m.source == sourceNote ? (rng.next() < 0.7f ? hit : value)
                 : lane ? (rng.next() < 0.55f ? hit : value) : value;
        const float way = rng.next() < 0.18f ? -1.0f : 1.0f;      // a line of its own: two throws in one line may fall in another order on a Mac
        m.depth = rng.range(0.15f, 0.5f) * way;
    }
    c.xy[0] = { rng.pick(7), value, rng.pick(7), rng.next() < 0.5f ? value : glide,
                xyOrbit, rng.range(0.25f, 0.6f), rng.range(0.4f, 0.85f) };
    static constexpr int xyTargets[] { xyDrift, xyPrism, xyLens, xyCamera };
    c.xy[1] = { sourceLfo + rng.pick(4), value, rng.next() < 0.5f ? sourceBar : sourceLfo + rng.pick(4), value,
                xyTargets[rng.pick(4)], rng.range(0.2f, 0.55f), rng.range(0.3f, 0.8f) };
    for (auto& l : c.lfos)
    {
        l.wave = rng.pick(waveCount);
        l.sync = rng.next() < 0.8f;
        l.rate = l.sync ? static_cast<float>(2 + rng.pick(6)) / 10.0f : rng.range(0.2f, 0.55f);
        l.offset = rng.next() < 0.5f ? 0.0f : 0.25f * static_cast<float>(rng.pick(4));
    }
    c.themeColours = keep.themeColours;
    c.laneLights = keep.laneLights;
    c.cycleBars = keep.cycleBars;
    c.melodyShapes = keep.melodyShapes;
    c.quality = keep.quality;          // performance settings are never randomised
    c.shapeEvery = keep.shapeEvery;
    c.variation = index;
    return c;
}
// Absolute song position -> variation, so a cycle is repeatable bar for bar.
inline int variationAt(double ppq, int bars) noexcept
{
    if (bars <= 0) return -1;
    return wrapIndex(floorToLong(ppq / (4.0 * bars)), variationCount);
}

// ---- 4D geometry ----------------------------------------------------------
struct V4 { float x = 0, y = 0, z = 0, w = 0; };
struct V3 { float x = 0, y = 0, z = 0; };
inline float length(const V4& v) noexcept
{ return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z + v.w * v.w); }
inline float& axis(V4& v, int a) noexcept
{ return a == 0 ? v.x : a == 1 ? v.y : a == 2 ? v.z : v.w; }

inline V4 rotate(V4 v, int a, int b, float angle) noexcept
{
    const float c = std::cos(angle), s = std::sin(angle);
    const float pa = axis(v, a), pb = axis(v, b);
    axis(v, a) = pa * c - pb * s;
    axis(v, b) = pa * s + pb * c;
    return v;
}

struct P2 { float x = 0, y = 0, scale = 1, w = 0; };
// Two perspective divisions (kept for v0.7.9 compatibility and tests).
inline P2 project(const V4& v, float depth) noexcept
{
    const float d4 = 1.6f + 2.4f * (1.0f - depth);
    const float k4 = d4 / std::max(0.2f, d4 - v.w);
    const float x3 = v.x * k4, y3 = v.y * k4, z3 = v.z * k4;
    const float d3 = 3.2f;
    const float k3 = d3 / std::max(0.2f, d3 - z3);
    return { x3 * k3, y3 * k3, k4 * k3, v.w };
}
// 4D -> 3D only (the cinematic camera does 3D -> 2D).
inline V3 project4to3(const V4& v, float depth) noexcept
{
    const float d4 = 1.6f + 2.4f * (1.0f - depth);
    const float k4 = d4 / std::max(0.2f, d4 - v.w);
    return { v.x * k4, v.y * k4, v.z * k4 };
}

struct Polytope
{
    std::vector<V4> vertices;
    std::vector<std::pair<int, int>> edges;
    std::vector<std::array<int, 4>> faces;   // -1 in slot 3 = triangle
};

// Draws a line between all corners that are nearest to each other: these are the edges of the shape.
inline void connectNearest(Polytope& p)
{
    float best = 1.0e9f;
    for (size_t i = 0; i < p.vertices.size(); ++i)
        for (size_t j = i + 1; j < p.vertices.size(); ++j)
        {
            const auto& a = p.vertices[i];
            const auto& b = p.vertices[j];
            const V4 d { a.x - b.x, a.y - b.y, a.z - b.z, a.w - b.w };
            const float l = length(d);
            if (l > 1.0e-4f) best = std::min(best, l);
        }
    for (size_t i = 0; i < p.vertices.size(); ++i)
        for (size_t j = i + 1; j < p.vertices.size(); ++j)
        {
            const auto& a = p.vertices[i];
            const auto& b = p.vertices[j];
            const V4 d { a.x - b.x, a.y - b.y, a.z - b.z, a.w - b.w };
            if (std::abs(length(d) - best) < 1.0e-3f)
                p.edges.emplace_back(static_cast<int>(i), static_cast<int>(j));
        }
}

// Tesseract: 16 vertices, 32 edges, 24 square faces.
inline Polytope tesseract()
{
    Polytope p;
    for (int i = 0; i < 16; ++i)
        p.vertices.push_back({ (i & 1) ? 0.5f : -0.5f, (i & 2) ? 0.5f : -0.5f,
                               (i & 4) ? 0.5f : -0.5f, (i & 8) ? 0.5f : -0.5f });
    connectNearest(p);
    for (int a = 0; a < 4; ++a)
        for (int b = a + 1; b < 4; ++b)
        {
            int fixedAxes[2], k = 0;
            for (int c = 0; c < 4; ++c) if (c != a && c != b) fixedAxes[k++] = c;
            for (int bits = 0; bits < 4; ++bits)
            {
                const int base = ((bits & 1) << fixedAxes[0]) | (((bits >> 1) & 1) << fixedAxes[1]);
                p.faces.push_back({ base, base | (1 << a), base | (1 << a) | (1 << b), base | (1 << b) });
            }
        }
    return p;
}

// 24-cell: 24 vertices, 96 edges, 96 triangular faces.
inline Polytope cell24()
{
    Polytope p;
    for (int a = 0; a < 4; ++a)
        for (int b = a + 1; b < 4; ++b)
            for (int s = 0; s < 4; ++s)
            {
                V4 v;
                axis(v, a) = (s & 1) ? 0.5f : -0.5f;
                axis(v, b) = (s & 2) ? 0.5f : -0.5f;
                p.vertices.push_back(v);
            }
    connectNearest(p);
    const int n = static_cast<int>(p.vertices.size());
    std::vector<std::vector<bool>> adj(static_cast<size_t>(n), std::vector<bool>(static_cast<size_t>(n), false));
    for (auto e : p.edges)
        adj[static_cast<size_t>(e.first)][static_cast<size_t>(e.second)] =
        adj[static_cast<size_t>(e.second)][static_cast<size_t>(e.first)] = true;
    for (int i = 0; i < n; ++i)
        for (int j = i + 1; j < n; ++j)
            if (adj[static_cast<size_t>(i)][static_cast<size_t>(j)])
                for (int k = j + 1; k < n; ++k)
                    if (adj[static_cast<size_t>(i)][static_cast<size_t>(k)] && adj[static_cast<size_t>(j)][static_cast<size_t>(k)])
                        p.faces.push_back({ i, j, k, -1 });
    return p;
}

inline V4 cliffordKnot(int p, int q, float t) noexcept
{
    const float r = 0.70710678f;
    return { r * std::cos(p * t), r * std::sin(p * t), r * std::cos(q * t), r * std::sin(q * t) };
}
inline int gcd(int a, int b) noexcept { while (b) { const int t = a % b; a = b; b = t; } return std::abs(a); }
inline std::pair<int, int> knotWinding(int lenA, int lenB) noexcept
{
    int a = std::clamp(lenA, 1, 32), b = std::clamp(lenB, 1, 32);
    const int g = gcd(a, b);
    if (g > 0) { a /= g; b /= g; }
    while (a > 9 || b > 9) { a = (a + 1) / 2; b = (b + 1) / 2; }
    if (a == b) b = a + 1;
    if (a < 2) a = 2;
    if (b < 2) b = 3;
    while (gcd(a, b) != 1) ++b;
    return { a, b };
}

// ---- Mosque halls ----------------------------------------------------------
// Cross-section of a pointed-arch (iwan) corridor, x right, y down, floor at +1.
constexpr int archPoints = 12;
inline const std::array<std::pair<float, float>, archPoints>& archProfile() noexcept
{
    static const std::array<std::pair<float, float>, archPoints> p {{
        { -1.00f,  1.00f }, { -1.00f,  0.05f }, { -0.95f, -0.40f }, { -0.78f, -0.78f },
        { -0.48f, -1.08f }, {  0.00f, -1.32f }, {  0.48f, -1.08f }, {  0.78f, -0.78f },
        {  0.95f, -0.40f }, {  1.00f,  0.05f }, {  1.00f,  1.00f }, {  0.00f,  1.00f } }};
    return p;
}
enum Surface : int { wallSurface = 0, vaultSurface, floorSurface };
// Edge j runs from profile point j to j+1.
inline int archSurface(int edge) noexcept
{
    edge = wrapIndex(edge, archPoints);
    if (edge == 0 || edge == 9) return wallSurface;
    if (edge >= 10) return floorSurface;
    return vaultSurface;
}
struct Seg { float u0, v0, u1, v1; };
// Unit-square line patterns mapped onto each tile (u across, v along the hall).
// Girih / khatam: an 8-point star whose tips run to the tile edges, so
// neighbouring tiles join into one continuous interlace.
inline const std::vector<Seg>& girihPattern()
{
    static const std::vector<Seg> segs = []
    {
        std::vector<Seg> s;
        const float c = 0.5f, r = 0.34f, ri = 0.17f;
        std::array<std::pair<float, float>, 8> tip {}, valley {};
        for (int k = 0; k < 8; ++k)
        {
            const float a = static_cast<float>(k) * pi / 4.0f;
            tip[static_cast<size_t>(k)] = { c + r * std::cos(a), c + r * std::sin(a) };
            const float b = a + pi / 8.0f;
            valley[static_cast<size_t>(k)] = { c + ri * std::cos(b), c + ri * std::sin(b) };
        }
        for (int k = 0; k < 8; ++k)
        {
            const auto& t = tip[static_cast<size_t>(k)];
            const auto& v0 = valley[static_cast<size_t>(k)];
            const auto& v1 = valley[static_cast<size_t>((k + 7) % 8)];
            s.push_back({ t.first, t.second, v0.first, v0.second });
            s.push_back({ t.first, t.second, v1.first, v1.second });
            // tips run out to edge midpoints (even) and corners (odd)
            const float a = static_cast<float>(k) * pi / 4.0f;
            const float ex = std::clamp(c + 0.5f * std::cos(a) * ((k & 1) ? 1.4142f : 1.0f), 0.0f, 1.0f);
            const float ey = std::clamp(c + 0.5f * std::sin(a) * ((k & 1) ? 1.4142f : 1.0f), 0.0f, 1.0f);
            s.push_back({ t.first, t.second, ex, ey });
        }
        return s;
    }();
    return segs;
}
// Muqarnas: two offset rows of pointed niche cells (the honeycomb vault).
inline const std::vector<Seg>& muqarnasPattern()
{
    static const std::vector<Seg> segs = []
    {
        std::vector<Seg> s;
        auto cell = [&s](float u0, float u1, float vBase, float vApex)
        {
            const float um = 0.5f * (u0 + u1);
            float pu = u0, pv = vBase;
            for (int i = 1; i <= 3; ++i)   // left flank
            {
                const float t = static_cast<float>(i) / 3.0f;
                const float u = u0 + (um - u0) * std::sin(t * pi * 0.5f);
                const float v = vBase + (vApex - vBase) * t * t;
                s.push_back({ pu, pv, u, v }); pu = u; pv = v;
            }
            for (int i = 1; i <= 3; ++i)   // right flank
            {
                const float t = static_cast<float>(i) / 3.0f;
                const float u = um + (u1 - um) * (1.0f - std::cos(t * pi * 0.5f));
                const float v = vApex + (vBase - vApex) * t * t;
                s.push_back({ pu, pv, u, v }); pu = u; pv = v;
            }
            s.push_back({ u0, vBase, u1, vBase });
        };
        for (int i = 0; i < 3; ++i) cell(static_cast<float>(i) / 3.0f, static_cast<float>(i + 1) / 3.0f, 1.0f, 0.5f);
        for (int i = 0; i < 2; ++i) cell(1.0f / 6.0f + static_cast<float>(i) / 3.0f, 1.0f / 6.0f + static_cast<float>(i + 1) / 3.0f, 0.5f, 0.02f);
        return s;
    }();
    return segs;
}
// Floor: a diamond lattice with a small inner square.
inline const std::vector<Seg>& floorPattern()
{
    static const std::vector<Seg> segs {
        { 0.0f, 0.5f, 0.5f, 0.0f }, { 0.5f, 0.0f, 1.0f, 0.5f }, { 1.0f, 0.5f, 0.5f, 1.0f }, { 0.5f, 1.0f, 0.0f, 0.5f },
        { 0.35f, 0.35f, 0.65f, 0.35f }, { 0.65f, 0.35f, 0.65f, 0.65f }, { 0.65f, 0.65f, 0.35f, 0.65f }, { 0.35f, 0.65f, 0.35f, 0.35f } };
    return segs;
}
// ---- Fungal hall (v0.8.1) --------------------------------------------------
// A softer, rounder corridor than the mosque: a cave-like arch, same point
// order (walls 0 and 9, floor 10-11, vault in between) so the same tiling
// code can dress it.
inline const std::array<std::pair<float, float>, archPoints>& caveProfile() noexcept
{
    static const std::array<std::pair<float, float>, archPoints> p {{
        { -1.10f,  1.00f }, { -1.18f,  0.30f }, { -1.12f, -0.30f }, { -0.92f, -0.78f },
        { -0.55f, -1.10f }, {  0.00f, -1.22f }, {  0.55f, -1.10f }, {  0.92f, -0.78f },
        {  1.12f, -0.30f }, {  1.18f,  0.30f }, {  1.10f,  1.00f }, {  0.00f,  1.05f } }};
    return p;
}
// Living veins on the hall's tiles: a six-armed spiral that slowly winds and
// unwinds ('phase' = time), inside a hexagonal cell. Rebuilt every frame by the
// renderer, so the walls look like they are growing. All points stay inside
// the unit square.
inline void veinPattern(float phase, std::vector<Seg>& out)
{
    out.clear();
    const float c = 0.5f;
    const float twist = 1.6f * std::sin(phase * 0.9f);
    for (int arm = 0; arm < 6; ++arm)
    {
        const float a0 = static_cast<float>(arm) * tau / 6.0f + phase * 0.35f;
        float pu = c, pv = c;
        for (int k = 1; k <= 4; ++k)
        {
            const float r = 0.11f * static_cast<float>(k);
            const float a = a0 + twist * r * 2.2f;
            const float u = c + r * std::cos(a), v = c + r * std::sin(a);
            out.push_back({ pu, pv, u, v });
            pu = u; pv = v;
        }
    }
    for (int k = 0; k < 6; ++k)   // the cell wall
    {
        const float a = static_cast<float>(k) * tau / 6.0f;
        const float b = static_cast<float>(k + 1) * tau / 6.0f;
        out.push_back({ c + 0.48f * std::cos(a), c + 0.48f * std::sin(a), c + 0.48f * std::cos(b), c + 0.48f * std::sin(b) });
    }
}

// ---- Low-poly meshes (v0.8.1) -----------------------------------------------
// A tiny 3D model: corner points, the lines between them, and flat faces
// (-1 in slot 3 = a triangle). Ships point their nose along +z.
struct Mesh
{
    std::vector<V3> v;
    std::vector<std::pair<int, int>> e;
    std::vector<std::array<int, 4>> f;
};
enum ShipKind : int { shipFighter = 0, shipInterceptor, shipCruiser, shipCapital, shipKindCount };
// One of the ships, as corners and faces.
inline Mesh shipMesh(int kind)
{
    Mesh m;
    const auto tri = [&m](int a, int b, int c) { m.f.push_back({ a, b, c, -1 }); };
    const auto quad = [&m](int a, int b, int c, int d) { m.f.push_back({ a, b, c, d }); };
    const auto edgesFromFaces = [&m]
    {
        for (const auto& f : m.f)
        {
            const int n = f[3] >= 0 ? 4 : 3;
            for (int k = 0; k < n; ++k)
            {
                int a = f[static_cast<size_t>(k)], b = f[static_cast<size_t>((k + 1) % n)];
                if (a > b) std::swap(a, b);
                if (std::find(m.e.begin(), m.e.end(), std::make_pair(a, b)) == m.e.end()) m.e.emplace_back(a, b);
            }
        }
    };
    switch (kind)
    {
        case shipInterceptor:   // twin-boom dart
            m.v = { { 0, 0, 1.0f }, { -0.55f, 0, -0.6f }, { 0.55f, 0, -0.6f }, { 0, 0.18f, -0.4f },
                    { 0, -0.12f, -0.5f }, { -0.3f, 0.05f, -0.9f }, { 0.3f, 0.05f, -0.9f } };
            tri(0, 1, 3); tri(0, 3, 2); tri(0, 4, 1); tri(0, 2, 4); tri(1, 5, 3); tri(2, 3, 6);
            break;
        case shipCruiser:       // long hexagonal hull with a bridge
        {
            for (int ring = 0; ring < 3; ++ring)
            {
                const float z = ring == 0 ? 1.0f : ring == 1 ? 0.1f : -1.0f;
                const float r = ring == 0 ? 0.18f : ring == 1 ? 0.42f : 0.32f;
                for (int k = 0; k < 6; ++k)
                {
                    const float a = static_cast<float>(k) * tau / 6.0f;
                    m.v.push_back({ std::cos(a) * r * 1.3f, std::sin(a) * r * 0.7f, z });
                }
            }
            for (int ring = 0; ring < 2; ++ring)
                for (int k = 0; k < 6; ++k)
                    quad(ring * 6 + k, ring * 6 + (k + 1) % 6, (ring + 1) * 6 + (k + 1) % 6, (ring + 1) * 6 + k);
            m.v.push_back({ 0, 0.55f, -0.3f });   // bridge tower
            tri(7, 8, 18); tri(8, 14, 18);
            break;
        }
        case shipCapital:       // a huge wedge dreadnought
            m.v = { { 0, 0, 1.0f }, { -0.7f, 0, -1.0f }, { 0.7f, 0, -1.0f }, { 0, 0.32f, -0.8f },
                    { 0, -0.2f, -0.9f }, { -0.25f, 0.42f, -0.6f }, { 0.25f, 0.42f, -0.6f }, { 0, 0.6f, -0.75f } };
            tri(0, 1, 3); tri(0, 3, 2); tri(0, 4, 1); tri(0, 2, 4); tri(1, 2, 3); tri(1, 4, 2);
            tri(5, 6, 7); tri(3, 5, 7); tri(3, 7, 6);
            break;
        default:                // fighter: arrowhead with a tail fin
            m.v = { { 0, 0, 1.0f }, { -0.7f, 0, -0.7f }, { 0.7f, 0, -0.7f }, { 0, 0.22f, -0.5f },
                    { 0, -0.1f, -0.6f }, { 0, 0.5f, -0.85f } };
            tri(0, 1, 3); tri(0, 3, 2); tri(0, 4, 1); tri(0, 2, 4); tri(1, 4, 3); tri(2, 3, 4); tri(3, 5, 4);
            break;
    }
    edgesFromFaces();
    return m;
}

// ---- Machine core (v0.8.1) -------------------------------------------------
// A gear's outline: for each tooth, two points on the rim and two on the
// root circle (a trapezoid tooth). Radius 1 = outer tip.
inline void gearOutline(int teeth, float rootRadius, std::vector<std::pair<float, float>>& out)
{
    out.clear();
    teeth = std::clamp(teeth, 4, 48);
    const float step = tau / static_cast<float>(teeth);
    for (int t = 0; t < teeth; ++t)
    {
        const float a = static_cast<float>(t) * step;
        const float pts[4][2] { { a, rootRadius }, { a + step * 0.18f, 1.0f },
                                { a + step * 0.50f, 1.0f }, { a + step * 0.68f, rootRadius } };
        for (const auto& pt : pts) out.emplace_back(std::cos(pt[0]) * pt[1], std::sin(pt[0]) * pt[1]);
    }
}
// Two gears mesh when their centre distance is the sum of their pitch radii.
// Speed ratio: a gear with half the teeth turns twice as fast, the other way.
inline float meshRatio(int drivingTeeth, int drivenTeeth) noexcept
{ return -static_cast<float>(std::max(1, drivingTeeth)) / static_cast<float>(std::max(1, drivenTeeth)); }

// Circuit-board traces: short routes made of straight runs and 45-degree
// jogs, like a real PCB. Coordinates on a -1..1 board; deterministic.
inline std::vector<std::vector<std::pair<float, float>>> circuitTraces(int count, std::uint32_t seed)
{
    std::vector<std::vector<std::pair<float, float>>> traces;
    Rng rng(seed);
    count = std::clamp(count, 1, 96);
    const auto snap = [](float v) { return std::round(v * 10.0f) / 10.0f; };
    for (int i = 0; i < count; ++i)
    {
        std::vector<std::pair<float, float>> t;
        float x = snap(rng.range(-0.9f, 0.9f)), y = snap(rng.range(-0.9f, 0.9f));
        t.emplace_back(x, y);
        const int legs = 2 + rng.pick(3);
        int dir = rng.pick(4);
        for (int l = 0; l < legs; ++l)
        {
            const float run = 0.1f * static_cast<float>(1 + rng.pick(5));
            const float dx = dir == 0 ? 1.0f : dir == 2 ? -1.0f : 0.0f;
            const float dy = dir == 1 ? 1.0f : dir == 3 ? -1.0f : 0.0f;
            x = std::clamp(x + dx * run, -0.95f, 0.95f);
            y = std::clamp(y + dy * run, -0.95f, 0.95f);
            t.emplace_back(x, y);
            if (l + 1 < legs)
            {   // 45-degree jog, then turn
                const int turn = rng.next() < 0.5f ? 1 : 3;
                const int nd = (dir + turn) % 4;
                const float jx = (dx + (nd == 0 ? 1.0f : nd == 2 ? -1.0f : 0.0f)) * 0.05f;
                const float jy = (dy + (nd == 1 ? 1.0f : nd == 3 ? -1.0f : 0.0f)) * 0.05f;
                x = std::clamp(x + jx, -0.95f, 0.95f);
                y = std::clamp(y + jy, -0.95f, 0.95f);
                t.emplace_back(x, y);
                dir = nd;
            }
        }
        traces.push_back(std::move(t));
    }
    return traces;
}

} // namespace PnordeHppd
