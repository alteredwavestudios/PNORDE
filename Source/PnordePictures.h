// ============================================================================
// PnordePictures.h - v0.24.0 small remembered pictures of soft colours
// ============================================================================
// WHAT IT DOES
//   A colour gradient (a halo, a fading tail, the soft shade of a lane) is slow to make: the graphics card needs about
//   75 times longer for it than for a picture it already has. Halos are needed dozens of times for every picture of the
//   window. So each of them is made once, small and in full strength, and then only drawn: bigger, paler, elsewhere.
//
// WHO USES IT
//   PnordeLights::cellHalo(), PnordeStyle::laser(), PnordeLaneVisual::laneBackdrop() and the chord cells.
//
// HOW IT WORKS
//   light(), tail() and shade() look for the picture in a list. If it is not there, it is painted point by point.
//   The strength is NOT part of the picture: the caller sets it with the opacity, so a fading light needs one picture.
//   The list belongs to all PNORDEs that are open (juce::SharedResourcePointer) and goes away with the last one.
//
// HOW TO CHANGE IT
//   side: how many points a light has. Lights are soft, 64 is plenty.
//
// BE CAREFUL
//   Only for the window's thread. A colour that changes with every picture must be rounded to a few steps first,
//   otherwise the list fills up (then it is emptied and starts again, which is slow but never wrong).
// ============================================================================
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <cmath>
#include <map>
#include <tuple>
#include "PnordeGraphics.h"
#include "PnordeToaster.h"

class PnordePictures final
{
public:
    using Shared = juce::SharedResourcePointer<PnordePictures>;
    static constexpr int side = 64;
    static constexpr size_t most = 600;

    // A round light: full strength in the middle, `knee` of it at `where` (0..1 of the way out), nothing at the edge.
    struct Glow
    {
        juce::Point<float> centre; float radius = 0.0f; juce::Colour colour; float strength = 0.0f, knee = 0.2f, where = 0.33f;      // strength: of its middle
        juce::Rectangle<float> area() const { return juce::Rectangle<float>(radius * 2.0f, radius * 2.0f).withCentre(centre); }
        bool operator==(const Glow& o) const noexcept { return centre == o.centre && radius == o.radius && colour == o.colour && strength == o.strength && knee == o.knee && where == o.where; }
    };
    // How much of it is left so far away from the middle (0 = the middle, 1 = the edge).
    static float left(float out, float knee, float where) noexcept
    { return out >= 1.0f ? 0.0f : out < where ? 1.0f + (knee - 1.0f) * out / where : knee * (1.0f - out) / (1.0f - where); }
    // The picture of such a light in full strength. It is made once and then only drawn, larger or smaller.
    const juce::Image& light(juce::Colour colour, float knee, float where)
    {
        return find({ 0, colour.withAlpha(1.0f).getARGB(), static_cast<juce::uint32>(juce::roundToInt(knee * 1000.0f)), juce::roundToInt(where * 1000.0f) }, [&]
        {
            juce::Image image(juce::Image::ARGB, side, side, true);
            juce::Image::BitmapData data(image, juce::Image::BitmapData::writeOnly);
            const float half = side * 0.5f;
            for (int y = 0; y < side; ++y) for (int x = 0; x < side; ++x)
            {
                const float out = std::hypot(static_cast<float>(x) + 0.5f - half, static_cast<float>(y) + 0.5f - half) / half;
                data.setPixelColour(x, y, colour.withAlpha(left(out, knee, where)));
            }
            return image;
        });
    }
    // Draws such a light. strength: how strong its middle is.
    void drawLight(juce::Graphics& g, const Glow& l) { drawLight(g, l.centre, l.radius, l.colour, l.strength, l.knee, l.where); }
    void drawLight(juce::Graphics& g, juce::Point<float> centre, float radius, juce::Colour colour, float strength, float knee, float where)
    {
        if (PnordeGraphics::retro()) { stampLight(g, centre, radius, colour, strength, knee, where); return; }
        g.setOpacity(juce::jlimit(0.0f, 1.0f, strength));
        g.drawImageTransformed(light(colour, knee, where), juce::AffineTransform::scale(2.0f * radius / static_cast<float>(side)).translated(centre.x - radius, centre.y - radius));
    }
    // v1.0.0 TOASTER: the same light as a sprite with big points. It lies on whole points of the page.
    void stampLight(juce::Graphics& g, juce::Point<float> centre, float radius, juce::Colour colour, float strength, float knee, float where)
    {
        if (strength < 0.03f) return;
        const int across = juce::jlimit(4, 120, juce::roundToInt(2.0f * radius / static_cast<float>(PnordeToaster::fat))), frame = PnordeToaster::frameOf(strength);
        const auto& sprite = find({ 3, PnordeGraphics::oldColour(colour.withAlpha(1.0f)).getARGB(), static_cast<juce::uint32>(juce::roundToInt(knee * 1000.0f) * 1000 + juce::roundToInt(where * 1000.0f)), across * 10 + frame }, [&]
        { return PnordeToaster::glow(PnordeGraphics::oldColour(colour.withAlpha(1.0f)), across, frame, knee, where); });
        const int half = across * PnordeToaster::fat / 2;
        g.setOpacity(1.0f);
        g.drawImageTransformed(sprite, juce::AffineTransform::translation(static_cast<float>(juce::roundToInt(centre.x) - half), static_cast<float>(juce::roundToInt(centre.y) - half)));
    }
    // From nothing (left) to full strength (right).
    void drawTail(juce::Graphics& g, juce::Rectangle<float> area, juce::Colour colour, float strength)
    {
        if (PnordeGraphics::byProcessor() && !PnordeGraphics::retro())   // every row is the same there, so it needs no picture
        {
            g.setGradientFill({ colour.withAlpha(0.0f), area.getX(), 0.0f, colour.withAlpha(juce::jlimit(0.0f, 1.0f, strength)), area.getRight(), 0.0f, false });
            g.fillRect(area);
            return;
        }
        const auto& image = find({ 1, colour.withAlpha(1.0f).getARGB(), 0, 0 }, [&]
        {
            juce::Image made(juce::Image::ARGB, 32, 4, true);
            juce::Image::BitmapData data(made, juce::Image::BitmapData::writeOnly);
            for (int y = 0; y < 4; ++y) for (int x = 0; x < 32; ++x) data.setPixelColour(x, y, colour.withAlpha((static_cast<float>(x) + 0.5f) / 32.0f));
            return made;
        });
        g.setOpacity(juce::jlimit(0.0f, 1.0f, strength));
        g.drawImageTransformed(image, juce::AffineTransform::scale(area.getWidth() / 32.0f, area.getHeight() / 4.0f).translated(area.getX(), area.getY()));
    }
    // A shade from one colour at the top to another at the bottom, to fill something with that is as high as `area`.
    juce::FillType shade(juce::Rectangle<float> area, juce::Colour top, juce::Colour bottom)
    {
        if (PnordeGraphics::retro()) return top.interpolatedWith(bottom, 0.5f);      // TOASTER: one plain colour, as an old computer did it
        // The processor paints such a shade quickly by itself, because each row has only one colour. A repeated picture is five
        // times slower there, and gets edges on a Mac (seen by test_v2400_smooth.cpp).
        if (PnordeGraphics::byProcessor()) return juce::ColourGradient(top, area.getX(), area.getY(), bottom, area.getX(), area.getBottom(), false);
        const int rows = juce::jlimit(2, 2048, juce::roundToInt(std::ceil(area.getHeight())));
        const auto& image = find({ 2, top.getARGB(), bottom.getARGB(), rows }, [&]
        {
            juce::Image made(juce::Image::ARGB, 4, rows + 2, true);      // one more row at both ends, so that top and bottom never mix
            juce::Image::BitmapData data(made, juce::Image::BitmapData::writeOnly);
            for (int y = 0; y < rows + 2; ++y)
            {
                const float t = juce::jlimit(0.0f, 1.0f, (static_cast<float>(y) - 0.5f) / static_cast<float>(rows));
                const auto mix = [t](float a, float b) { return a + (b - a) * t; };
                const auto colour = juce::Colour::fromFloatRGBA(mix(top.getFloatRed(), bottom.getFloatRed()), mix(top.getFloatGreen(), bottom.getFloatGreen()),
                                                                mix(top.getFloatBlue(), bottom.getFloatBlue()), mix(top.getFloatAlpha(), bottom.getFloatAlpha()));
                for (int x = 0; x < 4; ++x) data.setPixelColour(x, y, colour);
            }
            return made;
        });
        const float high = area.getHeight() / static_cast<float>(rows);
        return { image, juce::AffineTransform::scale(1.0f, high).translated(area.getX(), area.getY() - high) };
    }
    size_t remembered() const noexcept { return pictures.size(); }       // tests

private:
    using Key = std::tuple<int, juce::uint32, juce::uint32, int>;
    template <typename Make> const juce::Image& find(const Key& key, Make&& make)
    {
        if (const auto known = pictures.find(key); known != pictures.end()) return known->second;
        if (pictures.size() >= most) pictures.clear();
        return pictures.emplace(key, make()).first->second;
    }
    std::map<Key, juce::Image> pictures;
};
