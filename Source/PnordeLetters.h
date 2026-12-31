// ============================================================================
// PnordeLetters.h - v1.0.0 letters as finished masks (Mac and Linux)
// ============================================================================
// WHAT IT DOES
//   A number in a cell is written nine times: eight times dark for its outline, once bright. With all cells that is hundreds of
//   words in each picture. JUCE cuts every letter out of its shape each time. Here each letter is cut out once and kept as a
//   mask (how much of each point it covers). After that, writing it only means laying a colour through the mask.
// WHO USES IT
//   PnordeQuickPainter.h. Each window has its own (PnordeLayers.h), so they are gone when it closes.
// HOW IT WORKS
//   A Face is a font in one size. It has a mask for each letter, and because a letter can begin between two points of the
//   screen, up to `steps` of them.
// BE CAREFUL
//   The shapes come from JUCE, so a letter looks as if JUCE had drawn it. Letters with colours of their own (emoji) are left to it.
// ============================================================================
#pragma once
#include <juce_graphics/juce_graphics.h>
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

class PnordeLetters
{
public:
    static constexpr int steps = 8;                                      // places within a point where a letter can begin
    struct Letter { juce::Rectangle<int> place; std::vector<std::uint8_t> strength; };      // place: counted from the point where it is written

    class Face
    {
    public:
        Face(juce::Typeface::Ptr font, float size, float width) : typeface(std::move(font)), height(size), stretch(width) {}
        bool is(const juce::Typeface* font, float size, float width) const noexcept { return typeface.get() == font && height == size && stretch == width; }
        // The mask of a letter. nullptr: JUCE has to draw this one.
        const Letter* find(int number, int step)
        {
            const int key = number * steps + step;
            if (const auto found = letters.find(key); found != letters.end()) return found->second.get();
            if (letters.size() > 4000) letters.clear();
            return letters.emplace(key, make(number, step)).first->second.get();
        }
    private:
        // JUCE goes through the shape of a letter and calls these for everything that is covered.
        struct Cutter
        {
            Letter& letter; size_t row = 0;
            void put(int x, int level) noexcept { x -= letter.place.getX(); if (x >= 0 && x < letter.place.getWidth()) letter.strength[row + static_cast<size_t>(x)] = static_cast<std::uint8_t>(level); }
            void setEdgeTableYPos(int y) noexcept { row = static_cast<size_t>((y - letter.place.getY()) * letter.place.getWidth()); }
            void handleEdgeTablePixel(int x, int level) noexcept { put(x, level); }
            void handleEdgeTablePixelFull(int x) noexcept { put(x, 255); }
            void handleEdgeTableLine(int x, int width, int level) noexcept { while (--width >= 0) put(x++, level); }
            void handleEdgeTableLineFull(int x, int width) noexcept { handleEdgeTableLine(x, width, 255); }
        };
        std::unique_ptr<Letter> make(int number, int step) const
        {
            const auto layers = typeface->getLayersForGlyph(number, juce::AffineTransform::scale(height * stretch, height));
            auto letter = std::make_unique<Letter>();
            if (layers.empty()) return letter;                           // a space
            const auto* shape = std::get_if<juce::ColourLayer>(&layers.front().layer);
            if (layers.size() > 1 || shape == nullptr || shape->colour) return nullptr;
            auto edges = shape->clip;
            const int right = juce::jmax(0, 1 - edges.getMaximumBounds().getX());      // left of 0 JUCE counts wrongly, and a "j" reaches there
            edges.translate(static_cast<float>(right) + static_cast<float>(step) / static_cast<float>(steps), 0);
            if (edges.getMaximumBounds().isEmpty()) return letter;
            letter->place = edges.getMaximumBounds().withTrimmedRight(-1);      // one more: it may have moved to the right
            letter->strength.assign(static_cast<size_t>(letter->place.getWidth() * letter->place.getHeight()), 0);
            Cutter cutter { *letter }; edges.iterate(cutter);
            letter->place.translate(-right, 0);
            return letter;
        }
        juce::Typeface::Ptr typeface; float height, stretch;
        std::unordered_map<int, std::unique_ptr<Letter>> letters;
    };

    // scale: from the window to the picture.
    Face& face(const juce::Font& font, float scale)
    {
        const auto typeface = font.getTypefacePtr(); const float size = font.getHeightInPoints() * scale, width = font.getHorizontalScale();
        for (auto& f : faces) if (f->is(typeface.get(), size, width)) return *f;
        if (faces.size() >= 80) faces.clear();                           // the window has had many sizes
        faces.push_back(std::make_unique<Face>(typeface, size, width));
        return *faces.back();
    }
    void clear() { faces.clear(); }

private:
    std::vector<std::unique_ptr<Face>> faces;
};
