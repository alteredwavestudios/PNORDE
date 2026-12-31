// ============================================================================
// PnordeLayers.h - v0.24.0 the main page as pictures that lie on each other
// ============================================================================
// WHAT IT DOES
//   Without layers, every new HPPD picture means that all lanes, names, buttons and lights are drawn again, although
//   they did not change. With layers they are kept as pictures on the graphics card:
//
//        CRT SCREEN, when it is on        PnordeCrt.h, over everything
//        window that opens or closes      "ghosts", moved and faded here
//        names, markers, handles          layer `top`
//        (HPPD again, when BLEED is on)
//        lights, and what DARK MODE dims  layer `light`
//        lanes, buttons                   layer `front`   (see-through where nothing is)
//        HPPD
//        background, header               layer `back`
//
//   A new HPPD picture, or a window that glides, only puts them together again. That is nearly free. And a light
//   that runs over the cells is drawn again without the cells under it.
//
// WHO USES IT
//   PluginEditor.cpp: useLayers(), openContainedPanel(), dismissContainedPanel(), changeColours().
//
// HOW IT WORKS
//   JUCE calls paint() of this class instead of drawing the window (Component::setCachedComponentImage).
//   repaint(area) of anything in the window marks that area as old in all layers but the background; it is drawn
//   again before the layers are put together. Inside only(layers, ...) it marks just those layers, and inside
//   quietly(...) none: a new picture of the window is made, but nothing of it is drawn again.
//   Old pieces that lie next to each other become one: few big pieces are drawn faster than many small ones.
//
//   v1.0.0: on Windows the graphics card draws the layers and lays them on each other. On a Mac and on Linux the processor
//   does both, and there three helpers save most of the work: PnordeQuickPainter.h and PnordeLetters.h draw the layers,
//   PnordeOnePass.h makes one page of them. On a Mac that is six times as fast as what JUCE does there by itself.
//
//   TOASTER (PnordeGraphics.h) works in the same way everywhere. An old computer had one picture for everything, so here the
//   layers are joined to one picture, which gets the colours and dots of an old screen and is shown with big square points.
//   It is kept in tiles: a picture is copied as a whole before it can be shown, and a small one is copied quickly.
//
// HOW TO CHANGE IT
//   A further layer: one more name in Layer, one more case in PolyrhythmMIDIEditor::paintLayer(), one more line in
//   PnordeOnePass.h and PnordeGraphics::join().
//
// BE CAREFUL
//   The order of the layers must be the order in which paint() and paintOverChildren() draw without layers.
//   The pictures have no copy outside the graphics card (that copy was the slowest part). When the card is taken
//   away (driver update, laptop changes to its other card) the pictures are empty: paint() notices and draws all again.
//   Layers need memory on the card, so the window uses them only while they help (PolyrhythmMIDIEditor::layersHelp()).
// ============================================================================
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "PnordeMotion.h"
#include "PnordeGraphics.h"
#include "PnordeToaster.h"
#include "PnordeCrt.h"
#include "PnordeOnePass.h"
#include "PnordeQuickPainter.h"
#include "PnordeLetters.h"
#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

class PnordeLayers final : public juce::CachedComponentImage
{
public:
    enum Layer { back = 0, front, light, top, count };
    static constexpr int one(Layer l) noexcept { return 1 << l; }
    static constexpr int all = (1 << count) - 1;
    // draw: everything of one layer. between: what lies directly on this layer and is new in every picture (HPPD).
    PnordeLayers(juce::Component& window, std::function<void(juce::Graphics&, int)> draw, std::function<void(juce::Graphics&, int)> between)
        : owner(window), drawLayer(std::move(draw)), drawBetween(std::move(between)) {}
    ~PnordeLayers() override { if (onGone) onGone(); }
    std::function<void()> onGone;                                        // whoever takes them away: the window must forget them

    // A picture of a window that is opening or closing, or of the old colours.
    struct Ghost
    {
        enum Kind { opens = 0, closes, fades };
        juce::Image picture; juce::Rectangle<float> place; Kind kind = opens; double since = 0.0; double ms = 1.0;
        juce::Rectangle<float> frame; juce::Colour accent;               // corner brackets that close in on the window
        float at(double now) const noexcept { return juce::jlimit(0.0f, 1.0f, static_cast<float>((now - since) / ms)); }
        juce::Rectangle<int> area() const { return place.expanded(26.0f).getSmallestIntegerContainer(); }
    };
    void add(Ghost g) { ghosts.push_back(std::move(g)); }
    bool anyGhost() const noexcept { return !ghosts.empty(); }
    bool opening() const noexcept { for (const auto& g : ghosts) if (g.kind == Ghost::opens) return true; return false; }
    std::function<void(float)> onStart;                                  // a picture begins; how sharp the screen is
    std::function<void()> onEnd;
    std::function<PnordeOnePass::Sheet()> sheet;                         // HPPD and the glows, where the page is put together in one go
    bool glowsApart() const noexcept { return togetherNow; }             // then the glows are no part of a layer, and the dimmer belongs to the lanes
    static bool& inOnePass() noexcept { static bool on = true; return on; }      // Mac, Linux. Tests and the speed test compare it with what JUCE does by itself
    static bool& quickPainter() noexcept { static bool on = true; return on; }   // the same for PnordeQuickPainter.h
    void removeOpening() { ghosts.erase(std::remove_if(ghosts.begin(), ghosts.end(), [](const Ghost& g) { return g.kind == Ghost::opens; }), ghosts.end()); }
    void removeAllGhosts() { ghosts.clear(); }
    // Asks for new pictures where a window moves. true when one of them has arrived.
    bool moveGhosts(double now)
    {
        if (ghosts.empty()) return false;
        quietly([this] { for (const auto& g : ghosts) owner.repaint(g.area()); });
        const auto before = ghosts.size();
        ghosts.erase(std::remove_if(ghosts.begin(), ghosts.end(), [now](const Ghost& g) { return g.at(now) >= 1.0f; }), ghosts.end());
        return ghosts.size() != before;
    }
    // Repaints asked for in here mark only these layers as old: only(one(front) | one(light), ...).
    template <typename Work> void only(int which, Work&& work) { const juce::ScopedValueSetter<int> some(marked, which); work(); }
    // Repaints asked for in here show the window again, but nothing of it is drawn again.
    template <typename Work> void quietly(Work&& work) { only(0, std::forward<Work>(work)); }

    void paint(juce::Graphics& g) override
    {
        const float sharp = g.getInternalContext().getPhysicalPixelScaleFactor();
        const bool retro = PnordeGraphics::retro();
        const float scale = retro ? sharp / static_cast<float>(juce::jmax(1, static_cast<int>(sharp + 0.01f))) : sharp;      // TOASTER: 2 x 2 points of a fine screen are one
        const auto bounds = owner.getLocalBounds();
        if (bounds.isEmpty() || scale <= 0.0f) return;
        const juce::SoftwareImageType plain;                              // pictures in the usual memory: the processor can read and change every point
        native = g.getInternalContext().getPreferredImageTypeForTemporaryImages();
       #if JUCE_MAC
        byProcessor = true;
       #else
        byProcessor = native->getTypeID() == plain.getTypeID();
       #endif
        PnordeGraphics::byProcessor() = byProcessor;
        const bool together = byProcessor && !retro && inOnePass(), byHand = retro || together;      // byHand: PNORDE joins the layers, not JUCE
        const auto size = byHand ? (bounds.toFloat() * scale).getSmallestIntegerContainer() : bounds * scale;
        if (onStart) onStart(scale);
        if (retro != retroNow || together != togetherNow) { retroNow = retro; togetherNow = together; releaseResources(); }
        if (const bool tube = PnordeGraphics::crt(); tube != tubeNow) { tubeNow = tube; crt.clear(); for (auto& o : old) o.everything = true; }
        for (int i = 0; i < count; ++i)
        {
            auto& p = pictures[static_cast<size_t>(i)];
            if (p.isNull() || p.getBounds() != size)
            {
                p = juce::Image(i == back && !byHand ? juce::Image::RGB : juce::Image::ARGB, juce::jmax(1, size.getWidth()), juce::jmax(1, size.getHeight()), true,
                                byHand ? static_cast<const juce::ImageType&>(plain) : *native);
                p.setBackupEnabled(false);
                old[static_cast<size_t>(i)].everything = true;
                oldScreen.clear();
            }
            else if (auto data = p.getPixelData())
                if (auto* copy = data->getBackupExtensions(); copy != nullptr && copy->needsBackup() && !copy->canBackup()) { for (auto& o : old) o.everything = true; crt.clear(); }      // the graphics card is gone
        }
        const bool asked = std::exchange(askedFor, false);               // a Mac calls this once for each piece of a picture
        std::array<juce::RectangleList<int>, count> fresh;                // what is new in each layer
        for (int i = 0; i < count; ++i)
        {
            auto& pieces = fresh[static_cast<size_t>(i)];
            pieces = old[static_cast<size_t>(i)].take(bounds);            // a repaint from inside the drawing counts for the next picture
            if (pieces.isEmpty()) continue;
            ++drawn[static_cast<size_t>(i)];
            {
                std::optional<PnordeToaster::Painter> oldPainter; std::optional<PnordeQuickPainter> quick; std::optional<juce::Graphics> usual;
                auto& picture = pictures[static_cast<size_t>(i)];
                if (retro) { oldPainter.emplace(picture); usual.emplace(*oldPainter); }
                else if (together && quickPainter()) { quick.emplace(picture, &letters); usual.emplace(*quick); }
                else usual.emplace(picture);
                auto& into = *usual; auto& context = into.getInternalContext();
                // First the places, in whole points of the picture, then the size: the other way round JUCE makes a shape with
                // soft edges out of them, and everything that is drawn has to be cut with it.
                juce::RectangleList<int> places; for (const auto& piece : pieces) places.add(inPicture(piece, scale).getIntersection(size));
                context.clipToRectangleList(places);
                context.addTransform(juce::AffineTransform::scale(scale));
                if (i != back) { context.setFill(juce::Colours::transparentBlack); context.fillRect(bounds, true); context.setFill(juce::Colours::black); }
                drawLayer(into, i);
            }                                                              // the drawing is finished here: now it can be read
            if (tubeNow) crt.changed(i, pieces);
        }
        const auto fit = juce::AffineTransform::scale(static_cast<float>(bounds.getWidth()) / static_cast<float>(size.getWidth()),
                                                      static_cast<float>(bounds.getHeight()) / static_cast<float>(size.getHeight()));
        if (together)
        {
            std::optional<PnordeOnePass::Sheet> now; if (asked) now = sheet ? sheet() : PnordeOnePass::Sheet();
            onePass.show(g, pictures, fresh, now ? &*now : nullptr, scale, *native);
            const juce::Graphics::ScopedSaveState state(g);
            drawBetween(g, top);
        }
        else for (int i = 0; i < count; ++i)
        {
            g.setOpacity(1.0f);
            if (!retro) g.drawImageTransformed(pictures[static_cast<size_t>(i)], fit, false);
            else if (i == back) { joinAsOldScreen(fresh, scale, *native); showOldScreen(g, scale); }
            const juce::Graphics::ScopedSaveState state(g);
            drawBetween(g, i);
        }
        const double now = PnordeMotion::clock();
        for (const auto& ghost : ghosts) paintGhost(g, ghost, now);
        if (tubeNow) crt.paint(g, bounds, sharp, crtPainter());
        if (onEnd) onEnd();
    }
    // CRT SCREEN: its glow follows the page. Call it often. moves: HPPD is different in every picture.
    void followGlow(double now, bool moves)
    {
        if (!tubeNow || pictures[0].isNull() || native == nullptr) return;
        if (moves) crt.everywhere();
        static constexpr double every[PnordeGraphics::modeCount] { 50.0, 50.0, 66.0, 150.0, 100.0 };      // ms, for AUTO ... TOASTER
        Old together; together.everything = false;
        for (const auto& r : crt.follow(now, every[PnordeGraphics::level()], owner.getLocalBounds(), crtPainter(), [this](int i) -> const juce::Image& { return pictures[static_cast<size_t>(i)]; }, drawBetween)) together.add(r);
        quietly([&] { for (const auto& r : together.pieces) owner.repaint(r); });
    }
    bool invalidateAll() override { askedFor = true; for (int i = 0; i < count; ++i) if ((marked & (1 << i)) != 0) old[static_cast<size_t>(i)].everything = true; return true; }
    bool invalidate(const juce::Rectangle<int>& area) override
    {
        askedFor = true;
        // The background only changes with the size and the theme, and then the whole window is asked for.
        const bool whole = area.contains(owner.getLocalBounds());
        for (int i = 0; i < count; ++i) if ((marked & (1 << i)) != 0 && (i != back || whole)) old[static_cast<size_t>(i)].add(area.expanded(1));
        return true;
    }
    void releaseResources() override { askedFor = true; letters.clear(); for (auto& p : pictures) p = {}; oldScreen.clear(); for (auto& o : old) o.everything = true; crt.clear(); onePass.clear(); }
    int timesDrawn(int layer) const noexcept { return drawn[static_cast<size_t>(layer)]; }      // tests: how often it was really drawn
    int timesDrawn() const noexcept { int n = 0; for (const int d : drawn) n += d; return n; }

    // The places of one layer that have to be drawn again.
    struct Old
    {
        bool everything = true;
        std::vector<juce::Rectangle<int>> pieces;
        static double size(juce::Rectangle<int> r) noexcept { return static_cast<double>(r.getWidth()) * r.getHeight(); }
        void add(juce::Rectangle<int> r)
        {
            if (everything || r.isEmpty()) return;
            for (size_t i = 0; i < pieces.size();)
            {
                if (pieces[i].contains(r)) return;
                const auto both = pieces[i].getUnion(r);
                if (size(both) > 1.25 * (size(pieces[i]) + size(r)) + 400.0) { ++i; continue; }
                r = both; pieces[i] = pieces.back(); pieces.pop_back(); i = 0;      // the bigger piece may touch one that was too far away before
            }
            pieces.push_back(r);
            if (pieces.size() > mostPieces) { for (const auto& p : pieces) r = r.getUnion(p); pieces.assign(1, r); }
        }
        juce::RectangleList<int> take(juce::Rectangle<int> window)
        {
            juce::RectangleList<int> list;
            if (everything) list.add(window); else for (const auto& p : pieces) list.add(p.getIntersection(window));
            everything = false; pieces.clear();
            return list;
        }
    };

private:
    static constexpr size_t mostPieces = 64;                             // more pieces than this cost more than one big one

    // The points of the picture that belong to this part of the window. A little more than less.
    static juce::Rectangle<int> inPicture(juce::Rectangle<int> part, float scale) noexcept { return (part.toFloat() * scale).getSmallestIntegerContainer(); }

    // ---- TOASTER ----
    // Its tiles count in points of the PICTURE, so they fit without a gap at every interface size (75 % ... 150 %).
    static constexpr int tile = 256;
    static int tilesIn(int length) noexcept { return (length + tile - 1) / tile; }
    static juce::Rectangle<int> placeOf(int index, juce::Rectangle<int> picture) noexcept
    { const int across = tilesIn(picture.getWidth()); return juce::Rectangle<int>((index % across) * tile, (index / across) * tile, tile, tile).getIntersection(picture); }
    // Puts all layers together, where one of them is new, and gives them the colours of an old screen.
    void joinAsOldScreen(const std::array<juce::RectangleList<int>, count>& fresh, float scale, const juce::ImageType& type)
    {
        auto& mine = oldScreen;
        const auto area = pictures[back].getBounds();
        mine.resize(static_cast<size_t>(tilesIn(area.getWidth()) * tilesIn(area.getHeight())));
        for (size_t i = 0; i < mine.size(); ++i)
        {
            const auto place = placeOf(static_cast<int>(i), area);
            juce::RectangleList<int> parts;
            if (mine[i].isNull()) { mine[i] = PnordeTile::make(place.getWidth(), place.getHeight(), type); parts.add(place); }
            else for (const auto& pieces : fresh) for (const auto& piece : pieces) parts.add(inPicture(piece, scale).getIntersection(place));
            for (const auto& part : parts)
            {
                using Data = juce::Image::BitmapData;
                Data target(mine[i], part.getX() - place.getX(), part.getY() - place.getY(), part.getWidth(), part.getHeight(), Data::writeOnly);
                const auto source = [&](Layer layer) { return Data(pictures[static_cast<size_t>(layer)], part.getX(), part.getY(), part.getWidth(), part.getHeight()); };
                const Data ground = source(back), lanes = source(front), lights = source(light), names = source(top);
                for (int y = 0; y < part.getHeight(); ++y)
                    PnordeGraphics::join(target.getLinePointer(y), { ground.getLinePointer(y), lanes.getLinePointer(y), lights.getLinePointer(y), names.getLinePointer(y) }, part.getWidth());
                PnordeGraphics::oldScreen(target, part.getX(), part.getY());
            }
        }
    }
    // Shows it: the tiles that lie in the part of the window that is painted now.
    void showOldScreen(juce::Graphics& g, float scale) const
    {
        const juce::Graphics::ScopedSaveState state(g);
        g.setImageResamplingQuality(juce::Graphics::lowResamplingQuality);      // square points: nothing has to be smoothed
        for (size_t i = 0; i < oldScreen.size(); ++i)
        {
            const auto place = placeOf(static_cast<int>(i), pictures[back].getBounds());
            if (!g.clipRegionIntersects((place.toFloat() / scale).getSmallestIntegerContainer())) continue;
            g.drawImageTransformed(oldScreen[i], juce::AffineTransform::translation(static_cast<float>(place.getX()), static_cast<float>(place.getY())).scaled(1.0f / scale), false);
        }
    }
    // The picture of a window that opens, closes or changes. It is only a picture: the window itself is there at once.
    static void paintGhost(juce::Graphics& g, const Ghost& ghost, double now)
    {
        const float t = ghost.at(now);
        const juce::Graphics::ScopedSaveState state(g);
        float alpha = 1.0f, size = 1.0f, down = 0.0f;
        if (ghost.kind == Ghost::opens) { const float e = PnordeCurve::arrive().at(t); alpha = juce::jmin(1.0f, e * 1.25f); size = 0.955f + 0.045f * e; down = 12.0f * (1.0f - e); }
        else if (ghost.kind == Ghost::closes) { const float e = PnordeCurve::leave().at(t); alpha = 1.0f - e; size = 1.0f - 0.030f * e; down = 6.0f * e; }
        else alpha = 1.0f - PnordeCurve::glide().at(t);
        if (alpha <= 0.0f) return;
        const auto middle = ghost.place.getCentre();
        g.setOpacity(alpha);
        g.drawImageTransformed(ghost.picture, juce::AffineTransform::scale(ghost.place.getWidth() / static_cast<float>(juce::jmax(1, ghost.picture.getWidth())),
                                                                            ghost.place.getHeight() / static_cast<float>(juce::jmax(1, ghost.picture.getHeight())))
                                                  .translated(ghost.place.getX(), ghost.place.getY())
                                                  .scaled(size, size, middle.x, middle.y).translated(0.0f, down), false);
        if (ghost.kind != Ghost::opens || ghost.frame.isEmpty()) return;
        const float e = PnordeCurve::arrive().at(t);
        PnordeStyle::brackets(g, ghost.frame.expanded(3.0f + 20.0f * (1.0f - e)), ghost.accent.withAlpha(0.9f * (1.0f - t)), 22.0f, 2.0f);
    }

    juce::Component& owner;
    std::function<void(juce::Graphics&, int)> drawLayer, drawBetween;
    std::array<juce::Image, count> pictures;
    std::array<Old, count> old;
    std::vector<juce::Image> oldScreen;                                  // TOASTER: the finished page in tiles, row by row
    bool retroNow = false, tubeNow = false, togetherNow = false;
    PnordeCrt crt;
    PnordeOnePass onePass;                                               // Mac, Linux: the finished page
    PnordeLetters letters;                                               // Mac, Linux: the letters it is written with
    bool askedFor = true;                                                // somebody has called repaint() since the last picture
    std::unique_ptr<juce::ImageType> native;                             // the kind of picture that is shown fastest here
    bool byProcessor = false;                                            // Mac, Linux: the processor paints. Windows: the graphics card
    PnordeCrt::Painter crtPainter() const { return { byProcessor, byProcessor || retroNow, *native }; }      // TOASTER's layers can always be read
    std::vector<Ghost> ghosts;
    int marked = all;
    std::array<int, count> drawn {};
};
