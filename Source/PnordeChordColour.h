// ============================================================================
// PnordeChordColour.h - v0.23.0 a colour for every chord of the CHORD lane
// ============================================================================
// WHAT IT DOES
//   Says which colour a chord has. The colour tells how the chord feels in your key, so the same step of the key has the
//   same colour in every key:
//     HUE       how far the root is from the key note: 30 degrees for every half step. The home chord wears the CHORD
//               colour of the theme. Its fifth lands on the opposite side of the wheel (tension), the fourth beside it.
//     DEPTH     major = full, minor = deeper, sus = pale, diminished = greyish, augmented = extra bright
//     STRIPES   the notes on top of the plain chord (7, 9, 11, 13 ...), each in the colour of its own note
//     EDGE      a dissonant chord has a brighter edge
//
// WHO USES IT
//   PluginEditor.cpp: paintChordLane() and paintChordLaneForeground(). The rainbow of the lane's header, too.
//
// HOW IT WORKS
//   Colours are turned in the OKLCH space (lightness, colourfulness, hue), where equal steps look equal. The lightness
//   comes from the theme, so the chords stay as bright as the lanes around them. Björn Ottosson described this space
//   and put it into the public domain.
//
// HOW TO CHANGE IT
//   degreesPerHalfStep = 210 would go round the circle of fifths instead. kindOf() decides what counts as minor, sus ...
//
// BE CAREFUL
//   Only pictures. Nothing here is saved in a song. (The switch "chords in colour" is a setting of the computer.)
// ============================================================================
#pragma once
#include <juce_graphics/juce_graphics.h>
#include <algorithm>
#include <array>
#include <cmath>

namespace PnordeChordColour
{
constexpr int degreesPerHalfStep = 30;
enum Kind { major = 0, minor, suspended, diminished, augmented, kindCount };
constexpr int mostStripes = 5;

struct Look
{
    int step = 0;                                 // half steps from the key note to the root, 0..11
    Kind kind = major;
    int stripes = 0;
    std::array<int, mostStripes> stripe {};       // half steps from the key note, 0..11
    float tension = 0.0f;                         // 0 = calm, 1 = as dissonant as it gets
    bool valid = false;
};

// played: a set of 12 bits, bit 0 = C. root and key: 0..11.
inline Look lookOf(int key, int root, int played) noexcept
{
    Look l;
    if (root < 0 || (played & 0xfff) == 0) return l;
    const auto up = [root](int i) noexcept { return 1 << ((root + i) % 12); };
    const auto has = [&](int i) noexcept { return (played & up(i)) != 0; };
    l.valid = true; l.step = ((root - key) % 12 + 12) % 12;
    int plain = up(0);                            // the notes the plain chord is made of
    if (has(4)) { l.kind = has(8) && !has(7) ? augmented : major; plain |= up(4) | (l.kind == augmented ? up(8) : up(7)); }
    else if (has(3)) { l.kind = has(6) && !has(7) ? diminished : minor; plain |= up(3) | (l.kind == diminished ? up(6) : up(7)); }
    else if (has(5) || has(2)) { l.kind = suspended; plain |= up(7) | (has(5) ? up(5) : up(2)); }
    else plain |= up(7);                          // only root and fifth: a power chord
    for (int i : { 10, 11, 9, 2, 1, 5, 6, 8, 3 })
        if (has(i) && (plain & up(i)) == 0 && l.stripes < mostStripes) l.stripe[static_cast<size_t>(l.stripes++)] = (l.step + i) % 12;
    int rubs = 0;
    for (int n = 0; n < 12; ++n)
        if (played >> n & 1) { if (played >> ((n + 1) % 12) & 1) rubs += 3; if (n < 6 && (played >> (n + 6) & 1)) rubs += 2; }
    l.tension = std::min(1.0f, static_cast<float>(rubs) / 9.0f);
    return l;
}

// The switch: chords in colour, or all in the colour of the lane. A setting of this computer, for every PNORDE in the program.
inline bool& on() noexcept { static bool coloured = true; return coloured; }

// ---- the colour space ------------------------------------------------------------------------------
struct Lch { double light = 0.0, colour = 0.0, hue = 0.0; };         // hue in degrees
inline double toLinear(double c) noexcept { return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4); }
inline double fromLinear(double c) noexcept { return c <= 0.0031308 ? 12.92 * c : 1.055 * std::pow(c, 1.0 / 2.4) - 0.055; }
inline Lch lchOf(juce::Colour c) noexcept
{
    const double r = toLinear(c.getFloatRed()), g = toLinear(c.getFloatGreen()), b = toLinear(c.getFloatBlue());
    const double l = std::cbrt(0.4122214708 * r + 0.5363325363 * g + 0.0514459929 * b), m = std::cbrt(0.2119034982 * r + 0.6806995451 * g + 0.1073969566 * b), s = std::cbrt(0.0883024619 * r + 0.2817188376 * g + 0.6299787005 * b);
    const double a = 1.9779984951 * l - 2.4285922050 * m + 0.4505937099 * s, bb = 0.0259040371 * l + 0.7827717662 * m - 0.8086757660 * s;
    double hue = std::atan2(bb, a) * 180.0 / 3.14159265358979323846; if (hue < 0.0) hue += 360.0;
    return { 0.2104542553 * l + 0.7936177850 * m - 0.0040720468 * s, std::sqrt(a * a + bb * bb), hue };
}
inline std::array<double, 3> linearOf(const Lch& c) noexcept
{
    const double h = c.hue * 3.14159265358979323846 / 180.0, a = c.colour * std::cos(h), b = c.colour * std::sin(h);
    double l = c.light + 0.3963377774 * a + 0.2158037573 * b, m = c.light - 0.1055613458 * a - 0.0638541728 * b, s = c.light - 0.0894841775 * a - 1.2914855480 * b;
    l = l * l * l; m = m * m * m; s = s * s * s;
    return { 4.0767416621 * l - 3.3077115913 * m + 0.2309699292 * s, -1.2684380046 * l + 2.6097574011 * m - 0.3413193965 * s, -0.0041960863 * l - 0.7034186147 * m + 1.7076147010 * s };
}
inline bool shows(const Lch& c) noexcept { for (double v : linearOf(c)) if (v < -0.0005 || v > 1.0005) return false; return true; }
// The strongest colour a screen can show with this lightness and hue.
inline double strongest(double light, double hue) noexcept
{
    double low = 0.0, high = 0.4;
    for (int i = 0; i < 12; ++i) { const double mid = (low + high) * 0.5; if (shows({ light, mid, hue })) low = mid; else high = mid; }
    return low;
}
inline juce::Colour colourOf(Lch c) noexcept
{
    c.light = std::clamp(c.light, 0.0, 1.0); c.colour = std::min(c.colour, strongest(c.light, c.hue));
    const auto v = linearOf(c); const auto part = [](double x) { return static_cast<float>(std::clamp(fromLinear(std::clamp(x, 0.0, 1.0)), 0.0, 1.0)); };
    return juce::Colour::fromFloatRGBA(part(v[0]), part(v[1]), part(v[2]), 1.0f);
}

// All colours for one theme, worked out once.
class Palette
{
public:
    // Works the twelve colours out, but only when the theme has changed.
    void use(juce::Colour homeColour)
    {
        if (ready && homeColour == home) return;
        home = homeColour; ready = true;
        const auto base = lchOf(home);
        for (int step = 0; step < 12; ++step)
        {
            const double hue = std::fmod(base.hue + degreesPerHalfStep * step, 360.0);
            // Every hue is strongest at a lightness of its own (yellow is light, blue is dark): meet it part of the way.
            double light = base.light, best = -1.0;
            for (double l = base.light - 0.17; l <= base.light + 0.05; l += 0.02)
                if (const double worth = strongest(l, hue) - 0.30 * std::abs(l - base.light); worth > best) { best = worth; light = l; }
            const double colour = std::max(0.13, base.colour * 1.12);
            auto& row = table[static_cast<size_t>(step)];
            row[major] = step == 0 ? home : colourOf({ light, colour, hue });
            const auto full = lchOf(row[major]);
            row[minor] = colourOf({ full.light - 0.13, full.colour * 1.0, full.hue });
            row[suspended] = colourOf({ std::min(0.96, full.light + 0.07), full.colour * 0.48, full.hue });
            row[diminished] = colourOf({ full.light - 0.08, full.colour * 0.36, full.hue });
            row[augmented] = colourOf({ full.light + 0.02, 0.4, full.hue });
        }
    }
    juce::Colour of(int step, Kind kind = major) const noexcept { return table[static_cast<size_t>(((step % 12) + 12) % 12)][kind]; }
    juce::Colour of(const Look& l) const noexcept { return of(l.step, l.kind); }
    // The whole wheel from left to right, for the header of the lane. How: changes each colour (contrast, darkness).
    template <typename How> juce::ColourGradient rainbow(float left, float right, How&& how) const
    {
        juce::ColourGradient g(how(of(0)), left, 0.0f, how(of(11)), right, 0.0f, false);
        for (int i = 1; i < 11; ++i) g.addColour(i / 11.0, how(of(i)));
        return g;
    }
    juce::Colour at(float place) const noexcept        // 0 = left, 1 = right
    {
        const float p = juce::jlimit(0.0f, 1.0f, place) * 11.0f; const int i = juce::jmin(10, static_cast<int>(p));
        return of(i).interpolatedWith(of(i + 1), p - static_cast<float>(i));
    }
private:
    juce::Colour home; bool ready = false;
    std::array<std::array<juce::Colour, kindCount>, 12> table {};
};
}
