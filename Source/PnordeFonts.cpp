// ============================================================================
// PnordeFonts.cpp - loads the fonts, and remembers how texts are laid out
// ============================================================================
// WHAT IT DOES
//   The functions of PnordeFonts.h. It is a file of its own because the font data is large: this way the compiler reads it once.
//   draw() keeps the layout of texts it has drawn before. That makes the window much faster.
// WHO USES IT
//   Everything that draws text, through PnordeFonts.h.
// BE CAREFUL
//   The fonts belong to the open windows and go with the last one (see PnordeFonts.h).
// ============================================================================
#include "PnordeFonts.h"
#include "PnordeAccess.h"
#include "PnordeFontChakraPetch.h"
#include "PnordeFontJetBrainsMono.h"
#include "AudiowideEmbedded.h"
#include <map>
#include <unordered_map>

namespace PnordeFonts
{
namespace
{
juce::Typeface::Ptr load(const unsigned char* data, int size)
{
    return juce::Typeface::createSystemTypefaceFor(data, static_cast<size_t>(size));
}

const std::vector<juce::String>& fallbacks()
{
    static const std::vector<juce::String> names {
        "Bahnschrift", "Segoe UI Symbol", "Segoe UI" };
    return names;
}

// All six faces, loaded together on first use (message thread only).
struct Faces
{
    juce::Typeface::Ptr medium, semi, bold, monoMedium, monoBold, logo;
};

// Plain pointer and counter on purpose: nothing here has a destructor, so
// nothing font-related runs while Windows unloads the plug-in file.
Faces* faces = nullptr;
int holders = 0;

Faces& get()
{
    if (faces == nullptr)
        faces = new Faces {
            load(PnordeFontChakraPetch::medium, PnordeFontChakraPetch::mediumSize),
            load(PnordeFontChakraPetch::semiBold, PnordeFontChakraPetch::semiBoldSize),
            load(PnordeFontChakraPetch::bold, PnordeFontChakraPetch::boldSize),
            load(PnordeFontJetBrainsMono::medium, PnordeFontJetBrainsMono::mediumSize),
            load(PnordeFontJetBrainsMono::bold, PnordeFontJetBrainsMono::boldSize),
            load(AudiowideEmbedded::fontData, AudiowideEmbedded::fontSize) };
    return *faces;
}

// Ready-made fonts by face and size (v0.11.0): the grid asks for the same few
// hundreds of times per frame. Plain pointers for the reason given above.
using FontKey = std::pair<const void*, float>;
std::map<FontKey, juce::Font>* fontCache = nullptr;

// A font in this size. Letters it does not have come from the computer.
juce::Font make(juce::Typeface::Ptr face, float size)
{
    const auto build = [&]
    {
        return juce::Font(juce::FontOptions().withTypeface(face)
                                             .withHeight(juce::jmax(1.0f, size))
                                             .withFallbacks(fallbacks()));
    };
    if (!juce::MessageManager::existsAndIsCurrentThread()) return build();
    if (fontCache == nullptr) fontCache = new std::map<FontKey, juce::Font>();
    const FontKey key { face.get(), size };
    if (const auto found = fontCache->find(key); found != fontCache->end()) return found->second;
    if (fontCache->size() > 600) fontCache->clear();   // e.g. after dragging the window size
    return fontCache->emplace(key, build()).first->second;
}

struct LayoutKey
{
    juce::Font font; juce::String text; float width, height; int flags, lines; float scale; bool big = PnordeAccess::now().bigText;
    bool operator==(const LayoutKey& o) const
    {
        return width == o.width && height == o.height && flags == o.flags && lines == o.lines && big == o.big
            && juce::exactlyEqual(scale, o.scale) && text == o.text && font == o.font;
    }
};
struct LayoutHash
{
    size_t operator()(const LayoutKey& k) const noexcept
    {
        auto mix = static_cast<size_t>(k.text.hashCode64());
        for (float f : { k.width, k.height, k.scale, k.font.getHeight() })
            mix = mix * 1099511628211ull + static_cast<size_t>(juce::roundToInt(f * 64.0f));
        return mix * 31u + static_cast<size_t>(k.flags * 8 + k.lines);
    }
};
std::unordered_map<LayoutKey, juce::GlyphArrangement, LayoutHash>* layouts = nullptr;

template <typename Build>
void drawRemembered(juce::Graphics& g, LayoutKey key, juce::Point<float> origin, Build build)
{
    if (layouts == nullptr) layouts = new std::unordered_map<LayoutKey, juce::GlyphArrangement, LayoutHash>();
    auto found = layouts->find(key);
    if (found == layouts->end())
    {
        if (layouts->size() >= 4096) layouts->clear();
        juce::GlyphArrangement made;
        build(made, key);
        found = layouts->emplace(std::move(key), std::move(made)).first;
    }
    found->second.draw(g, juce::AffineTransform::translation(origin.x, origin.y));
}

// v0.23.1, bigger text (PnordeAccess.h): the font for this text, as big as its place allows. Small letters grow most.
juce::Font grown(const LayoutKey& k, int mostLines)
{
    const float size = k.font.getHeight(), most = size < 9.5f ? 1.4f : size < 12.5f ? 1.3f : size < 17.0f ? 1.2f : 1.1f;
    if (!k.big || k.width <= 1.0f || k.height <= 1.0f) return k.font;
    std::vector<float> widths;
    for (const auto& line : juce::StringArray::fromLines(k.text)) widths.push_back(juce::GlyphArrangement::getStringWidth(k.font, line));
    float word = 0.0f;                                                   // no word may be cut in two
    if (mostLines > 1) for (const auto& w : juce::StringArray::fromTokens(k.text, " \n", "")) word = juce::jmax(word, juce::GlyphArrangement::getStringWidth(k.font, w));
    for (float by = most; by > 1.03f; by -= 0.05f)
    {
        const int room = mostLines <= 1 ? (size * by <= k.height * 1.12f ? 1 : 0) : juce::jmin(mostLines, static_cast<int>(k.height / (size * by) + 0.02f));
        int lines = 0;
        for (float w : widths) lines += w * by <= k.width - 1.0f ? 1 : static_cast<int>(std::ceil(w * by * 1.12f / k.width));
        if (lines <= room && word * by <= k.width) return k.font.withHeight(size * by);
    }
    return k.font;
}
}

Lifetime::Lifetime() { ++holders; }

Lifetime::~Lifetime()
{
    // Last window closed: hand the fonts back now, while JUCE is running.
    if (--holders == 0 && faces != nullptr)
    {
        delete layouts;   layouts = nullptr;
        delete fontCache; fontCache = nullptr;
        delete faces;
        faces = nullptr;
    }
}

juce::Typeface::Ptr uiTypeface(Weight weight)
{
    auto& f = get();
    return weight == Weight::bold ? f.bold
         : weight == Weight::medium ? f.medium : f.semi;
}

juce::Font ui(float size, Weight weight)
{
    return make(uiTypeface(weight), size);
}

juce::Font mono(float size, bool bold)
{
    auto& f = get();
    return make(bold ? f.monoBold : f.monoMedium, size);
}

juce::Typeface::Ptr audiowide()
{
    return get().logo;
}
}

namespace PnordeText
{
void draw(juce::Graphics& g, const juce::String& text, juce::Rectangle<float> area,
          juce::Justification justification, bool ellipsesIfTooBig)
{
    if (text.isEmpty() || !g.clipRegionIntersects(area.getSmallestIntegerContainer())) return;
    if (!juce::MessageManager::existsAndIsCurrentThread())
    { g.drawText(text, area, justification, ellipsesIfTooBig); return; }
    PnordeFonts::drawRemembered(g, { g.getCurrentFont(), text, area.getWidth(), area.getHeight(),
                                     justification.getFlags(), ellipsesIfTooBig ? -1 : -2, 0.0f }, area.getPosition(),
        [](juce::GlyphArrangement& a, const PnordeFonts::LayoutKey& k)
        {
            a.addCurtailedLineOfText(PnordeFonts::grown(k, 1), k.text, 0.0f, 0.0f, k.width, k.lines == -1);
            a.justifyGlyphs(0, a.getNumGlyphs(), 0.0f, 0.0f, k.width, k.height, juce::Justification(k.flags));
        });
}

// Text that gets narrower, then smaller, until it fits into its place.
void fitted(juce::Graphics& g, const juce::String& text, juce::Rectangle<int> area,
            juce::Justification justification, int maximumLines, float minimumHorizontalScale)
{
    if (text.isEmpty() || area.isEmpty() || !g.clipRegionIntersects(area)) return;
    if (!juce::MessageManager::existsAndIsCurrentThread())
    { g.drawFittedText(text, area, justification, maximumLines, minimumHorizontalScale); return; }
    PnordeFonts::drawRemembered(g, { g.getCurrentFont(), text, float(area.getWidth()), float(area.getHeight()),
                                     justification.getFlags(), maximumLines, minimumHorizontalScale }, area.getPosition().toFloat(),
        [](juce::GlyphArrangement& a, const PnordeFonts::LayoutKey& k)
        {
            const auto font = PnordeFonts::grown(k, juce::jmax(1, k.lines));      // a grown text breaks its lines, it is never squeezed
            a.addFittedText(font, k.text, 0.0f, 0.0f, k.width, k.height,
                            juce::Justification(k.flags), k.lines, font.getHeight() > k.font.getHeight() ? 1.0f : k.scale);
        });
}

int rememberedLayouts() { return PnordeFonts::layouts == nullptr ? 0 : static_cast<int>(PnordeFonts::layouts->size()); }
}
