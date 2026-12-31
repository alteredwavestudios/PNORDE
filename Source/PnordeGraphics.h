// ============================================================================
// PnordeGraphics.h - v1.0.0 GRAPHICS QUALITY: how much PNORDE draws (HIGH ... TOASTER)
// ============================================================================
// WHAT IT DOES
//   HIGH      everything, up to 75 pictures a second
//   NORMAL    everything, up to 45 pictures a second, HPPD a little coarser
//   LOW       no gliding windows, no glow, up to 30 pictures a second, HPPD in its lightest form
//   TOASTER   for very slow computers, and because it is fun: a screen from around 1990. Big pixels (on a fine screen),
//             the 4096 colours of an old home computer, dots instead of smooth shades. Nothing glides, HPPD is not drawn.
//   AUTO      looks at the computer first (processor, memory), and then at how long PNORDE really needs to draw and whether
//             the pictures come in time. So it also suits a computer whose graphics chip is part of the processor.
//             It chooses between HIGH, NORMAL and LOW. TOASTER looks so different that only you can choose it.
// WHO USES IT
//   PluginEditor.cpp      the gear menu, animationsOn(), glowOn(), animationTick(), the colours of a theme (adapted())
//   PnordeMovement.inl    how often it is drawn, and whether windows glide
//   PnordeLayers.h        the big pixels and the dots (oldScreen())
// HOW IT WORKS
//   The choice belongs to this computer, not to a song: it is kept in the preferences ("graphicsQuality"), and every
//   PNORDE of the program shares it.
//   AUTO gets a report twice a second: which part of the time was spent on drawing, and how many of the pictures came in
//   time. Too much or too late for three seconds: one step down. Very little for a long time: one step up again. When that
//   was too much after all, it waits longer the next time. The level it found is where it begins the next time.
// HOW TO CHANGE IT
//   What a level leaves out: ask for level() where it is drawn. When AUTO changes: the numbers in Judge.
// BE CAREFUL
//   HIGH = exactly the PNORDE from before, and every test runs with it. Never reorder Mode: its numbers are saved.
//   Message thread only. Nothing here touches the notes.
// ============================================================================
#pragma once
#include <juce_graphics/juce_graphics.h>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace PnordeGraphics
{
enum Mode { automatic = 0, high, normal, low, toaster, modeCount };
inline const char* name(int mode) noexcept
{
    static constexpr const char* names[] { "AUTO", "HIGH", "NORMAL", "LOW", "TOASTER" };
    return names[mode >= 0 && mode < modeCount ? mode : 0];
}
struct State { int wish = automatic, found = high; bool crt = false; };  // found: what AUTO uses now. crt: PnordeCrt.h, for every mode
inline State& state() noexcept { static State s; return s; }
inline int wish() noexcept { return state().wish; }
inline int level() noexcept { return state().wish == automatic ? state().found : state().wish; }
// Does the processor paint the window (Mac, Linux), or the graphics card (Windows)? PnordeLayers.h finds it out.
inline bool& byProcessor() noexcept
{
   #if JUCE_WINDOWS
    static bool is = false;
   #else
    static bool is = true;
   #endif
    return is;
}
inline bool retro() noexcept { return level() == toaster; }
inline bool crt() noexcept { return state().crt; }

// Where AUTO begins on a computer like this. 0 = not known.
inline int beginOn(int processors, int memoryMB) noexcept
{
    if ((processors > 0 && processors <= 2) || (memoryMB > 0 && memoryMB < 3500)) return low;
    if ((processors > 0 && processors <= 4) || (memoryMB > 0 && memoryMB < 7000)) return normal;
    return high;
}

// AUTO's opinion about one window. report() twice a second; the answer is the level it wants from now on.
//   share   part of the time that was spent on drawing
//   smooth  part of the pictures that really came. A graphics chip that is part of the processor can be too slow even when
//           PNORDE itself has little to do: then the pictures come late, and only that shows it.
class Judge
{
public:
    static constexpr float tooMuch = 0.45f, veryLittle = 0.12f;          // of share
    static constexpr float late = 0.60f, inTime = 0.85f;                 // of smooth
    // Two numbers and the time in ms; the answer is the level that AUTO should use now.
    int report(float share, float smooth, double now) noexcept
    {
        const int before = state().found;
        const bool mayBeOurs = now >= notOursUntil, slow = mayBeOurs && smooth < late;
        average = average < 0.0f ? smooth : average + (smooth - average) * 0.3f;
        if (share > tooMuch || slow) { if (busySince < 0.0) busySince = now; ++busyReports; fineReports = 0; }
        else { busySince = -1.0; busyReports = 0; if (++fineReports >= 6) triedFrom = automatic; }
        if (share > veryLittle || (mayBeOurs && smooth < inTime)) quietSince = -1.0; else if (quietSince < 0.0) quietSince = now;
        if (busySince >= 0.0 && now - busySince >= 3000.0 && busyReports >= 5)
        {
            if (before < low)
            {
                if (raisedAt >= 0.0 && now - raisedAt < 60000.0) patience = juce::jmin(patience * 4.0, 1800000.0);      // the step up was a mistake
                if (share > tooMuch) triedFrom = automatic;
                else if (triedFrom == automatic) { triedFrom = before; smoothThen = average; }
                return go(before + 1);
            }
            if (triedFrom != automatic && average < smoothThen + 0.12f)
            {   // even LOW did not help: something else keeps the window waiting, maybe the program PNORDE runs in. So PNORDE may look good again
                notOursUntil = now + rest; rest = juce::jmin(rest * 3.0, 14400000.0);
                return go(triedFrom);
            }
        }
        if (quietSince >= 0.0 && now - quietSince >= patience && before > floor) { raisedAt = now; return go(before - 1); }
        return before;
    }
    int floor = high;                                                    // never better than this
private:
    int go(int level) noexcept { if (level < state().found) triedFrom = automatic; busySince = quietSince = -1.0; busyReports = fineReports = 0; average = -1.0f; return level; }
    double busySince = -1.0, quietSince = -1.0, raisedAt = -1.0, patience = 20000.0, notOursUntil = -1.0, rest = 600000.0;
    float average = -1.0f, smoothThen = 0.0f;
    int busyReports = 0, fineReports = 0, triedFrom = automatic;         // triedFrom: where it was when the pictures began to come late
};
// How much of its time the window may need for pictures before they come less often. On Windows the graphics card works on
// them, too, and that is not measured. Where the processor paints there is nothing else, so a little more is fine.
inline float tight() noexcept { return byProcessor() ? 0.40f : 0.30f; }
// How often the lanes may be drawn, in every mode: 0 (seldom) ... 2 (as often as it helps). See lanePace().
class Pace
{
public:
    void report(float share, float smooth, double now) noexcept
    {
        if (smooth < Judge::late) restUntil = now + 10000.0;             // it would only be too much again
        if (share > tight() || smooth < Judge::late) at = juce::jmax(0, at - 1);
        else if (share < tight() * 0.5f && smooth > Judge::inTime && now >= restUntil) at = juce::jmin(2, at + 1);      // twice as many still fit
    }
    int at = 1;
private:
    double restUntil = -1.0;
};

// ---- the old screen ---------------------------------------------------------------------------------
// 16 steps of red, green and blue: 4096 colours.
inline juce::Colour oldColour(juce::Colour c) noexcept
{
    const auto step = [](juce::uint8 v) { return static_cast<juce::uint8>(((v + 8) / 17) * 17); };
    return juce::Colour(step(c.getRed()), step(c.getGreen()), step(c.getBlue())).withAlpha(c.getAlpha());
}
inline juce::Colour shown(juce::Colour c) noexcept { return retro() ? oldColour(c) : c; }      // the colour as this mode has it
// A light that fades goes down in five steps. So its glow is only drawn again when it really looks different.
inline float oldLight(float light) noexcept { return std::round(juce::jlimit(0.0f, 1.0f, light) * 5.0f) / 5.0f; }
// Puts one row of four pictures on top of each other, the lowest one first. The four numbers of a point lie side by side
// in one word here, so all of them are mixed with one multiplication.
inline void join(std::uint8_t* to, std::array<const std::uint8_t*, 4> from, int points) noexcept
{
    static constexpr std::uint64_t bytes = 0x00ff00ff00ff00ffULL;
    for (int x = 0; x < points; ++x)
    {
        std::uint32_t p[4]; for (size_t i = 0; i < 4; ++i) std::memcpy(&p[i], from[i] + x * 4, 4);
        if ((p[1] | p[2] | p[3]) != 0)
        {
            std::uint64_t mix = (p[0] | static_cast<std::uint64_t>(p[0]) << 24) & bytes;
            for (size_t i = 1; i < 4; ++i)
                if (p[i] != 0)
                {
                    const std::uint64_t over = (p[i] | static_cast<std::uint64_t>(p[i]) << 24) & bytes;
                    mix = over + (((mix * (256 - (over >> 48))) >> 8) & bytes);      // alpha lies on top. Colours are kept multiplied with it, so nothing gets above 255
                }
            p[0] = static_cast<std::uint32_t>(mix | mix >> 24);
        }
        std::memcpy(to + x * 4, &p[0], 4);
    }
}
// The colours of a drawn picture. A shade between two steps becomes a pattern of dots. x, y: where the picture lies in the
// window, so that the dots of two neighbours fit together. A colour that is a step already stays without dots.
// It works on two points at once: their eight numbers lie side by side in two words, each with room for 16 bits. And
// (v * 241) >> 12 is v / 17, for all numbers that can come up here.
inline void oldScreen(juce::Image::BitmapData& picture, int x, int y) noexcept
{
    static constexpr std::uint64_t dots[16] { 2, 8, 4, 10, 11, 5, 13, 7, 5, 11, 3, 9, 14, 8, 12, 6 };      // 8 = the nearest step, less = rather the lower one
    static constexpr std::uint64_t bytes = 0x00ff00ff00ff00ffULL, stepsOnly = 0x000f000f000f000fULL;
    if (picture.pixelStride != 4) return;
    for (int row = 0; row < picture.height; ++row)
    {
        auto* p = picture.getLinePointer(row);
        const auto dot = [&](int column) { return dots[((row + y) & 3) * 4 + ((column + x) & 3)]; };
        const std::uint64_t pairs[2] { (dot(0) | dot(1) << 32) * 0x00010001ULL, (dot(2) | dot(3) << 32) * 0x00010001ULL };
        const auto change = [](std::uint64_t two, std::uint64_t add) noexcept
        {
            const auto low = ((((two & bytes) + add) * 241) >> 12) & stepsOnly, high = ((((two >> 8 & bytes) + add) * 241) >> 12) & stepsOnly;
            return low * 17 | (high * 17) << 8;
        };
        int column = 0;
        for (; column + 1 < picture.width; column += 2, p += 8) { std::uint64_t two; std::memcpy(&two, p, 8); two = change(two, pairs[(column >> 1) & 1]); std::memcpy(p, &two, 8); }
        if (column < picture.width) { std::uint32_t one; std::memcpy(&one, p, 4); one = static_cast<std::uint32_t>(change(one, pairs[(column >> 1) & 1])); std::memcpy(p, &one, 4); }
    }
}
}
