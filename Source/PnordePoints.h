// ============================================================================
// PnordePoints.h - v1.0.0 rows of points, worked on by the processor
// ============================================================================
// WHAT IT DOES
//   The few things PNORDE does with a row of points of a picture: lay one row over another, a colour through a mask, a plain
//   see-through colour, mix two rows, stretch a small row.
// WHO USES IT
//   PnordeOnePass.h (the page put together in one go) and PnordeQuickPainter.h (cells and frames), on a Mac and on Linux.
// HOW IT WORKS
//   A point is one number: alpha, red, green, blue, 8 bits each, and the colours are already multiplied with the alpha.
//   Two of the four lie far enough apart to be multiplied together, so two multiplications do a whole point.
// BE CAREFUL
//   Inside a loop there is no `if`, on purpose: only then the compiler works on several points at once.
//   No colour may ever get bigger than 255, or it spills into its neighbour. That is why the last step always rounds down.
// ============================================================================
#pragma once
#include <cstdint>

namespace PnordePoints
{
using Point = std::uint32_t;
constexpr Point two = 0x00ff00ffu, others = 0xff00ff00u;                 // two of the four numbers in a point, and the other two
constexpr Point half = 0x00800080u;                                      // added before a division: rounds to the nearest number, not down

// p over q: how the lower point looks through the upper one.
inline Point over(Point p, Point q) noexcept
{
    const Point left = 256u - (p >> 24);                                 // how much of the lower one can still be seen
    return p + ((((q & two) * left) >> 8) & two) + ((((q >> 8) & two) * left) & others);
}
// A point that is only `share` of 256 as strong.
inline Point weaker(Point p, Point share) noexcept { return (((p & two) * share + half) >> 8 & two) + ((((p >> 8) & two) * share + half) & others); }
// Between two points. share: how much of the second one, of 256.
inline Point between(Point a, Point b, Point share) noexcept
{
    const Point rest = 256u - share;
    return (((a & two) * rest + (b & two) * share + half) >> 8 & two) + ((((a >> 8) & two) * rest + ((b >> 8) & two) * share + half) & others);
}

// ---- rows ----
// Lays a row over another one. The second kind makes it see-through first.
inline void lay(Point* to, const Point* from, int points) noexcept { for (int x = 0; x < points; ++x) to[x] = over(from[x], to[x]); }
inline void lay(Point* to, const Point* from, Point share, int points) noexcept { for (int x = 0; x < points; ++x) to[x] = over(weaker(from[x], share), to[x]); }
// One colour, and how strong it is at each point (0 ... 255).
inline void shine(Point* to, const std::uint8_t* strength, Point colour, int points) noexcept { for (int x = 0; x < points; ++x) to[x] = over(weaker(colour, strength[x] + (static_cast<Point>(strength[x]) >> 7)), to[x]); }
// One colour everywhere.
inline void flat(Point* to, Point colour, int points) noexcept
{
    if ((colour >> 24) == 255u) for (int x = 0; x < points; ++x) to[x] = colour;
    else for (int x = 0; x < points; ++x) to[x] = over(colour, to[x]);
}
// A row between two rows.
inline void mix(Point* to, const Point* a, const Point* b, Point share, int points) noexcept { for (int x = 0; x < points; ++x) to[x] = between(a[x], b[x], share); }
// Stretches a small row. spots: where each point lies in it, between `first` and the one after that.
struct Spot { int first; Point share; };
inline void stretch(Point* to, const Point* from, const Spot* spots, int points) noexcept { for (int x = 0; x < points; ++x) to[x] = between(from[spots[x].first], from[spots[x].first + 1], spots[x].share); }
}
