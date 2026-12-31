// ============================================================================
// PnordeOnePass.h - v1.0.0 the layers of the page put together in one go (Mac and Linux)
// ============================================================================
// WHAT IT DOES
//   PnordeLayers.h keeps the page as four pictures that lie on each other, with HPPD between them. On Windows the graphics
//   card puts them together. On a Mac and on Linux the processor has to do it. JUCE lays one whole picture after the other
//   over the window, and that was the slowest part of PNORDE there, above all with HPPD.
//   Here it is done row by row instead: all layers of the first row, then the second row ... So the row never leaves the
//   fastest memory of the processor, and everything together takes about a fifth of the time.
// WHO USES IT
//   PnordeLayers.h, wherever the processor paints. TOASTER has a way of its own (PnordeGraphics::join()).
// HOW IT WORKS
//   The finished page is kept in tiles of 256 x 256 points of the screen. What has changed in a tile is mixed again, and when
//   HPPD has a new picture, the whole tile. All others are only shown.
//   Most of a layer is empty. Each tile knows which of its fields of 32 x 32 points have something in them, and only those are
//   laid over the rest.
//   When HPPD has a new picture, all tiles have to be mixed. A few helpers do that together (PnordeHelpers.h).
//   HPPD is a small picture. Every row of it is stretched once, and used twice: behind the lanes, and above them (BLEED).
//   A glow is a colour and a mask (how strong it is at each point). It costs nothing until a row reaches it, and while it
//   fades, no layer has to be drawn again.
// HOW TO CHANGE IT
//   A further layer: one more in PnordeLayers::Layer, and one more line in mix(), at its place in the order.
// BE CAREFUL
//   Everything must look like the usual way (PnordeBeta2GraphicsTests, group f, compares both).
//   Message thread only. But mixTile() runs in several threads at once: each has its own tile, and its own Desk to work on.
// ============================================================================
#pragma once
#include "PnordeHelpers.h"
#include "PnordePictures.h"
#include "PnordePoints.h"
#include "PnordeTile.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <optional>
#include <vector>

class PnordeOnePass
{
public:
    static constexpr int layerCount = 4, tile = 256;

    // What lies between the layers: HPPD, stretched over the whole window, and the glows of lit cells.
    struct Sheet
    {
        juce::Image picture;                                             // HPPD. No picture: it is off
        float behind = 0.0f, over = 0.0f;                                // how strong: behind the lanes, and above the lights (BLEED)
        std::vector<PnordePictures::Glow> glows;                         // above the lanes, under the lights
        juce::Rectangle<int> glowArea;                                   // they do not leave this place (points of the window)
        juce::RectangleList<int> windows;                                // BLEED and glows stay away from these
        int number = 0;                                                  // another number = another picture
        bool same(const Sheet& o) const noexcept                         // glows: see show()
        {
            return number == o.number && behind == o.behind && over == o.over && picture.isValid() == o.picture.isValid()
                && std::equal(windows.begin(), windows.end(), o.windows.begin(), o.windows.end());
        }
    };
    void clear() { tiles.clear(); }

    using Places = juce::RectangleList<int>;
    // Shows the page. layers: from the lowest to the highest, all of one size. changed: what is new in each of them since the
    // last time (points of the window). newSheet: what lies between them now; nullptr: the same as the last time. sharp: how
    // many points of the screen one point of the window has.
    void show(juce::Graphics& g, const std::array<juce::Image, layerCount>& layers, const std::array<Places, layerCount>& changed,
              const Sheet* newSheet, float sharp, const juce::ImageType& type)
    {
        const auto size = layers[0].getBounds();
        const int across = (size.getWidth() + tile - 1) / tile, down = (size.getHeight() + tile - 1) / tile;
        if (size != sizeNow || tiles.size() != static_cast<size_t>(across * down)) { sizeNow = size; tiles.assign(static_cast<size_t>(across * down), {}); }
        news.clear();                                                    // points of the screen that are not as before
        for (size_t k = 0; k < layerCount; ++k)
        {
            newIn[k].clear(); for (const auto& c : changed[k]) newIn[k].push_back((c.toFloat() * sharp).getSmallestIntegerContainer());
            news.insert(news.end(), newIn[k].begin(), newIn[k].end());
        }
        if (newSheet != nullptr || sharp != sharpNow)
        {
            const auto sheet = newSheet != nullptr ? *newSheet : sheetNow;
            if (!sheet.same(sheetNow) || sharp != sharpNow) ++sheetCount;      // all of it is different
            const auto onlyIn = [&](const auto& these, const auto& those) { for (const auto& l : these) if (std::find(those.begin(), those.end(), l) == those.end()) news.push_back((l.area() * sharp).getSmallestIntegerContainer().expanded(1)); };
            onlyIn(sheet.glows, sheetNow.glows); onlyIn(sheetNow.glows, sheet.glows);      // glows that came, changed or went
            sheetNow = sheet; sharpNow = sharp;
            prepareGlows(sharp);
        }
        std::optional<Data> small;                                        // HPPD's points
        if (sheetNow.picture.isValid()) { prepareStretching(sheetNow.picture, size.getWidth(), sharp); small.emplace(sheetNow.picture, Data::readOnly); }

        toMix.clear(); toShow.clear(); parts.clear(); int points = 0;
        for (int i = 0; i < across * down; ++i)
        {
            auto& t = tiles[static_cast<size_t>(i)];
            const auto place = juce::Rectangle<int>((i % across) * tile, (i / across) * tile, tile, tile).getIntersection(size);
            const bool fresh = t.picture.isNull();
            if (fresh) t.picture = PnordeTile::make(place.getWidth(), place.getHeight(), type);
            Places part; for (const auto& n : news) if (const auto here = n.getIntersection(place); !here.isEmpty()) part.add(here);
            const bool touched = fresh || !part.isEmpty(), seen = g.clipRegionIntersects((place.toFloat() / sharp).getSmallestIntegerContainer());
            if (seen) toShow.push_back({ &t, place });
            if (!seen && (fresh || t.sheet != sheetCount)) { t.sheet = -1; part.clear(); }      // later, when somebody can see it
            else if (fresh || t.sheet != sheetCount) { part = place; t.sheet = sheetCount; }
            else if (sizeOf(part) * 4 > sizeOf(part.getBounds()) * 3) part = part.getBounds();      // nearly all of it: one piece is quicker than many
            if (!touched && part.isEmpty()) continue;
            points += sizeOf(part);
            toMix.push_back({ &t, place, parts.size(), static_cast<size_t>(part.getNumRectangles()), fresh });
            parts.insert(parts.end(), part.begin(), part.end());
        }
        const auto mixTile = [&](int number, int who)
        {
            const auto& m = toMix[static_cast<size_t>(number)];
            for (size_t k = 1; k < layerCount; ++k)
                if (m.fresh) look(m.tile->holds[k], layers[k], m.place, m.place);
                else for (const auto& n : newIn[k]) if (const auto here = n.getIntersection(m.place); !here.isEmpty()) look(m.tile->holds[k], layers[k], m.place, here);
            for (size_t i = 0; i < m.count; ++i) mix(*m.tile, layers, small, m.place, parts[m.first + i], sharp, desks[static_cast<size_t>(who)]);
        };
        if (points < 400000) for (int i = 0; i < static_cast<int>(toMix.size()); ++i) mixTile(i, 0);      // less than a millisecond or two: waking somebody up is not worth it
        else { if (!helpers) helpers.emplace(); (*helpers)->share(static_cast<int>(toMix.size()), mixTile); }

        const juce::Graphics::ScopedSaveState state(g);
        g.setOpacity(1.0f);
        g.setImageResamplingQuality(juce::Graphics::lowResamplingQuality);      // point for point: nothing has to be smoothed
        g.setImageBlendMode(juce::BlendMode::source);                          // a tile is opaque: copying is enough
        for (const auto& [t, place] : toShow)
            g.drawImageTransformed(t->picture, juce::AffineTransform::translation(static_cast<float>(place.getX()), static_cast<float>(place.getY())).scaled(1.0f / sharp), false);
    }

private:
    using Point = PnordePoints::Point; using Spot = PnordePoints::Spot;
    using Data = juce::Image::BitmapData;
    static int sizeOf(juce::Rectangle<int> r) noexcept { return r.getWidth() * r.getHeight(); }
    static int sizeOf(const Places& all) noexcept { int n = 0; for (const auto& r : all) n += sizeOf(r); return n; }

    // Where a point of the screen lies between two points of the small picture.
    static Spot spotOf(int at, int length, int small) noexcept
    {
        const float s = juce::jlimit(0.0f, static_cast<float>(small - 1), (static_cast<float>(at) + 0.5f) * static_cast<float>(small) / static_cast<float>(length) - 0.5f);
        const int first = static_cast<int>(s);
        return { first, static_cast<Point>((s - static_cast<float>(first)) * 256.0f) };
    }

    // ---- glows ----
    struct Mask { float radius = 0.0f, knee = 0.0f, where = 0.0f; int size = 0; std::vector<std::uint8_t> points; };      // how strong a glow is at each point
    struct Shine { const Mask* mask; juce::Rectangle<int> place; Point colour; };      // a glow of now, in points of the screen
    // Glows of one size share a mask, so making one is rare.
    const Mask& maskOf(float radius, float knee, float where)
    {
        for (const auto& m : masks) if (m->radius == radius && m->knee == knee && m->where == where) return *m;
        auto m = std::make_unique<Mask>(); *m = { radius, knee, where, juce::jmax(2, juce::roundToInt(radius * 2.0f)), {} };
        m->points.resize(static_cast<size_t>(m->size * m->size));
        const float middle = static_cast<float>(m->size) * 0.5f;
        for (int y = 0; y < m->size; ++y) for (int x = 0; x < m->size; ++x)
            m->points[static_cast<size_t>(y * m->size + x)] = static_cast<std::uint8_t>(juce::roundToInt(255.0f * PnordePictures::left(std::hypot(static_cast<float>(x) + 0.5f - middle, static_cast<float>(y) + 0.5f - middle) / radius, knee, where)));
        masks.push_back(std::move(m));
        return *masks.back();
    }
    void prepareGlows(float sharp)
    {
        shines.clear();
        if (masks.size() > 8) masks.clear();                              // DARKNESS or the size of the window has been moved
        for (const auto& l : sheetNow.glows)
        {
            const auto& mask = maskOf(l.radius * sharp, l.knee, l.where);
            const juce::Rectangle<int> place(juce::roundToInt(l.centre.x * sharp - static_cast<float>(mask.size) * 0.5f), juce::roundToInt(l.centre.y * sharp - static_cast<float>(mask.size) * 0.5f), mask.size, mask.size);
            shines.push_back({ &mask, place, l.colour.withMultipliedAlpha(l.strength).getPixelARGB().getNativeARGB() });
        }
        glowsIn = (sheetNow.glowArea.toFloat() * sharp).getSmallestIntegerContainer();
    }

    // ---- a tile ----
    static constexpr int field = 32, fields = tile / field;
    using Fields = std::array<std::uint8_t, fields>;                     // one bit for each field of a tile: is there anything in it?
    struct Tile { juce::Image picture; int sheet = -1; std::array<Fields, layerCount> holds {}; };      // sheet: which HPPD picture is in it. holds: of each layer
    // Looks which fields are empty now. place: of the tile. part: only there something is new.
    static void look(Fields& f, const juce::Image& picture, juce::Rectangle<int> place, juce::Rectangle<int> part)
    {
        const Data d(picture, place.getX(), place.getY(), place.getWidth(), place.getHeight());
        part -= place.getPosition();
        for (int y = part.getY() / field; y * field < part.getBottom(); ++y)
            for (int x = part.getX() / field; x * field < part.getRight(); ++x)
            {
                const auto bit = static_cast<std::uint8_t>(1 << x); auto& row = f[static_cast<size_t>(y)];
                row = static_cast<std::uint8_t>(anythingIn(d, juce::Rectangle<int>(x * field, y * field, field, field).getIntersection({ d.width, d.height })) ? row | bit : row & ~bit);
            }
    }
    static bool anythingIn(const Data& d, juce::Rectangle<int> place) noexcept
    {
        for (int y = place.getY(); y < place.getBottom(); ++y)
        {
            const auto* line = reinterpret_cast<const Point*>(d.getLinePointer(y)) + place.getX();
            Point all = 0; for (int x = 0; x < place.getWidth(); ++x) all |= line[x];
            if (all != 0) return true;
        }
        return false;
    }
    // The full fields of one row, joined where they touch: where each run begins and how long it is, counted from `from`.
    struct Runs { int count = 0; std::array<std::pair<int, int>, fields / 2> run; };
    static Runs runsOf(int bits, int from, int to) noexcept
    {
        Runs r;
        for (int x = from / field; x * field < to; ++x)
        {
            if ((bits & (1 << x)) == 0) continue;
            const int a = juce::jmax(from, x * field) - from, b = juce::jmin(to, (x + 1) * field) - from;
            if (r.count > 0) if (auto& last = r.run[static_cast<size_t>(r.count - 1)]; last.first + last.second == a) { last.second += b - a; continue; }
            r.run[static_cast<size_t>(r.count++)] = { a, b - a };
        }
        return r;
    }

    // On a very sharp screen two points beside each other get the same colour of HPPD: it is a soft picture, nobody sees it.
    void prepareStretching(const juce::Image& small, int width, float sharp)
    {
        const int s = sharp >= 1.75f ? 2 : 1, count = (width + s - 1) / s;
        if (step == s && spotsFor == small.getWidth() && static_cast<int>(spots.size()) == count) return;
        step = s; spotsFor = small.getWidth();
        spots.resize(static_cast<size_t>(count));
        for (int x = 0; x < count; ++x) spots[static_cast<size_t>(x)] = spotOf(x, count, spotsFor);
    }
    // What a thread needs while it mixes: a row of HPPD, the same row stretched, and the glows that reach in.
    struct Desk { std::vector<Point> smallRow, wide; std::vector<std::pair<const Shine*, juce::Rectangle<int>>> here; };
    // Mixes one part of a tile again. place, part: points of the screen.
    void mix(Tile& t, const std::array<juce::Image, layerCount>& layers, const std::optional<Data>& small, juce::Rectangle<int> place, juce::Rectangle<int> part, float sharp, Desk& desk) const
    {
        if (part.isEmpty()) return;
        Places open(part), covered(part);                                 // covered: a window is in front of the lanes
        for (const auto& w : sheetNow.windows) open.subtract((w.toFloat() * sharp).getLargestIntegerWithin());      // JUCE rounds what is left out like this
        covered.subtract(open);
        for (const auto& r : open) mix(t, layers, small, place, r, true, desk);
        for (const auto& r : covered) mix(t, layers, small, place, r, false, desk);
    }
    // The same for a part that is either open or covered as a whole. Row by row: background, HPPD, lanes, glows, lights, HPPD
    // once more (BLEED), names.
    void mix(Tile& t, const std::array<juce::Image, layerCount>& layers, const std::optional<Data>& small, juce::Rectangle<int> place, juce::Rectangle<int> part, bool open, Desk& desk) const
    {
        auto& [smallRow, wide, here] = desk;
        const int w = part.getWidth(), h = part.getHeight();
        const auto of = [&](size_t layer) { return Data(layers[layer], part.getX(), part.getY(), w, h); };
        const Data ground = of(0), lanes = of(1), lights = of(2), names = of(3);
        Data target(t.picture, part.getX() - place.getX(), part.getY() - place.getY(), w, h, Data::writeOnly);
        const auto row = [](const Data& d, int y) { return reinterpret_cast<const Point*>(d.getLinePointer(y)); };

        const auto strength = [](float s) { return static_cast<Point>(juce::roundToInt(256.0f * juce::jlimit(0.0f, 1.0f, s))); };
        const Point behind = strength(sheetNow.behind), above = open ? strength(sheetNow.over) : 0u;
        const bool hppd = small && (behind | above) != 0;
        const int firstSpot = part.getX() / step, lastSpot = (part.getRight() - 1) / step, spotCount = lastSpot - firstSpot + 1;
        wide.resize(static_cast<size_t>(spotCount * step)); if (small) smallRow.resize(static_cast<size_t>(small->width + 1));
        const Point* const sheetRow = wide.data() + (part.getX() - firstSpot * step);
        int stretched = -1;                                              // which row of HPPD lies in `wide`
        std::array<Runs, layerCount> runs; int fieldRow = -1;            // which points of a row are not empty, for each layer
        const auto lay = [&](Point* to, size_t layer, const Data& from, int y) { const auto& all = runs[layer]; for (int i = 0; i < all.count; ++i) { const auto [at, points] = all.run[static_cast<size_t>(i)]; PnordePoints::lay(to + at, row(from, y) + at, points); } };
        here.clear();                                                    // the glows that reach in here
        if (open) for (const auto& s : shines) if (const auto a = s.place.getIntersection(glowsIn).getIntersection(part); !a.isEmpty()) here.push_back({ &s, a });

        for (int y = 0; y < h; ++y)
        {
            auto* to = reinterpret_cast<Point*>(target.getLinePointer(y));
            if (const int at = (part.getY() - place.getY() + y) / field; at != fieldRow)
            {
                fieldRow = at; const int left = part.getX() - place.getX();
                for (size_t k = 1; k < layerCount; ++k) runs[k] = runsOf(t.holds[k][static_cast<size_t>(at)], left, left + w);
            }
            std::memcpy(to, row(ground, y), static_cast<size_t>(w) * sizeof(Point));
            if (hppd)
            {
                if (const int at = (part.getY() + y) / step; at != stretched)
                {
                    stretched = at;
                    const auto s = spotOf(at, (sizeNow.getHeight() + step - 1) / step, small->height);
                    const int from = spots[static_cast<size_t>(firstSpot)].first, count = juce::jmin(small->width - from, spots[static_cast<size_t>(lastSpot)].first + 2 - from);
                    PnordePoints::mix(smallRow.data() + from, row(*small, s.first) + from, row(*small, juce::jmin(small->height - 1, s.first + 1)) + from, s.share, count);
                    smallRow[static_cast<size_t>(small->width)] = smallRow[static_cast<size_t>(small->width - 1)];      // the last point has no neighbour
                    PnordePoints::stretch(wide.data(), smallRow.data(), spots.data() + firstSpot, spotCount);
                    if (step == 2) for (int x = spotCount; --x >= 0;) wide[static_cast<size_t>(x * 2)] = wide[static_cast<size_t>(x * 2 + 1)] = wide[static_cast<size_t>(x)];
                }
                if (behind != 0) PnordePoints::lay(to, sheetRow, behind, w);
            }
            lay(to, 1, lanes, y);
            for (const auto& [s, a] : here)
                if (const int at = part.getY() + y; at >= a.getY() && at < a.getBottom())
                    PnordePoints::shine(to + (a.getX() - part.getX()), s->mask->points.data() + (at - s->place.getY()) * s->mask->size + (a.getX() - s->place.getX()), s->colour, a.getWidth());
            lay(to, 2, lights, y);
            if (hppd && above != 0) PnordePoints::lay(to, sheetRow, above, w);
            lay(to, 3, names, y);
        }
    }

    std::vector<Tile> tiles;                                             // the finished page, row by row
    juce::Rectangle<int> sizeNow;                                        // of the page, in points of the screen
    Sheet sheetNow; int sheetCount = 0;                                  // counts the pictures of HPPD
    float sharpNow = 0.0f;
    std::vector<Spot> spots; int spotsFor = 0, step = 1;                 // how a row of HPPD is stretched
    std::vector<juce::Rectangle<int>> news; std::array<std::vector<juce::Rectangle<int>>, layerCount> newIn;      // what is new, all together and in each layer
    std::vector<std::unique_ptr<Mask>> masks; std::vector<Shine> shines; juce::Rectangle<int> glowsIn;
    struct Job { Tile* tile; juce::Rectangle<int> place; size_t first, count; bool fresh; };      // first, count: its pieces in `parts`. fresh: nothing is known about it
    std::vector<Job> toMix; std::vector<juce::Rectangle<int>> parts; std::vector<std::pair<const Tile*, juce::Rectangle<int>>> toShow;
    std::array<Desk, PnordeHelpers::most + 1> desks;
    std::optional<juce::SharedResourcePointer<PnordeHelpers>> helpers;   // from the first time they are needed
};
