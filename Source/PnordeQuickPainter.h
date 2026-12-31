// ============================================================================
// PnordeQuickPainter.h - v1.0.0 cells and frames, quickly painted by the processor (Mac and Linux)
// ============================================================================
// WHAT IT DOES
//   Most of a PNORDE page are small rectangles with round corners (cells, bars, and the frames around them) and plates with
//   corners cut off. Every picture needs hundreds of them. JUCE makes a shape out of each one, cuts it into lines and works
//   out the soft edges. This painter knows how simple they are: it works out a few points at the edges and fills the rest, and
//   in the middle of a frame it does nothing at all. Letters come from PnordeLetters.h. That is many times as fast. It also
//   knows the background: a gradient across the page, and a pattern of dots. Everything else it leaves to JUCE.
// WHO USES IT
//   PnordeLayers.h, where the processor paints the page (PnordeOnePass.h). On Windows the graphics card does it.
// HOW IT WORKS
//   JUCE sends every shape of every window to one "graphics context". This is such a context. It listens to where the drawing
//   is allowed (the clip), how big it is and which colour it has, and then writes into the picture by itself.
//   A row of points has three parts. Left and right are corners and edges: a list of strengths there, 0 ... 255, says how much
//   of each point is covered. Between them all points are alike. In a round corner that depends on how far the point is from the
//   middle of the corner, in all other corners it is the average of `parts` thin rows.
// HOW TO CHANGE IT
//   Another quick shape: override its function, and call JUCE's own one when quick() says no.
// BE CAREFUL
//   It must look like JUCE's own drawing (PnordeBeta2GraphicsTests, group g, compares both), above all at the edges.
//   quick() says no whenever something is in the way it does not know: a turned picture, a clip that is no rectangle, a
//   see-through layer, a gradient that goes across a corner. Better slow than wrong.
// ============================================================================
#pragma once
#include <juce_graphics/juce_graphics.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <type_traits>
#include <vector>
#include "PnordeLetters.h"
#include "PnordePoints.h"

class PnordeQuickPainter final : public juce::LowLevelGraphicsSoftwareRenderer
{
    using Soft = juce::LowLevelGraphicsSoftwareRenderer;
    using Box = juce::Rectangle<float>;
    using Points = juce::Rectangle<int>;                                 // whole points of the picture
    using Move = juce::AffineTransform;
public:
    // known: the letters of this window. Without them JUCE writes the words.
    explicit PnordeQuickPainter(const juce::Image& picture, PnordeLetters* known = nullptr) : Soft(picture), data(picture, juce::Image::BitmapData::readWrite), letters(known) { states.back().clip.add(picture.getBounds()); }

    // ---- listening: where it is, where it may draw, with what ----
    void setOrigin(juce::Point<int> o) override { now().at = Move::translation(o).followedBy(now().at); Soft::setOrigin(o); }
    void addTransform(const Move& t) override
    {
        auto& n = now();
        const int x = static_cast<int>(t.getTranslationX() * 256.0f), y = static_cast<int>(t.getTranslationY() * 256.0f);
        if (n.wholeSteps && t.isOnlyTranslation() && ((x | y) & 0xf8) == 0) n.at = n.at.translated(static_cast<float>(x >> 8), static_cast<float>(y >> 8));      // JUCE counts like this, too
        else { n.at = t.followedBy(n.at); n.wholeSteps = false; }
        Soft::addTransform(t);
    }
    void saveState() override { Soft::saveState(); const State copy = now(); states.push_back(copy); }
    void restoreState() override { Soft::restoreState(); if (states.size() > 1) states.pop_back(); }
    void beginTransparencyLayer(float opacity) override { Soft::beginTransparencyLayer(opacity); State copy = now(); copy.known = false; states.push_back(copy); }
    void endTransparencyLayer() override { Soft::endTransparencyLayer(); if (states.size() > 1) states.pop_back(); }
    // What it draws with from now on. It knows one colour, two colours that go straight down or to the side, colours that go
    // across, and a small picture that repeats. Everything else (rings of colour, turned pictures) is left to JUCE.
    void setFill(const juce::FillType& fill) override
    {
        auto& n = now(); n.colour = fill.colour; n.plain = fill.isColour(); n.shade = n.sideways = false; n.across = nullptr; n.small = {};
        if (fill.isGradient() && fill.transform.isIdentity() && !fill.gradient->isRadial)
        {
            const auto& f = *fill.gradient;
            if (f.getNumColours() == 2 && (f.point1.x == f.point2.x) != (f.point1.y == f.point2.y))
            {
                n.shade = f.point1.x == f.point2.x; n.sideways = !n.shade; n.first = f.getColour(0); n.last = f.getColour(1);
                n.from = n.shade ? f.point1.y : f.point1.x; n.to = n.shade ? f.point2.y : f.point2.x;
            }
            else if (f.point1 != f.point2) n.across = std::make_shared<juce::ColourGradient>(f);
        }
        if (fill.isTiledImage() && fill.transform.isIdentity()) n.small = fill.image;
        Soft::setFill(fill);
    }
    void setInterpolationQuality(juce::Graphics::ResamplingQuality q) override { now().quality = q; Soft::setInterpolationQuality(q); }
    void setOpacity(float opacity) override { now().colour = now().colour.withAlpha(opacity); Soft::setOpacity(opacity); }
    bool clipToRectangle(const Points& r) override { if (straight()) now().clip.clipTo(r.transformedBy(now().at)); else now().known = false; return Soft::clipToRectangle(r); }
    bool clipToRectangleList(const juce::RectangleList<int>& list) override
    {
        if (now().wholeSteps) { auto mine = list; mine.offsetAll(juce::roundToInt(now().at.mat02), juce::roundToInt(now().at.mat12)); now().clip.clipTo(mine); }
        else now().known = false;                                        // JUCE makes a shape out of it
        return Soft::clipToRectangleList(list);
    }
    void excludeClipRectangle(const Points& r) override { if (straight()) now().clip.subtract(r.toFloat().transformedBy(now().at).getLargestIntegerWithin()); else now().known = false; Soft::excludeClipRectangle(r); }
    void clipToPath(const juce::Path& path, const Move& t) override { now().known = false; Soft::clipToPath(path, t); }
    void clipToImageAlpha(const juce::Image& image, const Move& t) override { now().known = false; Soft::clipToImageAlpha(image, t); }

    // ---- quick shapes ----
    void fillRoundedRectangle(const Box& r, float corner) override
    {
        if (!quick() || r.getWidth() > tooWide) { Soft::fillRoundedRectangle(r, corner); return; }
        if (!r.isEmpty()) paint(round(r, corner, 0.0f));
    }
    void drawRoundedRectangle(const Box& r, float corner, float thick) override
    {
        const float narrow = juce::jmin(r.getWidth(), r.getHeight());    // narrower than its corners: they are no circles then, and the line around them is a shape of its own
        if (!quick() || r.getWidth() > tooWide || thick <= 0.0f || corner < thick * 0.5f || narrow < corner * 2.0f || narrow <= thick) { Soft::drawRoundedRectangle(r, corner, thick); return; }
        const auto inside = round(r, corner, thick * -0.5f);
        paint(round(r, corner, thick * 0.5f), &inside);
    }
    void fillPath(const juce::Path& path, const Move& t) override
    {
        if (Sides s; quick() && sides(path, t.followedBy(now().at), s)) paint(s); else Soft::fillPath(path, t);
    }
    void strokePath(const juce::Path& path, const juce::PathStrokeType& line, const Move& t) override
    {
        const float half = line.getStrokeThickness() * 0.5f * now().at.mat00;
        if (Sides s, outside, inside; quick() && line.getJointStyle() == juce::PathStrokeType::mitered && sides(path, t.followedBy(now().at), s) && s.closed && grown(s, half, outside) && grown(s, -half, inside)) paint(outside, &inside);
        else Soft::strokePath(path, line, t);
    }
    // Words: each letter is a finished mask (PnordeLetters.h), and the colour goes through it.
    void drawGlyphs(juce::Span<const std::uint16_t> numbers, juce::Span<const juce::Point<float>> spots, const Move& t) override
    {
        if (letters == nullptr || !quick() || !now().plain || !t.isOnlyTranslation()) { Soft::drawGlyphs(numbers, spots, t); return; }
        const auto& at = now().at; const auto colour = Paint::point(now().colour);
        auto& face = letters->face(getFont(), at.mat00);
        for (size_t i = 0; i < numbers.size(); ++i)
        {
            const auto spot = spots[i].transformedBy(t).transformedBy(at);
            const int x = juce::roundToInt(spot.x * static_cast<float>(PnordeLetters::steps));
            const auto* letter = face.find(numbers[i], x & (PnordeLetters::steps - 1));
            if (letter == nullptr) { Soft::drawGlyphs({ numbers.data() + i, 1 }, { spots.data() + i, 1 }, t); continue; }
            const auto place = letter->place + juce::Point<int>(x >> 3, juce::roundToInt(spot.y));
            for (const auto& c : now().clip)
                if (const auto p = c.getIntersection(place); !p.isEmpty())
                    for (int y = p.getY(); y < p.getBottom(); ++y)
                        PnordePoints::shine(row(y) + p.getX(), letter->strength.data() + (y - place.getY()) * place.getWidth() + (p.getX() - place.getX()), colour, p.getWidth());
        }
    }
    void fillRect(const Points& r, bool replace) override
    {
        if (!replace) { if (!(now().across != nullptr && paintAcross(r)) && !(now().small.isValid() && paintPattern(r))) fillRect(r.toFloat()); return; }
        if (!now().plain || !free()) { Soft::fillRect(r, true); return; }
        const auto area = (r.toFloat().transformedBy(now().at)).getSmallestIntegerContainer(); const auto colour = Paint::point(now().colour);
        for (const auto& c : now().clip)
            if (const auto a = c.getIntersection(area); !a.isEmpty()) for (int y = a.getY(); y < a.getBottom(); ++y) std::fill_n(row(y) + a.getX(), a.getWidth(), colour);
    }
    void fillRect(const Box& r) override
    {
        if (r.isEmpty()) return;
        if (now().sideways && free() && r.getWidth() < tooWide) { paintSideways(r.transformedBy(now().at)); return; }
        if (!quick() || r.getWidth() > tooWide) { Soft::fillRect(r); return; }
        const auto b = r.transformedBy(now().at); const auto area = b.toNearestIntEdges(); const Paint colour(now()); if (colour.nothing()) return;
        if (std::abs(b.getX() - static_cast<float>(area.getX())) + std::abs(b.getY() - static_cast<float>(area.getY())) + std::abs(b.getRight() - static_cast<float>(area.getRight())) + std::abs(b.getBottom() - static_cast<float>(area.getBottom())) > 0.004f)
        { paint(round(r, 0.0f, 0.0f)); return; }                        // soft edges
        for (const auto& c : now().clip)
            if (const auto a = c.getIntersection(area); !a.isEmpty()) for (int y = a.getY(); y < a.getBottom(); ++y) PnordePoints::flat(row(y) + a.getX(), colour.at(y), a.getWidth());
    }

private:
    static constexpr float tooWide = 8000.0f;                            // nothing on the page is as wide as that
    struct State
    {
        Move at; bool wholeSteps = true;                                 // from the window to the picture. wholeSteps: only moved, by whole points
        juce::RectangleList<int> clip; bool known = true;                // where it may draw. known: only these rectangles, nothing else is in the way
        juce::Colour colour { juce::Colours::black }; bool plain = true; // plain: one colour, no gradient and no pattern
        bool shade = false, sideways = false;                            // shade: two colours, from one height of the window to another. sideways: from left to right
        float from = 0.0f, to = 1.0f; juce::Colour first, last;
        std::shared_ptr<const juce::ColourGradient> across;              // any other gradient
        juce::Image small;                                               // a pattern: this picture again and again
        juce::Graphics::ResamplingQuality quality = juce::Graphics::mediumResamplingQuality;
    };
    // What it paints with: the colour of each row (sideways: of each column).
    struct Paint
    {
        explicit Paint(const State& s) noexcept : shade(s.shade || s.sideways)
        {
            if (!shade) { first = point(s.colour); return; }
            const float strong = s.colour.getFloatAlpha();
            first = point(s.first.withMultipliedAlpha(strong)); last = point(s.last.withMultipliedAlpha(strong));
            const float move = s.sideways ? s.at.mat02 : s.at.mat12, a = s.from * s.at.mat00 + move, b = s.to * s.at.mat00 + move;
            slope = 256.0f / (b - a); begin = (0.5f - a) * slope;
        }
        PnordePoints::Point at(int y) const noexcept { return shade ? PnordePoints::between(first, last, static_cast<PnordePoints::Point>(juce::jlimit(0.0f, 256.0f, begin + slope * static_cast<float>(y)))) : first; }
        bool nothing() const noexcept { return first == 0 && last == 0; }      // so weak that it cannot be seen
        static PnordePoints::Point point(juce::Colour c) noexcept { return c.getPixelARGB().getNativeARGB(); }
        bool shade; PnordePoints::Point first = 0, last = 0; float begin = 0.0f, slope = 0.0f;
    };
    State& now() noexcept { return states.back(); }
    bool straight() noexcept { const auto& t = now().at; return t.mat01 == 0.0f && t.mat10 == 0.0f && t.mat00 > 0.0f && std::abs(t.mat00 - t.mat11) < 0.0001f; }
    bool quick() noexcept { return (now().plain || now().shade) && free(); }
    bool free() noexcept { return now().known && straight() && data.pixelFormat == juce::Image::ARGB; }      // nothing is in the way
    PnordePoints::Point* row(int y) const noexcept { return reinterpret_cast<PnordePoints::Point*>(data.getLinePointer(y)); }

    // ---- the shapes, in points of the picture ----
    // Every shape knows: left, top, right, bottom (its size), innerLeft and innerRight (between them each row is covered all the
    // way), even (the rows in its middle that are all alike) and at(y): where it begins and ends at this height.
    struct Row { float from, to; };
    static juce::Range<int> between(float top, float bottom) noexcept { const int a = static_cast<int>(std::ceil(top)); return { a, juce::jmax(a, static_cast<int>(std::floor(bottom))) }; }      // the whole rows there
    struct Round                                                         // a rectangle with round corners
    {
        float left, top, right, bottom, wide, high;                      // wide, high: of a corner. In a flat bar it is wider than high
        float innerLeft() const noexcept { return left + wide; }
        float innerRight() const noexcept { return right - wide; }
        juce::Range<int> even() const noexcept { return between(top + high, bottom - high); }
        bool circles() const noexcept { return wide > 1.5f && std::abs(wide - high) < 0.01f; }      // are its corners parts of a circle, and not tiny?
        Row at(float y) const noexcept
        {
            const float d = juce::jmax(top + high - y, y - (bottom - high));
            if (d <= 0.0f) return { left, right };
            const float part = d / high, in = wide * (1.0f - std::sqrt(juce::jmax(0.0f, 1.0f - part * part)));
            return { left + in, right - in };
        }
    };
    // more: so much bigger on every side (the outside of a frame), or smaller (its inside). The corners grow with it.
    Round round(const Box& r, float corner, float more) noexcept
    {
        const auto b = r.expanded(more).transformedBy(now().at); const float s = now().at.mat00;
        return { b.getX(), b.getY(), b.getRight(), b.getBottom(), (juce::jmin(corner, r.getWidth() * 0.5f) + more) * s, (juce::jmin(corner, r.getHeight() * 0.5f) + more) * s };
    }
    struct Sides                                                         // a few straight sides, and no dent anywhere: a plate with corners cut off
    {
        static constexpr int most = 8;
        std::array<juce::Point<float>, most> corner; int count = 0; bool closed = false;
        float left = 0.0f, top = 0.0f, right = 0.0f, bottom = 0.0f, inLeft = 0.0f, inRight = 0.0f;
        float innerLeft() const noexcept { return inLeft; }
        float innerRight() const noexcept { return inRight; }
        // Between two heights where a corner is, no side bends. If the sides are upright there, all rows are alike.
        juce::Range<int> even() const noexcept
        {
            juce::Range<int> best;
            for (int i = 0; i < count; ++i)
            {
                const float from = corner[static_cast<size_t>(i)].y; float to = bottom;
                for (int k = 0; k < count; ++k) if (const float y = corner[static_cast<size_t>(k)].y; y > from) to = juce::jmin(to, y);
                if (to - from < 2.0f) continue;
                const auto a = at(from + (to - from) * 0.25f), b = at(from + (to - from) * 0.75f);
                if (const auto rows = between(from, to); std::abs(a.from - b.from) + std::abs(a.to - b.to) < 0.002f && rows.getLength() > best.getLength()) best = rows;
            }
            return best;
        }
        Row at(float y) const noexcept
        {
            Row r { right, left };
            for (int i = 0; i < count; ++i)
            {
                const auto p = corner[static_cast<size_t>(i)], q = corner[static_cast<size_t>((i + 1) % count)];
                if (y < juce::jmin(p.y, q.y) || y > juce::jmax(p.y, q.y)) continue;
                const float x = p.y == q.y ? p.x : p.x + (q.x - p.x) * (y - p.y) / (q.y - p.y);
                r.from = juce::jmin(r.from, x); r.to = juce::jmax(r.to, x);
                if (p.y == q.y) { r.from = juce::jmin(r.from, q.x); r.to = juce::jmax(r.to, q.x); }
            }
            return r;
        }
    };
    // Is it such a shape? to: from the shape to the picture.
    static bool sides(const juce::Path& path, const Move& to, Sides& s) noexcept
    {
        juce::Path::Iterator i(path);
        while (i.next())
        {
            if (i.elementType == juce::Path::Iterator::closePath) { s.closed = true; continue; }
            const bool start = i.elementType == juce::Path::Iterator::startNewSubPath;
            if (s.closed || start != (s.count == 0) || (!start && i.elementType != juce::Path::Iterator::lineTo)) return false;      // a second shape, or a curve
            const auto p = juce::Point<float>(i.x1, i.y1).transformedBy(to);
            if (s.count > 0 && (p == s.corner[static_cast<size_t>(s.count - 1)] || p == s.corner[0])) continue;      // the same corner once more
            if (s.count == Sides::most || std::abs(p.x) + std::abs(p.y) > tooWide * 4.0f) return false;
            s.corner[static_cast<size_t>(s.count++)] = p;
        }
        if (s.count < 3) return false;
        int turns = 0;                                                   // it always has to turn the same way, once around
        float round = 0.0f;
        for (int k = 0; k < s.count; ++k)
        {
            const auto a = s.corner[static_cast<size_t>(k)], b = s.corner[static_cast<size_t>((k + 1) % s.count)] - a, c = s.corner[static_cast<size_t>((k + 2) % s.count)] - a - b;
            const float turn = b.x * c.y - b.y * c.x;
            if (turn != 0.0f) { if (turns != 0 && (turn > 0.0f) != (turns > 0)) return false; turns = turn > 0.0f ? 1 : -1; }
            round += std::abs(std::atan2(turn, b.x * c.x + b.y * c.y));
        }
        if (turns == 0 || round > 6.5f) return false;
        measure(s);
        return true;
    }
    static void measure(Sides& s) noexcept
    {
        s.left = s.right = s.corner[0].x; s.top = s.bottom = s.corner[0].y;
        for (int k = 1; k < s.count; ++k) { const auto p = s.corner[static_cast<size_t>(k)]; s.left = juce::jmin(s.left, p.x); s.right = juce::jmax(s.right, p.x); s.top = juce::jmin(s.top, p.y); s.bottom = juce::jmax(s.bottom, p.y); }
        s.inLeft = s.left; s.inRight = s.right;
        for (int k = 0; k < s.count; ++k) { const auto r = s.at(s.corner[static_cast<size_t>(k)].y); s.inLeft = juce::jmax(s.inLeft, r.from); s.inRight = juce::jmin(s.inRight, r.to); }
    }
    // The same shape with every side moved out by so much (or in: less than 0). false: that would be another kind of shape.
    static bool grown(const Sides& s, float by, Sides& to) noexcept
    {
        to.count = s.count; to.closed = true;
        const auto side = [&](int i) { return s.corner[static_cast<size_t>((i + 1) % s.count)] - s.corner[static_cast<size_t>(i % s.count)]; };
        float area = 0.0f;                                               // more than 0: clockwise
        for (int i = 0; i < s.count; ++i) { const auto p = s.corner[static_cast<size_t>(i)] - s.corner[0], q = p + side(i); area += p.x * q.y - p.y * q.x; }
        const auto outwards = [&](int i) { auto d = side(i); d /= juce::jmax(0.0001f, d.getDistanceFromOrigin()); return area > 0.0f ? juce::Point<float>(d.y, -d.x) : juce::Point<float>(-d.y, d.x); };
        for (int i = 0; i < s.count; ++i)
        {
            const auto a = outwards(i + s.count - 1), b = outwards(i); const float both = 1.0f + a.x * b.x + a.y * b.y;
            if (both < 0.35f) return false;                              // a very sharp corner: JUCE cuts its tip off
            to.corner[static_cast<size_t>(i)] = s.corner[static_cast<size_t>(i)] + (a + b) * (by / both);
        }
        for (int i = 0; i < s.count; ++i)
        {
            const auto before = side(i), after = to.corner[static_cast<size_t>((i + 1) % s.count)] - to.corner[static_cast<size_t>(i)];
            if (before.x * after.x + before.y * after.y <= 0.0f) return false;      // so narrow that a side is gone
        }
        measure(to);
        return true;
    }

    // ---- painting them ----
    // How much of a row of points lies between top and bottom of a shape: 0 ... 1.
    template <typename Kind> static float rows(const Kind& s, int y) noexcept { return juce::jmax(0.0f, juce::jmin(s.bottom, static_cast<float>(y + 1)) - juce::jmax(s.top, static_cast<float>(y))); }
    static constexpr int parts = 8;                                      // a row with corners is worked out as this many thin rows
    // Adds one row of a shape to `cover`, left and right of the middle. sign: -1 takes it away again (the inside of a frame).
    template <typename Kind> void add(const Kind& s, int y, bool even, float sign)
    {
        const float high = rows(s, y); if (high <= 0.0f) return;
        if constexpr (std::is_same_v<Kind, Round>) if (!even && s.circles()) { addCircles(s, y, sign); return; }
        const int n = even ? 1 : parts;
        const float from = juce::jmax(s.top, static_cast<float>(y)), share = sign * 255.0f * high / static_cast<float>(n);
        for (int k = 0; k < n; ++k)
        {
            const auto row = s.at(from + (static_cast<float>(k) + 0.5f) * high / static_cast<float>(n));
            const float l = juce::jmax(0.0f, row.from - static_cast<float>(start)), r = juce::jmin(static_cast<float>(cover.size() - 1), row.to - static_cast<float>(start));
            if (r <= l) continue;
            const int a = static_cast<int>(l), b = static_cast<int>(r);
            if (a == b) { cover[static_cast<size_t>(a)] += share * (r - l); continue; }
            cover[static_cast<size_t>(a)] += share * (static_cast<float>(a + 1) - l);
            for (int x = a + 1; x < juce::jmin(b, middle.getStart()); ++x) cover[static_cast<size_t>(x)] += share;
            for (int x = juce::jmax(a + 1, middle.getEnd()); x < b; ++x) cover[static_cast<size_t>(x)] += share;
            cover[static_cast<size_t>(b)] += share * (r - static_cast<float>(b));
        }
    }
    // The same for a row that goes through round corners. A point whose middle lies half a point inside of the circle is
    // covered, half a point outside it is not, and between them as much as it is nearer.
    void addCircles(const Round& s, int y, float sign) noexcept
    {
        const float at = static_cast<float>(y) + 0.5f, up = juce::jmax(0.0f, s.top + s.high - at, at - (s.bottom - s.high)), up2 = up * up, reach = s.wide + 0.5f, strong = sign * 255.0f;
        const float left = s.innerLeft() - static_cast<float>(start) - 0.5f, right = s.innerRight() - static_cast<float>(start) - 0.5f;      // the middles of the corners
        const auto part = [&](int from, int to)
        {
            for (int x = from; x < to; ++x)
            {
                const float here = static_cast<float>(x), away = juce::jmax(0.0f, juce::jmax(left - here, here - right));
                cover[static_cast<size_t>(x)] += strong * juce::jmax(0.0f, juce::jmin(1.0f, reach - std::sqrt(away * away + up2)));
            }
        };
        part(0, middle.getStart()); part(middle.getEnd(), static_cast<int>(cover.size()) - 1);
    }
    static std::uint8_t rounded(float covered) noexcept { return static_cast<std::uint8_t>(juce::jlimit(0.0f, 255.0f, covered + 0.5f)); }
    // Paints a shape. inside: a second one that is left out of it.
    template <typename Kind> void paint(const Kind& outside, const Kind* inside = nullptr)
    {
        const Paint colour(now()); if (colour.nothing()) return;
        const Points area = Box::leftTopRightBottom(outside.left, outside.top, outside.right, outside.bottom).getSmallestIntegerContainer();
        places.clear();
        for (const auto& c : now().clip) if (const auto p = c.getIntersection(area); !p.isEmpty()) places.push_back(p);
        if (places.empty()) return;

        start = area.getX();
        const int width = area.getWidth() + 1;                           // one more: a shape that ends exactly between two points
        float left = outside.innerLeft(), right = outside.innerRight();
        if (inside != nullptr) { left = juce::jmax(left, inside->innerLeft()); right = juce::jmin(right, inside->innerRight()); }
        middle = { static_cast<int>(std::ceil(left)) - start, juce::jmax(static_cast<int>(std::ceil(left)), static_cast<int>(std::floor(right))) - start };
        if (left >= right || middle.isEmpty()) middle = { width, width }; // too narrow: all of it is edge
        cover.assign(static_cast<size_t>(width + 1), 0.0f); strength.resize(cover.size());
        const auto zone = [&](auto&& work) { work(0, middle.getStart()); work(middle.getEnd(), width); };

        const auto outsideEven = outside.even(), insideEven = inside != nullptr ? inside->even() : outsideEven, bothEven = outsideEven.getIntersectionWith(insideEven);
        PnordePoints::Point share = 0;                                   // how much of the middle is covered, of 256
        bool ready = false;                                              // `strength` is that of a row without corners: they are all alike
        for (const auto& p : places)
        {
            const int a = p.getX() - start, b = p.getRight() - start;
            const bool edges = a < middle.getStart() || b > middle.getEnd();      // does this part reach an edge?
            for (int y = p.getY(); y < p.getBottom(); ++y)
            {
                const bool even = bothEven.contains(y);
                if (even && !edges && inside != nullptr) { y = bothEven.getEnd() - 1; continue; }      // the middle of a frame
                if (edges && (!even || !ready))
                {
                    zone([&](int a, int b) { for (int x = a; x < b; ++x) cover[static_cast<size_t>(x)] = 0.0f; });
                    add(outside, y, outsideEven.contains(y), 1.0f); if (inside != nullptr) add(*inside, y, insideEven.contains(y), -1.0f);
                    zone([&](int a, int b) { for (int x = a; x < b; ++x) strength[static_cast<size_t>(x)] = rounded(cover[static_cast<size_t>(x)]); });
                    ready = even;
                }
                share = rounded(255.0f * (rows(outside, y) - (inside != nullptr ? rows(*inside, y) : 0.0f))); share += share >> 7;
                auto* const line = row(y); const auto now = colour.at(y);
                if (edges) zone([&](int from, int to) { from = juce::jmax(from, a); to = juce::jmin(to, b); if (to > from) PnordePoints::shine(line + (start + from), strength.data() + from, now, to - from); });
                if (const int from = juce::jmax(a, middle.getStart()), to = juce::jmin(b, middle.getEnd()); to > from && share != 0) PnordePoints::flat(line + (start + from), PnordePoints::weaker(now, share), to - from);
            }
        }
    }
    // A rectangle with a shade from left to right: one row of colours, laid over every row. b: in points of the picture.
    void paintSideways(const Box& b)
    {
        const auto area = b.getSmallestIntegerContainer(); const Paint colour(now());
        colours.resize(static_cast<size_t>(area.getWidth())); size_t i = 0;
        for (int x = area.getX(); x < area.getRight(); ++x)
        {
            const float inside = juce::jmin(b.getRight(), static_cast<float>(x + 1)) - juce::jmax(b.getX(), static_cast<float>(x));      // less than 1 at a soft edge
            colours[i++] = PnordePoints::weaker(colour.at(x), static_cast<PnordePoints::Point>(juce::jlimit(0.0f, 256.0f, inside * 256.0f)));
        }
        for (const auto& c : now().clip)
            if (const auto a = c.getIntersection(area); !a.isEmpty())
                for (int y = a.getY(); y < a.getBottom(); ++y)
                {
                    const float inside = juce::jmin(b.getBottom(), static_cast<float>(y + 1)) - juce::jmax(b.getY(), static_cast<float>(y));
                    const auto* from = colours.data() + (a.getX() - area.getX());
                    if (inside > 0.999f) PnordePoints::lay(row(y) + a.getX(), from, a.getWidth()); else PnordePoints::lay(row(y) + a.getX(), from, static_cast<PnordePoints::Point>(juce::jlimit(0.0f, 256.0f, inside * 256.0f)), a.getWidth());
                }
    }
    // ---- the background ----
    // Calls work(points of the picture, share) for each row of a rectangle, wherever it may be drawn. share: how much of the row
    // is covered, of 256. false: it does not begin and end at a whole point, left and right.
    template <typename Work> bool eachRow(const Points& r, Work&& work)
    {
        const auto b = r.toFloat().transformedBy(now().at); const auto area = b.getSmallestIntegerContainer();
        for (const auto& c : now().clip)
        {
            const auto a = c.getIntersection(area); if (a.isEmpty()) continue;
            if (static_cast<float>(a.getX()) < b.getX() - 0.004f || static_cast<float>(a.getRight()) > b.getRight() + 0.004f) return false;
        }
        for (const auto& c : now().clip)
            if (const auto a = c.getIntersection(area); !a.isEmpty())
                for (int y = a.getY(); y < a.getBottom(); ++y)
                    work(a.withY(y).withHeight(1), static_cast<PnordePoints::Point>(juce::jlimit(0, 256, juce::roundToInt(256.0f * (juce::jmin(b.getBottom(), static_cast<float>(y + 1)) - juce::jmax(b.getY(), static_cast<float>(y)))))));
        return true;
    }
    // A gradient in any direction. JUCE makes the list of its colours; how far along it a point is grows by the same step from
    // one point to the next.
    bool paintAcross(const Points& r)
    {
        if (!free()) return false;
        const auto& g = *now().across; juce::HeapBlock<juce::PixelARGB> list; const int count = g.createLookupTable(now().at, list);
        const auto strong = static_cast<PnordePoints::Point>(juce::roundToInt(256.0f * now().colour.getFloatAlpha())); const bool solid = strong == 256u && g.isOpaque();
        colours.resize(static_cast<size_t>(count)); for (int i = 0; i < count; ++i) colours[static_cast<size_t>(i)] = PnordePoints::weaker(list[i].getNativeARGB(), strong);
        const auto from = g.point1.transformedBy(now().at), way = g.point2.transformedBy(now().at) - from;
        const double one = 65536.0 * (count - 1) / (static_cast<double>(way.x) * way.x + static_cast<double>(way.y) * way.y);
        const double farthest = one * (std::abs(way.x) * (static_cast<double>(data.width) + std::abs(from.x)) + std::abs(way.y) * (static_cast<double>(data.height) + std::abs(from.y)));
        if (!(farthest < 2.0e9)) return false;                           // more than fits into a whole number: a tiny gradient on an enormous page
        const int step = juce::roundToInt(way.x * one);
        return eachRow(r, [&](const Points& place, PnordePoints::Point share)
        {
            auto* const to = row(place.getY()) + place.getX();
            const int begin = juce::roundToInt(one * ((0.5 - from.x) * way.x + (place.getY() + 0.5 - from.y) * way.y)) + step * place.getX(), most = count - 1;
            const auto at = [&](int x) { return colours[static_cast<size_t>(juce::jlimit(0, most, (begin + step * x) >> 16))]; };
            if (solid && share == 256u) for (int x = 0; x < place.getWidth(); ++x) to[x] = at(x);
            else for (int x = 0; x < place.getWidth(); ++x) to[x] = PnordePoints::over(PnordePoints::weaker(at(x), share), to[x]);
        });
    }
    // A pattern. JUCE draws some of the small pictures beside and under each other in their final size, just so many that they
    // end at a whole point. From there on it is copying, and rows with nothing in them are left out.
    bool paintPattern(const Points& r)
    {
        const auto& s = now(); const float scale = s.at.mat00; const auto from = juce::Point<float>(s.at.mat02, s.at.mat12).roundToInt();
        if (!free() || std::abs(s.at.mat02 - static_cast<float>(from.x)) + std::abs(s.at.mat12 - static_cast<float>(from.y)) > 0.004f) return false;
        const auto enough = [scale](int length, float atLeast)
        {
            for (int n = 1; n <= 100; ++n) if (const float l = scale * static_cast<float>(length * n); l >= atLeast && std::abs(l - std::round(l)) < 0.004f) return n;
            return 0;
        };
        const int beside = enough(s.small.getWidth(), 200.0f), under = enough(s.small.getHeight(), 1.0f);
        if (beside == 0 || under == 0) return false;
        const Points some(s.small.getWidth() * beside, s.small.getHeight() * under);
        const juce::Image ready(juce::Image::ARGB, juce::roundToInt(scale * static_cast<float>(some.getWidth())), juce::roundToInt(scale * static_cast<float>(some.getHeight())), true, juce::SoftwareImageType());
        { Soft painter(ready); painter.addTransform(Move::scale(scale)); painter.setInterpolationQuality(s.quality); painter.setFill(juce::FillType(s.small, {})); painter.fillRect(some, false); }
        const juce::Image::BitmapData dots(ready, juce::Image::BitmapData::readOnly);
        const auto line = [&](int y) { return reinterpret_cast<const PnordePoints::Point*>(dots.getLinePointer(y)); };
        std::vector<bool> empty; for (int y = 0; y < dots.height; ++y) empty.push_back(std::all_of(line(y), line(y) + dots.width, [](PnordePoints::Point p) { return p == 0; }));
        const float strong = s.colour.getFloatAlpha();
        return eachRow(r, [&](const Points& place, PnordePoints::Point share)
        {
            const int y = juce::negativeAwareModulo(place.getY() - from.y, dots.height); if (empty[static_cast<size_t>(y)]) return;
            const auto visible = static_cast<PnordePoints::Point>(juce::roundToInt(strong * static_cast<float>(share)));
            for (int x = place.getX(); x < place.getRight();)
            {
                const int at = juce::negativeAwareModulo(x - from.x, dots.width), points = juce::jmin(dots.width - at, place.getRight() - x);
                PnordePoints::lay(row(place.getY()) + x, line(y) + at, visible, points); x += points;
            }
        });
    }
    juce::Image::BitmapData data;
    PnordeLetters* letters;
    std::vector<State> states { State {} };
    // For the shape that is being drawn:
    std::vector<Points> places;                                          // the parts of it that can be seen
    int start = 0; juce::Range<int> middle;                              // where it begins in the picture, and which points of a row are all alike (counted from there)
    std::vector<float> cover; std::vector<std::uint8_t> strength;        // how much of each point of this row is covered
    std::vector<PnordePoints::Point> colours;                            // a row of a sideways shade, or the colours of a gradient
};
