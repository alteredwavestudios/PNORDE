// ============================================================================
// PnordeToaster.h - v1.0.0 the painter of an old computer (GRAPHICS QUALITY: TOASTER)
// ============================================================================
// WHAT IT DOES
//   Draws everything with whole points, as a home computer around 1990 did it: no soft edges, corners made of steps,
//   circles made of small squares, bars with a light top and a dark bottom. A glow is a sprite: a small picture with a
//   few steps and dots, made once and then only stamped.
// WHO USES IT
//   PnordeLayers.h      paints the page with Painter instead of JUCE's own painter
//   PnordePictures.h    drawLight() stamps glow()
// HOW IT WORKS
//   JUCE sends every shape of every window to one "graphics context". Painter is such a context. It works out which points
//   of the picture a shape covers and gives JUCE only rectangles of whole points. So no button and no window has to know
//   about TOASTER, and it is quick: a soft edge is the slowest part of a shape.
//   The colours and the dots come afterwards, for the finished picture: PnordeGraphics::oldScreen().
// HOW TO CHANGE IT
//   steps()     the corners           shaded()    the light and the dark part of a block
//   fat, frames, tones   how coarse a glow is
// BE CAREFUL
//   JUCE's own painter (Soft) never hears of a scale or of a moved origin: everything it gets counts in points of the
//   picture. So every call that has a place in it must be translated here, a new one in a later JUCE, too.
//   Text is drawn by JUCE, softly: hard letters of this size cannot be read.
//   Every shape must stay where it was, or a click would miss it: only round, never move.
// ============================================================================
#pragma once
#include <juce_graphics/juce_graphics.h>
#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace PnordeToaster
{
// ---- a glow as a sprite ----------------------------------------------------------------------------
constexpr int fat = 3;                                                   // one point of a glow is as big as this many points of the page
constexpr int frames = 4;                                                // a glow that fades has this many pictures
constexpr int tones = 5;                                                 // and each of them this many strengths
// The frame for a light of this strength: 1 (nearly out) ... frames.
inline int frameOf(float strength) noexcept { return juce::jlimit(1, frames, static_cast<int>(std::ceil(strength * static_cast<float>(frames)))); }
// across: how many fat points the glow is wide. knee and where: as in PnordePictures::light(). The picture has its full size
// already: stamping it is much quicker than making it bigger every time.
inline juce::Image glow(juce::Colour colour, int across, int frame, float knee, float where)
{
    static constexpr float dots[4] { -0.375f, 0.125f, 0.375f, -0.125f };       // where two strengths meet, they mix like a chess board
    juce::Image image(juce::Image::ARGB, across * fat, across * fat, true, juce::SoftwareImageType());
    juce::Image::BitmapData data(image, juce::Image::BitmapData::writeOnly);
    const float half = static_cast<float>(across) * 0.5f, most = static_cast<float>(frame) / static_cast<float>(frames);
    for (int y = 0; y < across; ++y) for (int x = 0; x < across; ++x)
    {
        const float out = std::hypot(static_cast<float>(x) + 0.5f - half, static_cast<float>(y) + 0.5f - half) / half;
        const float soft = out >= 1.0f ? 0.0f : out < where ? 1.0f + (knee - 1.0f) * out / where : knee * (1.0f - out) / (1.0f - where);
        const int tone = soft <= 0.0f ? 0 : juce::jlimit(0, tones, static_cast<int>(std::floor(std::pow(soft * most, 0.72f) * static_cast<float>(tones) + 0.45f + dots[(y & 1) * 2 + (x & 1)])));
        if (tone == 0) continue;
        const auto shade = colour.withAlpha(static_cast<float>(tone) / static_cast<float>(tones));
        for (int k = 0; k < fat * fat; ++k) data.setPixelColour(x * fat + k % fat, y * fat + k / fat, shade);
    }
    return image;
}

// ---- the painter -----------------------------------------------------------------------------------
class Painter final : public juce::LowLevelGraphicsSoftwareRenderer
{
    using Soft = juce::LowLevelGraphicsSoftwareRenderer;
    using Box = juce::Rectangle<float>;
    using Points = juce::Rectangle<int>;                                 // whole points of the picture
    using Move = juce::AffineTransform;
public:
    explicit Painter(const juce::Image& picture) : Soft(picture) { Soft::setInterpolationQuality(juce::Graphics::lowResamplingQuality); }

    // ---- where it is and with what it draws ----
    void setOrigin(juce::Point<int> o) override { now().at = Move::translation(o).followedBy(now().at); }
    void addTransform(const Move& t) override { now().at = t.followedBy(now().at); }
    float getPhysicalPixelScaleFactor() const override { return juce::jmax(0.01f, std::sqrt(std::abs(states.back().at.getDeterminant()))); }
    void saveState() override { Soft::saveState(); const State copy = now(); states.push_back(copy); }
    void restoreState() override { Soft::restoreState(); if (states.size() > 1) states.pop_back(); }
    void beginTransparencyLayer(float opacity) override { Soft::beginTransparencyLayer(opacity); const State copy = now(); states.push_back(copy); }
    void endTransparencyLayer() override { Soft::endTransparencyLayer(); if (states.size() > 1) states.pop_back(); }
    void setFill(const juce::FillType& fill) override { now().fill = fill; if (fill.isColour()) Soft::setFill(fill); }
    void setOpacity(float opacity) override { now().fill.setOpacity(opacity); Soft::setOpacity(opacity); }
    void setInterpolationQuality(juce::Graphics::ResamplingQuality) override {}      // pictures get big square points
    void setFont(const juce::Font& font) override { now().font = font; }
    const juce::Font& getFont() override { return now().font; }

    // ---- where it may draw ----
    bool clipToRectangle(const Points& r) override
    {
        if (turned()) { juce::Path p; p.addRectangle(r); clipToPath(p, {}); return !isClipEmpty(); }
        return Soft::clipToRectangle(onScreen(r.toFloat(), 0));
    }
    bool clipToRectangleList(const juce::RectangleList<int>& list) override
    {
        if (turned()) { clipToPath(list.toPath(), {}); return !isClipEmpty(); }
        juce::RectangleList<int> mine; for (const auto& r : list) mine.addWithoutMerging(onScreen(r.toFloat(), 0));
        return Soft::clipToRectangleList(mine);
    }
    void excludeClipRectangle(const Points& r) override { if (!turned()) Soft::excludeClipRectangle(onScreen(r.toFloat(), 0)); }
    void clipToPath(const juce::Path& path, const Move& t) override
    {
        rows(path, t);
        juce::RectangleList<int> mine; for (const auto& b : boxes) mine.addWithoutMerging(b);
        Soft::clipToRectangleList(mine);
    }
    void clipToImageAlpha(const juce::Image& image, const Move& t) override { Soft::clipToImageAlpha(image, t.followedBy(now().at)); }
    bool clipRegionIntersects(const Points& r) override { return Soft::clipRegionIntersects(r.toFloat().transformedBy(now().at).getSmallestIntegerContainer()); }
    Points getClipBounds() const override { return Soft::getClipBounds().toFloat().transformedBy(states.back().at.inverted()).getSmallestIntegerContainer(); }

    // ---- straight things ----
    void fillRect(const Points& r, bool replace) override
    {
        if (turned()) { fillRect(r.toFloat()); return; }
        ready(); Soft::fillRect(onScreen(r.toFloat(), 0), replace);
    }
    void fillRect(const Box& r) override
    {
        if (turned()) { juce::Path p; p.addRectangle(r); fillPath(p, {}); return; }
        if (r.isEmpty()) return;
        ready(); Soft::fillRect(onScreen(r), false);
    }
    void fillRectList(const juce::RectangleList<float>& list) override
    {
        if (turned()) { fillPath(list.toPath(), {}); return; }
        boxes.clear(); for (const auto& r : list) if (!r.isEmpty()) boxes.push_back(onScreen(r));
        paint();
    }
    void drawRect(const Box& r, float thick) override
    {
        if (turned()) { juce::Path p; p.addRectangle(r); strokePath(p, juce::PathStrokeType(thick), {}); } else frame(r, thick, 0);
    }
    void fillRoundedRectangle(const Box& r, float corner) override
    {
        if (turned()) { juce::Path p; p.addRoundedRectangle(r, corner); fillPath(p, {}); return; }
        if (r.isEmpty()) return;
        const auto b = onScreen(r); const int s = steps(b, corner);
        if (shaded(b, s)) return;
        boxes.clear();
        for (int i = 0; i < s; ++i) { boxes.push_back(rowOf(b, s, i)); boxes.push_back(rowOf(b, s, b.getHeight() - 1 - i)); }
        boxes.push_back(b.reduced(0, s));
        paint();
    }
    void drawRoundedRectangle(const Box& r, float corner, float thick) override
    {
        if (turned()) { juce::Path p; p.addRoundedRectangle(r, corner); strokePath(p, juce::PathStrokeType(thick), {}); return; }
        frame(r.expanded(thick * 0.5f), thick, steps(onScreen(r), corner));
    }

    // ---- round and slanted things: line by line, a point is there or it is not ----
    void fillEllipse(const Box& r) override { juce::Path p; p.addEllipse(r); fillPath(p, {}); }
    void drawEllipse(const Box& r, float thick) override
    {
        const float t = atLeastOne(thick);
        juce::Path p; p.addEllipse(r.expanded(t * 0.5f)); p.addEllipse(r.reduced(t * 0.5f)); p.setUsingNonZeroWinding(false); fillPath(p, {});
    }
    void drawLine(const juce::Line<float>& line) override { drawLineWithThickness(line, 1.0f); }
    void drawLineWithThickness(const juce::Line<float>& line, float thick) override { juce::Path p; p.addLineSegment(line, atLeastOne(thick)); fillPath(p, {}); }
    void strokePath(const juce::Path& path, const juce::PathStrokeType& kind, const Move& t) override
    {
        juce::Path line; juce::PathStrokeType(atLeastOne(kind.getStrokeThickness()), kind.getJointStyle(), kind.getEndStyle()).createStrokedPath(line, path, t, getPhysicalPixelScaleFactor());
        fillPath(line, {});
    }
    void fillPath(const juce::Path& path, const Move& t) override { rows(path, t); paint(); }

    // ---- pictures and words ----
    void drawImage(const juce::Image& image, const Move& t) override { ready(); Soft::drawImage(image, t.followedBy(now().at)); }
    void drawGlyphs(juce::Span<const uint16_t> glyphs, juce::Span<const juce::Point<float>> positions, const Move& t) override
    {
        ready();
        const auto whole = t.followedBy(now().at);
        const bool plain = whole.mat01 == 0.0f && whole.mat10 == 0.0f && whole.mat00 > 0.0f && std::abs(whole.mat00 - whole.mat11) < 0.001f;
        if (!plain) { Soft::setFont(now().font); Soft::drawGlyphs(glyphs, positions, whole); return; }
        if (std::abs(whole.mat00 - 1.0f) < 0.0001f) Soft::setFont(now().font); else Soft::setFont(now().font.withHeight(now().font.getHeight() * whole.mat00));
        places.clear(); for (const auto& p : positions) places.push_back(p.transformedBy(whole));
        Soft::drawGlyphs(glyphs, juce::Span<const juce::Point<float>>(places.data(), places.size()), {});
    }

private:
    struct State { Move at; juce::FillType fill { juce::Colours::black }; juce::Font font { juce::FontOptions {} }; };
    struct Side { float x1, y1, x2, y2; };
    State& now() noexcept { return states.back(); }
    bool turned() noexcept { const auto& t = now().at; return t.mat01 != 0.0f || t.mat10 != 0.0f || t.mat00 <= 0.0f || t.mat11 <= 0.0f; }
    float atLeastOne(float thick) const { return juce::jmax(thick, 1.0f / getPhysicalPixelScaleFactor()); }
    static int nearest(float v) noexcept { return static_cast<int>(std::floor(v + 0.5f)); }
    Points onScreen(Box r, int least = 1) noexcept
    {
        const auto b = r.transformedBy(now().at);
        const int x = nearest(b.getX()), y = nearest(b.getY());
        return { x, y, juce::jmax(least, nearest(b.getRight()) - x), juce::jmax(least, nearest(b.getBottom()) - y) };
    }
    // A colour is with JUCE already. A shade or a pattern lies on the page, so it needs the place it has now.
    void ready() { const auto& fill = now().fill; if (!fill.isColour()) { auto f = fill; f.transform = fill.transform.followedBy(now().at); Soft::setFill(f); } }
    // Fills what is in `boxes`.
    void paint()
    {
        if (boxes.empty()) return;
        ready();
        if (now().fill.isColour() || boxes.size() == 1) { for (const auto& b : boxes) Soft::fillRect(b, false); return; }
        juce::RectangleList<float> list; list.ensureStorageAllocated(static_cast<int>(boxes.size()));      // a shade is worked out once for all of them
        for (const auto& b : boxes) if (!b.isEmpty()) list.addWithoutMerging(b.toFloat());
        Soft::fillRectList(list);
    }
    // How many steps a corner has.
    static int steps(Points b, float corner) noexcept
    {
        const int side = juce::jmin(b.getWidth(), b.getHeight());
        return corner < 1.4f || side < 5 ? 0 : corner < 4.5f || side < 10 ? 1 : 2;
    }
    // One row of a block with such corners: 1 step = 1 point is missing, 2 steps = 2 points and then 1.
    static Points rowOf(Points b, int s, int row) noexcept
    {
        const int cut = juce::jmax(0, s - juce::jmin(row, b.getHeight() - 1 - row));
        return { b.getX() + cut, b.getY() + row, b.getWidth() - 2 * cut, 1 };
    }
    // An outline with the same corners. No point is painted twice, or a see-through line would get spots.
    void frame(Box r, float thick, int s)
    {
        if (r.isEmpty()) return;
        const auto b = onScreen(r); const int t = juce::jmin(juce::jmax(1, nearest(thick * getPhysicalPixelScaleFactor())), juce::jmax(1, juce::jmin(b.getWidth(), b.getHeight()) / 2));
        boxes.clear();
        for (int i = 0; i < b.getHeight(); ++i)
        {   // one row after the other: from the outer edge to the inner edge
            const int fromEdge = juce::jmin(i, b.getHeight() - 1 - i), out = juce::jmax(0, s - fromEdge), in = fromEdge < t ? -1 : t + juce::jmax(0, s - (fromEdge - t));
            const int high = fromEdge >= t + s ? b.getHeight() - 2 * (t + s) : 1;
            if (in < 0 || in * 2 >= b.getWidth()) boxes.push_back({ b.getX() + out, b.getY() + i, b.getWidth() - 2 * out, high });
            else { boxes.push_back({ b.getX() + out, b.getY() + i, in - out, high }); boxes.push_back({ b.getRight() - in, b.getY() + i, in - out, high }); }
            i += high - 1;
        }
        paint();
    }
    // A cell, a bar or a button with one full colour: light from above, in plain stripes. false = draw it in the plain way.
    bool shaded(Points b, int s)
    {
        const auto& fill = now().fill; const int h = b.getHeight();
        if (!fill.isColour() || fill.colour.getFloatAlpha() < 0.55f || h < 7 || h > 60 || b.getWidth() < 7) return false;
        const auto colour = fill.colour; const auto white = juce::Colours::white.withAlpha(colour.getAlpha()), black = juce::Colours::black.withAlpha(colour.getAlpha());
        const int high = juce::jmax(2, h / 4);
        const auto part = [&](int from, int to, juce::Colour c)
        {
            Soft::setFill(c);
            for (; from < to && from < s; ++from) Soft::fillRect(rowOf(b, s, from), false);
            const int flat = juce::jmin(to, h - s);
            if (from < flat) { Soft::fillRect({ b.getX(), b.getY() + from, b.getWidth(), flat - from }, false); from = flat; }
            for (; from < to; ++from) Soft::fillRect(rowOf(b, s, from), false);
        };
        part(0, 1, colour.interpolatedWith(white, 0.45f));
        part(1, high, colour.interpolatedWith(white, 0.16f));
        part(high, h - high, colour);
        part(h - high, h - 1, colour.interpolatedWith(black, 0.20f));
        part(h - 1, h, colour.interpolatedWith(black, 0.48f));
        Soft::setFill(fill);
        return true;
    }
    // Puts the points inside a shape into `boxes`, as rows. Equal rows below each other become one box.
    void rows(const juce::Path& path, const Move& t)
    {
        boxes.clear();
        const auto whole = t.followedBy(now().at);
        const auto area = path.getBoundsTransformed(whole).getSmallestIntegerContainer().getIntersection(Soft::getClipBounds());
        if (area.isEmpty()) return;
        sides.clear();
        for (juce::PathFlatteningIterator i(path, whole, 0.5f); i.next();)
            if (i.y1 != i.y2) sides.push_back({ i.x1, i.y1, i.x2, i.y2 });
        const bool winding = path.isUsingNonZeroWinding();
        int since = area.getY(); before.clear();
        const auto finish = [&](int y) { for (const auto& s : before) boxes.push_back({ s.first, since, s.second - s.first, y - since }); since = y; };
        for (int y = area.getY(); y < area.getBottom(); ++y)
        {
            const float middle = static_cast<float>(y) + 0.5f;
            crossings.clear(); row.clear();
            for (const auto& s : sides)
                if (middle >= juce::jmin(s.y1, s.y2) && middle < juce::jmax(s.y1, s.y2))
                    crossings.push_back({ s.x1 + (middle - s.y1) * (s.x2 - s.x1) / (s.y2 - s.y1), s.y1 < s.y2 ? 1 : -1 });
            std::sort(crossings.begin(), crossings.end());
            int inside = 0; float from = 0.0f;
            for (const auto& c : crossings)
            {
                const bool was = winding ? inside != 0 : (inside & 1) != 0;
                inside += winding ? c.second : 1;
                const bool is = winding ? inside != 0 : (inside & 1) != 0;
                if (!was && is) from = c.first;
                if (!was || is) continue;
                int a = nearest(from), b = nearest(c.first);
                if (a == b) { if (c.first - from < 0.3f) continue; b = a + 1; }        // a thin line has no holes
                if (!row.empty() && a <= row.back().second) row.back().second = juce::jmax(row.back().second, b); else row.push_back({ a, b });
            }
            if (row != before) { finish(y); before = row; }
        }
        finish(area.getBottom());
    }
    std::vector<State> states { State {} };
    // Lists for the shape that is being drawn. They are kept, so memory has to be asked for only once.
    std::vector<Points> boxes;
    std::vector<Side> sides;
    std::vector<std::pair<float, int>> crossings;
    std::vector<std::pair<int, int>> before, row;
    std::vector<juce::Point<float>> places;
};
}
