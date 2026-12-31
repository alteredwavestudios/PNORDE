// ============================================================================
// PnordeCrt.h - v1.0.0 the screen of an old television (gear menu: CRT SCREEN)
// ============================================================================
// WHAT IT DOES
//   Lays over the whole window what a picture tube did to every picture:
//     lines    every second or third row of the screen is darker
//     dots     each point of the screen leans a little towards red, green or blue
//     edges    round corners, and a little darker towards them
//     glow     bright things light up the dark next to them
// WHO USES IT
//   PnordeLayers.h      draws it above everything, and says where something is new
//   PluginEditor.cpp    the gear menu; animationTick() lets the glow follow
// HOW IT WORKS
//   Lines, dots and edges never change, so they are one picture ("glass") that is made once for each window size.
//   The glow needs to know what is bright. So there is a very small copy of the page (an eighth as wide and high). What is
//   brighter there than its surroundings is kept and made soft, and lies over the page eight times bigger. It is
//   see-through and only falls on what is dark: on a bright button it would wash out the dark writing.
//   10 to 20 times a second is enough for it, and only where something is new.
//   On a graphics card (Windows) the card stretches the glow and lays the glass on it. It also makes the small copy, and
//   that is read one step later, when it is certainly finished: reading at once would make everything wait.
//   Where the processor paints (Linux, Mac), stretching costs too much. There glow and glass are mixed to one picture in
//   tiles, and only the part where the glow has changed is mixed again. Both ways look the same.
// HOW TO CHANGE IT
//   lineDark, dotStrength, edgeWidth, glowStrength. Look at a light and a dark theme afterwards, on a normal and on a fine
//   screen: small text must stay easy to read.
// BE CAREFUL
//   An own design with simple means. Shader filters like CRT-Royale do much more, with much more work for the computer.
//   Message thread only.
// ============================================================================
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <functional>
#include <vector>

class PnordeCrt
{
public:
    static constexpr float lineDark = 0.25f;                             // how dark the dark rows are
    static constexpr float dotStrength = 0.10f;                          // how much a point leans to its colour
    static constexpr float edgeWidth = 10.0f, corner = 20.0f;            // in points of the window
    static constexpr float glowStrength = 1.15f, glowMost = 0.55f;
    static constexpr int coarse = 8;                                      // one point of the small copy is 8 x 8 points of the page
    static constexpr int layerCount = 4, tile = 256;
    using Data = juce::Image::BitmapData;

    // Who paints: the graphics card, or the processor?
    struct Painter { bool processor = false, readable = false; const juce::ImageType& type; };      // readable: the processor can read the layers at once

    void clear() { for (auto& c : copies) c = {}; for (auto* p : { &page, &glow, &glass }) *p = {}; mixed.clear(); shown.clear(); asked = false; fresh = true; }

    void paint(juce::Graphics& g, juce::Rectangle<int> bounds, float sharp, const Painter& by)
    {
        const auto size = (bounds.toFloat() * sharp).getSmallestIntegerContainer();
        if (size.isEmpty()) return;
        if (glass.isNull() || glass.getBounds() != size || std::abs(glassSharp - sharp) > 0.001f || glassMixed != by.processor)
        {
            glassSharp = sharp; glassMixed = by.processor; mixed.clear();
            glass = makeGlass(size.getWidth(), size.getHeight(), sharp, by.processor ? static_cast<const juce::ImageType&>(juce::SoftwareImageType()) : by.type);
        }
        const juce::Graphics::ScopedSaveState state(g);
        g.setOpacity(1.0f);
        const auto back = juce::AffineTransform::scale(1.0f / sharp);
        if (!by.processor)
        {
            g.setImageResamplingQuality(juce::Graphics::mediumResamplingQuality);
            if (glow.isValid()) g.drawImageTransformed(glow, juce::AffineTransform::scale(static_cast<float>(coarse)), false);
            g.setImageResamplingQuality(juce::Graphics::lowResamplingQuality);      // point for point
            g.drawImageTransformed(glass, back, false);
            return;
        }
        g.setImageResamplingQuality(juce::Graphics::lowResamplingQuality);
        const int across = parts(size.getWidth(), tile), down = parts(size.getHeight(), tile);
        const bool all = mixed.size() != static_cast<size_t>(across * down);
        if (all) mixed.assign(static_cast<size_t>(across * down), {});
        for (int i = 0; i < across * down; ++i)
        {
            const auto place = juce::Rectangle<int>((i % across) * tile, (i / across) * tile, tile, tile).getIntersection(size);
            auto& picture = mixed[static_cast<size_t>(i)];
            if (picture.isNull())
            {
                picture = juce::Image(juce::Image::ARGB, place.getWidth(), place.getHeight(), false, by.type); picture.setBackupEnabled(false);
                mix(picture, place, place);
            }
            if (g.clipRegionIntersects((place.toFloat() / sharp).getSmallestIntegerContainer()))
                g.drawImageTransformed(picture, juce::AffineTransform::translation(static_cast<float>(place.getX()), static_cast<float>(place.getY())).followedBy(back), false);
        }
    }

    // ---- the glass -----------------------------------------------------------------------------------
    // How many rows of the screen one line takes. On a fine screen as many as one big point of TOASTER.
    static int rowsPerLine(float sharp) noexcept { return sharp >= 1.75f ? juce::roundToInt(sharp) : 3; }
    // Lines, dots and edges as one see-through picture, w x h points of the screen.
    static juce::Image makeGlass(int w, int h, float sharp, const juce::ImageType& type)
    {
        juce::Image image(juce::Image::ARGB, w, h, false, type); image.setBackupEnabled(false);
        Data data(image, Data::writeOnly);
        const int line = rowsPerLine(sharp);
        const auto point = [](float rows, float darker, int which)
        {
            const float through = (1.0f - rows) * (1.0f - darker), tint = through * dotStrength * 0.38f;      // through: how much of the picture is left
            const auto colour = static_cast<std::uint8_t>(juce::roundToInt(255.0f * tint));
            return juce::PixelARGB(static_cast<std::uint8_t>(juce::roundToInt(255.0f * juce::jlimit(tint, 1.0f, 1.0f - through * (1.0f - dotStrength)))),
                                   which == 0 ? colour : std::uint8_t(0), which == 1 ? colour : std::uint8_t(0), which == 2 ? colour : std::uint8_t(0));      // colours are kept multiplied with the alpha
        };
        std::vector<float> fade(static_cast<size_t>(reach * 4 + 1)); for (size_t i = 0; i < fade.size(); ++i) fade[i] = edge(static_cast<float>(i) * 0.25f);
        std::vector<juce::PixelARGB> middle(static_cast<size_t>(w));
        for (int y = 0; y < h; ++y)
        {
            const int part = y % line;
            const float rows = part == line - 1 ? lineDark : line > 2 && part == 0 ? lineDark * 0.35f : 0.0f;      // the ray is brightest in the middle of its line
            const float dy = (static_cast<float>(juce::jmin(y, h - 1 - y)) + 0.5f) / sharp;
            auto* to = reinterpret_cast<juce::PixelARGB*>(data.getLinePointer(y));
            const juce::PixelARGB plain[3] { point(rows, 0.0f, 0), point(rows, 0.0f, 1), point(rows, 0.0f, 2) };
            for (int x = 0; x < w; ++x)
            {
                const float dx = (static_cast<float>(juce::jmin(x, w - 1 - x)) + 0.5f) / sharp;
                if (dx >= reach && dy >= reach) { to[x] = plain[x % 3]; continue; }
                const float in = dx < corner && dy < corner ? corner - std::hypot(corner - dx, corner - dy) : juce::jmin(dx, dy);
                to[x] = point(rows, in < 0.0f ? edge(in) : fade[static_cast<size_t>(in * 4.0f + 0.5f)], x % 3);
            }
        }
        return image;
    }

    // ---- the glow ------------------------------------------------------------------------------------
    // One layer has been drawn over in these pieces of the window.
    void changed(int layer, const juce::RectangleList<int>& pieces)
    {
        auto& c = copies[static_cast<size_t>(layer)];
        if (!c.everything) for (const auto& p : pieces) c.old.add(juce::Rectangle<int>::leftTopRightBottom(p.getX() / coarse - 1, p.getY() / coarse - 1, parts(p.getRight(), coarse) + 1, parts(p.getBottom(), coarse) + 1));
        if (c.old.getNumRectangles() > 24) { const auto one = c.old.getBounds(); c.old.clear(); c.old.add(one); }
        fresh = true;
    }
    void everywhere() noexcept { fresh = moving = true; }                 // HPPD: each picture is new everywhere
    // Call it often. Now and then it works out the glow, and then it returns where that looks different now.
    // picture(i): layer i. between(g, i): what lies on layer i (HPPD).
    std::vector<juce::Rectangle<int>> follow(double now, double every, juce::Rectangle<int> bounds, const Painter& by,
                                             const std::function<const juce::Image&(int)>& picture, const std::function<void(juce::Graphics&, int)>& between)
    {
        if (asked) { asked = false; return light(bounds, by); }
        if (!fresh || now - last < every) return {};
        last = now; fresh = false;
        const juce::Rectangle<int> size(parts(bounds.getWidth(), coarse), parts(bounds.getHeight(), coarse));
        if (size.getWidth() < 4 || size.getHeight() < 4) return {};
        const juce::SoftwareImageType plain; const auto& type = by.readable ? static_cast<const juce::ImageType&>(plain) : by.type;
        if (page.isNull() || page.getBounds() != size || pageReadable != by.readable)
        {
            pageReadable = by.readable;
            page = juce::Image(juce::Image::ARGB, size.getWidth(), size.getHeight(), true, type);
            for (auto& c : copies) c = { by.readable ? juce::Image(juce::Image::ARGB, size.getWidth(), size.getHeight(), true, type) : juce::Image(), {}, true };
        }
        juce::Rectangle<int> where;                                       // on the card: what is new in any layer. One big piece is faster there than some small ones
        for (int i = 0; i < layerCount; ++i)
        {
            auto& c = copies[static_cast<size_t>(i)];
            if (c.everything) { c.old.clear(); c.old.add(size); }
            c.old.clipTo(size);
            if (by.readable) shrink(picture(i), c, bounds); else where = where.getUnion(c.old.getBounds());
            c.old.clear(); c.everything = false;
        }
        if (by.readable || moving) where = size;
        moving = false;
        {
            juce::Graphics g(page);
            g.reduceClipRegion(where);
            for (int i = 0; i < layerCount; ++i)
            {
                const juce::Graphics::ScopedSaveState state(g);
                g.setOpacity(1.0f);
                if (by.readable) g.drawImageAt(copies[static_cast<size_t>(i)].picture, 0, 0);
                else
                {
                    const auto& p = picture(i);
                    g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);      // all points count, not only every eighth
                    g.drawImageTransformed(p, juce::AffineTransform::scale(static_cast<float>(bounds.getWidth()) / static_cast<float>(p.getWidth() * coarse), static_cast<float>(bounds.getHeight()) / static_cast<float>(p.getHeight() * coarse)), false);
                }
                g.addTransform(juce::AffineTransform::scale(1.0f / static_cast<float>(coarse)));
                between(g, i);
            }
        }
        if (!by.readable) { asked = true; return {}; }                    // read it the next time
        return light(bounds, by);
    }
    const juce::Image& glowPicture() const noexcept { return glow; }      // tests

private:
    static constexpr float reach = 160.0f;                                 // the edges do not reach further in than this
    struct Copy { juce::Image picture; juce::RectangleList<int> old; bool everything = true; };      // old: in points of the small picture

    static int parts(int length, int each) noexcept { return (length + each - 1) / each; }
    // How much darker it is so far away from the edge (0 = nothing). Less than 0: outside of a round corner, there is no picture.
    static float edge(float in) noexcept
    {
        if (in < 0.0f) return juce::jmin(1.0f, 0.55f - in * 0.45f);
        return in >= reach ? 0.0f : 0.42f * std::exp(-in / edgeWidth) + 0.09f * std::exp(-in / (edgeWidth * 5.0f));
    }
    // The small copy of a layer, where it is old: the average of 4 x 4 points out of each square.
    static void shrink(const juce::Image& picture, Copy& to, juce::Rectangle<int> bounds)
    {
        if (to.old.isEmpty()) return;
        const Data from(picture, Data::readOnly); Data target(to.picture, Data::readWrite);
        const float sx = static_cast<float>(from.width) / static_cast<float>(bounds.getWidth()), sy = static_cast<float>(from.height) / static_cast<float>(bounds.getHeight());
        const bool see = from.pixelFormat == juce::Image::ARGB;
        for (const auto& piece : to.old)
            for (int y = piece.getY(); y < piece.getBottom(); ++y) for (int x = piece.getX(); x < piece.getRight(); ++x)
            {
                std::uint32_t sum[4] {};
                for (int k = 0; k < 16; ++k)
                {
                    const int px = juce::jmin(from.width - 1, static_cast<int>(static_cast<float>(x * coarse + (k & 3) * 2 + 1) * sx)), py = juce::jmin(from.height - 1, static_cast<int>(static_cast<float>(y * coarse + (k >> 2) * 2 + 1) * sy));
                    const auto* p = from.getPixelPointer(px, py);
                    for (int c = 0; c < 3; ++c) sum[c] += p[c];
                    sum[3] += see ? p[3] : 255u;
                }
                auto* t = target.getPixelPointer(x, y);
                for (int c = 0; c < 4; ++c) t[c] = static_cast<std::uint8_t>((sum[c] + 8) >> 4);
            }
    }
    // Makes numbers soft: each becomes the average of a square, r to each side.
    static void soften(std::vector<float>& v, std::vector<float>& helper, int w, int h, int r)
    {
        const float share = 1.0f / static_cast<float>((2 * r + 1) * (2 * r + 1));
        helper.resize(v.size() + static_cast<size_t>(w));
        for (int y = 0; y < h; ++y)
        {
            const float* from = v.data() + y * w; float* to = helper.data() + y * w; float sum = 0.0f;
            for (int i = -r; i <= r; ++i) sum += from[juce::jlimit(0, w - 1, i)];
            for (int x = 0; x < w; ++x) { to[x] = sum; sum += from[std::min(x + r + 1, w - 1)] - from[std::max(x - r, 0)]; }
        }
        float* sums = helper.data() + h * w; std::fill(sums, sums + w, 0.0f);      // a whole row at once
        const auto row = [&](int y) { return helper.data() + juce::jlimit(0, h - 1, y) * w; };
        for (int i = -r; i <= r; ++i) for (int x = 0; x < w; ++x) sums[x] += row(i)[x];
        for (int y = 0; y < h; ++y)
        {
            float* to = v.data() + y * w; const float *in = row(y + r + 1), *out = row(y - r);
            for (int x = 0; x < w; ++x) { to[x] = juce::jmax(0.0f, sums[x] * share); sums[x] += in[x] - out[x]; }
        }
    }
    // Works out the glow from the small copy of the page.
    std::vector<juce::Rectangle<int>> light(juce::Rectangle<int> bounds, const Painter& by)
    {
        const int w = page.getWidth(), h = page.getHeight(); const auto n = static_cast<size_t>(w * h);
        for (auto& s : soft) s.resize(n);
        room.resize(n); made.resize(n);
        {
            const Data from(page, Data::readOnly);
            for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x)
            {
                const auto p = *reinterpret_cast<const juce::PixelARGB*>(from.getPixelPointer(x, y)); const auto i = static_cast<size_t>(y * w + x);
                soft[0][i] = static_cast<float>(p.getRed()) / 255.0f; soft[1][i] = static_cast<float>(p.getGreen()) / 255.0f; soft[2][i] = static_cast<float>(p.getBlue()) / 255.0f;
                room[i] = juce::jlimit(0.0f, 1.0f, 1.12f - 2.0f * (0.30f * soft[0][i] + 0.59f * soft[1][i] + 0.11f * soft[2][i]));
            }
        }
        for (auto& s : soft)
        {   // only what is brighter than its surroundings shines
            wide = s; soften(wide, helper, w, h, 7); soften(wide, helper, w, h, 5);
            for (size_t i = 0; i < n; ++i) s[i] = juce::jmax(0.0f, s[i] - wide[i] * 0.92f - 0.05f);
            soften(s, helper, w, h, 1);
            wide = s; soften(wide, helper, w, h, 2); soften(wide, helper, w, h, 2);
            for (size_t i = 0; i < n; ++i) s[i] = juce::jmin(glowMost, (0.45f * s[i] + 0.75f * wide[i]) * glowStrength) * room[i];
        }
        for (size_t i = 0; i < n; ++i)
        {
            std::uint8_t c[3]; for (size_t k = 0; k < 3; ++k) c[k] = static_cast<std::uint8_t>(soft[k][i] * 255.0f + 0.5f);
            made[i] = juce::PixelARGB(juce::jmax(c[0], c[1], c[2]), c[0], c[1], c[2]).getNativeARGB();
        }
        // Where does it look different? In squares of 4 x 4 of its points; neighbours in a row become one piece.
        std::vector<juce::Rectangle<int>> different;
        if (shown.size() != n || shownWidth != w) different.push_back(bounds);
        else for (int y = 0; y < h; y += 4)
        {
            int from = -1;
            for (int x = 0; x < w + 4; x += 4)
            {
                bool other = false;
                for (int k = 0; k < 16 && !other; ++k) if (const int px = x + (k & 3), py = y + (k >> 2); px < w && py < h) other = differs(made[static_cast<size_t>(py * w + px)], shown[static_cast<size_t>(py * w + px)]);
                if (other) { if (from < 0) from = x; continue; }
                if (from >= 0) different.push_back(juce::Rectangle<int>((from - 1) * coarse, (y - 1) * coarse, (x - from + 2) * coarse, 6 * coarse).getIntersection(bounds));
                from = -1;
            }
        }
        if (different.empty()) return different;
        shown.swap(made); shownWidth = w;
        if (by.processor) { mixAgain(different, bounds); return different; }
        if (glow.isNull() || glow.getWidth() != w || glow.getHeight() != h) { glow = juce::Image(juce::Image::ARGB, w, h, false, by.type); glow.setBackupEnabled(false); }
        Data to(glow, Data::writeOnly);
        for (int y = 0; y < h; ++y) std::memcpy(to.getLinePointer(y), shown.data() + y * w, static_cast<size_t>(w) * 4);
        return different;
    }
    static bool differs(std::uint32_t a, std::uint32_t b) noexcept
    {
        for (int k = 0; k < 32; k += 8) if (std::abs(static_cast<int>((a >> k) & 255u) - static_cast<int>((b >> k) & 255u)) > 2) return true;
        return false;
    }

    // ---- glow and glass as one picture (where the processor paints) ----
    void mixAgain(const std::vector<juce::Rectangle<int>>& pieces, juce::Rectangle<int> bounds)
    {
        if (glass.isNull() || mixed.empty()) return;                      // the first paint() makes all of it
        const auto size = glass.getBounds(); const int across = parts(size.getWidth(), tile);
        for (size_t i = 0; i < mixed.size(); ++i)
        {
            const auto place = juce::Rectangle<int>((static_cast<int>(i) % across) * tile, (static_cast<int>(i) / across) * tile, tile, tile).getIntersection(size);
            juce::Rectangle<int> part;
            for (const auto& p : pieces) part = part.getUnion((p.getIntersection(bounds).toFloat() * glassSharp).getSmallestIntegerContainer().getIntersection(place));
            if (!part.isEmpty() && mixed[i].isValid()) mix(mixed[i], place, part);
        }
    }
    // part: which points of the screen. A point gets its glow from the four nearest points of the small picture. The four
    // numbers of a point lie side by side in one word, so that one multiplication does all of them (like PnordeGraphics::join()).
    void mix(juce::Image& picture, juce::Rectangle<int> place, juce::Rectangle<int> part) const
    {
        static constexpr std::uint64_t bytes = 0x00ff00ff00ff00ffULL;
        const auto spread = [](std::uint32_t p) noexcept { return (p | static_cast<std::uint64_t>(p) << 24) & bytes; };
        const Data source(glass, part.getX(), part.getY(), part.getWidth(), part.getHeight());
        Data target(picture, part.getX() - place.getX(), part.getY() - place.getY(), part.getWidth(), part.getHeight(), Data::writeOnly);
        const int w = shownWidth, h = w > 0 ? static_cast<int>(shown.size()) / w : 0;
        if (h == 0) { for (int y = 0; y < part.getHeight(); ++y) std::memcpy(target.getLinePointer(y), source.getLinePointer(y), static_cast<size_t>(part.getWidth()) * 4); return; }
        struct Spot { int first, second; std::uint64_t share; };          // between which two, and how much of the second one (of 256)
        const auto spot = [this](int at, int count) { const float s = (static_cast<float>(at) + 0.5f) / (glassSharp * static_cast<float>(coarse)) - 0.5f; const float f = std::floor(s); const int i = static_cast<int>(f);
                                                      return Spot { juce::jlimit(0, count - 1, i), juce::jlimit(0, count - 1, i + 1), static_cast<std::uint64_t>((s - f) * 256.0f) }; };
        std::vector<Spot> columns(static_cast<size_t>(part.getWidth())); for (int x = 0; x < part.getWidth(); ++x) columns[static_cast<size_t>(x)] = spot(part.getX() + x, w);
        std::vector<std::uint64_t> line(static_cast<size_t>(w));
        for (int y = 0; y < part.getHeight(); ++y)
        {
            const auto v = spot(part.getY() + y, h);
            for (int x = columns.front().first; x <= columns.back().second; ++x)
                line[static_cast<size_t>(x)] = ((spread(shown[static_cast<size_t>(v.first * w + x)]) * (256 - v.share) + spread(shown[static_cast<size_t>(v.second * w + x)]) * v.share) >> 8) & bytes;
            const auto* from = source.getLinePointer(y); auto* to = target.getLinePointer(y);
            for (size_t x = 0; x < columns.size(); ++x)
            {
                std::uint32_t over; std::memcpy(&over, from + x * 4, 4);
                const auto& c = columns[x]; const auto a = line[static_cast<size_t>(c.first)], b = line[static_cast<size_t>(c.second)];
                if ((a | b) != 0)
                {
                    const auto light = ((a * (256 - c.share) + b * c.share) >> 8) & bytes, top = spread(over);
                    const auto both = top + (((light * (256 - (top >> 48))) >> 8) & bytes);      // the glass lies on the glow
                    over = static_cast<std::uint32_t>(both | both >> 24);
                }
                std::memcpy(to + x * 4, &over, 4);
            }
        }
    }

    juce::Image glass, glow, page;                                       // page: the small copy of everything
    std::array<Copy, layerCount> copies;                                 // the small copy of each layer. On the card there is only `page`
    std::vector<juce::Image> mixed;                                      // glow and glass in tiles, row by row
    float glassSharp = 0.0f; bool glassMixed = false;
    std::array<std::vector<float>, 3> soft;                              // red, green, blue
    std::vector<float> wide, helper, room;                               // room: 1 = dark, light may fall there. 0 = bright already
    std::vector<std::uint32_t> made, shown;                              // the glow that is on the screen
    int shownWidth = 0;
    double last = -1.0e9;
    bool asked = false, fresh = true, moving = false, pageReadable = false;
};
