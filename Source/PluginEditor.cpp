// ============================================================================
// PluginEditor.cpp - the main window
// ============================================================================
// WHAT IT DOES
//   Draws the lanes, the header and the footer, reacts to the mouse and the keyboard, and
//   opens the pop-up windows. It never makes MIDI itself: it writes values into the engine
//   (PluginProcessor) and shows what the engine reports back.
//
//   CHAPTERS, from top to bottom
//     colour themes and fonts - small drawing helpers - the pop-up windows (EXPRESS, strum
//     editor, feel, lane directions, settings, chord editor, preferences) - undo and redo -
//     the constructor (creates every control) - where everything sits (…Bounds, …Top, cell) -
//     resized() - paint and its parts - the timer - mouse - tooltips - opening the windows -
//     presets - lane menus - applying COMPOSITION, RHYTHM and GENERATE - themes (look and
//     feel) - STRUM lane - drag to the DAW
//
//   The windows with a file of their own are included in the middle of this one:
//     PnordeComposerPanel.inl (COMPOSITION), PnordeRhythmPanel.inl (RHYTHM), PnordeHelpPanel.inl
// WHO USES IT
//   the DAW creates one PolyrhythmMIDIEditor each time the plugin window opens.
// HOW TO CHANGE IT
//   to move something, look for its ...Bounds() or ...Top() function: painting and mouse
//   clicks both ask it, so they can never disagree. Wrap a change the user makes in
//   beginEdit() ... finishEdit() and UNDO works by itself.
// BE CAREFUL
//   everything here runs on the DAW's own window thread. A slow paint() makes the whole DAW
//   feel slow. Repaint small areas (repaintColumn, repaintRail), not the whole window.
// Words and the big picture: docs/SOURCE_GUIDE.md
// ============================================================================

#include "PluginEditor.h"
#include "PnordeVoiceLeading.h"    // v0.12.0: + PnordeTheory.h and PnordeProgression.h
#include "PnordeSongBook.h"        // v0.15.0: progressions by mood, what real songs do next
#include "PnordeShapeBook.h"       // v0.15.0: the shapes every guitarist learns, and their names
#include "PnordeShutdownTrace.h"
#include <array>
#include "PnordeLaneHover.h"
#include "PnordeMidiExport.h"   // v0.9.6 DRAG MIDI / .mid drop
#include "PnordeProjectVersion.h"
#include "PnordeUIViewport.h"
#include "PnordeStrumEdit.h"
#include "PnordeDiagramView.h"
#include "PnordeCompositionApply.h"
#include "PnordeFonts.h"
#include "PnordeLayoutGeometry.h"
#include "PnordeLights.h"
#include "PnordeChordNaming.h"
#include "PnordeChordBuilder.h"
#include "PnordeChordBuilderState.h"
#include "PnordeChordExtensions.h"
#include "PnordeAdvancedVoicings.h"
#include "PnordeChordColumns.h"
#include "PnordeVisualPolicy.h"
#include "PnordePresetFormat.h"
#include "PnordeFactoryPresets.h"
#include "PnordeCompositionEngine.h"
#include "PnordeBand.h"
#include "PnordeRhythm.h"
#include "PnordeMess.h"             // v0.23.0: FCK MY SH*T UP
#include "PnordeWildRolls.h"        // v0.24.1: DIGITAL HARDCORE, the RATCHET lane
#include "PnordeRhythmLine.h"       // v0.21.0: a melody or a bass line on its hits
#include "PnordeEuclidLanes.h"
#include "PnordePlayback.h"
#include "PnordeChordClock.h"
#include "PnordePatternLibrary.h"
#include "PnordeSafeCC.h"
#include "PnordeGlobalReverse.h"
#include "PnordeStyle.h"
#include "PnordeInterfaceSize.h"
#include "PnordePractice.h"
#include "PnordeFingering.h"           // v0.21.0: which string, fret and finger
#include "PnordeStarterSongs.h"
#include <cmath>
#include <limits>
#include <utility>
#include <vector>

namespace
{
// One colour theme. Every colour in the window comes from here; add a theme at the END of themes[].
struct ThemeDefinition
{
    const char* name;
    juce::Colour paper, cream, middle, ink, coral, blue, sage, lavender, amber, teal, pink, cyan;
};
// Original palettes, inspired by seasonal Japanese art, lacquer, textiles and neon streets.
const ThemeDefinition themeTable[] = {
    // v0.9.1: themes 0-11 recoloured from traditional Japanese colours
    // (dento-shoku). IDs and names unchanged, so saved projects keep their theme.
    // Shironeri paper, sakura and taikou blush, kon ink; kobai, gunjo, rokusho, fuji, yamabuki, asagi, nadeshiko
    {"Sakura Haze", juce::Colour(0xffFCF8F0), juce::Colour(0xffF9E6E6), juce::Colour(0xffF3C3CB), juce::Colour(0xff1F2A44), juce::Colour(0xffD9466F), juce::Colour(0xff3F63B0), juce::Colour(0xff24936E), juce::Colour(0xff7E6FBF), juce::Colour(0xffD8920F), juce::Colour(0xff1E93A6), juce::Colour(0xffCC7FA0), juce::Colour(0xff00A3AF)},
    // Aizome: kon, hanada and kachi blues; sangosho, sora, byakuroku, fuji, kuchinashi, mizuasagi, toki
    {"Indigo Rain", juce::Colour(0xff0F2540), juce::Colour(0xff173556), juce::Colour(0xff2B5F75), juce::Colour(0xffF6F2E6), juce::Colour(0xffF17C67), juce::Colour(0xff58B2DC), juce::Colour(0xffA8D8B9), juce::Colour(0xffA59ACA), juce::Colour(0xffF6C555), juce::Colour(0xff66BAB7), juce::Colour(0xffEEA9A9), juce::Colour(0xffA5DEE4)},
    // Tea ceremony: kinari, urayanagi, yanagizome; akane, hanada, moegi, kikyo, kohaku, rokusho, umemurasaki
    {"Matcha Silk", juce::Colour(0xffEFEBD8), juce::Colour(0xffD9DFC4), juce::Colour(0xffB5CAA0), juce::Colour(0xff1F3326), juce::Colour(0xffC24A3C), juce::Colour(0xff2E6E8E), juce::Colour(0xff5E8A2A), juce::Colour(0xff6A4C9C), juce::Colour(0xffB8681F), juce::Colour(0xff1C8063), juce::Colour(0xffA8497A), juce::Colour(0xff2FA4A0)},
    // Festival lanterns: shojohi, botan, kin, ruri against night murasaki
    {"Neon Matsuri", juce::Colour(0xff1D0F1E), juce::Colour(0xff3A1730), juce::Colour(0xff6E2440), juce::Colour(0xffFFF6E8), juce::Colour(0xffFF4B2B), juce::Colour(0xff51A8DD), juce::Colour(0xff9BD46A), juce::Colour(0xffA884E0), juce::Colour(0xffFFB11B), juce::Colour(0xff2DC6A2), juce::Colour(0xffE04A9F), juce::Colour(0xff6FD3F0)},
    // Washi lantern: kinari, torinoko, araishu; koi shu, hanada, aoni, umemurasaki, kohaku, mizuasagi, toki
    {"Koi Lantern", juce::Colour(0xffF7EEDD), juce::Colour(0xffEFD9B4), juce::Colour(0xffF3B48E), juce::Colour(0xff3F2A22), juce::Colour(0xffD9431B), juce::Colour(0xff2B6F8E), juce::Colour(0xff5F8545), juce::Colour(0xff8E5C8A), juce::Colour(0xffC0701E), juce::Colour(0xff2F8F89), juce::Colour(0xffCF6E7A), juce::Colour(0xff1A9EB0)},
    // Ink and moonlight: sumi, keshizumi, namari; kokiake, ainezumi, urayanagi, fujinezumi, kuchinashi, seiji
    {"Sumi Moon", juce::Colour(0xff1C1C1C), juce::Colour(0xff343434), juce::Colour(0xff55534E), juce::Colour(0xffECE9DF), juce::Colour(0xffD2675E), juce::Colour(0xff7D9FB8), juce::Colour(0xffB5CAA0), juce::Colour(0xffA69ABD), juce::Colour(0xffD9B560), juce::Colour(0xff69B0AC), juce::Colour(0xffC4A19F), juce::Colour(0xffA5DEE4)},
    // Kihada and tamago yellows; benihi, ruri, wakana, kikyo, yamabuki, rokusho, kobai, sora
    {"Yuzu Pop", juce::Colour(0xffFFF9E0), juce::Colour(0xffFCEFB4), juce::Colour(0xffF7D27A), juce::Colour(0xff3A2E45), juce::Colour(0xffE9501F), juce::Colour(0xff2E64B3), juce::Colour(0xff4F9A2E), juce::Colour(0xff7D5CB8), juce::Colour(0xffD98A00), juce::Colour(0xff1E9A82), juce::Colour(0xffD9577E), juce::Colour(0xff1F9CCF)},
    // Plum dusk: kurobeni, ebizome, umemurasaki; kobai, benifuji, byakuroku, fuji, kuchinashi, toki
    {"Ume Shadow", juce::Colour(0xff2A1626), juce::Colour(0xff4A2342), juce::Colour(0xff7A3A63), juce::Colour(0xffFBE8EA), juce::Colour(0xffEF7A98), juce::Colour(0xff8FA3E0), juce::Colour(0xffA8D8B9), juce::Colour(0xffC3A3DA), juce::Colour(0xffF6C555), juce::Colour(0xff7CCFC4), juce::Colour(0xffF4B3C2), juce::Colour(0xffA5DEE4)},
    // Tetsukon night with karakurenai, ruri, wakatake, fuji, yamabuki and botan signs
    {"Shibuya Neon", juce::Colour(0xff160F31), juce::Colour(0xff2E2052), juce::Colour(0xff5D2A6B), juce::Colour(0xffFBEFF5), juce::Colour(0xffFF3F78), juce::Colour(0xff4D8FE8), juce::Colour(0xff6FE0A0), juce::Colour(0xffB38CFF), juce::Colour(0xffFFB11B), juce::Colour(0xff33D6D0), juce::Colour(0xffFF5FB4), juce::Colour(0xff7FE6FF)},
    // Fukamidori and tokiwa greens; sangosho, sora, wakana, fuji, kuchinashi, seiji, sakura
    {"Matcha Vapor", juce::Colour(0xff0F2419), juce::Colour(0xff1E3B2C), juce::Colour(0xff2C5E43), juce::Colour(0xffF2F4E6), juce::Colour(0xffF17C67), juce::Colour(0xff7FC1E4), juce::Colour(0xffA5D98A), juce::Colour(0xffA99BD8), juce::Colour(0xffF6C555), juce::Colour(0xff7FD1C1), juce::Colour(0xffF4A7B9), juce::Colour(0xffA5DEE4)},
    // Temple night: kachi and konjo; torii shu, gunjo, moegi, kikyo, kin gold, asagi, nadeshiko
    {"Asakusa Night", juce::Colour(0xff0E1A2F), juce::Colour(0xff1E2C48), juce::Colour(0xff3A3561), juce::Colour(0xffFFF5E1), juce::Colour(0xffF0603A), juce::Colour(0xff6E90D6), juce::Colour(0xffA3C06B), juce::Colour(0xffA089D6), juce::Colour(0xffE8C15A), juce::Colour(0xff3FB5C0), juce::Colour(0xffE9A3BD), juce::Colour(0xff8FD6E6)},
    // Ebicha and bengara dusk; benihi, hanada, yanagizome, umemurasaki, yamabuki, mizuasagi, toki
    {"Koi Sunset", juce::Colour(0xff2E1A1F), juce::Colour(0xff4F2A2C), juce::Colour(0xff8A4038), juce::Colour(0xffFFF1DC), juce::Colour(0xffFF6B3D), juce::Colour(0xff7FA9C9), juce::Colour(0xffA7C584), juce::Colour(0xffC79BC2), juce::Colour(0xffFFB11B), juce::Colour(0xff6CC9C0), juce::Colour(0xffF7B3B0), juce::Colour(0xffA5DEE4)},
    // v0.7.7: appended "cybernetic" palettes (IDs 12-15). Near-black glass
    // with saturated signal colours; existing IDs 0-11 are untouched.
    // Order: name, paper, cream, middle, ink, coral, blue, sage, lavender, amber, teal, pink, cyan.
    {"Ghost Grid",   juce::Colour(0xff07090F), juce::Colour(0xff0E1420), juce::Colour(0xff151D2E), juce::Colour(0xffDDE8F5), juce::Colour(0xffFF3D7F), juce::Colour(0xff3D8BFF), juce::Colour(0xff3DFFB0), juce::Colour(0xffA67CFF), juce::Colour(0xffFFB23D), juce::Colour(0xff00E5FF), juce::Colour(0xffFF6AD5), juce::Colour(0xff00F0FF)},
    {"Phosphor",     juce::Colour(0xff040A06), juce::Colour(0xff0A1710), juce::Colour(0xff10261A), juce::Colour(0xffC8FFD8), juce::Colour(0xffFF6B4A), juce::Colour(0xff4AC8FF), juce::Colour(0xff39FF7A), juce::Colour(0xffB8A6FF), juce::Colour(0xffFFD23F), juce::Colour(0xff2BF5C8), juce::Colour(0xffFF7FB0), juce::Colour(0xff7BFFE0)},
    {"Chrome Dusk",  juce::Colour(0xff121316), juce::Colour(0xff1D1F24), juce::Colour(0xff2A2D34), juce::Colour(0xffECEFF4), juce::Colour(0xffFF5A36), juce::Colour(0xff6FA8FF), juce::Colour(0xff9BE564), juce::Colour(0xffC39BFF), juce::Colour(0xffFFA726), juce::Colour(0xff3FD8D0), juce::Colour(0xffFF7AA8), juce::Colour(0xff59E3FF)},
    {"Ice Circuit",  juce::Colour(0xff06122A), juce::Colour(0xff0B1E3F), juce::Colour(0xff123060), juce::Colour(0xffEAF6FF), juce::Colour(0xffFF5E7A), juce::Colour(0xff5AB0FF), juce::Colour(0xff63F2C1), juce::Colour(0xff9F8CFF), juce::Colour(0xffFFD166), juce::Colour(0xff3FF0FF), juce::Colour(0xffFF8FE0), juce::Colour(0xffB0F4FF)}
};
constexpr int themeCount = static_cast<int>(sizeof(themeTable) / sizeof(themeTable[0]));

// v0.23.1: a theme as the wishes of ACCESSIBILITY (PnordeAccess.h) want it. Without a wish: exactly the one in the table.
static ThemeDefinition adapted(ThemeDefinition t)
{
    const auto& wish = PnordeAccess::now();
    const bool dark = t.paper.getPerceivedBrightness() < 0.5f;
    juce::Colour ThemeDefinition::* const signs[] { &ThemeDefinition::coral, &ThemeDefinition::blue, &ThemeDefinition::sage, &ThemeDefinition::lavender,
                                                    &ThemeDefinition::amber, &ThemeDefinition::teal, &ThemeDefinition::pink, &ThemeDefinition::cyan };
    if (wish.safeColours) for (int i = 0; i < 8; ++i) t.*signs[i] = PnordeAccess::safe(i, dark);
    if (wish.contrast)
    {
        const auto ground = dark ? juce::Colours::black : juce::Colours::white, ink = dark ? juce::Colours::white : juce::Colours::black;
        t.paper = t.paper.interpolatedWith(ground, 0.72f); t.cream = t.cream.interpolatedWith(ground, 0.55f); t.middle = t.middle.interpolatedWith(ground, 0.30f); t.ink = ink;
        for (auto sign : signs)
            for (int i = 0; i < 20 && PnordeStyle::contrast(t.*sign, t.paper) < 4.5f; ++i) t.*sign = (t.*sign).interpolatedWith(ink, 0.08f);
    }
    return t;
}
// v1.0.0, TOASTER: the same theme in colours an old screen has, so plain areas stay plain.
static ThemeDefinition rounded(ThemeDefinition t)
{
    if (PnordeGraphics::retro())
        for (auto part : { &ThemeDefinition::paper, &ThemeDefinition::cream, &ThemeDefinition::middle, &ThemeDefinition::ink, &ThemeDefinition::coral, &ThemeDefinition::blue,
                           &ThemeDefinition::sage, &ThemeDefinition::lavender, &ThemeDefinition::amber, &ThemeDefinition::teal, &ThemeDefinition::pink, &ThemeDefinition::cyan })
            t.*part = PnordeGraphics::oldColour(t.*part);
    return t;
}
// The themes as they are shown. They change in place, so a window that holds one of them sees its new colours.
struct ThemeShelf
{
    const ThemeDefinition& operator[](int i) const { return both(0)[i]; }
    // Before TOASTER has rounded it. The lanes look for their hues here, so every mode gives them the same ones.
    const ThemeDefinition& exact(int i) const { return both(1)[i]; }
    int indexOf(const ThemeDefinition& t) const { const auto* first = &(*this)[0]; return &t >= first && &t < first + themeCount ? static_cast<int>(&t - first) : -1; }
private:
    static const ThemeDefinition* both(int which)
    {
        static ThemeDefinition shown[2][themeCount]; static int made = 0;
        if (made != PnordeAccess::revision())
        { made = PnordeAccess::revision(); for (int k = 0; k < themeCount; ++k) { shown[1][k] = adapted(themeTable[k]); shown[0][k] = rounded(shown[1][k]); } }
        return shown[which];
    }
};
const ThemeShelf themes {};
// The small credit line in the footer: a label and a name in two fonts.
struct PnordeCreditLockup
{
    juce::Rectangle<float> label, word;
    juce::Font labelFont { juce::FontOptions() }, wordFont { juce::FontOptions() };
    float wordWidth = 0.0f;
};
// The SINGLE colour order for every conventional lane. All five editor
// paint/layout passes use this palette, rather than repeating hue arrays.
// Changing a colour here updates its cell, label, clock dial, animation,
// hover outline and secondary control together across every PNORDE theme.
static std::array<juce::Colour, 21> pnordeNormalLaneColours(
    const ThemeDefinition& theme) noexcept
{
    // v0.9.1: every lane gets its OWN colour. SEQ, PITCH, VELOCITY, OCTAVE,
    // SLIDE and AFTERTOUCH keep the theme's own pigments; GATE LENGTH, the
    // eight MACROs and the CC lanes take the hues farthest from everything
    // already on screen (including CHORD and PROGRAM), borrowing saturation
    // and brightness from the theme's nearest pigment so they still belong.
    // Computed once per theme on the message thread.
    static std::array<std::array<juce::Colour, 21>, 64> cache {};
    static std::array<bool, 64> ready {};
    static int madeFor = 0;                                              // v0.23.1: ACCESSIBILITY can change the themes
    const int index = themes.indexOf(theme);
    const auto& t = index >= 0 ? themes.exact(index) : theme;
    const auto slot = static_cast<size_t>(juce::jlimit(0, 63, index));
    if (madeFor != PnordeAccess::revision()) { madeFor = PnordeAccess::revision(); ready.fill(false); }
    if (index >= 0 && ready[slot]) return cache[slot];
    std::array<juce::Colour, 21> out {};
    const juce::Colour pigments[] { t.coral, t.blue, t.sage, t.lavender, t.amber, t.teal, t.pink, t.cyan };
    const bool darkTheme = t.paper.getPerceivedBrightness() < 0.5f;
    if (PnordeAccess::now().safeColours)
    {   // v0.23.1: only the eight safe colours. The second and third round are paler, so no two neighbours look alike.
        for (size_t i = 0; i < out.size(); ++i)
            out[i] = PnordeGraphics::shown(pigments[i % 8].interpolatedWith(t.ink, 0.10f * static_cast<float>(i / 8)));
        if (index >= 0) { cache[slot] = out; ready[slot] = true; }
        return out;
    }
    std::vector<float> used;
    const auto take = [&](int lane, juce::Colour c) { out[static_cast<size_t>(lane)] = c; used.push_back(c.getHue()); };
    take(0, t.coral); take(1, t.blue); take(2, t.sage);
    take(4, t.amber); take(5, t.teal); take(6, t.pink);
    used.push_back(t.lavender.getHue());                                    // PROGRAM
    used.push_back(t.cyan.interpolatedWith(t.sage, 0.16f).getHue());        // CHORD
    const auto hueGap = [](float a, float b) { const float d = std::abs(a - b); return juce::jmin(d, 1.0f - d); };
    const int order[] { 3, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20 };
    for (int n = 0; n < 15; ++n)
    {
        const int lane = order[n];
        float bestHue = 0.0f, bestGap = -1.0f;
        for (int k = 0; k < 360; ++k)
        {
            const float hue = static_cast<float>(k) / 360.0f;
            float gap = 1.0f;
            for (float u : used) gap = juce::jmin(gap, hueGap(hue, u));
            // Prefer a clear change from the lane drawn just above.
            if (lane > 0 && out[static_cast<size_t>(lane - 1)] != juce::Colour())
                gap += 0.35f * juce::jmin(0.12f, hueGap(hue, out[static_cast<size_t>(lane - 1)].getHue()));
            if (gap > bestGap + 1.0e-6f) { bestGap = gap; bestHue = hue; }
        }
        const juce::Colour* nearest = &pigments[0];
        for (const auto& p : pigments)
            if (hueGap(p.getHue(), bestHue) < hueGap(nearest->getHue(), bestHue)) nearest = &p;
        float sat = juce::jlimit(0.30f, 0.95f, nearest->getSaturation());
        float bri = juce::jlimit(0.35f, 1.0f, nearest->getBrightness());
        // Cycle three tones (dark themes: base / pale / vivid; light themes:
        // base / deep / soft) so lanes of neighbouring hues still read apart.
        if (n % 3 == 1)
        {
            if (darkTheme) { sat *= 0.50f; bri = juce::jmin(1.0f, bri * 1.12f); }
            else { sat = juce::jmin(1.0f, sat * 1.18f); bri *= 0.72f; }
        }
        else if (n % 3 == 2)
        {
            if (darkTheme) { sat = juce::jmin(1.0f, sat * 1.35f); bri *= 0.92f; }
            else { sat *= 0.62f; bri = juce::jmin(1.0f, bri * 1.08f); }
        }
        take(lane, juce::Colour::fromHSV(bestHue, sat, bri, 1.0f));
    }
    for (auto& c : out) c = PnordeGraphics::shown(c);
    if (index >= 0) { cache[slot] = out; ready[slot] = true; }
    return out;
}


const char* names[] {"SEQ", "PITCH", "VELOCITY", "GATE LENGTH", "OCTAVE", "SLIDE", "AFTERTOUCH", "MACRO 1", "MACRO 2", "MACRO 3", "MACRO 4", "MACRO 5", "MACRO 6", "MACRO 7", "MACRO 8", "MOD WHEEL", "EXPRESSION PEDAL", "VIBRATO", "PAN", "SUSTAIN PEDAL", "MIDI CHANNEL SELECT"};
const char* divisionsText[] {"1/32","1/16","1/8","1/4","1/2","1","2","4","8","16","32"};
// Preserve the CC lane's identity at the midpoint while showing cool-to-hot glide.
juce::Colour glideColour(juce::Colour laneColour, float amount)
{
    amount = juce::jlimit(0.0f, 1.0f, amount);
    const auto cool = juce::Colour(0xff3A9BD5);
    const auto hot = juce::Colour(0xffE65E47);
    if (amount < 0.5f)
        return cool.interpolatedWith(laneColour, amount * 2.0f);
    return laneColour.interpolatedWith(hot, (amount - 0.5f) * 2.0f);
}

// v0.9.3: one grouped SCALE menu, used by the SCALE dial and COMPOSITION.
// Item id = scale index + idOffset.
static void pnordeAddScaleMenu(juce::PopupMenu& menu, int current, int idOffset)
{
    const auto add = [&](juce::PopupMenu& m, int index)
    { m.addItem(index + idOffset, PnordeScales::names[index], true, index == current); };
    juce::PopupMenu common, pent, jazz, world, maqam, makam, asia;
    for (int i : {1, 2, 3, 4, 22, 12, 23, 5, 0}) add(common, i);
    for (int i : {14, 15, 16, 6, 7}) add(pent, i);
    for (int i : {8, 11, 9, 24, 25, 26, 27, 28, 29}) add(jazz, i);
    for (int k = 0; k < PnordeTunings::catalogueCount; ++k)
    {
        const int index = PnordeTunings::catalogueFirst + k;
        if (!PnordeTunings::isTuned(index)) continue;   // a reserved number
        const int divisions = PnordeTunings::divisionsOf(index);
        add(divisions == 12 ? jazz : divisions == 24 ? maqam : divisions == 53 ? makam : asia, index);
    }
    for (int i : {17, 18, 19, 20, 21, 10, 30, 31}) add(world, i);
    menu.addSubMenu("Major / minor / modes", common);
    menu.addSubMenu("Pentatonic & blues", pent);
    menu.addSubMenu("Jazz & chromatic", jazz);
    menu.addSubMenu("World (piano keys)", world);
    menu.addSubMenu("Arabic maqamat (quarter tones)", maqam);
    menu.addSubMenu("Turkish makamlar (commas)", makam);
    menu.addSubMenu("Slendro-like / Thai-like", asia);
    add(menu, 13);   // Free (0.1 semitone steps)
}

// The normal text font at this size.
juce::Font font(float size, bool bold = false)
{
    return PnordeFonts::ui(size, bold);
}

// v0.7.7: lane headers use embedded Chakra Petch Bold with HUD letter-spacing
// (previously Orbitron-if-installed, else Bahnschrift SemiCondensed).
juce::Font laneLabelFont(float size)
{
    auto chosen = PnordeFonts::ui(size, PnordeFonts::Weight::bold);
    chosen.setExtraKerningFactor(0.07f);
    return chosen;
}

// Shared value-bar geometry prevents the dark-mode light mask from drifting
// away from the underlying cell fill as layout/parameter types change.
const juce::String& stepNumberLabel(int zeroBasedIndex)
{
    static const auto labels = []
    {
        std::array<juce::String, 128> texts;
        for (int i = 0; i < 128; ++i) texts[static_cast<size_t>(i)] = juce::String(i + 1);
        return texts;
    }();
    return labels[static_cast<size_t>(juce::jlimit(0, 127, zeroBasedIndex))];
}

// The coloured part of a cell. PITCH and OCTAVE grow from the middle, all others from below.
juce::Rectangle<float> parameterFillBounds(int row, juce::Rectangle<float> outer,
                                             float proportion, int optionalType)
{
    const auto inner = outer.reduced(2.0f);
    const float f = juce::jlimit(0.0f, 1.0f, proportion);
    const float height = inner.getHeight() *
        ((row == 1 || row == 4) ? std::abs(f - 0.5f) * 2.0f : f);
    if (row == 1 || row == 4)
    {
        const float mid = inner.getCentreY();
        return f >= 0.5f
            ? juce::Rectangle<float>(inner.getX(), mid - height * 0.5f,
                                     inner.getWidth(), height * 0.5f)
            : juce::Rectangle<float>(inner.getX(), mid,
                                     inner.getWidth(), height * 0.5f);
    }
    if (optionalType == 4)
    {
        const float mid = inner.getCentreX();
        const float x = inner.getX() + inner.getWidth() * f;
        return {juce::jmin(mid, x), inner.getY(), std::abs(x - mid), inner.getHeight()};
    }
    return {inner.getX(), inner.getBottom() - height, inner.getWidth(), height};
}
}

// Self-contained gear panel. Only message-thread controls live here;
// processor MIDI/clock state remains atomic and the audio callback unchanged.
// Dismiss-on-click-away JUCE callouts, never on the audio thread.
// The Bandcamp address is SELECTABLE TEXT, not an actionable hyperlink.
// v0.6.15: Popups are owned by the plugin editor itself. Unlike a native
// CallOutBox their layers/shadows cannot overdraw the Ableton host window.
class PnordeOverlayHost final : public juce::Component
{
public:
    // v0.7.8: every contained panel (CHORD, RHYTHM, Composition, Help,
    // Settings, Preferences, Probability, Direction...) is a floating window:
    //   * drag it by its top strip (any non-interactive area within 40 px),
    //     double-click that strip to re-centre;
    //   * it casts a soft drop shadow and a hairline frame;
    //   * the rest of the editor is NOT dimmed, so the background (including
    //     DARKNESS) looks the same with or without a popup.
    // Positions are editor-only and are kept across editor resizes.
    PnordeOverlayHost(std::unique_ptr<juce::Component> panel,
                      juce::Rectangle<int> requested, std::function<void()> onClose,
                      std::function<void()> beforeClose = {})
        : body(std::move(panel)), anchor(requested), close(std::move(onClose)),
          closingCallback(std::move(beforeClose))
    {
        setInterceptsMouseClicks(true, true);
        addAndMakeVisible(*body);
        body->addMouseListener(this, true);
    }
    ~PnordeOverlayHost() override
    {
        if (body != nullptr) body->removeMouseListener(this);
    }
    // Kept for API compatibility: v0.7.8 no longer dims the editor behind a
    // panel, so callers' backdrop values are ignored.
    void setBackdropOpacity(float) {}
    std::function<bool(const juce::MouseEvent&)> beside;      // v0.25.0: a click beside the window. true = it was meant for something, do not close
    juce::Rectangle<int> getPanelBounds() const { return body->getBounds(); }
    juce::Component* getContent() const { return body.get(); }

    void paint(juce::Graphics& g) override
    {
        const auto r = body->getBounds();
        juce::DropShadow(juce::Colours::black.withAlpha(0.42f), 28, {0, 10}).drawForRectangle(g, r);
        juce::DropShadow(juce::Colours::black.withAlpha(0.30f), 6, {0, 2}).drawForRectangle(g, r);
    }
    void paintOverChildren(juce::Graphics& g) override
    {
        const auto r = body->getBounds().toFloat();
        g.setColour(juce::Colours::white.withAlpha(0.16f));
        g.drawRect(r.expanded(1.0f), 1.0f);
        // Grip: three short bars centred on the drag strip.
        const float cx = r.getCentreX(), y = r.getY() + 5.0f;
        g.setColour(juce::Colours::white.withAlpha(dragHover || dragging ? 0.55f : 0.22f));
        for (int i = -1; i <= 1; ++i)
            g.fillRoundedRectangle(cx - 9.0f + (i + 1) * 7.0f, y, 4.0f, 2.0f, 1.0f);
    }
    void resized() override
    {
        constexpr int margin = 12;
        const int width = juce::jmin(body->getWidth(), juce::jmax(100, getWidth() - 2 * margin));
        const int height = juce::jmin(body->getHeight(), juce::jmax(100, getHeight() - 2 * margin));
        int left, top;
        if (userMoved)
        {
            left = body->getX();
            top = body->getY();
        }
        else
        {
            left = anchor.getCentreX() - width / 2;
            top = anchor.getBottom() + 8;
        }
        left = juce::jlimit(margin, juce::jmax(margin, getWidth() - width - margin), left);
        top = juce::jlimit(margin, juce::jmax(margin, getHeight() - height - margin), top);
        body->setBounds(left, top, width, height);
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        if (e.eventComponent == this)
        {
            if (body->getBounds().contains(e.getPosition()) || (beside && beside(e))) return;
            if (close) close();
            return;
        }
        dragging = isDragStrip(e);
        if (dragging)
        {
            dragStart = body->getPosition();
            mouseStart = e.getScreenPosition();
        }
    }
    void mouseDrag(const juce::MouseEvent& e) override
    {
        if (!dragging || e.eventComponent == this) return;
        const auto delta = e.getScreenPosition() - mouseStart;
        constexpr int margin = 4;
        const int x = juce::jlimit(margin, juce::jmax(margin, getWidth() - body->getWidth() - margin),
                                   dragStart.x + delta.x);
        const int y = juce::jlimit(margin, juce::jmax(margin, getHeight() - body->getHeight() - margin),
                                   dragStart.y + delta.y);
        if (body->getPosition() != juce::Point<int>(x, y))
        {
            body->setTopLeftPosition(x, y);
            userMoved = true;
            repaint();
        }
    }
    void mouseUp(const juce::MouseEvent&) override
    {
        if (dragging) { dragging = false; repaint(); }
    }
    void mouseMove(const juce::MouseEvent& e) override
    {
        const bool over = e.eventComponent != this && isDragStrip(e);
        if (over != dragHover) { dragHover = over; repaint(body->getBounds().withHeight(14)); }
    }
    void mouseExit(const juce::MouseEvent& e) override
    {
        if (dragHover && e.eventComponent == body.get()) { dragHover = false; repaint(); }
    }
    void mouseDoubleClick(const juce::MouseEvent& e) override
    {
        if (e.eventComponent == this || !isDragStrip(e)) return;
        userMoved = false;
        anchor = getLocalBounds().withSizeKeepingCentre(1, 1).translated(0, -body->getHeight() / 2 - 8);
        resized();
        repaint();
    }
    // Finalise recording before Undo is committed and before panel destruction.
    void finalizeBeforeClose()
    {
        if (closingCallback) { auto cb = std::move(closingCallback); cb(); }
    }
private:
    // Only the top strip of the panel, and only where the press did not
    // land on an interactive control (buttons, lists, editors, sliders...).
    bool isDragStrip(const juce::MouseEvent& e) const
    {
        const auto local = e.getEventRelativeTo(body.get()).getPosition();
        if (local.y < 0 || local.y >= dragStripHeight) return false;
        for (auto* c = e.eventComponent; c != nullptr && c != body.get(); c = c->getParentComponent())
            if (dynamic_cast<juce::Button*>(c) || dynamic_cast<juce::Slider*>(c) ||
                dynamic_cast<juce::ComboBox*>(c) || dynamic_cast<juce::TextEditor*>(c) ||
                dynamic_cast<juce::ListBox*>(c) || dynamic_cast<juce::ScrollBar*>(c))
                return false;
        return true;
    }
    static constexpr int dragStripHeight = 40;
    std::unique_ptr<juce::Component> body;
    juce::Rectangle<int> anchor;
    std::function<void()> close, closingCallback;
    juce::Point<int> dragStart, mouseStart;
    bool dragging = false, dragHover = false, userMoved = false;
};

// ============================================================================
// Shared checkbox of the RHYTHM and COMPOSITION windows
// ============================================================================
// A theme-aware checkbox drawn at full contrast even on the palest themes.
// JUCE's default tick was too faint when the translucent panel was pale.
class PnordeGeneratorToggle final : public juce::ToggleButton
{
public:
    explicit PnordeGeneratorToggle(const juce::String& label) : juce::ToggleButton(label) {}
    void setThemeColours(juce::Colour foreground, juce::Colour accent)
    { ink=foreground; highlight=accent; repaint(); }
    void paintButton(juce::Graphics& g, bool hovered, bool pressed) override
    {
        const auto square=juce::Rectangle<float>(5.0f, (getHeight()-17.0f)/2.0f, 17.0f,17.0f);
        g.setColour(getToggleState() ? highlight : ink.withAlpha(0.15f));
        g.fillRoundedRectangle(square, 3.5f);
        g.setColour(hovered || pressed ? highlight.brighter(0.2f) : ink.withAlpha(0.85f));
        g.drawRoundedRectangle(square,3.5f, getToggleState()?1.7f:1.9f);
        if(getToggleState())
        {
            juce::Path check;
            check.startNewSubPath(9.0f, getHeight()*0.52f);
            check.lineTo(12.5f,getHeight()*0.65f);
            check.lineTo(19.0f,getHeight()*0.34f);
            g.setColour(highlight.contrasting(1.0f));
            g.strokePath(check, juce::PathStrokeType(2.3f));
        }
        g.setFont(font(12.0f,true));
        g.setColour(ink);
        PnordeText::fitted(g, getButtonText(),27,0,getWidth()-29,getHeight(),
                         juce::Justification::centredLeft,1);
    }
private:
    juce::Colour ink=juce::Colours::black, highlight=juce::Colours::mediumpurple;
};

// Move a floating editor panel by grabbing its header. Positions are stored
// only in the editor, NOT in the song or host automation. A dragged window is
// always clamped to the parent overlay so its Close button stays reachable.
struct PnordeFloatingHeaderDrag
{
    juce::Point<int> mouseStartScreen{};
    juce::Rectangle<int> startBounds{};
    bool dragging=false;

    void mouseDown(juce::Component& panel,const juce::MouseEvent& e) noexcept
    {
        dragging=e.getPosition().y>=0 && e.getPosition().y<72;
        if(dragging)
        {
            mouseStartScreen=e.getScreenPosition();
            startBounds=panel.getBounds();
        }
    }
    void mouseDrag(juce::Component& panel,const juce::MouseEvent& e) noexcept
    {
        if(!dragging)return;
        auto* parent=panel.getParentComponent();
        if(parent==nullptr)return;
        const auto delta=e.getScreenPosition()-mouseStartScreen;
        const int maxX=juce::jmax(0,parent->getWidth()-panel.getWidth());
        const int maxY=juce::jmax(0,parent->getHeight()-panel.getHeight());
        panel.setTopLeftPosition(
            juce::jlimit(0,maxX,startBounds.getX()+delta.x),
            juce::jlimit(0,maxY,startBounds.getY()+delta.y));
    }
    void mouseUp() noexcept {dragging=false;}
    void mouseDoubleClick(juce::Component& panel,const juce::MouseEvent& e) noexcept
    {
        if(e.getPosition().y>=72)return;
        if(auto* parent=panel.getParentComponent())
            panel.setTopLeftPosition(juce::jmax(0,(parent->getWidth()-panel.getWidth())/2),
                                     juce::jmax(0,(parent->getHeight()-panel.getHeight())/2));
        dragging=false;
    }
};

#include "PnordeHelpPanel.inl"     // v0.11.0: the "?" window
// The GENRE list, grouped by family (COMPOSITION and RHYTHM). Item ids = PnordeBand::Genre + 1.
static void pnordeFillGenres(juce::ComboBox& box)
{
    using namespace PnordeBand;
    struct Family { const char* name; std::vector<int> genres; };
    std::vector<Family> families {
        { "GROOVE / SOUL / DISCO", { Funk, Soul, RnB, Gospel, HipHop, Disco } },
        { "POP / ROCK", { Pop, Ballad, JPop, JRock, Rock, Blues, Metal, MathRock, ProgRock, PsychRock, PostPunk, Ska } },
        { "ELECTRONIC", { EDM, House, Techno } },
        { "JAZZ", { Jazz, Bossa } },
        { "CLASSICAL / ORCHESTRAL / FILM", { Classical, Orchestral, Cinematic } },
        { "WORLD", { AfroCuban, Flamenco, Highlife } } };
    // v0.12.0: the pages of PnordeGenreBook.h bring their own shelf.
    for (int g = tableGenres; g < genreCount; ++g)
    {
        const juce::String shelf(PnordeGenreBook::page(g).shelf);
        auto f = std::find_if(families.begin(), families.end(), [&](const Family& x) { return shelf == x.name; });
        if (f == families.end()) f = families.insert(families.begin() + 2, Family { PnordeGenreBook::page(g).shelf, {} });
        f->genres.push_back(g);
    }
    for (const auto& f : families) { box.addSectionHeading(f.name); for (int g : f.genres) box.addItem(genreName(g), g + 1); }
    jassert(box.getNumItems() == genreCount);
}
#include "PnordeChordStrip.inl"      // v0.14.0: the arrows on a chord; v0.25.2: the UNDO and REDO buttons
#include "PnordeRhythmPanel.inl"   // v0.11.0: the RHYTHM window (one generator instead of three)

#include "PnordeChordZoom.inl"       // v0.13.0: the big picture next to the mouse
#include "PnordeGuide.inl"           // v0.13.0: a window that explains itself, one part after the other
#include "PnordeNotice.inl"          // v0.13.1: a message you must not miss
#include "PnordeRhythmPicker.inl"    // v0.13.0: every strum pattern as a picture, to choose from
#include "PnordeComposerPanel.inl"   // v0.12.0: the COMPOSITION window (chords, strum, voices, melody, learn)
#include "PnordeExpressPanel.inl"    // v0.13.0: EXPRESS (chords that move) and OUTPUT (how notes reach your synth)
#include "PnordeAccessPanel.inl"     // v0.23.1: the ACCESSIBILITY window

// ================================================================
// v0.9.7 HUMAN FEEL PANEL (STRUM cell menu, COMPOSITION FEEL)
// ================================================================
// Six controls instead of one HUMAN amount. Each can be AUTO (-1: follows
// HUMAN exactly as before). Changes are heard at once (state-only setting).
class PnordeFeelPanel final : public juce::Component
{
public:
    std::function<void()> onClose;
    // The FEEL window: a preset, and one slider for each of its values.
    PnordeFeelPanel(const ThemeDefinition& theme, PolyrhythmMIDIProcessor& p)
        : palette(theme), processor(p)
    {
        setSize(560, 452);
        setOpaque(false);
        for (int i = 0; i < PnordeFeel::presetCount; ++i) presets.addItem(PnordeFeel::preset(i).name, i + 1);
        presets.addItem("CUSTOM (your own settings)", 100);
        presets.setColour(juce::ComboBox::backgroundColourId, palette.paper);
        presets.setColour(juce::ComboBox::textColourId, palette.ink);
        presets.setColour(juce::ComboBox::outlineColourId, palette.teal);
        presets.onChange = [this]
        {
            const int id = presets.getSelectedId();
            if (id >= 1 && id <= PnordeFeel::presetCount) { processor.setHumanFeel(PnordeFeel::preset(id - 1).values); sync(); }
        };
        addAndMakeVisible(presets);
        static const char* tips[PnordeFeel::fieldCount] {
            "TIMING: how far each note lands behind the grid (slow drift + a little jitter). AUTO = the HUMAN amount.",
            "VELOCITY: accents by beat (the one, on-beats, light off-16ths) and note-to-note loudness variation.",
            "ROLL: how much each strum's speed changes stroke to stroke (+-50% at 100). No two strums alike.",
            "STROKE SHAPE: the first strings struck land hardest, the end of the stroke thins out (real strums do).",
            "UPSTROKE CATCH: upstrokes catch fewer strings - 0 = all of them, 100 = only the top three.",
            "LAY BACK: a steady 0-30 ms behind the beat (PNORDE plays live, so it never lands early)." };
        for (int f = 0; f < PnordeFeel::fieldCount; ++f)
        {
            auto& s = sliders[static_cast<size_t>(f)];
            s.setRange(-1.0, PnordeFeel::fieldMax(f), 1.0);
            s.setSliderStyle(juce::Slider::LinearHorizontal);
            s.setTextBoxStyle(juce::Slider::TextBoxRight, false, 58, 22);
            s.textFromValueFunction = [f](double v) { return v < 0.0 ? juce::String("AUTO") : juce::String(juce::roundToInt(v)) + (f == PnordeFeel::layBack ? " ms" : ""); };
            s.valueFromTextFunction = [](const juce::String& t) { return t.trim().equalsIgnoreCase("AUTO") ? -1.0 : t.getDoubleValue(); };
            s.setTooltip(tips[f]);
            const auto accent = f < 2 ? palette.amber : f < 4 ? palette.coral : palette.lavender;
            s.setColour(juce::Slider::trackColourId, accent);
            s.setColour(juce::Slider::thumbColourId, accent.brighter(0.3f));
            s.setColour(juce::Slider::backgroundColourId, palette.middle);
            s.setColour(juce::Slider::textBoxBackgroundColourId, palette.paper);
            s.setColour(juce::Slider::textBoxTextColourId, palette.ink);
            s.setColour(juce::Slider::textBoxOutlineColourId, accent);
            s.onValueChange = [this, f]
            {
                auto v = processor.getHumanFeel();
                v[static_cast<size_t>(f)] = juce::roundToInt(sliders[static_cast<size_t>(f)].getValue());
                processor.setHumanFeel(v);
                const int found = PnordeFeel::findPreset(processor.getHumanFeel());
                presets.setSelectedId(found >= 0 ? found + 1 : 100, juce::dontSendNotification);
                repaint();
            };
            addAndMakeVisible(s);
        }
        close.setButtonText("CLOSE");
        close.onClick = [this] { if (onClose) onClose(); };
        allAuto.setButtonText("ALL AUTO");
        allAuto.onClick = [this] { processor.setHumanFeel(PnordeFeel::automatic); sync(); };
        for (auto* b : { &close, &allAuto })
        {
            b->setColour(juce::TextButton::buttonColourId, palette.middle);
            b->setColour(juce::TextButton::textColourOffId, palette.ink);
            addAndMakeVisible(*b);
        }
        sync();
    }
    void resized() override
    {
        presets.setBounds(120, 62, 412, 28);
        for (int f = 0; f < PnordeFeel::fieldCount; ++f) sliders[static_cast<size_t>(f)].setBounds(176, 112 + f * 40, 356, 26);
        allAuto.setBounds(28, 404, 120, 28);
        close.setBounds(412, 404, 120, 28);
    }
    void paint(juce::Graphics& g) override
    {
        const auto frame = getLocalBounds().toFloat().reduced(2.0f);
        g.setColour(palette.paper.withAlpha(0.97f));
        g.fillRoundedRectangle(frame, 14.0f);
        g.setColour(palette.teal);
        g.drawRoundedRectangle(frame, 14.0f, 2.0f);
        g.setColour(palette.amber); g.fillRoundedRectangle(19, 19, 5, 33, 2);
        g.setColour(palette.ink); g.setFont(font(21, true));
        PnordeText::draw(g, "HUMAN FEEL", 35, 18, 300, 32, juce::Justification::centredLeft);
        g.setFont(font(10.5f));
        PnordeText::draw(g, "How the chords are played: STRUM lane, own-clock chords, DRAG MIDI", 220, 18, 312, 32, juce::Justification::centredRight);
        g.setColour(palette.teal); g.setFont(font(11, true));
        PnordeText::draw(g, "PRESET", 28, 62, 90, 28, juce::Justification::centredLeft);
        for (int f = 0; f < PnordeFeel::fieldCount; ++f)
        {
            g.setColour(f < 2 ? palette.amber : f < 4 ? palette.coral : palette.lavender);
            PnordeText::draw(g, PnordeFeel::fieldName(f), 28, 112 + f * 40, 146, 26, juce::Justification::centredLeft);
        }
        const int found = PnordeFeel::findPreset(processor.getHumanFeel());
        g.setColour(palette.ink.withAlpha(0.8f)); g.setFont(font(10));
        PnordeText::fitted(g, found >= 0 ? juce::String(PnordeFeel::preset(found).about)
                                    : juce::String("Your own feel. AUTO controls follow the HUMAN amount (")
                                      + juce::String(processor.getStrumHumanise()) + ").",
                         160, 352, 372, 40, juce::Justification::topLeft, 3);
    }
private:
    const ThemeDefinition palette;
    PolyrhythmMIDIProcessor& processor;
    juce::ComboBox presets;
    std::array<juce::Slider, PnordeFeel::fieldCount> sliders;
    juce::TextButton close, allAuto;
    void sync()
    {
        const auto v = processor.getHumanFeel();
        for (int f = 0; f < PnordeFeel::fieldCount; ++f) sliders[static_cast<size_t>(f)].setValue(v[static_cast<size_t>(f)], juce::dontSendNotification);
        const int found = PnordeFeel::findPreset(v);
        presets.setSelectedId(found >= 0 ? found + 1 : 100, juce::dontSendNotification);
        repaint();
    }
};

// v0.25.0 BY TIME SIGNATURE: a submenu with the strums that are written in 3/4, 5/4, 7/8 and so on, each instrument
// under its own name, the one you play first. add(menu, strum) puts one in and says whether it did.
// The menus of the STRUM lane and the STRUM EDITOR use it; the list in COMPOSITION has its TIME box.
template <typename Add>
static void pnordeStrumsByTime(juce::PopupMenu& menu, int instrumentFirst, Add&& add)
{
    juce::PopupMenu times;
    for (int meter : { PnordeMeter::m34, PnordeMeter::m54, PnordeMeter::m68, PnordeMeter::m78, PnordeMeter::m98, PnordeMeter::m128 })
    {
        juce::PopupMenu list;
        std::vector<int> families { instrumentFirst };
        for (int f : { int(PnordeStrum::guitar), int(PnordeStrum::piano), int(PnordeStrum::keys), int(PnordeStrum::ukulele), int(PnordeStrum::banjo), int(PnordeStrum::mandolin),
                       int(PnordeStrum::oud), int(PnordeStrum::harp), int(PnordeStrum::bowed), int(PnordeStrum::arp) }) if (f != instrumentFirst) families.push_back(f);
        int found = 0;
        for (int family : families)
        {
            juce::PopupMenu one; int rows = 0;               // the name of an instrument only stands there when it has a strum
            for (int k = 0; k < PnordeStrum::libraryCount(); ++k)
                if (const int i = PnordeStrum::libraryIndex(k); PnordeStrum::pattern(i).family == family && (PnordeFlow::timesOf(i) >> meter & 1) != 0)
                { if (rows == 0) one.addSectionHeader(PnordeStrum::familyName(family)); if (add(one, i)) ++rows; }
            if (rows == 0) continue;
            found += rows;
            for (juce::PopupMenu::MenuItemIterator it(one); it.next();) list.addItem(juce::PopupMenu::Item(it.getItem()));
        }
        times.addSubMenu(PnordeMeter::shortName(meter), list, found > 0);
    }
    menu.addSubMenu("BY TIME SIGNATURE  (3/4, 5/4, 7/8 ...)", times);
}

// ================================================================
// v0.9.4 STRUM EDITOR: a folded piano roll for strum patterns
// ================================================================
// Rows = chord voices (1 = lowest ... 9, O = bass an octave lower), columns
// = slots of the pattern's note value. Presets open read-only (to study how
// they work); COPY TO MY PATTERNS makes an editable copy. MY PATTERNS play
// live while you edit (the engine reads them every slot).
class PnordeStrumEditorPanel final : public juce::Component
{
public:
    std::function<int(int)> stringSetup;                 // v0.11.0: tuning + capo per instrument
    std::function<void(int, int)> onStringSetup;
    std::function<void()> onClose;
    std::function<void(int patternIndex)> onUseEverywhere;
    // v0.9.7: opened from a STRUM cell (step >= 0), the pattern chosen / edited here goes into that cell.
    // Editing a preset makes a THIS SONG copy (this PNORDE only, saved with the project).
    std::function<int(const PnordeStrum::UserSlot&)> onMakeSongCopy;   // -> pattern index, -1 = all in use
    std::function<void(int step, int patternIndex)> onAssignStep;
    std::function<void(int patternIndex)> onDeleteSong;
    std::function<bool(int patternIndex)> ownsSong;
    double bpm = 120.0;          // to draw each stroke's roll at the song tempo
    double humanMs = 0.0;        // HUMAN / FEEL timing spread drawn behind each note
    int noteLength = 0;          // v0.13.1 NOTE LENGTH of the song: presets are drawn (and copied) as they sound
    // Call once the callbacks are set.
    void attach() { fillPatternMenu(); load(current); }
    std::vector<int> stepChord;                      // the chord of the step it was opened from
    juce::String stepChordName;
    int playedOn = -1;                               // v0.20.0: the instrument that plays that chord, -1 = nobody knows
    std::function<void(bool)> onAdvanced;            // remembers the view
    void setAdvanced(bool on)
    {
        advanced = on;
        more.setButtonText(on ? "SIMPLE" : "ADVANCED");
        for (juce::Component* c : std::initializer_list<juce::Component*> { &chordSelect, &nameEditor, &gridSelect, &lengthSlider, &swingSlider, &speedSlider, &clearButton, &deleteButton })
            c->setVisible(on);
        resized();
        repaint();
    }
    // The strum editor. step: the CHORD step it was opened for, -1 = none.
    PnordeStrumEditorPanel(const ThemeDefinition& theme, int patternIndex, int step = -1)
        : palette(theme), editStep(step)
    {
        setSize(780, 650);
        setOpaque(false);
        setWantsKeyboardFocus(true);
        fillPatternMenu();
        patternSelect.onChange = [this]
        {
            const int id = patternSelect.getSelectedId();
            if (id <= 0) return;
            const int index = id >= 2000 ? PnordeStrum::songFirst + id - 2000 : id >= 1000 ? PnordeStrum::userFirst + id - 1000 : id - 1;
            load(index);
            if (editStep >= 0 && onAssignStep) onAssignStep(editStep, index);   // v0.9.7: insert it into the cell
        };
        for (int n = 3; n <= 6; ++n) chordSelect.addItem(juce::String(n) + "-note chord", n);
        chordSelect.onChange = [this] { chordSize = chordSelect.getSelectedId(); if (!editable()) load(current); else repaint(); };
        for (int g = 1; g < PnordeStrum::gridCount; ++g) gridSelect.addItem(PnordeStrum::gridName(g), g);
        gridSelect.onChange = [this] { if (ensureEditable()) { model.grid = gridSelect.getSelectedId(); commit(); } };
        for (auto* combo : { &patternSelect, &chordSelect, &gridSelect })
        {
            combo->setColour(juce::ComboBox::backgroundColourId, palette.paper);
            combo->setColour(juce::ComboBox::textColourId, palette.ink);
            combo->setColour(juce::ComboBox::outlineColourId, palette.teal);
            addAndMakeVisible(*combo);
        }
        setupSlider(lengthSlider, 1, PnordeStrumEdit::maxColumns, 1, "LENGTH: how many slots before the pattern repeats.");
        lengthSlider.onValueChange = [this] { if (ensureEditable()) { model.setColumns(juce::roundToInt(lengthSlider.getValue())); commit(); } };
        setupSlider(swingSlider, 50, 75, 1, "SWING: 50 = straight, 67 = triplet shuffle (every 2nd slot late).");
        swingSlider.onValueChange = [this] { if (ensureEditable()) { model.swing = static_cast<float>(swingSlider.getValue() / 100.0); commit(); } };
        setupSlider(speedSlider, 0, 80, 1, "STRUM ms: time between neighbouring strings in a strummed column.");
        speedSlider.onValueChange = [this] { if (ensureEditable()) { model.strumMs = static_cast<float>(speedSlider.getValue()); commit(); } };
        nameEditor.setColour(juce::TextEditor::backgroundColourId, palette.paper);
        nameEditor.setColour(juce::TextEditor::textColourId, palette.ink);
        nameEditor.setColour(juce::TextEditor::outlineColourId, palette.teal);
        nameEditor.setInputRestrictions(30);
        nameEditor.onTextChange = [this] { if (ensureEditable()) { model.name = nameEditor.getText().toStdString(); commit(false); } };
        addAndMakeVisible(nameEditor);
        copyButton.setButtonText("COPY TO MY PATTERNS");
        copyButton.setTooltip("Make an editable copy in one of your 16 MY PATTERNS slots.");
        copyButton.onClick = [this] { showCopyMenu(); };
        clearButton.setButtonText("CLEAR NOTES");
        clearButton.onClick = [this] { if (ensureEditable()) { model.notes.clear(); std::fill(model.direction.begin(), model.direction.end(), 0); commit(); } };
        deleteButton.setButtonText("DELETE PATTERN");
        deleteButton.onClick = [this]
        {
            if (!editable()) return;
            if (PnordeStrum::isSong(current))
            {
                if (onDeleteSong) onDeleteSong(current);   // its steps go back to BLOCK
                fillPatternMenu();
                load(0);
                return;
            }
            PnordeStrum::userBank().clear(current - PnordeStrum::userFirst);
            PolyrhythmMIDIProcessor::saveMyStrumLibrary();
            fillPatternMenu();
            load(current);
        };
        useButton.setButtonText("USE ON EVERY STRUM STEP");
        useButton.onClick = [this] { if (onUseEverywhere) onUseEverywhere(current); };
        close.setButtonText("CLOSE");
        close.onClick = [this] { if (onClose) onClose(); };
        closeX.setButtonText("X");
        closeX.onClick = [this] { if (onClose) onClose(); };
        for (auto* b : { &copyButton, &clearButton, &deleteButton, &useButton, &close, &closeX })
        {
            addAndMakeVisible(*b);
            b->setColour(juce::TextButton::buttonColourId, palette.middle);
            b->setColour(juce::TextButton::textColourOffId, palette.ink);
        }
        copyButton.setColour(juce::TextButton::buttonColourId, palette.teal.brighter(0.2f));
        copyButton.setColour(juce::TextButton::textColourOffId, palette.teal.contrasting(1.0f));
        closeX.setColour(juce::TextButton::buttonColourId, palette.coral.brighter(0.2f));
        closeX.setColour(juce::TextButton::textColourOffId, palette.coral.contrasting(1.0f));
        for (auto* b : { &more, &copyTab })
        {
            addAndMakeVisible(*b);
            b->setColour(juce::TextButton::buttonColourId, palette.middle);
            b->setColour(juce::TextButton::textColourOffId, palette.ink);
        }
        more.onClick = [this] { setAdvanced(!advanced); if (onAdvanced) onAdvanced(advanced); };
        copyTab.setButtonText("COPY TAB");
        copyTab.setTooltip("Copy the chord and this pattern as text tab.");
        copyTab.onClick = [this] { updatePicture(); if (picture.count > 0) juce::SystemClipboard::copyTextToClipboard(picture.tab(chordTitle() + "  -  " + PnordeStrum::pattern(current).name)); };
        setAdvanced(false);
        load(patternIndex);
    }
    void resized() override
    {
        patternSelect.setBounds(110, 62, 330, 26);
        chordSelect.setBounds(522, 62, 130, 26);
        nameEditor.setBounds(110, 96, 220, 26);
        gridSelect.setBounds(400, 96, 80, 26);
        lengthSlider.setBounds(548, 96, 204, 26);
        swingSlider.setBounds(110, 128, 220, 24);
        speedSlider.setBounds(400, 128, 180, 24);
        copyButton.setBounds(28, 604, 180, 28);
        clearButton.setBounds(214, 604, 110, 28);
        deleteButton.setBounds(330, 604, 120, 28);
        useButton.setBounds(456, 604, 180, 28);
        close.setBounds(642, 604, 110, 28);
        closeX.setBounds(742, 19, 32, 30);
        more.setBounds(630, 19, 104, 30);
        copyTab.setBounds(advanced ? 660 : 214, advanced ? 474 : 604, advanced ? 86 : 110, advanced ? 20 : 28);
        if (!advanced) { patternSelect.setBounds(110, 62, 642, 28); useButton.setBounds(330, 604, 306, 28); }
    }
    void paint(juce::Graphics& g) override
    {
        const auto frame = getLocalBounds().toFloat().reduced(2.0f);
        g.setColour(palette.paper.withAlpha(0.97f));
        g.fillRoundedRectangle(frame, 14.0f);
        g.setColour(palette.teal);
        g.drawRoundedRectangle(frame, 14.0f, 2.0f);
        g.setColour(palette.amber); g.fillRoundedRectangle(19, 19, 5, 33, 2);
        g.setColour(palette.ink); g.setFont(font(21, true));
        PnordeText::draw(g, "STRUM EDITOR", 35, 18, 400, 32, juce::Justification::centredLeft);
        g.setFont(font(11));
        const juce::String where = editStep >= 0 ? "STEP " + juce::String(editStep + 1) + ":  " : juce::String();
        PnordeText::fitted(g, songFull ? juce::String("All 12 THIS SONG slots are in use - delete one, or COPY TO MY PATTERNS")
                   : !advanced ? where + (PnordeStrum::pattern(current).oneShot ? "one stroke, once per chord" : "click a column to change what the hand does there")
                   : where + (PnordeStrum::isSong(current) ? "THIS SONG copy" : editable() ? "MY PATTERN" : "PRESET (an edit makes a THIS SONG copy)")
                       + "   " PNORDE_CTRL "-drag = velocity, Alt-drag = late, right-click = more",
                   200, 18, 420, 32, juce::Justification::centredRight, 2);
        g.setFont(font(11, true));
        g.setColour(palette.teal);
        PnordeText::draw(g, "PATTERN", 28, 62, 80, 26, juce::Justification::centredLeft);
        if (!advanced) { paintPicture(g, pictureArea()); return; }
        PnordeText::draw(g, "SHOW ON", 454, 62, 66, 26, juce::Justification::centredLeft);
        PnordeText::draw(g, "NAME", 28, 96, 80, 26, juce::Justification::centredLeft);
        PnordeText::draw(g, "NOTE", 344, 96, 56, 26, juce::Justification::centredLeft);
        PnordeText::draw(g, "SLOTS", 494, 96, 54, 26, juce::Justification::centredLeft);
        PnordeText::draw(g, "SWING", 28, 128, 80, 24, juce::Justification::centredLeft);
        PnordeText::draw(g, "STRUM ms", 336, 128, 64, 24, juce::Justification::centredLeft);
        paintRoll(g);
        paintPicture(g, pictureArea());
    }
    void mouseDown(const juce::MouseEvent& e) override
    {
        drag = {};
        const auto p = e.getPosition();
        if (!advanced)
        {
            if (const int part = tuningBar().at(e.position); part > 0)
            {
                const int instrument = instrumentNow();
                PnordeDiagramView::showTuningMenu(*this, tuningBar(), part, instrument, setupNow(), [this, instrument](int setup) { if (onStringSetup) onStringSetup(instrument, setup); repaint(); });
                return;
            }
            cycleColumn(e.position);
            return;
        }
        if (!(directionArea().contains(p) || velocityArea().contains(p) || rollArea().contains(p))) return;
        if (!ensureEditable()) return;   // v0.9.7: the first edit of a preset makes a THIS SONG copy
        if (directionArea().contains(p))
        {
            const int c = columnAt(p.x);
            if (c >= 0) { auto& d = model.direction[static_cast<size_t>(c)]; d = (d + 1) % PnordeStrumEdit::directionCount; commit(); }
            return;
        }
        if (velocityArea().contains(p))
        {
            // v0.9.6: grab one lollipop (its own note), or the whole column between them.
            const int pick = lollipopAt(p);
            if (pick >= 0) { selected = pick; drag.lollipop = pick; setLollipopVelocity(pick, p.y); return; }
            setVelocityAt(p); drag.velocity = true; return;
        }
        if (!rollArea().contains(p)) return;
        const int c = columnAt(p.x), r = rowAt(p.y);
        if (c < 0 || r < 0) return;
        const int hit = noteAt(p);
        if (e.mods.isPopupMenu())
        {
            if (hit >= 0) { selected = hit; repaint(); showNoteMenu(hit); }   // v0.9.8: length / offset / delete
            return;
        }
        if (hit >= 0 && e.mods.isAltDown() && !e.mods.isCtrlDown())
        {
            // v0.9.8: Alt-drag sideways = play this note late (a hand off the grid), across columns.
            selected = hit;
            drag.offset = true; drag.note = hit; drag.startX = p.x;
            drag.original = model.notes[static_cast<size_t>(hit)];
            repaint();
            return;
        }
        if (hit >= 0 && (e.mods.isCtrlDown() || e.mods.isCommandDown()))
        {
            // Ableton style: Ctrl-drag a note up / down to set its velocity.
            selected = hit;
            drag.noteVelocity = true; drag.note = hit; drag.startY = p.y;
            drag.original = model.notes[static_cast<size_t>(hit)];
            repaint();
            return;
        }
        if (hit >= 0)
        {
            selected = hit;
            const auto box = shownBox(hit);
            drag.note = hit;
            drag.shift = rollShift(hit);
            drag.resize = p.x > box.getRight() - 7.0f;
            drag.startX = p.x; drag.startY = p.y;
            drag.original = model.notes[static_cast<size_t>(hit)];
            repaint();
            return;
        }
        PnordeStrumEdit::Note note;
        note.column = c; note.row = r; note.velocity = 100; note.length = 100;
        model.notes.push_back(note);
        selected = static_cast<int>(model.notes.size()) - 1;
        drag.note = selected; drag.resize = true; drag.startX = p.x; drag.startY = p.y; drag.original = note;
        commit(false);
    }
    void mouseDrag(const juce::MouseEvent& e) override
    {
        if (!editable()) return;
        const auto p = e.getPosition();
        if (drag.velocity) { setVelocityAt(p); return; }
        if (drag.lollipop >= 0) { setLollipopVelocity(drag.lollipop, p.y); return; }
        if (drag.noteVelocity && drag.note >= 0 && drag.note < static_cast<int>(model.notes.size()))
        {
            const int step = e.mods.isShiftDown() ? 4 : 1;   // Shift = fine
            model.notes[static_cast<size_t>(drag.note)].velocity
                = juce::jlimit(1, 150, drag.original.velocity + (drag.startY - p.y) / step);
            commit(false);
            return;
        }
        if (drag.note < 0 || drag.note >= static_cast<int>(model.notes.size())) return;
        auto& n = model.notes[static_cast<size_t>(drag.note)];
        const float colW = columnWidth();
        if (drag.offset)
        {
            const int quantum = e.mods.isShiftDown() ? 1 : 5;
            const int moved = juce::roundToInt((p.x - drag.startX) / colW * 100.0f / quantum) * quantum;
            setPlace(drag.note, drag.original.column * 100 + drag.original.offset + moved);
            commit(false);
            return;
        }
        if (drag.resize)
        {
            const int quantum = e.mods.isShiftDown() ? 5 : 25;
            const float slots = (p.x - noteBox(drag.original).getX() - drag.shift) / colW;
            n.length = juce::jlimit(10, 6400, juce::roundToInt(slots * 100.0f / quantum) * quantum);
        }
        else
        {
            const int dc = juce::roundToInt((p.x - drag.startX) / colW);
            const int dr = -juce::roundToInt((p.y - drag.startY) / rowHeight());
            const int c = juce::jlimit(0, model.columns - 1, drag.original.column + dc);
            const int r = juce::jlimit(0, PnordeStrumEdit::rowCount - 1, drag.original.row + dr);
            const int clash = model.find(c, r);
            if (clash < 0 || clash == drag.note) { n.column = c; n.row = r; }
        }
        commit(false);
    }
    void mouseUp(const juce::MouseEvent&) override
    {
        if (editable() && (drag.note >= 0 || drag.velocity || drag.lollipop >= 0)) commit();
        drag = {};
    }
    void mouseDoubleClick(const juce::MouseEvent& e) override
    {
        if (!advanced || !ensureEditable()) return;
        const int hit = noteAt(e.getPosition());
        if (hit >= 0) { model.notes.erase(model.notes.begin() + hit); selected = -1; commit(); }
    }
    bool keyPressed(const juce::KeyPress& key) override
    {
        // v0.9.8: Left / Right = later / earlier by 5% of a slot (Shift: 1%), [ / ] = shorter / longer.
        if (editable() && selected >= 0 && selected < static_cast<int>(model.notes.size()))
        {
            auto& n = model.notes[static_cast<size_t>(selected)];
            const bool fine = key.getModifiers().isShiftDown();
            const int code = key.getKeyCode();
            if (code == juce::KeyPress::rightKey || code == juce::KeyPress::leftKey)
            {
                const int by = (fine ? 1 : 5) * (code == juce::KeyPress::rightKey ? 1 : -1);
                setPlace(selected, n.column * 100 + n.offset + by);
                commit();
                return true;
            }
            const auto ch = key.getTextCharacter();
            if (ch == '[' || ch == ']' || ch == '{' || ch == '}')
            {
                const int by = (fine || ch == '{' || ch == '}' ? 5 : 25) * (ch == '[' || ch == '{' ? -1 : 1);
                n.length = juce::jlimit(10, 6400, n.length + by);
                commit();
                return true;
            }
        }
        if (editable() && (key == juce::KeyPress::deleteKey || key == juce::KeyPress::backspaceKey)
            && selected >= 0 && selected < static_cast<int>(model.notes.size()))
        {
            model.notes.erase(model.notes.begin() + selected);
            selected = -1;
            commit();
            return true;
        }
        return false;
    }
    int currentPattern() const noexcept { return current; }

private:
    struct Drag { int note = -1; bool resize = false, velocity = false; int startX = 0, startY = 0; PnordeStrumEdit::Note original;
                  int lollipop = -1; bool noteVelocity = false, offset = false; float shift = 0.0f; };
    // v0.9.8: a note's place in 1/100 slots (column * 100 + offset). Sounds only late,
    // never early (PNORDE plays live) - "early" is the previous column, late.
    void setPlace(int index, int place)
    {
        if (index < 0 || index >= static_cast<int>(model.notes.size())) return;
        auto& n = model.notes[static_cast<size_t>(index)];
        place = juce::jlimit(0, model.columns * 100 - 5, place);
        int column = place / 100, offset = place % 100;
        if (offset > 95) { ++column; offset = 0; }
        column = juce::jmin(column, model.columns - 1);
        const int clash = model.find(column, n.row);
        if (clash >= 0 && clash != index) return;   // another note already sits in that column
        n.column = column;
        n.offset = offset;
    }
    // Right-click on a note: its length, loudness and other settings.
    void showNoteMenu(int index)
    {
        if (!editable() && !ensureEditable()) return;
        if (index < 0 || index >= static_cast<int>(model.notes.size())) return;
        const auto& n = model.notes[static_cast<size_t>(index)];
        juce::PopupMenu menu;
        menu.addSectionHeader("NOTE  -  length " + juce::String(n.length) + "%,  " + (n.offset > 0 ? juce::String(n.offset) + "% late" : juce::String("on the grid")));
        juce::PopupMenu lengths;
        for (int l : { 10, 25, 50, 75, 100, 150, 200, 400 })
            lengths.addItem(100 + l, juce::String(l) + "% of a slot" + (l < 50 ? "  (staccato / muted)" : l > 100 ? "  (rings on)" : ""), true, n.length == l);
        menu.addSubMenu("LENGTH  (shorten / lengthen)", lengths);
        juce::PopupMenu late;
        for (int o : { 0, 5, 10, 15, 25, 33, 50, 66, 75 })
            late.addItem(1000 + o, o == 0 ? juce::String("On the grid") : juce::String(o) + "% of a slot late", true, n.offset == o);
        menu.addSubMenu("PLAY LATE  (offset - Alt-drag or arrow keys for fine moves)", late);
        menu.addItem(3, "Reset length and offset", n.length != 100 || n.offset != 0);
        menu.addSeparator();
        menu.addItem(2, "Delete note");
        juce::Component::SafePointer<juce::Component> safe(this);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this).withMousePosition(), [this, safe, index](int id)
        {
            if (safe == nullptr || id == 0 || index >= static_cast<int>(model.notes.size())) return;
            auto& note = model.notes[static_cast<size_t>(index)];
            if (id == 2) { model.notes.erase(model.notes.begin() + index); selected = -1; }
            else if (id == 3) { note.length = 100; note.offset = 0; }
            else if (id >= 1000) note.offset = juce::jlimit(0, 95, id - 1000);
            else if (id > 100) note.length = id - 100;
            commit();
        });
    }
    juce::Rectangle<float> shownBox(int index) const
    {
        return noteBox(model.notes[static_cast<size_t>(index)]).translated(rollShift(index), 0.0f);
    }
    // v0.9.6 velocity lollipops: notes sharing a column fan out (low voice left),
    // one stem + circle each, so every note is its own handle (Ableton style).
    float lollipopX(int index) const
    {
        const auto& n = model.notes[static_cast<size_t>(index)];
        int count = 0, rank = 0;
        for (size_t i = 0; i < model.notes.size(); ++i)
        {
            const auto& o = model.notes[i];
            if (o.column != n.column) continue;
            ++count;
            if (o.row < n.row || (o.row == n.row && static_cast<int>(i) < index)) ++rank;
        }
        const float colW = columnWidth();
        const float spacing = juce::jmin(9.0f, colW * 0.8f / static_cast<float>(juce::jmax(1, count)));
        return static_cast<float>(velocityArea().getX()) + (static_cast<float>(n.column) + 0.5f) * colW
             + (static_cast<float>(rank) - 0.5f * static_cast<float>(count - 1)) * spacing;
    }
    float lollipopY(int index) const
    {
        const auto vel = velocityArea().toFloat();
        return vel.getBottom() - (vel.getHeight() - 6.0f) * static_cast<float>(model.notes[static_cast<size_t>(index)].velocity) / 150.0f;
    }
    int lollipopAt(juce::Point<int> p) const
    {
        int best = -1;
        float bestDistance = 5.0f;
        for (int i = 0; i < static_cast<int>(model.notes.size()); ++i)
        {
            const float dx = std::abs(lollipopX(i) - static_cast<float>(p.x));
            // Prefer the selected note when stems overlap.
            const float d = dx - (i == selected ? 1.5f : 0.0f);
            if (d < bestDistance) { bestDistance = d; best = i; }
        }
        return best;
    }
    void setLollipopVelocity(int index, int y)
    {
        if (index < 0 || index >= static_cast<int>(model.notes.size())) return;
        const auto vel = velocityArea().toFloat();
        model.notes[static_cast<size_t>(index)].velocity
            = juce::jlimit(1, 150, juce::roundToInt(150.0f * (vel.getBottom() - static_cast<float>(y)) / (vel.getHeight() - 6.0f)));
        commit(false);
    }
    const ThemeDefinition palette;
    juce::ComboBox patternSelect, chordSelect, gridSelect;
    juce::Slider lengthSlider, swingSlider, speedSlider;
    juce::TextEditor nameEditor;
    juce::TextButton copyButton, clearButton, deleteButton, useButton, close, closeX;
    juce::TextButton more, copyTab;
    bool advanced = false;
    PnordeDiagramView::Picture picture;
    PnordeStrumEdit::Model model;
    int current = 0, chordSize = 6, selected = -1, lostVoices = 0;
    Drag drag;

    bool editable() const noexcept { return PnordeStrum::isEditable(current); }
    int editStep = -1;
    bool songFull = false;
    // What you drew, in the form in which MY PATTERNS saves it.
    PnordeStrum::UserSlot slotFromModel() const
    {
        PnordeStrum::UserSlot slot;
        slot.used = true;
        slot.family = model.family;
        slot.grid = model.grid;
        slot.swing = model.swing;
        slot.strumMs = model.strumMs;
        juce::String(model.name).replaceCharacters("|\t\r\n", "    ").copyToUTF8(slot.name, sizeof(slot.name));
        auto score = PnordeStrumEdit::toScore(model);
        if (score.size() >= sizeof(slot.score)) score.resize(sizeof(slot.score) - 1);   // never cut mid-word
        if (const auto cut = score.find_last_of(' '); score.size() == sizeof(slot.score) - 1 && cut != std::string::npos) score.resize(cut);
        std::memcpy(slot.score, score.c_str(), score.size() + 1);
        return slot;
    }
    // A preset becomes a THIS SONG copy on its first edit (and goes into the cell it was opened from).
    bool ensureEditable()
    {
        if (editable()) return true;
        if (!onMakeSongCopy) return false;
        auto copy = model;
        juce::String name = juce::String(PnordeStrum::pattern(current).name);
        if (name.length() > 24) name = name.substring(0, 24);
        copy.name = (name + " *").toStdString();
        model = copy;
        const int index = onMakeSongCopy(slotFromModel());
        if (index < 0) { songFull = true; repaint(); return false; }
        songFull = false;
        current = index;
        if (editStep >= 0 && onAssignStep) onAssignStep(editStep, current);
        fillPatternMenu();
        patternSelect.setSelectedId(2000 + current - PnordeStrum::songFirst, juce::dontSendNotification);
        nameEditor.setText(model.name, juce::dontSendNotification);
        deleteButton.setEnabled(true);
        copyButton.setButtonText("SAVE TO MY PATTERNS");
        repaint();
        return true;
    }
    // Where each note really sounds: a strummed column rolls string by string
    // (STRUM ms apart, at the song tempo), low->high or high->low.
    float rollShift(int index) const
    {
        const auto& n = model.notes[static_cast<size_t>(index)];
        const int d = n.column < static_cast<int>(model.direction.size()) ? model.direction[static_cast<size_t>(n.column)] : PnordeStrumEdit::together;
        if ((d != PnordeStrumEdit::strumUp && d != PnordeStrumEdit::strumDown) || model.strumMs <= 0.0f) return 0.0f;
        int rank = 0;
        for (const auto& o : model.notes)
            if (o.column == n.column && (d == PnordeStrumEdit::strumUp ? o.row < n.row : o.row > n.row)) ++rank;
        const double beats = rank * model.strumMs * juce::jlimit(20.0, 400.0, bpm) / 60000.0;
        return static_cast<float>(juce::jmin(0.9 * columnWidth(), beats / PnordeStrum::gridBeats(model.grid) * columnWidth()));
    }
    juce::Rectangle<int> rollArea() const { return { 92, 186, 660, 220 }; }
    juce::Rectangle<int> directionArea() const { return { 92, 164, 660, 20 }; }
    juce::Rectangle<int> velocityArea() const { return { 92, 412, 660, 50 }; }
    float columnWidth() const { return static_cast<float>(rollArea().getWidth()) / static_cast<float>(juce::jmax(1, model.columns)); }
    float rowHeight() const { return static_cast<float>(rollArea().getHeight()) / PnordeStrumEdit::rowCount; }
    int columnAt(int x) const
    {
        const auto a = rollArea();
        if (x < a.getX() || x >= a.getRight()) return -1;
        return juce::jlimit(0, model.columns - 1, static_cast<int>((x - a.getX()) / columnWidth()));
    }
    int rowAt(int y) const
    {
        const auto a = rollArea();
        if (y < a.getY() || y >= a.getBottom()) return -1;
        return PnordeStrumEdit::rowCount - 1 - juce::jlimit(0, PnordeStrumEdit::rowCount - 1, static_cast<int>((y - a.getY()) / rowHeight()));
    }
    juce::Rectangle<float> noteBox(const PnordeStrumEdit::Note& n) const
    {
        const auto a = rollArea().toFloat();
        const float x = a.getX() + (static_cast<float>(n.column) + static_cast<float>(n.offset) / 100.0f) * columnWidth();   // v0.9.8 offset
        const float w = juce::jmax(4.0f, juce::jmin(a.getRight() - x, columnWidth() * n.length / 100.0f));
        const float y = a.getY() + (PnordeStrumEdit::rowCount - 1 - n.row) * rowHeight();
        return { x + 1.0f, y + 2.0f, w - 2.0f, rowHeight() - 4.0f };
    }
    int noteAt(juce::Point<int> p) const
    {
        for (int i = static_cast<int>(model.notes.size()) - 1; i >= 0; --i)
            if (shownBox(i).contains(p.toFloat())) return i;   // v0.9.8: hit where it is drawn
        return -1;
    }
    std::array<int, 6> sampleChord() const
    {
        switch (chordSize)
        {
            case 3: return { 60, 64, 67, 0, 0, 0 };
            case 4: return { 60, 64, 67, 71, 0, 0 };
            case 5: return { 48, 52, 55, 60, 64, 0 };
            default: return { 43, 47, 50, 55, 59, 67 };
        }
    }
    static juce::String noteName(int midi)
    {
        static const char* pitchNames[12] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        if (midi < 0 || midi > 127) return "-";
        return juce::String(pitchNames[midi % 12]) + juce::String(midi / 12 - 1);
    }
    void setVelocityAt(juce::Point<int> p)
    {
        const int c = columnAt(p.x);
        if (c < 0) return;
        const auto a = velocityArea();
        const int v = juce::jlimit(1, 150, juce::roundToInt(150.0f * (a.getBottom() - p.y) / static_cast<float>(a.getHeight())));
        const bool selectedHere = selected >= 0 && selected < static_cast<int>(model.notes.size())
                                  && model.notes[static_cast<size_t>(selected)].column == c;
        for (size_t i = 0; i < model.notes.size(); ++i)
            if (model.notes[i].column == c && (!selectedHere || static_cast<int>(i) == selected)) model.notes[i].velocity = v;
        commit(false);
    }
    // One slider of the editor: its range, its look and its tip.
    void setupSlider(juce::Slider& s, int lo, int hi, int step, const char* tip)
    {
        s.setRange(lo, hi, step);
        s.setSliderStyle(juce::Slider::LinearHorizontal);
        s.setTextBoxStyle(juce::Slider::TextBoxRight, false, 40, 20);
        s.setTooltip(tip);
        s.setColour(juce::Slider::trackColourId, palette.teal);
        s.setColour(juce::Slider::thumbColourId, palette.teal.brighter(0.3f));
        s.setColour(juce::Slider::backgroundColourId, palette.middle);
        s.setColour(juce::Slider::textBoxBackgroundColourId, palette.paper);
        s.setColour(juce::Slider::textBoxTextColourId, palette.ink);
        s.setColour(juce::Slider::textBoxOutlineColourId, palette.teal);
        addAndMakeVisible(s);
    }
    void fillPatternMenu()
    {
        patternSelect.clear(juce::dontSendNotification);
        auto* root = patternSelect.getRootMenu();
        pnordeStrumsByTime(*root, PnordeStrum::pattern(current).family, [this](juce::PopupMenu& to, int i) { PnordeDiagramView::addPattern(to, 1 + i, i, nullptr, 0, i == current, true); return true; });      // v0.25.0
        for (int family = PnordeStrum::block; family < PnordeStrum::familyCount; ++family)
        {
            juce::PopupMenu sub;
            for (int k = 0; k < PnordeStrum::libraryCount(); ++k)
            {
                const int i = PnordeStrum::libraryIndex(k);
                if (PnordeStrum::pattern(i).family == family)
                    PnordeDiagramView::addPattern(sub, 1 + i, i, nullptr, 0, i == current, true);
            }
            root->addSubMenu(PnordeStrum::familyName(family), sub);
        }
        juce::PopupMenu mine;
        for (int i = 0; i < PnordeStrum::userCount; ++i)
            mine.addItem(1000 + i, PnordeStrum::pattern(PnordeStrum::userFirst + i).name);
        root->addSubMenu("MY PATTERNS", mine);
        juce::PopupMenu song;
        for (int i = 0; i < PnordeStrum::songCount; ++i)
            if (ownsSong && ownsSong(PnordeStrum::songFirst + i) && PnordeStrum::songBank().get(i).used)
                song.addItem(2000 + i, PnordeStrum::pattern(PnordeStrum::songFirst + i).name);
        if (song.getNumItems() > 0) root->addSubMenu("THIS SONG", song);
    }
    // Shows this pattern in the editor.
    void load(int patternIndex)
    {
        current = PnordeStrum::validIndex(patternIndex);
        songFull = false;
        const auto& p = PnordeStrum::pattern(current);
        if (!editable() && chordSelect.getSelectedId() == 0)
            chordSize = p.family == PnordeStrum::ukulele || p.family == PnordeStrum::mandolin || p.family == PnordeStrum::keys
                        || p.family == PnordeStrum::arp || p.family == PnordeStrum::bowed ? 4 : p.family == PnordeStrum::banjo ? 5
                        : p.family == PnordeStrum::guitar ? 6 : p.family == PnordeStrum::oud ? 3 : 4;
        chordSelect.setSelectedId(chordSize, juce::dontSendNotification);
        const auto chord = sampleChord();
        if (editable() && !PnordeStrum::bankFor(current).get(PnordeStrum::bankSlot(current)).used)
        {
            model = {};
            model.name = juce::String("MY PATTERN " + juce::String(current - PnordeStrum::userFirst + 1)).toStdString();
            lostVoices = 0;
        }
        else model = PnordeStrumEdit::fromPattern(p, chord.data(), chordSize, &lostVoices, editable() ? 0 : noteLength);
        if (editable()) model.name = PnordeStrum::bankFor(current).get(PnordeStrum::bankSlot(current)).used ? std::string(p.name) : model.name;
        selected = -1;
        patternSelect.setSelectedId(PnordeStrum::isSong(current) ? 2000 + current - PnordeStrum::songFirst
                                    : editable() ? 1000 + current - PnordeStrum::userFirst : current + 1, juce::dontSendNotification);
        nameEditor.setText(model.name, juce::dontSendNotification);
        gridSelect.setSelectedId(model.grid, juce::dontSendNotification);
        lengthSlider.setValue(model.columns, juce::dontSendNotification);
        swingSlider.setValue(model.swing * 100.0, juce::dontSendNotification);
        speedSlider.setValue(model.strumMs, juce::dontSendNotification);
        // v0.9.7: everything is editable (a preset turns into a THIS SONG copy on its first change).
        const bool copies = editable() || static_cast<bool>(onMakeSongCopy);
        for (juce::Component* c : std::initializer_list<juce::Component*>{ &nameEditor, &gridSelect, &lengthSlider, &swingSlider, &speedSlider, &clearButton })
            c->setEnabled(copies);
        deleteButton.setEnabled(editable());
        copyButton.setButtonText(PnordeStrum::isSong(current) ? "SAVE TO MY PATTERNS" : editable() ? "DUPLICATE TO..." : "COPY TO MY PATTERNS");
        repaint();
    }
    // Writes the model into the MY PATTERNS bank (heard at once).
    void commit(bool saveFile = true)
    {
        if (!editable()) return;
        auto slot = slotFromModel();
        const bool song = PnordeStrum::isSong(current);
        (juce::String(song ? "SONG " : "MY ") + juce::String(PnordeStrum::bankSlot(current) + 1)).copyToUTF8(slot.shortName, sizeof(slot.shortName));
        PnordeStrum::bankFor(current).set(PnordeStrum::bankSlot(current), slot);
        if (saveFile && !song)
        {
            PolyrhythmMIDIProcessor::saveMyStrumLibrary();
            const int id = patternSelect.getSelectedId();
            fillPatternMenu();
            patternSelect.setSelectedId(id, juce::dontSendNotification);
        }
        repaint();
    }
    // COPY: into which place of MY PATTERNS?
    void showCopyMenu()
    {
        juce::PopupMenu menu;
        menu.addSectionHeader("Copy into which MY PATTERNS slot?");
        for (int i = 0; i < PnordeStrum::userCount; ++i)
        {
            const auto slot = PnordeStrum::userBank().get(i);
            menu.addItem(1 + i, juce::String(i + 1) + ":  " + (slot.used ? juce::String::fromUTF8(slot.name) + "  (replace)" : juce::String("(empty)")));
        }
        juce::Component::SafePointer<PnordeStrumEditorPanel> safe(this);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&copyButton), [safe](int id)
        {
            if (safe == nullptr || id <= 0) return;
            auto copy = safe->model;
            if (!PnordeStrum::isUser(safe->current)) copy.name = "MY " + copy.name;
            safe->current = PnordeStrum::userFirst + id - 1;
            safe->model = copy;
            safe->commit();
            safe->load(safe->current);
        });
    }
    // The grid: strings or keys from top to bottom, time from left to right.
    void paintRoll(juce::Graphics& g)
    {
        const auto roll = rollArea().toFloat();
        const auto dirs = directionArea().toFloat();
        const auto vel = velocityArea().toFloat();
        const float colW = columnWidth(), rowH = rowHeight();
        const auto chord = sampleChord();
        // Keyboard column: the voice rows, named for the sample chord.
        g.setFont(font(10, true));
        for (int r = 0; r < PnordeStrumEdit::rowCount; ++r)
        {
            const float y = roll.getY() + (PnordeStrumEdit::rowCount - 1 - r) * rowH;
            const int voice = r == 0 ? PnordeStrum::voiceOctaveBelow : r - 1;
            const int midi = PnordeStrum::noteFor(chord.data(), chordSize, voice);
            const bool chordTone = r == 0 || r <= chordSize;
            g.setColour(chordTone ? palette.cream : palette.middle.withAlpha(0.6f));
            g.fillRect(28.0f, y + 1.0f, 60.0f, rowH - 2.0f);
            g.setColour(palette.ink.withAlpha(chordTone ? 0.95f : 0.55f));
            PnordeText::draw(g, (r == 0 ? juce::String("O ") : juce::String(r) + " ") + noteName(midi), 32, juce::roundToInt(y), 54, juce::roundToInt(rowH),
                       juce::Justification::centredLeft);
            g.setColour(r % 2 == 0 ? palette.middle.withAlpha(0.22f) : palette.middle.withAlpha(0.10f));
            g.fillRect(roll.getX(), y, roll.getWidth(), rowH);
        }
        // Grid: beat lines strong, slot lines faint, count names above.
        const double slotBeats = PnordeStrum::gridBeats(model.grid);
        g.setFont(font(9));
        for (int c = 0; c <= model.columns; ++c)
        {
            const float x = roll.getX() + c * colW;
            const double at = slotBeats * c;
            const bool onBeat = std::abs(at - std::round(at)) < 1.0e-6;
            const bool onBar = onBeat && static_cast<int>(std::lround(at)) % 4 == 0;
            g.setColour(palette.ink.withAlpha(onBar ? 0.55f : onBeat ? 0.3f : 0.1f));
            g.drawVerticalLine(juce::roundToInt(x), roll.getY(), vel.getBottom());
            if (c < model.columns && colW >= 12.0f)
            {
                g.setColour(onBeat ? palette.ink : palette.ink.withAlpha(0.6f));
                PnordeText::draw(g, juce::String(PnordeStrumEdit::countName(model.grid, c)), juce::Rectangle<float>(x, dirs.getY() - 16.0f, colW, 14.0f),
                           juce::Justification::centred);
            }
        }
        // Direction lane: arrows (strum), = (together), X (stop).
        for (int c = 0; c < model.columns; ++c)
        {
            const auto cell = juce::Rectangle<float>(dirs.getX() + c * colW, dirs.getY(), colW, dirs.getHeight()).reduced(1.0f);
            const int d = model.direction[static_cast<size_t>(c)];
            const bool any = model.notesIn(c) > 0;
            g.setColour(d == PnordeStrumEdit::stopAll ? palette.coral : any ? palette.lavender.withAlpha(0.8f) : palette.middle.withAlpha(0.3f));
            g.fillRoundedRectangle(cell, 3.0f);
            g.setColour(palette.ink);
            g.setFont(font(11, true));
            // Low string first is a DOWN stroke of the hand (as in the picture below).
            const char* glyph = d == PnordeStrumEdit::strumUp ? "v" : d == PnordeStrumEdit::strumDown ? "^" : d == PnordeStrumEdit::stopAll ? "X" : (any ? "=" : "");
            PnordeText::draw(g, glyph, cell, juce::Justification::centred);
        }
        g.setColour(palette.ink); g.setFont(font(9, true));
        PnordeText::draw(g, "STROKE", 28, dirs.toNearestInt().getY(), 60, 20, juce::Justification::centredLeft);
        PnordeText::draw(g, "VELOCITY", 28, vel.toNearestInt().getY(), 60, 20, juce::Justification::centredLeft);
        // Notes, coloured by velocity (DAW style), with a length handle.
        for (size_t i = 0; i < model.notes.size(); ++i)
        {
            const auto& n = model.notes[i];
            auto box = noteBox(n).translated(rollShift(static_cast<int>(i)), 0.0f);   // v0.9.7: drawn where it sounds
            box.setRight(juce::jmax(box.getX() + 4.0f, juce::jmin(box.getRight(), roll.getRight() - 1.0f)));
            const float v = juce::jlimit(0.0f, 1.0f, n.velocity / 150.0f);
            const auto colour = palette.teal.interpolatedWith(palette.coral, v);
            g.setColour(colour.withAlpha(0.35f + 0.6f * v));
            g.fillRoundedRectangle(box, 3.0f);
            // HUMAN / FEEL: how far this note may drift late (each repeat lands somewhere in the band).
            if (humanMs > 0.0)
            {
                const float px = static_cast<float>(humanMs * juce::jlimit(20.0, 400.0, bpm) / 60000.0
                                                    / PnordeStrum::gridBeats(model.grid) * colW);
                g.setColour(colour.withAlpha(0.22f));
                g.fillRoundedRectangle(box.getX(), box.getY() - 2.0f, juce::jmax(2.0f, px), box.getHeight() + 4.0f, 2.0f);
            }
            g.setColour(static_cast<int>(i) == selected ? palette.ink : colour.darker(0.4f));
            g.drawRoundedRectangle(box, 3.0f, static_cast<int>(i) == selected ? 2.0f : 1.0f);
            if (editable()) { g.setColour(palette.ink.withAlpha(0.5f)); g.fillRect(box.getRight() - 4.0f, box.getY() + 3.0f, 2.0f, box.getHeight() - 6.0f); }
        }
        // Velocity lollipops (selected last, on top).
        for (int pass = 0; pass < 2; ++pass)
            for (int i = 0; i < static_cast<int>(model.notes.size()); ++i)
            {
                if ((i == selected) != (pass == 1)) continue;
                const auto& n = model.notes[static_cast<size_t>(i)];
                const float v = juce::jlimit(0.0f, 1.0f, n.velocity / 150.0f);
                const auto colour = palette.teal.interpolatedWith(palette.coral, v);
                const float x = lollipopX(i), y = lollipopY(i);
                const bool on = i == selected;
                g.setColour(on ? palette.ink : colour.withAlpha(0.9f));
                g.drawLine(x, vel.getBottom(), x, y, on ? 2.0f : 1.4f);
                g.setColour(on ? palette.amber : colour);
                g.fillEllipse(x - 3.5f, y - 3.5f, 7.0f, 7.0f);
                g.setColour(on ? palette.ink : colour.darker(0.5f));
                g.drawEllipse(x - 3.5f, y - 3.5f, 7.0f, 7.0f, on ? 1.6f : 1.0f);
                if (on)
                {
                    g.setFont(font(9, true));
                    PnordeText::draw(g, juce::String(n.velocity), juce::Rectangle<float>(x + 5.0f, juce::jmax(vel.getY(), y - 7.0f), 28.0f, 12.0f),
                               juce::Justification::centredLeft);
                }
            }
        g.setColour(palette.ink.withAlpha(0.3f));
        g.drawRect(roll);
        g.drawRect(vel);
    }
    // ---- v0.10.0: what it looks like on the instrument (no words) ------------------
    juce::Rectangle<float> pictureArea() const
    { return advanced ? juce::Rectangle<float>(28.0f, 470.0f, 724.0f, 128.0f) : juce::Rectangle<float>(28.0f, 104.0f, 724.0f, 484.0f); }
    juce::Rectangle<float> pictureInside() const { return pictureArea().reduced(advanced ? 10.0f : 18.0f, advanced ? 6.0f : 14.0f).withTrimmedTop(advanced ? 0.0f : 34.0f); }
    std::vector<int> pictureChord() const
    {
        if (!stepChord.empty() && (!advanced || static_cast<int>(stepChord.size()) == chordSize)) return stepChord;
        // No chord to show it on: a common one of this instrument (C / Cmaj7 / E ...).
        switch (PnordeStrum::pattern(current).family)
        {
            case PnordeStrum::guitar: return { 48, 52, 55, 60, 64 };
            case PnordeStrum::ukulele: return { 60, 64, 67, 72 };
            case PnordeStrum::banjo: return { 50, 55, 59, 62, 67 };
            case PnordeStrum::mandolin: return { 55, 64, 72, 76 };
            case PnordeStrum::oud: return { 50, 57, 62 };
            default: return { 36, 48, 60, 64, 67, 71 };
        }
    }
    juce::String chordTitle() const
    {
        if (!stepChord.empty() && stepChordName.isNotEmpty()) return stepChordName;
        const int family = PnordeStrum::pattern(current).family;
        return family == PnordeStrum::banjo ? "G" : family == PnordeStrum::oud ? "D5" : "C";
    }
    void updatePicture()
    {
        const auto c = pictureChord();
        std::array<int, 12> notes {};
        int count = juce::jmin(12, static_cast<int>(c.size()));
        std::copy_n(c.begin(), count, notes.begin());
        if (stepChord.empty()) PnordeChordDiagram::retune(instrumentNow(), setupNow(), notes, count);   // the example chord, as this tuning plays it
        picture.set(notes.data(), count, instrumentNow(), PnordeStrum::pack(current, -1), setupNow(), noteLength);
    }
    // v0.20.0: a strum for keys is shown on keys. Everything else (also BLOCK and the arpeggios, which every
    // instrument can play) is shown on the instrument that plays the chord, when that is known.
    int instrumentNow() const
    {
        const int family = PnordeStrum::pattern(current).family, own = PnordeChordDiagram::forFamily(family);
        const bool anybody = family == PnordeStrum::block || family == PnordeStrum::arp;
        return playedOn >= 0 && !stepChord.empty() && (anybody || (PnordeChordDiagram::isStringed(own) && PnordeChordDiagram::isStringed(playedOn))) ? playedOn : own;
    }
    int setupNow() const { return stringSetup ? stringSetup(instrumentNow()) : 0; }
    PnordeDiagramView::TuningBar tuningBar() const
    { return PnordeDiagramView::TuningBar::in({ pictureArea().getX() + 110.0f, pictureArea().getY() + 9.0f, 372.0f, 23.0f }, instrumentNow()); }
    // v0.20.0: diagram or sheet music, right of the tuning
    juce::Rectangle<float> sheetChip() const
    { return { pictureArea().getX() + (PnordeChordDiagram::isStringed(instrumentNow()) ? 490.0f : 130.0f), pictureArea().getY() + 9.0f, 82.0f, 23.0f }; }
    PnordeDiagramView::Look pictureLook() const
    { return { palette.paper, palette.ink, palette.teal, palette.amber, palette.coral }; }
    // The picture of the feel: where the notes of a chord land.
    void paintPicture(juce::Graphics& g, juce::Rectangle<float> box)
    {
        updatePicture();
        g.setColour(palette.middle.withAlpha(0.22f));
        g.fillRoundedRectangle(box, 6.0f);
        if (!advanced)
        {
            g.setColour(palette.ink); g.setFont(PnordeFonts::ui(24.0f, true));
            PnordeText::draw(g, chordTitle(), box.withHeight(40.0f).reduced(18.0f, 4.0f), juce::Justification::centredLeft);
            g.setFont(font(12, true)); g.setColour(palette.coral);
            PnordeText::draw(g, juce::String(PnordeStrum::familyName(PnordeStrum::pattern(current).family)) + "   " + PnordeStrum::gridName(model.grid)
                       + (model.swing > 0.52f ? "  swung" : ""), box.withHeight(40.0f).reduced(18.0f, 4.0f), juce::Justification::centredRight);
            PnordeDiagramView::paintTuningBar(g, tuningBar(), picture.instrument, picture.setup, pictureLook());
            PnordeDiagramView::paintSheetChip(g, sheetChip(), pictureLook());
        }
        PnordeDiagramView::draw(g, pictureInside(), picture, pictureLook());
    }
    // SIMPLE editing: a click walks a column through what a hand can do there.
    // Strings: nothing -> down -> up -> stop. Two hands: nothing -> both -> left -> right.
    void cycleColumn(juce::Point<float> p)
    {
        if (PnordeStrum::pattern(current).oneShot) return;
        updatePicture();
        const auto parts = PnordeDiagramView::split(pictureInside(), picture, true);
        const int shown = PnordeDiagramView::columnAt(parts.pattern, picture.strip, p);
        if (shown < 0) return;
        const auto before = picture.strip.columns[static_cast<size_t>(shown)];
        if (!ensureEditable()) return;
        const int c = shown % juce::jmax(1, model.columns);
        auto& notes = model.notes;
        notes.erase(std::remove_if(notes.begin(), notes.end(), [c](const auto& n) { return n.column == c; }), notes.end());
        auto& direction = model.direction[static_cast<size_t>(c)];
        direction = PnordeStrumEdit::together;
        selected = -1;
        const auto chord = pictureChord();
        const int voices = juce::jmin(PnordeStrumEdit::rowCount - 1, static_cast<int>(chord.size()));
        const auto add = [&](int from, int to)
        {
            for (int r = from; r <= to; ++r)
            {
                PnordeStrumEdit::Note n;
                n.column = c; n.row = r; n.velocity = before.onBeat ? 105 : 85; n.length = 100;
                notes.push_back(n);
            }
        };
        using namespace PnordeChordDiagram;
        if (picture.stringed())
        {
            if (before.stroke == none) { add(1, voices); direction = PnordeStrumEdit::strumUp; }              // low string first = hand down
            else if (before.stroke == down) { add(juce::jmax(1, voices - 3), voices); direction = PnordeStrumEdit::strumDown; }
            else if (before.stroke == up) direction = PnordeStrumEdit::stopAll;
            else if (before.stroke == together) { add(1, voices); direction = PnordeStrumEdit::strumUp; }
        }
        else
        {
            const int hands = juce::jmax(1, PnordeHands::splitHands(chord.data(), voices));
            const bool left = !before.left.empty(), right = !before.right.empty();
            if (!left && !right) add(1, voices);
            else if (left && right) add(1, hands);
            else if (left) add(juce::jmin(voices, hands + 1), voices);
        }
        commit();
    }
};

// Four-step graduated beat groups: 1 DARK -> 2 softer -> 3 lighter ->
// 4 LIGHT, then repeat every four. These are BACKGROUNDS only, never painted
// over interactive cells; lane colours and light-up playheads stay intact.
static juce::Colour pnordeStepColumnBackground(juce::Colour paper,
                                               juce::Colour accent,
                                               int absoluteStep) noexcept
{
    const int beat = juce::jlimit(0, 3, absoluteStep % 4);
    const bool darkPalette = paper.getPerceivedBrightness() < 0.50f;
    const float shadows[] {0.23f, 0.16f, 0.09f, 0.02f};
    const auto shadow = paper.interpolatedWith(juce::Colours::black,
        shadows[beat] * (darkPalette ? 1.05f : 0.80f));
    return shadow.interpolatedWith(accent,
        (darkPalette ? 0.10f : 0.065f) + 0.018f * static_cast<float>(beat));
}

// ---- WINDOW: ABOUT AND LINKS ------------------------------------------------
// Text and a link, nothing to set. A click on the logo opens "about", a click on the credit opens the link.
// BE CAREFUL: "about" is the legal notice of the program: who made it, the licence, no warranty, where the source is.
//   The licence (LICENSE, section 5d, and NOTICE.md) asks everybody who shares PNORDE or a changed PNORDE to keep it.
class PnordeInfoPanel final : public juce::Component
{
public:
    enum class Kind { bandcamp, about };
    // ABOUT and BANDCAMP: the same window with different words.
    PnordeInfoPanel(Kind kind, juce::Colour paper, juce::Colour ink,
                    juce::Colour accent)
        : isBandcamp(kind == Kind::bandcamp),
          background(juce::Colour::fromRGB(20, 27, 41)),
          foreground(juce::Colours::white), line(accent)
    {
        juce::ignoreUnused(ink, paper);
        setOpaque(true);
        setSize(isBandcamp ? 390 : 470, isBandcamp ? 139 : 252);
        heading.setText(isBandcamp ? "Check out my bandcamp!!" : "PNORDE - DREAM SEQUENCER",
                        juce::dontSendNotification);
        heading.setFont(font(19.0f, true));
        heading.setColour(juce::Label::textColourId, foreground);
        heading.setBounds(15, 13, 360, 32);
        addAndMakeVisible(heading);
        if (isBandcamp)
        {
            copyableUrl.setMultiLine(false);
            copyableUrl.setReadOnly(true);
            copyableUrl.setText("l4nterns.bandcamp.com", false);
            copyableUrl.setColour(juce::TextEditor::backgroundColourId,
                                  juce::Colour::fromRGB(34, 43, 61));
            copyableUrl.setColour(juce::TextEditor::textColourId,
                                  juce::Colours::white);
            copyableUrl.setColour(juce::TextEditor::highlightColourId, line.withAlpha(0.30f));
            copyableUrl.setColour(juce::TextEditor::highlightedTextColourId,
                                  juce::Colours::white);
            copyableUrl.setColour(juce::TextEditor::outlineColourId, line.withAlpha(0.55f));
            copyableUrl.setFont(font(18.0f));
            copyableUrl.setBounds(18, 57, 352, 35);
            copyableUrl.setPopupMenuEnabled(true);
            addAndMakeVisible(copyableUrl);
            hint.setText("Select and copy the address to open it yourself.",
                         juce::dontSendNotification);
            hint.setBounds(17, 103, 361, 21);
            addAndMakeVisible(hint);
        }
        else
        {
            hint.setText(juce::String("Version ") + PnordeProjectVersion::displayVersion + PnordeProjectVersion::stage, juce::dontSendNotification);
            hint.setBounds(17, 45, 436, 23);
            addAndMakeVisible(hint);
            const auto say = [this](juce::Label& l, const juce::String& text, int y, int h, float size, bool bold)
            {
                l.setText(text, juce::dontSendNotification); l.setFont(font(size, bold)); l.setColour(juce::Label::textColourId, foreground);
                l.setJustificationType(juce::Justification::topLeft); l.setMinimumHorizontalScale(1.0f); l.setBounds(17, y, 436, h); addAndMakeVisible(l);
            };
            say(credit, juce::String::fromUTF8("Created by L\xd0\x94NTERNS, Altered Wave Studios.  \xc2\xa9 2026"), 74, 24, 14.5f, true);
            say(licence, "Free software under the GNU AGPL, version 3. You may use, share and change it, if this credit stays and your changes are "
                         "shared under the same licence. There is no warranty. The licence: gnu.org/licenses/agpl-3.0\nThe music you make with PNORDE is yours.", 102, 76, 13.5f, false);
            say(source, "The source code:", 180, 22, 13.5f, false);
            copyableUrl.setMultiLine(false);
            copyableUrl.setReadOnly(true);
            copyableUrl.setText("github.com/alteredwavestudios/PNORDE", false);
            copyableUrl.setColour(juce::TextEditor::backgroundColourId,
                                  juce::Colour::fromRGB(34, 43, 61));
            copyableUrl.setColour(juce::TextEditor::textColourId,
                                  juce::Colours::white);
            copyableUrl.setColour(juce::TextEditor::highlightColourId, line.withAlpha(0.30f));
            copyableUrl.setColour(juce::TextEditor::highlightedTextColourId,
                                  juce::Colours::white);
            copyableUrl.setColour(juce::TextEditor::outlineColourId, line.withAlpha(0.55f));
            copyableUrl.setFont(font(14.0f));
            copyableUrl.setBounds(18, 204, 434, 34);
            copyableUrl.setPopupMenuEnabled(true);
            addAndMakeVisible(copyableUrl);
        }
        hint.setColour(juce::Label::textColourId, juce::Colours::white);
        copyableUrl.setColour(juce::TextEditor::highlightedTextColourId,
                              juce::Colours::white);
        // Force a real opaque background and contrasting text in EVERY palette.
        // Relying on the inherited TextEditor colours made dark themes unreadable.
        copyableUrl.setOpaque(true);
    }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(background);
        g.setColour(line);
        g.fillRect(0, 0, getWidth(), 3);
    }
private:
    bool isBandcamp;
    juce::Colour background, foreground, line;
    juce::Label heading, hint, credit, licence, source;
    juce::TextEditor copyableUrl;
};

// Lightweight lane-direction dial. Its existing host parameter is the sole
// source of truth, so Ableton automation/MIDI mapping and this UI stay in sync.
class PnordeDirectionDial final : public PnordeLaneDial
{
public:
    PnordeDirectionDial()
    { setup(3, 0, labels, "Direction: FWD, REV, PING or RAND"); }
private:
    static constexpr const char* labels[] { "FWD", "REV", "PING", "RAND" };
};

// ---- WINDOW: LANE DIRECTION -------------------------------------------------
// The direction of one lane: forward, backward, ping-pong, random.
class PnordeDirectionPanel final : public juce::Component, private juce::Timer
{
public:
    // The dial for the direction of a lane, for everybody who likes a dial better than a menu.
    PnordeDirectionPanel(PolyrhythmMIDIProcessor& p, int lane, juce::Colour bg,
                         juce::Colour ink, juce::Colour accent)
        : processor(p), row(lane), background(bg), foreground(ink)
    {
        setSize(238, 164);
        setOpaque(true);
        dial.setPalette(bg, ink, accent);
        dial.setValue(processor.getLaneDirection(row));
        dial.onChange = [this](int direction)
        { processor.setLaneDirection(row, direction); };
        addAndMakeVisible(dial);
        reset.setButtonText("RESTART LANE");
        reset.onClick = [this] { processor.requestLaneReset(row); };
        reset.setColour(juce::TextButton::buttonColourId, bg);
        reset.setColour(juce::TextButton::textColourOffId, ink);
        addAndMakeVisible(reset);
        startTimerHz(12);
    }
    void resized() override
    {
        dial.setBounds(76, 36, 86, 83);
        reset.setBounds(64, 130, 110, 25);
    }
    void paint(juce::Graphics& g) override
    {
        g.fillAll(background);
        g.setColour(foreground);
        g.setFont(font(15.0f, true));
        PnordeText::fitted(g, "LANE DIRECTION", 8, 8, 222, 23,
            juce::Justification::centred, 1);
        g.setFont(font(10.5f));
        PnordeText::draw(g, "FWD / REV / PING-PONG / RANDOM", 9, 114, 220, 16,
            juce::Justification::centred);
    }
private:
    void timerCallback() override
    {
        dial.setValue(processor.getLaneDirection(row));
    }
    PolyrhythmMIDIProcessor& processor;
    const int row;
    juce::Colour background, foreground;
    PnordeDirectionDial dial;
    juce::TextButton reset;
};

// ---- WINDOW: SETTINGS -------------------------------------------------------
// Settings that belong to the song or to this instance (MIDI channel, bend range, theme,
// microtonal output, developer tools). Settings of the computer are in PnordePreferencesPanel.
class PnordeSettingsPanel final : public juce::Component, private juce::Timer
{
public:
    // v0.24.0: the theme here is the one a NEW PNORDE starts with (preferences of the computer). The theme of this
    // song is changed on the main page. hppdSwitch: what HPPD MODE does (PolyrhythmMIDIEditor::switchHppdMode).
    PnordeSettingsPanel(PolyrhythmMIDIProcessor& p, juce::PropertiesFile* prefs, std::function<void()> changed, std::function<void(bool)> hppdSwitch)
        : processor(p), onChanged(std::move(changed))
    {
        setSize(408, 1174);   // v0.7.9: HPPD block moved to the footer HPPD panel
        setOpaque(true);
        theme.addItem("PNORDE default", 1);
        for (int i = 0; i < themeCount; ++i) theme.addItem(themes[i].name, i + 2);
        for (int i = 1; i <= 16; ++i)
            channel.addItem("Channel " + juce::String(i), i);
        const char* ranges[] { "+/-2 semitones", "+/-12 semitones",
                                "+/-24 semitones", "+/-48 semitones" };
        for (int i = 0; i < 4; ++i) bend.addItem(ranges[i], i + 1);
        theme.setSelectedId(PnordeLimits::preferredTheme.keep(prefs == nullptr ? 1 : prefs->getIntValue("defaultTheme", 1)), juce::dontSendNotification);
        theme.setEnabled(prefs != nullptr);
        theme.setTooltip("Every new PNORDE starts with this theme. Songs keep the theme they have. To change the theme of this song, use the theme button at the bottom of the main page.");
        channel.setSelectedId(processor.getDefaultMidiChannel(), juce::dontSendNotification);
        bend.setSelectedId(processor.getEffectiveBendRangeIndex() + 1, juce::dontSendNotification);
        bend.setEnabled(!processor.isMicrotonalScaleSelected());
        bend.setTooltip("Microtonal scales automatically use +/-2 semitones. Match your receiving synth; standard scales restore your saved preference.");
        theme.onChange = [this, prefs]
        {
            if (prefs == nullptr) return;
            prefs->reload(); prefs->setValue("defaultTheme", theme.getSelectedId()); prefs->saveIfNeeded();
            repaint();
        };
        channel.onChange = [this]
        { processor.setDefaultMidiChannel(channel.getSelectedId()); };
        bend.onChange = [this]
        {
            if (!processor.isMicrotonalScaleSelected())
                processor.setBendRangeIndex(bend.getSelectedId() - 1);
            else
                bend.setSelectedId(1, juce::dontSendNotification);
        };
        for (auto* combo : { &theme, &channel, &bend }) addAndMakeVisible(*combo);
        quickProgram.setSliderStyle(juce::Slider::LinearHorizontal);
        quickProgram.setTextBoxStyle(juce::Slider::TextBoxRight, false, 56, 25);
        quickProgram.setRange(1, 4, 1);
        quickProgram.setValue(processor.getSelectedProgram() + 1, juce::dontSendNotification);
        quickProgram.setTooltip("PNORDE Quick Program 1-4. Host parameter PNORDE Quick Program can be mapped to hardware in your DAW.");
        quickProgram.onValueChange = [this]
        {
            processor.selectProgram(juce::roundToInt(quickProgram.getValue()) - 1);
            if (onChanged) onChanged();
        };
        addAndMakeVisible(quickProgram);
        applyPalette();

        animations.setButtonText("Smooth playhead and marker animations");
        fades.setButtonText("Fading scroll edges");
        tooltips.setButtonText("Parameter tooltips");
        animations.setToggleState(processor.getAnimationsEnabled(), juce::dontSendNotification);
        fades.setToggleState(processor.getScrollFadesEnabled(), juce::dontSendNotification);
        tooltips.setToggleState(processor.getTooltipsEnabled(), juce::dontSendNotification);
        animations.onClick = [this]
        { processor.setAnimationsEnabled(animations.getToggleState()); };
        fades.onClick = [this]
        { processor.setScrollFadesEnabled(fades.getToggleState()); if (onChanged) onChanged(); };
        tooltips.onClick = [this]
        { processor.setTooltipsEnabled(tooltips.getToggleState()); if (onChanged) onChanged(); };
        for (auto* toggle : { &animations, &fades, &tooltips }) addAndMakeVisible(*toggle);
        // v0.24.0: the hidden extra. Switching it on gives the footer an HPPD button.
        psychedelic.setButtonText("HPPD MODE");
        psychedelic.setToggleState(PnordeSecrets::hppd(), juce::dontSendNotification);
        psychedelic.onClick = [this, hppdSwitch]
        {
            const bool wanted = psychedelic.getToggleState();
            psychedelic.setToggleState(PnordeSecrets::hppd(), juce::dontSendNotification);      // it changes when the question is answered
            if (hppdSwitch) hppdSwitch(wanted);
        };
        psychedelic.setTooltip("Hallucinogenic Polyrhythm Pattern Discombobulator: moving pictures that play along with your lanes. They move and flash.");
        addAndMakeVisible(psychedelic);
        psychedelicAmount.setSliderStyle(juce::Slider::LinearHorizontal);
        psychedelicAmount.setTextBoxStyle(juce::Slider::TextBoxRight,false,44,23);
        psychedelicAmount.setRange(0,40,1);
        psychedelicAmount.setValue(processor.getPsychedelicIntensity(),juce::dontSendNotification);
        psychedelicAmount.setTextValueSuffix("%");
        psychedelicAmount.setTooltip("HPPD intensity (0-40). Bright, crisp themed geometry.");
        psychedelicAmount.onValueChange=[this]
        {processor.setPsychedelicIntensity(juce::roundToInt(psychedelicAmount.getValue()));
         if (onChanged) onChanged();};
        addAndMakeVisible(psychedelicAmount);
        vibesBleed.setSliderStyle(juce::Slider::LinearHorizontal);
        vibesBleed.setTextBoxStyle(juce::Slider::TextBoxRight, false, 44, 23);
        vibesBleed.setRange(0, 50, 1);
        vibesBleed.setValue(processor.getVibesBleed(), juce::dontSendNotification);
        vibesBleed.setTextValueSuffix("% bleed");
        vibesBleed.setTooltip("HPPD overlay visibility across the interface. 0 = background only.");
        vibesBleed.onValueChange = [this]
        { processor.setVibesBleed(juce::roundToInt(vibesBleed.getValue()));
          if (onChanged) onChanged(); };
        addAndMakeVisible(vibesBleed);
        hppdFps.setSliderStyle(juce::Slider::LinearHorizontal);
        hppdFps.setTextBoxStyle(juce::Slider::TextBoxRight, false, 56, 23);
        hppdFps.setRange(1, 60, 1);
        hppdFps.setValue(processor.getHppdFps(), juce::dontSendNotification);
        hppdFps.setTextValueSuffix(" fps");
        hppdFps.setTooltip("Heavy HPPD frames per second (1-60). Default 12. Higher values increase GUI load; MIDI timing is independent.");
        hppdFps.onValueChange = [this]
        { processor.setHppdFps(juce::roundToInt(hppdFps.getValue())); };
        addAndMakeVisible(hppdFps);
        glowEnabled.setButtonText("Grid glow / halos");
        glowEnabled.setToggleState(processor.getVisualGlowEnabled(), juce::dontSendNotification);
        glowEnabled.setTooltip("Disable bloom/halo passes to save GPU/GUI resources while keeping bright flash changes.");
        glowEnabled.onClick = [this]
        { processor.setVisualGlowEnabled(glowEnabled.getToggleState()); if (onChanged) onChanged(); };
        addAndMakeVisible(glowEnabled);
        hypnosis.setSliderStyle(juce::Slider::LinearHorizontal);
        hypnosis.setTextBoxStyle(juce::Slider::TextBoxRight, false, 84, 23);      // room for "100% glow"
        hypnosis.setRange(0, 100, 1);
        hypnosis.setValue(processor.getHypnosis(), juce::dontSendNotification);
        hypnosis.setTextValueSuffix("% glow");
        hypnosis.setTooltip("How brightly the playing steps glow (0-100).");
        hypnosis.onValueChange = [this]
        { processor.setHypnosis(juce::roundToInt(hypnosis.getValue())); if (onChanged) onChanged(); };
        addAndMakeVisible(hypnosis);
        vibesMode.addItem("NEON NODAL  /  kaleidoscopic geometry", 1);
        vibesMode.addItem("PHASE WEAVE  /  flowing rhythmic ribbons", 2);
        vibesMode.addItem("PRISM SPIKES  /  incoming triangular shards", 3);
        vibesMode.addItem("UNCANNY CHESS  /  warped chessboard", 4);
        vibesMode.addItem("CHROMATIC DRIFT  /  living gradient", 5);
        vibesMode.setSelectedId(processor.getVibesMode() + 1, juce::dontSendNotification);
        vibesMode.setTooltip("Only the selected effect is loaded. Switches release the old renderer and its cached image.");
        vibesMode.onChange = [this]
        {
            processor.setVibesMode(vibesMode.getSelectedId() - 1);
            if (onChanged) onChanged();
        };
        addAndMakeVisible(vibesMode);
        nextVibe.setButtonText("NEXT HPPD >");
        nextVibe.setTooltip("Unload the current HPPD renderer and load the next one; only one stays active.");
        nextVibe.onClick = [this]
        {
            const int nextId = vibesMode.getSelectedId() % 5 + 1;
            vibesMode.setSelectedId(nextId, juce::sendNotificationSync);
        };
        addAndMakeVisible(nextVibe);

        microMode.addItem("Standard bend: +/-2; SLIDE = pitch approach", 1);
        microMode.addItem("EXPERIMENTAL MPE: +/-2; member channel 2", 2);
        // Older mode 2 is an alias for standard; do not expose a duplicate.
        microMode.setSelectedId(processor.getMicroOutputMode() == 1 ? 2 : 1,
                                juce::dontSendNotification);
        microMode.onChange = [this]
        {
            processor.setMicroOutputMode(microMode.getSelectedId()-1);
            processor.requestMidiPanic();
            if (onChanged) onChanged();
        };
        // v0.9.4: OUTPUT (STANDARD / POLY AT / MPE / KEYMAP) lives in the footer now.
        microMode.setVisible(false);
        mpePoly.setButtonText("EXPERIMENTAL: Poly Aftertouch (independent)");
        mpePoly.setToggleState(processor.getExperimentalPolyPressure(), juce::dontSendNotification);
        mpePoly.onClick = [this]
        { processor.setExperimentalPolyPressure(mpePoly.getToggleState()); };
        mpePoly.setVisible(false);   // v0.9.4: footer OUTPUT = POLY AT
        diagnostics.setJustificationType(juce::Justification::centredLeft);
        diagnostics.setFont(font(11.0f));
        addAndMakeVisible(diagnostics);
        refreshDiagnostics.setButtonText("Refresh MIDI Diagnostics");
        refreshDiagnostics.setTooltip("Displays PNORDE-generated pitch bends, not what your DAW delivers.");
        refreshDiagnostics.onClick = [this] { updateDiagnostics(); };
        addAndMakeVisible(refreshDiagnostics);
        updateDiagnostics();
        experimental.setButtonText("Dark mode lighting");
        experimental.setToggleState(processor.getExperimentalLightsEnabled(), juce::dontSendNotification);
        experimental.onClick = [this]
        {
            processor.setExperimentalLightsEnabled(experimental.getToggleState());
            darkness.setEnabled(experimental.getToggleState());
            if (onChanged) onChanged();
        };
        addAndMakeVisible(experimental);

        darkness.setSliderStyle(juce::Slider::LinearHorizontal);
        darkness.setTextBoxStyle(juce::Slider::TextBoxRight, false, 42, 22);
        darkness.setRange(0.0, 75.0, 1.0);
        darkness.setTextValueSuffix("%");
        darkness.setValue(processor.getDarknessPercent(), juce::dontSendNotification);
        darkness.onValueChange = [this]
        { processor.setDarknessPercent(juce::roundToInt(darkness.getValue()));
          updateDarknessTip();
          if (onChanged) onChanged(); };
        addAndMakeVisible(darkness);
        darkness.setEnabled(processor.getExperimentalLightsEnabled());
        darkness.setTooltip("Ctrl/Cmd + mouse wheel anywhere over PNORDE: up = brighter, down = darker. Disabled in simple mode.");
        darknessTip.setJustificationType(juce::Justification::centredRight);
        darknessTip.setFont(font(12.0f, true));
        addAndMakeVisible(darknessTip);
        updateDarknessTip();
        developerEnabled.setButtonText("Enable Developer Tools (diagnostics only)");
        developerEnabled.setToggleState(processor.isDeveloperModeEnabled(), juce::dontSendNotification);
        developerEnabled.setTooltip("Opt-in timing and MIDI counters; does not change playback or saved presets.");
        developerEnabled.onClick = [this]
        {
            processor.setDeveloperModeEnabled(developerEnabled.getToggleState());
            processor.resetDeveloperStats();
            refreshDeveloperReport();
        };
        addAndMakeVisible(developerEnabled);
        developerReport.setMultiLine(true);
        developerReport.setReadOnly(true);
        developerReport.setScrollbarsShown(true);
        developerReport.setFont(PnordeFonts::mono(12.0f, false));
        developerReport.setTooltip("Output-only MIDI flight recorder freezes at a stop. Reset to record the next stop.");
        addAndMakeVisible(developerReport);
        developerRefresh.setButtonText("Refresh / Reset counters");
        developerRefresh.onClick = [this]
        {
            processor.resetDeveloperStats();
            refreshDeveloperReport();
        };
        addAndMakeVisible(developerRefresh);
        developerCopy.setButtonText("Copy diagnostic report");
        developerCopy.onClick = [this]
        { juce::SystemClipboard::copyTextToClipboard(processor.getDeveloperReport()); };
        addAndMakeVisible(developerCopy);
        applyPalette(); // Style the newly constructed diagnostic controls too.
        refreshDeveloperReport();
        startTimerHz(12); // UI only: synchronise host/shortcut brightness updates.

        panic.setButtonText("MIDI PANIC - All Notes Off");
        panic.onClick = [this] { processor.preview().stop(); processor.requestMidiPanic(); };
        addAndMakeVisible(panic);
    }

    void paint(juce::Graphics& g) override
    {
        const auto& p = themes[juce::jlimit(0, themeCount - 1, processor.getThemeIndex())];
        g.fillAll(p.paper);
        g.setColour(p.coral); g.fillRect(0, 0, getWidth(), 5);
        g.setColour(p.ink); g.setFont(font(22.0f, true));
        PnordeText::draw(g, "PNORDE  /  SETTINGS", 18, 18, getWidth() - 36, 35,
                   juce::Justification::centredLeft);
        g.setFont(font(12.0f)); g.setColour(p.ink.withAlpha(0.95f));
        PnordeText::draw(g, "Theme of every new PNORDE", 20, 75, 240, 18, juce::Justification::centredLeft);
        {
            const auto& swatch = themes[juce::jlimit(0, themeCount - 1, theme.getSelectedId() - 2)];
            const float d = 20.0f, x = static_cast<float>(getWidth()) - 40.0f, y = 73.0f;
            juce::ColourGradient grad(swatch.coral, x, y, swatch.teal, x + d, y + d, false);
            grad.addColour(0.50, swatch.lavender);
            g.setGradientFill(grad);
            g.fillEllipse(x, y, d, d);
            g.setColour(p.ink.withAlpha(0.55f));
            g.drawEllipse(x, y, d, d, 1.0f);
        }
        g.setColour(p.ink.withAlpha(0.95f));       // v0.24.0: these words were pale before
        PnordeText::draw(g, "Default MIDI channel", 20, 133, 230, 18,
                   juce::Justification::centredLeft);
        PnordeText::draw(g, "Quick-load program (1-4)", 20, 191, 230, 18, juce::Justification::centredLeft);
        PnordeText::draw(g, "Pitch bend range", 20, 249, 230, 18,
                   juce::Justification::centredLeft);
        PnordeText::draw(g, "DARK MODE", 20, 307, 155, 18,
                   juce::Justification::centredLeft);
        g.setColour(p.ink.withAlpha(0.24f));
        g.drawHorizontalLine(378, 18.0f, static_cast<float>(getWidth() - 18));
        g.drawHorizontalLine(508, 18.0f, static_cast<float>(getWidth() - 18));
        g.drawHorizontalLine(756, 18.0f, static_cast<float>(getWidth() - 18));
        g.setColour(p.ink.withAlpha(0.92f));
        PnordeText::draw(g, "GRID GLOW / HYPNOSIS", 20, 510, 355, 17,
                   juce::Justification::centredLeft);
        g.setFont(font(12.0f));
        g.setColour(p.ink.withAlpha(0.92f));
        PnordeText::draw(g, "Microtonal MIDI output", 20, 620, 330, 16,
                   juce::Justification::centredLeft);
        g.setFont(font(11.0f));
        PnordeText::draw(g, "Now on the main page: footer OUT (STANDARD / POLY AT / MPE / KEYMAP) and EXPRESS.", 20, 641, 520, 26,
                   juce::Justification::centredLeft);
        g.setColour(p.ink.withAlpha(0.85f));
        PnordeText::draw(g, juce::String("PNORDE v") + PnordeProjectVersion::displayVersion
                   , 18, 785,
                   getWidth() - 36, 15, juce::Justification::centredLeft);
        g.setColour(p.ink.withAlpha(0.24f));
        g.drawHorizontalLine(807, 18.0f, static_cast<float>(getWidth() - 18));
        g.setColour(p.ink);
        g.setFont(font(16.0f, true));
        PnordeText::draw(g, "DEVELOPER TOOLS  /  OPT-IN", 20, 813, getWidth() - 40, 22,
                   juce::Justification::centredLeft);
    }
    void resized() override
    {
        const int w = getWidth() - 40;
        theme.setBounds(20, 95, w, 28);
        channel.setBounds(20, 153, w, 28);
        quickProgram.setBounds(20, 211, w, 28);
        bend.setBounds(20, 269, w, 28);
        darkness.setBounds(20, 329, w, 32);
        darknessTip.setBounds(178, 300, w - 160, 28);
        experimental.setBounds(20, 373, w, 26);
        animations.setBounds(20, 410, w, 26);
        fades.setBounds(20, 440, w, 26);
        tooltips.setBounds(20, 470, w, 26);

        // v0.7.9: the HPPD controls moved to the footer HPPD panel.
        psychedelic.setBounds(20, 585, w, 26);          // v0.24.0: HPPD MODE
        for (juce::Component* c : { static_cast<juce::Component*>(&psychedelicAmount),
                                    static_cast<juce::Component*>(&vibesBleed),
                                    static_cast<juce::Component*>(&vibesMode),
                                    static_cast<juce::Component*>(&nextVibe),
                                    static_cast<juce::Component*>(&hppdFps) })
        { c->setVisible(false); c->setBounds(0, 0, 0, 0); }
        glowEnabled.setBounds(20, 532, w, 23);
        hypnosis.setBounds(20, 558, w, 25);
        microMode.setBounds(20, 641, w, 26);
        mpePoly.setBounds(20, 672, w, 23);
        diagnostics.setBounds(20, 698, w, 15);
        refreshDiagnostics.setBounds(20, 716, w, 24);
        panic.setBounds(20, 747, w, 25);
        developerEnabled.setBounds(20, 839, w, 25);
        developerReport.setBounds(20, 869, w, 245);
        developerRefresh.setBounds(20, 1125, (w - 8) / 2, 28);
        developerCopy.setBounds(28 + (w - 8) / 2, 1125, (w - 8) / 2, 28);
    }
private:
    void updateDarknessTip()
    {
        const auto next = juce::String(processor.getDarknessPercent())
            + "% dimmed  |  Ctrl/Cmd + wheel";
        if (darknessTip.getText() != next)
            darknessTip.setText(next, juce::dontSendNotification);
    }
    void timerCallback() override
    {
        const auto enabled = processor.getExperimentalLightsEnabled();
        if (experimental.getToggleState() != enabled)
            experimental.setToggleState(enabled, juce::dontSendNotification);
        darkness.setEnabled(enabled);
        if (juce::roundToInt(quickProgram.getValue()) != processor.getSelectedProgram() + 1)
            quickProgram.setValue(processor.getSelectedProgram() + 1, juce::dontSendNotification);
        if (juce::roundToInt(darkness.getValue()) != processor.getDarknessPercent())
            darkness.setValue(processor.getDarknessPercent(), juce::dontSendNotification);
        updateDarknessTip();
        if (++developerRefreshTicks >= 6)
        {
            developerRefreshTicks = 0;
            // Only redraw the diagnostic text while Developer Mode is ON.
            if (processor.isDeveloperModeEnabled()) refreshDeveloperReport();
        }
    }
    void refreshDeveloperReport()
    {
        developerReport.setText(processor.getDeveloperReport(), false);
    }
    // The colours of the theme, for every control of this window.
    void applyPalette()
    {
        const auto& p = themes[juce::jlimit(0, themeCount - 1, processor.getThemeIndex())];
        for (auto* combo : { &theme, &channel, &bend, &microMode, &vibesMode })
        {
            combo->setColour(juce::ComboBox::backgroundColourId, p.cream);
            combo->setColour(juce::ComboBox::textColourId, p.ink);
            combo->setColour(juce::ComboBox::arrowColourId, p.ink);
            combo->setColour(juce::ComboBox::outlineColourId, p.teal);
        }
        for (auto* toggle : { &animations, &fades, &tooltips, &experimental, &mpePoly, &psychedelic, &glowEnabled })
        {
            toggle->setColour(juce::ToggleButton::textColourId, p.ink);
            toggle->setColour(juce::ToggleButton::tickColourId,
                p.paper.getPerceivedBrightness() > 0.55f ? juce::Colours::black : p.ink);
            toggle->setColour(juce::ToggleButton::tickDisabledColourId, p.ink.withAlpha(0.5f));
        }
        psychedelicAmount.setColour(juce::Slider::textBoxTextColourId,p.ink);
        psychedelicAmount.setColour(juce::Slider::textBoxBackgroundColourId,p.cream);
        psychedelicAmount.setColour(juce::Slider::thumbColourId,p.teal);
        vibesBleed.setColour(juce::Slider::textBoxTextColourId,p.ink);
        vibesBleed.setColour(juce::Slider::textBoxBackgroundColourId,p.cream);
        vibesBleed.setColour(juce::Slider::thumbColourId,p.lavender);
        hppdFps.setColour(juce::Slider::textBoxTextColourId,p.ink);
        hppdFps.setColour(juce::Slider::textBoxBackgroundColourId,p.cream);
        hppdFps.setColour(juce::Slider::thumbColourId,p.cyan);
        hypnosis.setColour(juce::Slider::textBoxTextColourId,p.ink);
        hypnosis.setColour(juce::Slider::textBoxBackgroundColourId,p.cream);
        hypnosis.setColour(juce::Slider::thumbColourId,p.pink);
        darknessTip.setColour(juce::Label::textColourId, p.ink);
        darknessTip.setColour(juce::Label::backgroundColourId, p.teal.withAlpha(0.10f));
        darkness.setColour(juce::Slider::textBoxTextColourId, p.ink);
        darkness.setColour(juce::Slider::textBoxBackgroundColourId, p.cream);
        darkness.setColour(juce::Slider::textBoxOutlineColourId, p.middle);
        darkness.setColour(juce::Slider::thumbColourId, p.teal);
        darkness.setColour(juce::Slider::trackColourId, p.teal);
        quickProgram.setColour(juce::Slider::thumbColourId, p.teal);
        quickProgram.setColour(juce::Slider::trackColourId, p.teal);
        quickProgram.setColour(juce::Slider::textBoxTextColourId, p.ink);
        quickProgram.setColour(juce::Slider::textBoxBackgroundColourId, p.cream);
        diagnostics.setColour(juce::Label::textColourId, p.ink);
        refreshDiagnostics.setColour(juce::TextButton::buttonColourId, p.cream);
        refreshDiagnostics.setColour(juce::TextButton::textColourOffId, p.ink);
        panic.setColour(juce::TextButton::buttonColourId, p.cream);
        panic.setColour(juce::TextButton::textColourOffId, p.ink);
        developerEnabled.setColour(juce::ToggleButton::textColourId, p.ink);
        developerEnabled.setColour(juce::ToggleButton::tickColourId, p.teal);
        developerReport.setColour(juce::TextEditor::backgroundColourId, p.cream);
        developerReport.setColour(juce::TextEditor::textColourId, p.ink);
        for (auto* button : { &developerRefresh, &developerCopy })
        {
            button->setColour(juce::TextButton::buttonColourId, p.cream);
            button->setColour(juce::TextButton::textColourOffId, p.ink);
        }
    }
    void updateDiagnostics()
    {
        const int bendValue = processor.getLastPitchWheelValue();
        diagnostics.setText("Bend=" + juce::String(bendValue) +
            "  Tuning offset=" + juce::String(processor.getLastTuningOffsetCents()) +
            "c  Messages=" + juce::String(processor.getPitchWheelSendCount()),
            juce::dontSendNotification);
    }
    PolyrhythmMIDIProcessor& processor;
    std::function<void()> onChanged;
    juce::ComboBox theme, channel, bend, microMode, vibesMode;
    juce::ToggleButton animations, fades, tooltips, experimental, mpePoly, psychedelic, glowEnabled;
    juce::Label diagnostics;
    juce::TextButton refreshDiagnostics;
    juce::TextButton nextVibe;
    juce::Slider darkness, psychedelicAmount, vibesBleed, hppdFps, hypnosis, quickProgram;
    juce::Label darknessTip;
    juce::TextButton panic;
    juce::ToggleButton developerEnabled;
    juce::TextEditor developerReport;
    juce::TextButton developerRefresh, developerCopy;
    int developerRefreshTicks = 0;
};


// Settings are intentionally taller than a minimum-height PNORDE editor.
// Keep their full-size controls legible and scroll within a bounded child,
// rather than allowing a 914px CallOutBox to escape a 760px host window.
class PnordeSettingsViewport final : public juce::Component
{
public:
    PnordeSettingsViewport(std::unique_ptr<juce::Component> contents, int maxHeight)
    {
        const int contentWidth = contents->getWidth();
        const int contentHeight = contents->getHeight();
        const int panelHeight = juce::jmin(contentHeight, juce::jmax(240, maxHeight));
        setSize(contentWidth + 12, panelHeight);
        viewport.setViewedComponent(contents.release(), true);
        viewport.setScrollBarsShown(true, false);
        viewport.setScrollBarThickness(10);
        addAndMakeVisible(viewport);
    }
    void resized() override { viewport.setBounds(getLocalBounds()); }
private:
    juce::Viewport viewport;
};

// ============================================================================
// UNIFIED LANE VISUAL RULES - used by ordinary, PROGRAM and CHORD rows
// ============================================================================
// This is one source of truth for header contrast, inactive ON/OFF identity,
// step-number contrast, rail lighting and after-dimmer cell illumination.
// The *content* of a cell (pitch bar, chord count, PROGRAM value) remains
// lane-specific. No audio-thread or saved-state data passes through here.
struct PnordeLaneVisual final
{
    static juce::Colour accent(const ThemeDefinition& theme, bool chord) noexcept
    {
        return chord ? theme.cyan.interpolatedWith(theme.sage, 0.16f)
                     : theme.lavender;
    }
    // v0.9.1: a FREE STRUM lane is its own instrument, so it wears a sibling
    // of the CHORD colour (turned ~40 degrees toward violet) instead of the same one.
    static juce::Colour strum(const ThemeDefinition& theme, bool linked) noexcept
    {
        const auto chord = accent(theme, true);
        if (linked) return chord;
        float hue = chord.getHue() + 0.11f;
        if (hue > 1.0f) hue -= 1.0f;
        return juce::Colour::fromHSV(hue, juce::jlimit(0.35f, 1.0f, chord.getSaturation() * 1.05f),
                                     chord.getBrightness(), 1.0f);
    }
    static float darkness(const PolyrhythmMIDIProcessor& processor) noexcept
    {
        return PnordeVisualPolicy::darkness(
            static_cast<float>(processor.getDarknessPercent()),
            processor.getExperimentalLightsEnabled());
    }
    static juce::Colour title(juce::Colour hue, juce::Colour paper,
                              float dimmerFraction) noexcept
    {
        const float emit = PnordeVisualPolicy::emission(
            paper.getPerceivedBrightness(), dimmerFraction);
        const auto onLight = hue.interpolatedWith(juce::Colours::black, 0.46f);
        const auto onDark = hue.interpolatedWith(juce::Colours::white, 0.44f);
        return onLight.interpolatedWith(onDark, emit);
    }
    static juce::Colour number(juce::Colour hue,
                               float darknessFraction, bool lit) noexcept
    {
        const float dim = juce::jlimit(0.0f, 0.75f, darknessFraction);
        if (PnordeAccess::now().contrast)                                // v0.23.1: the numbers of the steps, clearly readable
        {
            const bool dark = PnordeVisualPolicy::highContrastLightText(PnordeStyle::surface().getPerceivedBrightness(), darknessFraction);
            return lit ? (dark ? juce::Colours::white : juce::Colours::black) : hue.interpolatedWith(dark ? juce::Colours::white : juce::Colours::black, 0.62f);
        }
        if (!lit)
            return hue.interpolatedWith(juce::Colours::black,
                0.46f + dim * 0.48f);
        return hue.interpolatedWith(juce::Colours::white,
            0.35f + dim * 0.73f);
    }
    static juce::Colour off(juce::Colour paper, juce::Colour hue) noexcept
    {
        // OFF means subdued in the SAME hue, not generic neutral grey.
        // The auxiliary OFF state must not look as bright as a populated
        // PROGRAM/CHORD cell on pale themes, nor wash out under HPPD.
        const bool dark = paper.getPerceivedBrightness() < 0.5f;
        const auto subduedBase = dark ? paper.darker(0.26f)
                                      : paper.interpolatedWith(juce::Colours::black, 0.19f);
        return subduedBase.interpolatedWith(hue, dark ? 0.19f : 0.12f);
    }
    static juce::Colour valueText(juce::Colour paper, juce::Colour ink,
                                  float darknessFraction, bool filled) noexcept
    {
        if (filled) return juce::Colours::black.withAlpha(0.96f);
        const auto brightText = juce::Colours::white.withAlpha(0.95f);
        const auto normalText = paper.getPerceivedBrightness() < 0.5f
            ? brightText : ink.withAlpha(0.96f);
        return normalText.interpolatedWith(brightText,
            PnordeVisualPolicy::emission(paper.getPerceivedBrightness(), darknessFraction));
    }
    static void laneBackdrop(juce::Graphics& g,
                             juce::Rectangle<float> bounds, juce::Colour paper,
                             juce::Colour hue, float hoverFade)
    {
        // v0.7.7: chamfered HUD panel with a permanent hairline in the lane
        // hue. Hover keeps its eased fade but now "locks on" with brackets
        // that slide in from slightly outside the panel.
        const bool dark = paper.getPerceivedBrightness() < 0.50f;
        const float hover = PnordeLaneHover::ease(hoverFade);
        const auto panel = PnordeStyle::chamfer(bounds, PnordeStyle::panelCut);
        const PnordePictures::Shared pictures;       // v0.24.0: a remembered picture of the shade, it is much faster
        g.setFillType(pictures->shade(bounds, paper.brighter(dark ? 0.05f : 0.0f).withAlpha(0.66f), paper.darker(dark ? 0.05f : 0.02f).withAlpha(0.56f)));
        g.fillPath(panel);
        g.setColour(hue.withAlpha(dark ? 0.26f : 0.30f));
        g.strokePath(panel, juce::PathStrokeType(1.0f));
        // Tiny index notch on the cut corner: a hint of instrument labelling.
        g.setColour(hue.withAlpha(0.70f));
        g.fillRect(bounds.getX() + PnordeStyle::panelCut + 4.0f, bounds.getY(), 14.0f, 2.0f);
        if (hover <= 0.001f) return;
        g.setColour(hue.interpolatedWith(juce::Colours::white, 0.5f)
                       .withAlpha((dark ? 0.06f : 0.05f) * hover));
        g.fillPath(panel);
        g.setColour(hue.brighter(dark ? 0.70f : 0.25f).withAlpha(0.60f * hover));
        g.strokePath(panel, juce::PathStrokeType(dark ? 1.6f : 1.3f));
        const float slide = (1.0f - hover) * 6.0f;
        PnordeStyle::brackets(g, bounds.expanded(3.0f + slide),
            hue.brighter(dark ? 0.80f : 0.15f).withAlpha(0.95f * hover), 14.0f, 2.0f);
    }
    // One cell of the CHORD or PROGRAM lane, in the same style as all others.
    static void auxCell(juce::Graphics& g, juce::Rectangle<float> bounds,
                        juce::Colour paper, juce::Colour hue, bool inRange,
                        bool filled, bool active, bool hovered, float progress,
                        bool animated)
    {
        if (active || hovered)
        {
            g.setColour(hue.brighter(0.65f).withAlpha(active ? 0.28f : 0.19f));
            g.fillRoundedRectangle(bounds.expanded(active ? 8.0f : 5.0f), 11.0f);
        }
        if (inRange && filled)
        {
            g.setColour(hue.brighter(0.65f).withAlpha(0.23f));
            g.fillRoundedRectangle(bounds.expanded(4.0f), 8.0f);
        }
        g.setColour(!inRange ? paper.contrasting(0.06f).withAlpha(0.08f)
                    : filled ? hue.brighter(0.54f) : off(paper, hue));
        g.fillRoundedRectangle(bounds, PnordeStyle::cellRadius);
        g.setColour(hue.brighter(active ? 1.05f : hovered ? 0.85f : 0.48f)
                       .withAlpha(inRange ? 0.94f : 0.17f));
        g.drawRoundedRectangle(bounds, PnordeStyle::cellRadius,
                               active ? 2.4f : hovered ? 2.0f : 1.3f);
        if (active && animated)
        {
            g.setColour(hue.brighter(0.8f).withAlpha(0.85f));
            g.fillRoundedRectangle(bounds.getX() + 3.0f,
                bounds.getBottom() - 6.0f,
                juce::jmax(1.0f, (bounds.getWidth() - 6.0f)
                    * juce::jlimit(0.0f, 1.0f, progress)), 3.0f, 1.5f);
        }
    }
    static void rail(juce::Graphics& g, juce::Rectangle<float> bounds,
                     juce::Colour hue, float phase, bool playing,
                     bool animated, float darknessFraction)
    {
        // PnordeLights is already the standard renderer for ordinary lanes.
        const float attack = playing && animated
            ? std::exp(-9.0f * juce::jlimit(0.0f, 1.0f, phase)) : 0.0f;
        PnordeLights::draw(g, bounds, hue, 0.13f + 0.87f * attack,
                           darknessFraction, 1.0f, 2.0f);
    }
    static void reilluminate(juce::Graphics& g, juce::Rectangle<float> bounds,
                             juce::Colour paper, juce::Colour hue,
                             float darknessFraction, bool inRange, bool filled,
                             bool active, float phase, bool animated,
                             bool glowEnabled, float glowStrength)
    {
        const float amount = PnordeVisualPolicy::relightOpacity(darknessFraction);
        if (!inRange) return;
        // A light palette under heavy HPPD darkness needs DARK empty cells
        // with WHITE lettering. Re-lighting its original cream-coloured OFF
        // fill would make white text disappear again (the v0.6.45 bug).
        const bool dimmedLightTheme = paper.getPerceivedBrightness() >= 0.50f
            && darknessFraction >= 0.30f;
        const auto inactive = dimmedLightTheme
            ? hue.interpolatedWith(juce::Colours::black, 0.58f)
            : off(paper, hue);
        const auto tint = filled ? hue.brighter(0.54f) : inactive;
        if (amount >= 0.01f)
        {
            g.setColour(tint.withAlpha(amount));
            g.fillRoundedRectangle(bounds, 5.0f);
        }
        // All lane types now use the SAME light engine on the final pass.
        // There is a small steady backlight even for an OFF cell, then an
        // immediate clock-edge flash that decays with the lane's step phase.
        // ON cells are intentionally brighter than OFF cells. This function
        // runs *after* the global darkness overlay and before foreground text.
        const float attack = active ? (animated
            ? std::exp(-8.0f * juce::jlimit(0.0f, 1.0f, phase)) : 1.0f) : 0.0f;
        const float flash = active ? 0.28f + 0.72f * attack : 0.0f;
        const float power = filled ? 1.0f : 0.61f;
        const float gain = glowEnabled ? juce::jlimit(0.0f, 1.0f, glowStrength) : 0.0f;
        if (flash > 0.02f && gain > 0.01f)
        {
            // Broad radial gradient = a soft, blurred halo, not an opaque
            // rectangular outline.  Paint it before the solid cell flash.
            // Only the active cell pays the cost of this extra draw call.
            const float radius = juce::jmax(bounds.getWidth() * 1.95f, 33.0f);
            const auto centre = bounds.getCentre();
            const auto glowColour = hue.brighter(0.55f);
            const PnordePictures::Shared pictures;       // v0.24.0
            pictures->drawLight(g, centre, radius, glowColour, juce::jlimit(0.0f, 0.34f, flash * power * gain * 0.29f), 0.12f / 0.29f, 0.35f);
            PnordeLights::cellHalo(g, bounds, hue,
                flash * power, darknessFraction, gain);
        }
        PnordeLights::cellBackdrop(g, bounds, hue, darknessFraction,
            flash * power * (0.75f + 0.25f * gain), filled);
        if (active)
        {
            g.setColour(hue.brighter(filled ? 0.8f : 0.35f)
                .withAlpha((filled ? 0.64f : 0.40f) * flash));
            g.fillRoundedRectangle(bounds.reduced(1.4f), 4.0f);
            if (filled)
                PnordeLights::cellFill(g, bounds.reduced(3.0f), hue,
                    darknessFraction, flash, flash * gain);
            g.setColour(hue.interpolatedWith(juce::Colours::white,
                0.45f + 0.40f * attack).withAlpha(0.98f));
            g.drawRoundedRectangle(bounds.expanded(2.5f), 7.5f,
                filled ? 2.8f : 2.0f);
        }
    }
    // The name of a lane, with its glow.
    static void drawTitle(juce::Graphics& g, const juce::String& label,
                          juce::Rectangle<int> bounds, juce::Colour hue,
                          juce::Colour paper, float dimmerFraction, bool glowing)
    {
        const auto light = title(hue, paper, dimmerFraction);
        const float glow = PnordeVisualPolicy::emission(
            paper.getPerceivedBrightness(), dimmerFraction);
        if (glowing && glow > 0.10f)
        {
            g.setColour(light.withAlpha(0.25f * glow));
            PnordeText::fitted(g, label, bounds.translated(-1, 0), juce::Justification::centred, 1);
            PnordeText::fitted(g, label, bounds.translated(1, 0), juce::Justification::centred, 1);
        }
        g.setColour(light.withAlpha(0.99f));
        PnordeText::fitted(g, label, bounds, juce::Justification::centred, 1);
    }
};

// JUCE's stock ToggleButton drawing depends on its surrounding LookAndFeel.
// A small, explicit high-contrast checkbox avoids washed-out boxes/ticks on
// the light palettes and remains legible when the future SLIDE box is disabled.
class PnordeChordOptionToggle final : public juce::ToggleButton
{
public:
    void setPalette(juce::Colour paper, juce::Colour ink, juce::Colour hue)
    { surface = paper; type = ink; accentColour = hue; repaint(); }
    void paintButton(juce::Graphics& g, bool highlighted, bool pressed) override
    {
        const bool enabled = isEnabled();
        const float x = 3.0f, y = (getHeight() - 17.0f) * 0.5f;
        juce::Rectangle<float> square(x, y, 17.0f, 17.0f);
        g.setColour(enabled ? surface.interpolatedWith(accentColour, 0.13f)
                            : surface.interpolatedWith(type, 0.07f));
        g.fillRoundedRectangle(square, 3.5f);
        g.setColour(enabled ? type.withAlpha(0.88f) : type.withAlpha(0.52f));
        g.drawRoundedRectangle(square, 3.5f, 1.5f);
        if (getToggleState())
        {
            juce::Path tick;
            tick.startNewSubPath(x + 4.0f, y + 8.5f);
            tick.lineTo(x + 7.1f, y + 12.0f);
            tick.lineTo(x + 13.8f, y + 4.7f);
            g.setColour(enabled ? type : type.withAlpha(0.60f));
            g.strokePath(tick, juce::PathStrokeType(2.4f));
        }
        g.setColour(type.withAlpha(enabled ? 1.0f : 0.58f));
        g.setFont(font(13.0f));
        PnordeText::fitted(g, getButtonText(), 28, 0, juce::jmax(0,getWidth()-31),
                         getHeight(), juce::Justification::centredLeft, 1);
        (void) highlighted;
        (void) pressed;
    }
private:
    juce::Colour surface = juce::Colours::black;
    juce::Colour type = juce::Colours::white;
    juce::Colour accentColour = juce::Colours::cyan;
};

// This helper is GUI-only: it computes what the chord currently SOUNDS like,
// using the same pure function as the MIDI engine.  It never changes saved
// notes and is NEVER called from the real-time audio callback.
static PnordeChordNaming::PlaybackNotes pnordeChordSoundingNotes(
    const PolyrhythmMIDIProcessor& processor, int step)
{
    std::array<int, 12> original {};
    original.fill(-1);
    const int count = juce::jlimit(0, 12, processor.getChordNoteCount(step));
    for (int i = 0; i < count; ++i)
        original[static_cast<size_t>(i)] = processor.getChordNote(step, i);
    const int octaveLaneStep = processor.getLaneCurrentStep(4);
    const int octaveLaneValue = processor.getChordFollowOctave(step)
        ? processor.getLaneValue(4, juce::jlimit(0, 127, octaveLaneStep)) : 0;
    PnordeChordNaming::PlaybackNotes out;
    for (int i = 0; i < count; ++i)
    {   // v0.25.1: the engine itself says what it plays
        const double exact = processor.chordExact(step, original[static_cast<size_t>(i)], processor.getChordFollowOctave(step), octaveLaneValue);
        const int note = exact < 0.0 ? -1 : static_cast<int>(std::lround(exact));
        if (note < 0 || note > 127) continue;
        out.micro = out.micro || (processor.getScale() >= 32 && std::abs(exact - note) > 0.001);
        if (std::find(out.notes.begin(), out.notes.begin() + out.count, note) == out.notes.begin() + out.count) out.notes[static_cast<size_t>(out.count++)] = note;
    }
    return out;
}
// The name of the chord in this cell, from the notes that really sound.
static PnordeChordNaming::Result pnordeChordAnalysis(
    const PolyrhythmMIDIProcessor& processor, int step)
{
    const auto sounding = pnordeChordSoundingNotes(processor, step);
    return PnordeChordNaming::detect(sounding.notes.data(), sounding.count,
                                     sounding.micro);
}
// v0.7.7: chord names use the UI face; flat/sharp signs (not in Chakra
// Petch) are filled per glyph run from Segoe UI Symbol by font fallback.
static juce::Font pnordeChordSymbolFont(float size, bool bold = true)
{
    return PnordeFonts::ui(size, bold);
}

// The CHORD recorder stores the pitches from live MIDI exactly as
// played. Names are read-only descriptions. Note Off never removes a captured
// pitch, so a musician can record the voicing one note at a time.
class PnordeChordRecorderPanel final : public juce::Component, private juce::Timer
{
    // Each column is an independent scrollable list. This model converts
    // the chosen row into a chord parameter; no MIDI memory is edited until
    // the user explicitly presses APPLY CHORD.
    class ChoiceModel final : public juce::ListBoxModel
    {
    public:
        ChoiceModel(PnordeChordRecorderPanel& p, int kind) : panel(p), column(kind) {}
        int getNumRows() override
        {
            return column == 0 ? PnordeChordBuilder::qualityCount() :
                   column == 1 ? 12 :
                   int(PnordeAdvancedVoicings::Count);
        }
        void paintListBoxItem(int row, juce::Graphics& g, int width, int height,
                              bool selected) override
        {
            // Selection can change while JUCE is repainting after a quality
            // change. Never look up a stale row in the chord recipe array.
            if (row < 0 || row >= getNumRows()) return;
            // The selected row must remain legible in every PNORDE palette.
            if (selected)
            {
                g.setColour(panel.accent.withAlpha(0.82f));
                g.fillRoundedRectangle(1.0f, 1.0f,
                    static_cast<float>(width-2), static_cast<float>(height-2), 4.0f);
            }
            else if ((row % 2) == 0)
            {
                g.setColour(panel.background.interpolatedWith(panel.accent, 0.09f));
                g.fillRect(0, 0, width, height);
            }
            juce::String label;
            if (column == 0) label = juce::String::fromUTF8(PnordeChordBuilder::recipes[row].name);
            else if (column == 1) label = juce::String::fromUTF8(PnordeChordBuilder::rootName(row));
            else label = juce::String(PnordeAdvancedVoicings::name(row));
            const bool enabled = column != 2 || panel.validVoicing(row);
            g.setColour((selected ? panel.accent.contrasting(0.96f) : panel.textColour)
                .withAlpha(enabled ? 1.0f : 0.40f));
            g.setFont(column == 1 ? pnordeChordSymbolFont(15.0f,selected)
                                    : font(12.0f, selected));
            PnordeText::fitted(g, label, 6, 0, juce::jmax(1, width-12), height,
                column == 1 ? juce::Justification::centred
                            : juce::Justification::centredLeft, 1);
        }
        juce::String getTooltipForRow(int row) override
        {
            // v0.10.0: no explanations - the picture under the lists shows every voicing.
            if (column != 2 || row<0 || row>=getNumRows()) return {};
            const juce::String tip = panel.validVoicing(row) ? "" : "Not possible for this chord.";
            return tip;
        }
        void selectedRowsChanged(int lastRowSelected) override
        {
            if (lastRowSelected < 0) return;
            if (column == 0)
            {
                panel.selectedQuality = lastRowSelected;
                if (!panel.validVoicing(panel.selectedInversion))
                    panel.selectedInversion = 0;
                panel.voicingChoices.updateContent();
                panel.voicingChoices.selectRow(panel.selectedInversion);
                panel.extensionMask = PnordeChordExtensions::compatibleSubset(
                    panel.selectedQuality, panel.extensionMask);
                panel.extensionChoices.repaint();
            }
            else if (column == 1) panel.selectedRoot = lastRowSelected;
            else if (panel.validVoicing(lastRowSelected)) { panel.selectedInversion = lastRowSelected; panel.followVoicing(); }
            else {
                panel.voicingChoices.selectRow(panel.selectedInversion);
                return;
            }
            panel.builderStatus.clear();
            panel.extensionChoices.repaint();
            panel.repaint();
        }
    private:
        PnordeChordRecorderPanel& panel;
        int column; // 0=type, 1=root, 2=voicing
    };
    // Advanced tensions are independent switches, NOT a single-selection
    // list. Clicking one replaces a conflicting tension of the same degree.
    // No Ctrl modifier is needed to select several compatible extensions.
    bool tensionFitsScale(PnordeChordExtensions::Mask candidate) const
    {
        const int scale = processor.getScale();
        // Chromatic and Free intentionally have no scale restrictions.
        if (!builderScaleFollowing || scale == 0 || scale == 13) return true;
        // Don't claim precise filtering for scales between the piano keys. The existing playback quantiser remains authoritative.
        if (scale >= 32) return true;
        const auto built = PnordeChordExtensions::generate(selectedQuality,
            selectedRoot, selectedInversion<4?selectedInversion:0, candidate);
        if (!built.valid) return false;
        for (int i=0;i<built.count;++i)
        {
            const int original=built.notes[static_cast<size_t>(i)];
            const int quantised=PnordeChordTransform::pitch(original,0,0,
                false,0,true,processor.getKey(),processor.getKey(),scale);
            if (quantised != original) return false;
        }
        return true;
    }
    class ExtensionModel final : public juce::ListBoxModel
    {
    public:
        explicit ExtensionModel(PnordeChordRecorderPanel& p) : panel(p) {}
        int getNumRows() override { return int(PnordeChordExtensions::Count); }
        void paintListBoxItem(int row, juce::Graphics& g, int width,
                              int height, bool) override
        {
            if (row < 0 || row >= getNumRows()) return;
            const auto tension = static_cast<PnordeChordExtensions::Tension>(row);
            const bool chosen = PnordeChordExtensions::has(panel.extensionMask,tension);
            const bool allowed = chosen ||
                (PnordeChordExtensions::supports(panel.selectedQuality,tension) &&
                 panel.tensionFitsScale(PnordeChordExtensions::toggle(panel.selectedQuality,
                     panel.extensionMask,tension)));
            g.setColour(chosen ? panel.accent.withAlpha(0.80f) :
                panel.background.interpolatedWith(panel.accent,row%2 ? 0.04f : 0.10f));
            g.fillRoundedRectangle(1.0f,1.0f,float(width-2),float(height-2),4.0f);
            g.setColour(chosen ? panel.accent.contrasting(0.95f) :
                panel.textColour.withAlpha(allowed ? 1.0f : 0.35f));
            // The normal UI font may lack the Unicode music symbols.
            g.setFont(pnordeChordSymbolFont(12.0f,chosen));
            // ASCII selection markers avoid broken checkbox glyphs in JUCE fonts
            // while the accidental itself is decoded explicitly as UTF-8.
            const auto label = juce::String(chosen ? "[x]  " : "[ ]  ") +
                juce::String::fromUTF8(PnordeChordExtensions::options[static_cast<size_t>(row)].label);
            PnordeText::fitted(g, label,5,0,width-10,height,juce::Justification::centredLeft,1);
        }
        void listBoxItemClicked(int row, const juce::MouseEvent&) override
        {
            if (row < 0 || row >= getNumRows()) return;
            const auto candidate=PnordeChordExtensions::toggle(panel.selectedQuality,
                panel.extensionMask,static_cast<PnordeChordExtensions::Tension>(row));
            const auto tension=static_cast<PnordeChordExtensions::Tension>(row);
            const bool removing=PnordeChordExtensions::has(panel.extensionMask,tension);
            if (!removing && !panel.tensionFitsScale(candidate))
                panel.builderStatus="Extension unavailable in the selected KEY + SCALE.";
            else { panel.extensionMask=candidate; panel.builderStatus.clear(); }
            panel.extensionChoices.repaint();
            panel.repaint();
        }
    private:
        PnordeChordRecorderPanel& panel;
    };
    class BassModel final : public juce::ListBoxModel
    {
    public:
        explicit BassModel(PnordeChordRecorderPanel& p):panel(p){}
        int getNumRows() override {return 13;}
        void paintListBoxItem(int row,juce::Graphics& g,int width,int height,bool selected) override
        {
            if(row<0||row>=13)return;
            g.setColour(selected?panel.accent.withAlpha(0.82f):
                panel.background.interpolatedWith(panel.accent,row%2?0.04f:0.09f));
            g.fillRoundedRectangle(1.0f,1.0f,float(width-2),float(height-2),3.0f);
            g.setColour(selected?panel.accent.contrasting(0.96f):panel.textColour);
            g.setFont(pnordeChordSymbolFont(12.0f,selected));
            PnordeText::fitted(g, row==0?"NONE":juce::String::fromUTF8(
                PnordeChordBuilder::rootName(row-1)),3,0,width-6,height,
                juce::Justification::centred,1);
        }
        void selectedRowsChanged(int row) override
        {if(row>=0&&row<13){panel.selectedBass=row-1;panel.repaint();}}
    private:PnordeChordRecorderPanel& panel;
    };
public:
    PnordeChordRecorderPanel(PolyrhythmMIDIProcessor& owner, int chordStep,
                             juce::Colour paper, juce::Colour ink, juce::Colour highlight,
                             bool defaultScaleFollow, bool saveOnClose,
                             juce::PropertiesFile* preferences, int instrumentOfStep = -1)      // v0.20.0: laneInstrument()
        : processor(owner), step(chordStep), background(paper), textColour(ink), accent(highlight),
          computerPreferences(preferences),
          builderAdvanced(preferences != nullptr &&
              preferences->getBoolValue("chordWindowAdvanced", false)),
          builderSemitones(owner.getChordSemitones(chordStep)),
          builderOctaves(owner.getChordOctaves(chordStep)),
          builderScaleFollowing(owner.getChordFollowScale(chordStep)),
          defaultFollowScale(defaultScaleFollow), autoSaveOnClose(saveOnClose),
          programAtOpen(owner.getSelectedProgram())
    {
        // Column order is a computer-local display preference; it cannot
        // modify any recorded chord or MIDI routing.
        if (computerPreferences != nullptr)
        {
            const auto serialized = computerPreferences->getValue(
                "chordBuilderColumnOrder", "0,1,2,3,4");
            const auto parts = juce::StringArray::fromTokens(serialized, ",", "");
            if (parts.size() == PnordeChordColumns::count || parts.size() == 4)
            {
                PnordeChordColumns::Order candidate = PnordeChordColumns::defaults;
                for (int i=0; i<parts.size(); ++i)
                    candidate[static_cast<size_t>(i)] = parts[i].getIntValue();
                // 0.7.2-0.7.4 had four columns; append the optional bass.
                if (parts.size() == 4) candidate[4] = PnordeChordColumns::Bass;
                if (PnordeChordColumns::valid(candidate)) columnOrder = candidate;
            }
        }
        extensionsVisible = computerPreferences != nullptr ?
            computerPreferences->getBoolValue("chordBuilderExtensionsVisible",builderAdvanced)
            : builderAdvanced;
        bassVisible = computerPreferences != nullptr &&
            computerPreferences->getBoolValue("chordBuilderBassVisible",false);
        // v0.7.1: the builder generates real notes, but only APPLY commits
        // them. The original MIDI recorder is still the same component.
        recordTab.setButtonText("RECORD MIDI");
        buildTab.setButtonText("BUILD CHORD");
        simpleMode.setButtonText("SIMPLE");
        advancedMode.setButtonText("ADVANCED");
        recordTab.onClick = [this] { switchTab(false); };
        buildTab.onClick = [this] { switchTab(true); };
        simpleMode.onClick = [this] { setAdvancedMode(false); };
        advancedMode.onClick = [this] { setAdvancedMode(true); };
        // Independent mouse-wheel lists. Root is intentionally narrow;
        // the other columns receive the space needed for longer names.
        for (auto* list : { &typeChoices, &rootChoices, &voicingChoices })
        {
            addAndMakeVisible(*list);
            list->setRowHeight(28);
            list->setMultipleSelectionEnabled(false);
            list->setColour(juce::ListBox::backgroundColourId,
                background.interpolatedWith(accent, 0.07f));
            list->setColour(juce::ListBox::outlineColourId,
                accent.withAlpha(0.42f));
            list->setOutlineThickness(1);
        }
        addAndMakeVisible(extensionChoices);
        extensionChoices.setRowHeight(26);
        extensionChoices.setMultipleSelectionEnabled(false);
        extensionChoices.setColour(juce::ListBox::backgroundColourId,
            background.interpolatedWith(accent, 0.07f));
        extensionChoices.setColour(juce::ListBox::outlineColourId,
            accent.withAlpha(0.42f));
        extensionChoices.setOutlineThickness(1);
        extensionChoices.updateContent();
        addAndMakeVisible(bassChoices);
        bassChoices.setRowHeight(26);
        bassChoices.setColour(juce::ListBox::backgroundColourId,
            background.interpolatedWith(accent,0.07f));
        bassChoices.setOutlineThickness(1);
        bassChoices.updateContent();
        bassChoices.selectRow(0);
        typeChoices.updateContent();
        rootChoices.updateContent();
        voicingChoices.updateContent();
        typeChoices.selectRow(selectedQuality);
        rootChoices.selectRow(selectedRoot);
        voicingChoices.selectRow(selectedInversion);
        copyTab.setButtonText("COPY TAB");
        copyTab.setTooltip("Copy the chord and its rhythm as text tab.");
        copyTab.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff26344d));
        copyTab.setColour(juce::TextButton::textColourOffId, juce::Colours::white);
        copyTab.onClick = [this] { if (picture.count > 0) juce::SystemClipboard::copyTextToClipboard(picture.tab(pictureName)); };
        addAndMakeVisible(copyTab);
        applyChord.setButtonText("APPLY CHORD");
        applyChord.setColour(juce::TextButton::buttonColourId, accent);
        applyChord.setColour(juce::TextButton::textColourOffId, accent.contrasting(0.95f));
        applyChord.onClick = [this] { applyGeneratedChord(); };
        addAndMakeVisible(applyChord);
        addColumn.setButtonText("+ COLUMN");
        addColumn.setColour(juce::TextButton::buttonColourId,
            background.interpolatedWith(accent,0.22f));
        addColumn.setColour(juce::TextButton::textColourOffId,textColour);
        addColumn.onClick = [this] { showColumnMenu(); };
        addAndMakeVisible(addColumn);
        // The builder's transpose and scale controls are PREVIEW ONLY until
        // APPLY. Never expose the recorded chord to accidental editing.
        auto setupBuilderTransform = [this](juce::TextButton& button,
                                            int amount, bool octave)
        {
            button.setButtonText(amount < 0 ? "-" : "+");
            button.setColour(juce::TextButton::buttonColourId, accent);
            button.setColour(juce::TextButton::textColourOffId, accent.contrasting(0.95f));
            button.onClick = [this, amount, octave]
            {
                if (octave)
                    builderOctaves = juce::jlimit(-4, 4, builderOctaves+amount);
                else
                    builderSemitones = juce::jlimit(-24, 24, builderSemitones+amount);
                builderStatus.clear();
                repaint();
            };
            addAndMakeVisible(button);
        };
        setupBuilderTransform(builderSemitoneDown,-1,false);
        setupBuilderTransform(builderSemitoneUp,1,false);
        setupBuilderTransform(builderOctaveDown,-1,true);
        setupBuilderTransform(builderOctaveUp,1,true);
        builderFollow.setPalette(background, textColour, accent);
        builderFollow.setButtonText("Follow global KEY + SCALE (non-destructive)");
        builderFollow.setToggleState(builderScaleFollowing,juce::dontSendNotification);
        builderFollow.onClick = [this]
        {
            builderScaleFollowing = builderFollow.getToggleState();
            builderStatus.clear();
            extensionChoices.repaint();
            repaint();
        };
        addAndMakeVisible(builderFollow);
        for (auto* button : { &recordTab, &buildTab, &simpleMode, &advancedMode })
        {
            addAndMakeVisible(*button);
            button->setColour(juce::TextButton::textColourOffId,
                accent.contrasting(0.95f));
        }
        record.setButtonText("RECORD"); stop.setButtonText("STOP & SAVE");
        erase.setButtonText("CLEAR CHORD"); done.setButtonText("CLOSE");
        record.onClick = [this]
        {
            initiallyEmpty = processor.getChordNoteCount(step) == 0;
            if (processor.beginChordRecording(step))
            { recording = true; if (onBeforeEdit) onBeforeEdit(); repaint(); }
        };
        stop.onClick = [this] { finishCapture(true); };
        erase.onClick = [this]
        {
            if (recording) { processor.cancelChordRecording(); recording = false; }
            if (onBeforeEdit) onBeforeEdit();
            processor.emptyChordCell(step);
            processor.setChordSemitones(step, 0);
            processor.setChordOctaves(step, 0);
            processor.setChordFollowOctave(step, false);
            processor.setChordOwnFollow(step, false);
            if (onAfterEdit) onAfterEdit();
            status = "Chord cleared.";
            repaint();
        };
        done.onClick = [this] { if (onClose) onClose(); };
        for (auto* b : {&record, &stop, &erase, &done})
        {
            b->setColour(juce::TextButton::buttonColourId, accent);
            b->setColour(juce::TextButton::textColourOffId, accent.contrasting(0.95f));
            addAndMakeVisible(*b);
        }
        // The original chord never changes when transposing. These step-local
        // values are stored with the selected Quick Program and are undoable.
        semitoneDown.setButtonText("-"); semitoneUp.setButtonText("+");
        octaveDown.setButtonText("-"); octaveUp.setButtonText("+");
        auto installButton = [this](juce::TextButton& button, int amount, bool octave)
        {
            button.onClick = [this, amount, octave]
            {
                if (onBeforeEdit) onBeforeEdit();
                if (octave) processor.setChordOctaves(step, processor.getChordOctaves(step)+amount);
                else processor.setChordSemitones(step, processor.getChordSemitones(step)+amount);
                if (onAfterEdit) onAfterEdit();
                repaint();
            };
            button.setColour(juce::TextButton::buttonColourId, accent);
            button.setColour(juce::TextButton::textColourOffId, accent.contrasting(0.95f));
            addAndMakeVisible(button);
        };
        installButton(semitoneDown,-1,false); installButton(semitoneUp,1,false);
        installButton(octaveDown,-1,true); installButton(octaveUp,1,true);
        for (auto* toggle : { &followOctave, &moveOctave, &followScale, &followSlide })
            toggle->setPalette(background, textColour, accent);
        followOctave.setButtonText("Follow OCTAVE lane");
        moveOctave.setButtonText("MOVE WITH GLOBAL OCTAVE");
        moveOctave.setTooltip("On: this chord moves up/down when you turn the GLOBAL OCTAVE dial. Off: the chord stays where it was written (freed).");
        moveOctave.setToggleState(processor.getChordMoveOctave(step), juce::dontSendNotification);
        moveOctave.onClick = [this]
        {
            if (onBeforeEdit) onBeforeEdit();
            processor.setChordMoveOctave(step, moveOctave.getToggleState());
            if (onAfterEdit) onAfterEdit(); repaint();
        };
        addAndMakeVisible(moveOctave);
        followScale.setButtonText(processor.getChordMatch() ? "Follow global KEY + SCALE  (MATCH KEY is on)" : "Follow global KEY + SCALE (non-destructive)");
        followScale.setTooltip(processor.getChordMatch()
            ? "MATCH KEY in the CHORD lane makes every chord follow KEY and SCALE. Untick this to keep just this chord as you wrote it."
            : "This chord follows the global KEY and SCALE. What you wrote is kept. To do this for all chords at once, use MATCH KEY in the CHORD lane.");
        followSlide.setButtonText("Follow SLIDE lane (future polyphonic update)");
        followSlide.setEnabled(false);
        followSlide.setTooltip("A polyphonic chord glide requires safe independent bend handling; this option is not active yet.");
        followOctave.setToggleState(processor.getChordFollowOctave(step),juce::dontSendNotification);
        followScale.setToggleState(processor.getChordFollowScale(step),juce::dontSendNotification);
        followOctave.onClick = [this]
        {
            if (onBeforeEdit) onBeforeEdit();
            processor.setChordFollowOctave(step,followOctave.getToggleState());
            if (onAfterEdit) onAfterEdit(); repaint();
        };
        followScale.onClick = [this]
        {
            if (onBeforeEdit) onBeforeEdit();
            processor.setChordFollowScale(step,followScale.getToggleState());
            if (onAfterEdit) onAfterEdit(); repaint();
        };
        addAndMakeVisible(followOctave);
        addAndMakeVisible(followScale);
        addAndMakeVisible(followSlide);
        // Give the permanent DAW arm/monitoring reminder its own line,
        // instead of covering the recording status or the controls.
        builderTooltipWindow.setColour(juce::TooltipWindow::backgroundColourId,
            juce::Colour(0xff101923));
        builderTooltipWindow.setColour(juce::TooltipWindow::textColourId,
            juce::Colours::white);
        builderTooltipWindow.setColour(juce::TooltipWindow::outlineColourId,accent);
        selectedStrum = PnordeStrum::patternOf(owner.getStrumStep(chordStep));
        shownOn = juce::jlimit(0, PnordeChordDiagram::instrumentCount - 1,
            preferences != nullptr ? preferences->getIntValue("chordInstrument", PnordeChordDiagram::guitar) : int(PnordeChordDiagram::guitar));
        if (instrumentOfStep >= 0) { shownOn = juce::jmin(instrumentOfStep, PnordeChordDiagram::instrumentCount - 1); instrumentTold = true; }      // v0.20.0: the one that plays this chord
        // v0.10.0: opens on BUILD, unless this step holds notes you recorded.
        builderVisible = owner.getChordNoteCount(chordStep) == 0 || owner.getChordBuilderRecipe(chordStep) != 0;
        recallBuilderRecipe();
        refillFeels();
        setSize(540, 650);
        updateViewControls();
        startTimerHz(12); // Message thread only; MIDI capture runs in processBlock.
    }
    ~PnordeChordRecorderPanel() override { if (recording) processor.cancelChordRecording(); }
    // Called while the panel is alive, before the overlay and Undo transaction
    // are disposed. Also used for clicks outside the modal, not just CLOSE.
    void finalizeBeforeClose() { if (recording) finishCapture(autoSaveOnClose); }
    std::function<void()> onBeforeEdit, onAfterEdit, onClose;
    // Changing tabs while MIDI is being captured must never silently discard
    // notes. This explicitly finishes the take before showing the builder.
    // This is the only generator used by both preview and Apply. In Advanced
    // Mode the voicing works on the COMPLETE extended chord (up to 12 voices).
    bool validVoicing(int choice) const
    {
        const auto baseline=PnordeChordExtensions::generate(selectedQuality,
            selectedRoot,0,extensionMask);
        if (!PnordeAdvancedVoicings::permitted(choice,selectedQuality,baseline)) return false;
        if (choice==PnordeAdvancedVoicings::Quartal ||
            choice==PnordeAdvancedVoicings::Quintal ||
            choice==PnordeAdvancedVoicings::GuitarComp ||
            choice==PnordeAdvancedVoicings::GuitarShell ||
            choice==PnordeAdvancedVoicings::Ukulele)
            return PnordeAdvancedVoicings::arrange(baseline,selectedRoot,
                selectedQuality,choice).valid;
        return true;
    }
    // Restore intentional builder settings rather than re-detecting them
    // from ambiguous MIDI pitches. Legacy/recorded chords have no recipe.
    void recallBuilderRecipe()
    {
        PnordeChordBuilderState::Recipe saved;
        if (!PnordeChordBuilderState::decode(processor.getChordBuilderRecipe(step),saved))
        {
            selectedInversion = voicingFor(shownOn);
            builderStatus = processor.getChordNoteCount(step) > 0 ? "This step holds recorded notes. APPLY replaces them." : "";
            return;
        }
        selectedQuality=saved.quality;
        selectedRoot=saved.root;
        selectedInversion=saved.voicing;
        extensionMask=saved.extensions;
        selectedBass=saved.bass;
        // SIMPLE can show guitar, piano and ukulele voicings; anything else opens ADVANCED.
        followVoicing();
        const int family = PnordeStrum::pattern(selectedStrum).family;
        if (!instrumentTold && selectedStrum != 0 && family != PnordeStrum::arp && PnordeChordDiagram::forFamily(family) != shownOn
            && voicingFor(PnordeChordDiagram::forFamily(family)) == selectedInversion) shownOn = PnordeChordDiagram::forFamily(family);
        if (extensionMask!=0 || selectedBass>=0 || selectedInversion != voicingFor(shownOn)) builderAdvanced=true;
        if(extensionMask!=0) extensionsVisible=true;
        if(selectedBass>=0) bassVisible=true;
        // All affected JUCE lists exist before this function is called.
        typeChoices.updateContent();
        rootChoices.updateContent();
        voicingChoices.updateContent();
        extensionChoices.updateContent();
        bassChoices.updateContent();
        typeChoices.selectRow(selectedQuality);
        rootChoices.selectRow(selectedRoot);
        voicingChoices.selectRow(selectedInversion);
        bassChoices.selectRow(selectedBass+1);
        extensionChoices.repaint();
        builderStatus.clear();
    }
    // The chord as it is set now: kind, extensions, voicing, bass, tuning. This is what you see, hear and get.
    PnordeChordBuilder::Chord createPreviewChord() const
    {
        const int inversion=selectedInversion<4?selectedInversion:0;
        auto chord=PnordeChordExtensions::generate(selectedQuality,
            selectedRoot,inversion,extensionMask);
        const auto full=chord;
        if(chord.valid&&selectedInversion>=4)
            chord=PnordeAdvancedVoicings::arrange(chord,selectedRoot,
                selectedQuality,selectedInversion);
        // Hiding the BASS column is a display choice, not a note deletion.
        if(chord.valid&&selectedBass>=0)
            chord=PnordeAdvancedVoicings::withBass(chord,full,selectedRoot,
                selectedQuality,selectedInversion,selectedBass,2);
        // v0.11.0: the instrument's own voicing is fingered in the chosen tuning.
        if (chord.valid && selectedInversion == voicingFor(shownOn))
            PnordeChordDiagram::retune(shownOn, processor.getStringSetup(shownOn), chord.notes, chord.count);
        return chord;
    }
    void applyGeneratedChord()
    {
        // Guard against accidentally applying a chord to a different Quick
        // Program if the user changed programs with the editor open.
        if (processor.getSelectedProgram() != programAtOpen)
        {
            builderStatus = "Program changed: reopen CHORD to apply.";
            repaint();
            return;
        }
        const auto created = createPreviewChord();
        if (!created.valid) { builderStatus = "Invalid chord selection."; repaint(); return; }
        std::array<int, PnordeChordMemory::maxNotes> pitches{};
        pitches.fill(-1);
        for (int i = 0; i < created.count; ++i)
            pitches[static_cast<size_t>(i)] = created.notes[static_cast<size_t>(i)];
        // One Undo transaction encompasses both the notes and their new
        // reference key. Existing semitone, octave and follow choices stay.
        if (onBeforeEdit) onBeforeEdit();
        processor.markChordRecordedInCurrentKey(step);
        processor.setChordNotes(step, pitches, created.count);
        processor.setChordSemitones(step, builderSemitones);
        processor.setChordOctaves(step, builderOctaves);
        processor.setChordFollowScale(step, builderScaleFollowing);
        const PnordeChordBuilderState::Recipe recipe {
            selectedQuality,selectedRoot,selectedInversion,selectedBass,extensionMask
        };
        processor.setChordBuilderRecipe(step,PnordeChordBuilderState::encode(recipe));
        if (strumTouched && processor.getStrumLinked())
        {
            processor.setStrumStep(step, PnordeStrum::pack(selectedStrum, -1));
            if (selectedStrum != 0) processor.setStrumShown(true);
        }
        followScale.setToggleState(builderScaleFollowing, juce::dontSendNotification);
        if (onAfterEdit) onAfterEdit();
        builderStatus = "Applied " + juce::String::fromUTF8(created.symbol.c_str()) +
                        " to step " + juce::String(step+1) + ".";
        repaint();
    }
    // Between the two pages: play a chord yourself, or build one.
    void switchTab(bool showBuilder)
    {
        if (showBuilder == builderVisible) return;
        if (showBuilder && recording) finishCapture(true);
        if (showBuilder)
        {
            recallBuilderRecipe();
            refillFeels();
            builderSemitones = processor.getChordSemitones(step);
            builderOctaves = processor.getChordOctaves(step);
            builderScaleFollowing = processor.getChordFollowScale(step);
            builderFollow.setToggleState(builderScaleFollowing, juce::dontSendNotification);
        }
        builderVisible = showBuilder;
        updateViewControls();
        resized();
        repaint();
    }
    void setAdvancedMode(bool enabled)
    {
        if (builderAdvanced == enabled) return;
        builderAdvanced = enabled;
        // Simple/Advanced are visibility presets, not different data models.
        // Hide/show Extensions, but never change any actual chord selection.
        extensionsVisible = enabled;
        if (computerPreferences != nullptr)
            computerPreferences->setValue("chordBuilderExtensionsVisible",extensionsVisible);
        // Computer-local UI preference only; never write to a PNORDE preset
        // or the host state, and never touch the audio thread.
        if (computerPreferences != nullptr)
        {
            computerPreferences->setValue("chordWindowAdvanced", enabled);
            computerPreferences->saveIfNeeded();
        }
        if (!validVoicing(selectedInversion))selectedInversion=0;
        if (!enabled) refillFeels();
        voicingChoices.updateContent();
        voicingChoices.selectRow(selectedInversion);
        updateViewControls();
        resized();
        repaint();
    }
    // Returns the current horizontal column geometry. A 62px ROOT
    // stays narrow even when users reorder or hide other columns.
    struct ColumnBox { int id, x, width; };
    std::array<ColumnBox, PnordeChordColumns::count> columnBoxes {};
    int visibleColumnCount = 0;
    // Shares the room out between the columns that are shown.
    void computeColumns()
    {
        visibleColumnCount = 0;
        int weightSum = 0;
        for (int id : columnOrder)
            if ((id != PnordeChordColumns::Extensions || extensionsVisible) &&
                (id != PnordeChordColumns::Bass || bassVisible))
            {
                if (id != PnordeChordColumns::Root && id != PnordeChordColumns::Bass)
                    weightSum += PnordeChordColumns::widthWeight(id);
                ++visibleColumnCount;
            }
        const int gap=8;   // (v0.10.0: the lists start at listTop)
        const int available=500-gap*(visibleColumnCount-1)-62-(bassVisible?70:0);
        int x=20, remaining=available, remainingWeight=weightSum, count=0;
        for (int id : columnOrder)
        {
            if (id==PnordeChordColumns::Extensions && !extensionsVisible) continue;
            if (id==PnordeChordColumns::Bass && !bassVisible) continue;
            int width=id==PnordeChordColumns::Bass?70:62;
            if (id != PnordeChordColumns::Root && id != PnordeChordColumns::Bass)
            {
                const int weight = PnordeChordColumns::widthWeight(id);
                width = remainingWeight==weight ? remaining
                    : juce::roundToInt(static_cast<float>(remaining*weight)/remainingWeight);
                remaining-=width;
                remainingWeight-=weight;
            }
            columnBoxes[static_cast<size_t>(count++)] = {id,x,width};
            x += width+gap;
        }
    }
    // Remembers the order of the columns, and which are shown, on this computer.
    void saveColumns()
    {
        if (computerPreferences == nullptr) return;
        juce::String value;
        for (int i=0; i<PnordeChordColumns::count; ++i)
        {
            if (i) value += ",";
            value += juce::String(columnOrder[static_cast<size_t>(i)]);
        }
        computerPreferences->setValue("chordBuilderColumnOrder",value);
        computerPreferences->setValue("chordBuilderExtensionsVisible",extensionsVisible);
        computerPreferences->setValue("chordBuilderBassVisible",bassVisible);
        computerPreferences->saveIfNeeded();
    }
    // Shows or hides EXTENSIONS and BASS, or puts the columns back in order.
    void showColumnMenu()
    {
        juce::PopupMenu menu;
        menu.addItem(1, extensionsVisible ? "Hide Extensions" : "Add Extensions");
        menu.addItem(3, bassVisible ? "Hide Bass / Pedal" : "Add Bass / Pedal");
        menu.addSeparator();
        menu.addItem(2, "Reset column order");
        juce::Component::SafePointer<PnordeChordRecorderPanel> safe(this);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&addColumn),
            [safe](int result)
            {
                if (safe == nullptr) return;
                if (result == 1) safe->extensionsVisible = !safe->extensionsVisible;
                if (result == 3) safe->bassVisible = !safe->bassVisible;
                if (result == 2) safe->columnOrder = PnordeChordColumns::defaults;
                if (result == 0) return;
                safe->saveColumns();
                safe->updateViewControls(); safe->resized(); safe->repaint();
            });
    }
    int headerAt(juce::Point<float> point) const noexcept
    {
        if (!builderAdvanced || point.y < listTop - 22.0f || point.y > float(listTop)) return -1;
        for (int i=0; i<visibleColumnCount; ++i)
        {
            const auto& col=columnBoxes[static_cast<size_t>(i)];
            if (point.x >= col.x && point.x < col.x+col.width) return i;
        }
        return -1;
    }
    void mouseDown(const juce::MouseEvent& e) override
    {
        if (!builderVisible || !e.mods.isLeftButtonDown()) return;
        if (chipDown(e.position)) return;
        draggingColumn=headerAt(e.position);
        columnDragPosition=e.position;
    }
    void mouseDrag(const juce::MouseEvent& e) override
    {
        if (draggingColumn < 0) return;
        columnDragPosition=e.position;
        repaint();
    }
    void mouseUp(const juce::MouseEvent& e) override
    {
        if (draggingColumn < 0) return;
        const int target=headerAt(e.position);
        if (target >= 0 && target != draggingColumn)
        {
            // Translate visible positions back to the complete order, which
            // also contains a potentially hidden Extensions column.
            const int fromId=columnBoxes[static_cast<size_t>(draggingColumn)].id;
            const int toId=columnBoxes[static_cast<size_t>(target)].id;
            int from=-1,to=-1;
            for (int i=0; i<PnordeChordColumns::count; ++i)
            {
                if (columnOrder[static_cast<size_t>(i)]==fromId) from=i;
                if (columnOrder[static_cast<size_t>(i)]==toId) to=i;
            }
            if (PnordeChordColumns::move(columnOrder,from,to)) saveColumns();
        }
        draggingColumn=-1;
        resized(); repaint();
    }
    void updateViewControls()
    {
        // An explicit tab state determines visibility. No invisible controls
        // may intercept a click in the other tab.
        const std::array<juce::Component*, 11> recorderWidgets { &record, &stop,
            &erase, &semitoneDown, &semitoneUp, &octaveDown, &octaveUp,
            &followOctave, &moveOctave, &followScale, &followSlide };
        for (auto* widget : recorderWidgets)
            widget->setVisible(!builderVisible);
        // The builder uses separate PREVIEW controls. The recorder's
        // original knobs remain hidden, preserving its previously saved state.
        // C++ cannot infer one initializer_list type from different derived
        // JUCE controls (TextButton and PnordeChordOptionToggle).  They all
        // inherit juce::Component, so explicitly store pointers to that common
        // base class, exactly as the recorderWidgets array above does.
        const std::array<juce::Component*, 5> builderWidgets {
            &builderSemitoneDown, &builderSemitoneUp,
            &builderOctaveDown, &builderOctaveUp, &builderFollow
        };
        const bool lists = builderVisible && builderAdvanced;
        for (auto* widget : builderWidgets)
            widget->setVisible(lists);
        for (auto* list : { &typeChoices, &rootChoices, &voicingChoices })
            list->setVisible(lists);
        extensionChoices.setVisible(lists && extensionsVisible);
        bassChoices.setVisible(lists && bassVisible);
        applyChord.setVisible(builderVisible);
        copyTab.setVisible(builderVisible);
        addColumn.setVisible(lists);
        simpleMode.setVisible(builderVisible);
        advancedMode.setVisible(builderVisible);
        for (auto* button : { &recordTab, &buildTab, &simpleMode, &advancedMode })
            button->setColour(juce::TextButton::buttonColourId,
                button == (builderVisible ? &buildTab : &recordTab) ||
                (builderVisible && button == (builderAdvanced ? &advancedMode : &simpleMode))
                    ? accent : background.interpolatedWith(accent, 0.28f));
        done.setButtonText("CLOSE");
    }
    void resized() override
    {
        recordTab.setBounds(20, 10, 246, 36);
        buildTab.setBounds(274, 10, 246, 36);
        simpleMode.setBounds(324, 52, 94, 26);
        advancedMode.setBounds(422, 52, 98, 26);
        copyTab.setBounds(438, juce::roundToInt(pictureBox().getY()) + 5, 76, 22);
        if (builderVisible)
        {
            computeColumns();
            for (int i=0; i<visibleColumnCount; ++i)
            {
                const auto& c=columnBoxes[static_cast<size_t>(i)];
                if (c.id == PnordeChordColumns::Type)
                    typeChoices.setBounds(c.x,listTop,c.width,listHeight);
                if (c.id == PnordeChordColumns::Root)
                    rootChoices.setBounds(c.x,listTop,c.width,listHeight);
                if (c.id == PnordeChordColumns::Voicing)
                    voicingChoices.setBounds(c.x,listTop,c.width,listHeight);
                if (c.id == PnordeChordColumns::Extensions)
                    extensionChoices.setBounds(c.x,listTop,c.width,listHeight);
                if (c.id == PnordeChordColumns::Bass)
                    bassChoices.setBounds(c.x,listTop,c.width,listHeight);
            }
            addColumn.setBounds(204, 52, 112, 26);
            builderSemitoneDown.setBounds(134, 272, 26, 26);
            builderSemitoneUp.setBounds(200, 272, 26, 26);
            builderOctaveDown.setBounds(354, 272, 26, 26);
            builderOctaveUp.setBounds(420, 272, 26, 26);
            builderFollow.setBounds(25, 302, 490, 22);
            applyChord.setBounds(20, 588, 242, 34);
            done.setBounds(278, 588, 242, 34);
            return;
        }
        // Existing recorder geometry is offset uniformly so its layout and
        // interactive controls remain unchanged inside their own tab.
        record.setBounds(20,273+tabHeight,92,33);
        stop.setBounds(118,273+tabHeight,122,33);
        erase.setBounds(248,273+tabHeight,126,33);
        done.setBounds(386,(builderVisible ? 518 : 273+tabHeight),134,33);
        semitoneDown.setBounds(206,319+tabHeight,34,29);
        semitoneUp.setBounds(330,319+tabHeight,34,29);
        octaveDown.setBounds(206,361+tabHeight,34,29);
        octaveUp.setBounds(330,361+tabHeight,34,29);
        followOctave.setBounds(25,408+tabHeight,245,25);
        moveOctave.setBounds(275,408+tabHeight,240,25);
        followScale.setBounds(25,437+tabHeight,490,25);
        followSlide.setBounds(25,466+tabHeight,490,25);
    }
    // The page where you build a chord.
    void paintBuilder(juce::Graphics& g)
    {
        g.setColour(textColour);
        g.setFont(font(20.0f, true));
        g.setFont(font(17.0f, true));
        PnordeText::draw(g, "STEP " + juce::String(step+1), 20, 52, 180, 26, juce::Justification::centredLeft);
        if (!builderAdvanced) paintSimple(g);
        paintPlayers(g);
        paintPicture(g);
        g.setColour(textColour.withAlpha(0.76f));
        g.setFont(font(10.0f));
        PnordeText::fitted(g, builderStatus, 20, 626, 500, 17, juce::Justification::centred, 1);
        if (!builderAdvanced) return;
        // Column labels are drawn by the parent; the actual scrollable
        // listboxes above are JUCE children and receive mouse clicks.
        const auto drawHeading = [&g, this](const juce::String& title,
                                             int x, int width)
        {
            g.setColour(accent.withAlpha(0.13f));
            g.fillRoundedRectangle(static_cast<float>(x), float(listTop - 22),
                static_cast<float>(width), 22.0f, 4.0f);
            g.setColour(textColour);
            g.setFont(font(10.0f, true));
            PnordeText::fitted(g, title, x+2, listTop - 22, width-4, 22,
                             juce::Justification::centred, 1);
        };
        for (int i=0; i<visibleColumnCount; ++i)
        {
            const auto& c=columnBoxes[static_cast<size_t>(i)];
            const char* titles[] = {"TYPE", "ROOT", "VOICING", "EXTENSIONS", "BASS"};
            drawHeading(titles[c.id],c.x,c.width);
            if (draggingColumn == i)
            {
                g.setColour(accent.brighter(0.5f).withAlpha(0.83f));
                g.drawRoundedRectangle(static_cast<float>(c.x),float(listTop - 22),
                    static_cast<float>(c.width),float(listHeight + 22),5.0f,2.0f);
            }
        }
        g.setColour(textColour);
        g.setFont(font(11.5f,true));
        PnordeText::draw(g, "Semitones", 24, 272, 106, 26, juce::Justification::centredLeft);
        PnordeText::draw(g, "Octaves", 270, 272, 80, 26, juce::Justification::centredLeft);
        g.setColour(accent);
        PnordeText::draw(g, juce::String(builderSemitones), 165, 272, 32, 26,
                   juce::Justification::centred);
        PnordeText::draw(g, juce::String(builderOctaves), 387, 272, 29, 26,
                   juce::Justification::centred);
    }
    // ---- v0.10.0 SIMPLE: root, chord, instrument, feel - then the picture ------------
    static constexpr int listTop = 106, listHeight = 130;
    static constexpr int feelsShown = 4;
    juce::Rectangle<float> rootChip(int i) const { return { 20.0f + static_cast<float>(i) * 41.8f, 86.0f, 39.5f, 28.0f }; }
    juce::Rectangle<float> typeChip(int i) const { return { 20.0f + static_cast<float>(i % 5) * 100.4f, 120.0f + static_cast<float>(i / 5) * 27.0f, 97.5f, 24.0f }; }
    juce::Rectangle<float> playerChip(int i) const { return { 20.0f + static_cast<float>(i) * 83.7f, builderAdvanced ? 242.0f : 208.0f, 81.0f, 25.0f }; }
    juce::Rectangle<float> feelCard(int i) const { return { 44.0f + static_cast<float>(i) * 113.5f, 241.0f, 111.0f, 50.0f }; }
    juce::Rectangle<float> feelArrow(int side) const { return { side == 0 ? 20.0f : 500.0f, 241.0f, 20.0f, 50.0f }; }
    juce::Rectangle<float> pictureBox() const { return builderAdvanced ? juce::Rectangle<float>(20.0f, 328.0f, 500.0f, 252.0f) : juce::Rectangle<float>(20.0f, 298.0f, 500.0f, 282.0f); }
    PnordeDiagramView::TuningBar tuningBar() const
    { const auto box = pictureBox(); return PnordeDiagramView::TuningBar::in({ box.getX() + 10.0f, box.getY() + 33.0f, box.getWidth() - 20.0f, 20.0f }, shownOn); }
    // The voicing SIMPLE uses for an instrument (0 = close position when its own is impossible).
    int voicingFor(int instrument) const
    {
        const int kind = instrument == PnordeChordDiagram::guitar ? int(PnordeAdvancedVoicings::GuitarComp)
                       : instrument == PnordeChordDiagram::piano ? int(PnordeAdvancedVoicings::PianoTwoHands)
                       : instrument == PnordeChordDiagram::oud ? 0 : int(PnordeAdvancedVoicings::Ukulele);
        return kind != 0 && validVoicing(kind) ? kind : 0;
    }
    void followVoicing()
    {
        // A voicing made for one instrument is shown on it; the others keep your choice.
        const int kind = selectedInversion;
        if (kind == PnordeAdvancedVoicings::GuitarComp || kind == PnordeAdvancedVoicings::GuitarShell
            || (kind == PnordeAdvancedVoicings::Ukulele && (shownOn == PnordeChordDiagram::guitar || shownOn == PnordeChordDiagram::piano || shownOn == PnordeChordDiagram::oud))
            || PnordeAdvancedVoicings::isPiano(kind))
            shownOn = PnordeChordDiagram::forVoicing(kind);
    }
    // Which strums fit this chord and this instrument: whole patterns first, then single strokes.
    void refillFeels()
    {
        using namespace PnordeStrum;
        feels.clear();
        feels.push_back(0);
        const auto chord = createPreviewChord();
        if (!chord.valid) return;
        auto notes = chord.notes;
        std::sort(notes.begin(), notes.begin() + chord.count);
        const PnordeStrum::ChordShape shape { chord.count, notes[0], notes[static_cast<size_t>(chord.count - 1)], selectedInversion };
        const auto add = [&](int family, bool once)
        {
            for (int k = 1; k < libraryCount(); ++k)
            {
                const int i = libraryIndex(k);
                if (pattern(i).family == family && pattern(i).oneShot == once && available(i, shape)) feels.push_back(i);
            }
        };
        static const int families[] { PnordeStrum::guitar, PnordeStrum::piano, PnordeStrum::ukulele, PnordeStrum::banjo, PnordeStrum::mandolin, PnordeStrum::oud };
        const int family = families[juce::jlimit(0, 5, shownOn)];
        add(family, false);
        if (family == PnordeStrum::piano) { add(PnordeStrum::keys, false); add(PnordeStrum::keys, true); }
        add(family, true);
        add(PnordeStrum::arp, false);
        const auto at = std::find(feels.begin(), feels.end(), selectedStrum);
        if (at == feels.end()) { if (selectedStrum != 0 && !strumTouched) feels.insert(feels.begin() + 1, selectedStrum); else selectedStrum = 0; }
        const int where = static_cast<int>(std::find(feels.begin(), feels.end(), selectedStrum) - feels.begin());
        feelPage = where < static_cast<int>(feels.size()) ? where / feelsShown : 0;
    }
    // v0.20.0: diagram or sheet music, in the corner of the picture
    juce::Rectangle<float> sheetChip() const { const auto box = pictureBox(); return { box.getRight() - 170.0f, box.getY() + 6.0f, 80.0f, 20.0f }; }      // left of COPY TAB
    // A click on one of the small buttons that are painted, not real controls. true = it was one.
    bool chipDown(juce::Point<float> p)
    {
        if (sheetChip().contains(p)) { PnordeDiagramView::switchSheet(*this); return true; }
        if (const int part = tuningBar().at(p); part > 0)
        {
            const int instrument = shownOn;
            PnordeDiagramView::showTuningMenu(*this, tuningBar(), part, instrument, processor.getStringSetup(instrument), [this, instrument](int setup)
            {
                if (onBeforeEdit) onBeforeEdit();
                processor.setStringSetup(instrument, setup);
                if (onAfterEdit) onAfterEdit();
                refillFeels();
                repaint();
            });
            return true;
        }
        for (int i = 0; i < PnordeChordDiagram::instrumentCount; ++i)
            if (playerChip(i).contains(p))
            {
                shownOn = i;
                if (computerPreferences != nullptr) computerPreferences->setValue("chordInstrument", i);
                if (!builderAdvanced) { selectedInversion = voicingFor(i); if (selectedStrum != 0) { selectedStrum = 0; strumTouched = true; } refillFeels(); }
                repaint();
                return true;
            }
        if (builderAdvanced) return false;
        const auto chosen = [this] { selectedInversion = voicingFor(shownOn); refillFeels(); builderStatus.clear(); repaint(); };
        for (int i = 0; i < 12; ++i) if (rootChip(i).contains(p)) { selectedRoot = i; rootChoices.selectRow(i); chosen(); return true; }
        for (int i = 0; i < PnordeChordBuilder::qualityCount(); ++i)
            if (typeChip(i).contains(p))
            {
                selectedQuality = i;
                extensionMask = PnordeChordExtensions::compatibleSubset(i, extensionMask);
                typeChoices.selectRow(i);
                chosen();
                return true;
            }
        const int pages = (static_cast<int>(feels.size()) + feelsShown - 1) / feelsShown;
        for (int side = 0; side < 2; ++side)
            if (feelArrow(side).contains(p) && pages > 0) { feelPage = (feelPage + (side == 0 ? pages - 1 : 1)) % pages; repaint(); return true; }
        for (int i = 0; i < feelsShown; ++i)
        {
            const int k = feelPage * feelsShown + i;
            if (!feelCard(i).contains(p) || k >= static_cast<int>(feels.size())) continue;
            if (!processor.getStrumLinked()) builderStatus = "STRUM runs FREE: set its patterns in the STRUM strip.";
            else { selectedStrum = feels[static_cast<size_t>(k)]; strumTouched = true; builderStatus.clear(); }
            repaint();
            return true;
        }
        return false;
    }
    void chip(juce::Graphics& g, juce::Rectangle<float> r, const juce::String& label, bool on, juce::Font f) const
    {
        g.setColour(on ? accent : background.interpolatedWith(accent, 0.16f));
        g.fillRoundedRectangle(r, 4.0f);
        g.setColour(on ? accent.contrasting(0.96f) : textColour);
        g.setFont(f);
        PnordeText::fitted(g, label, r.toNearestInt().reduced(2, 0), juce::Justification::centred, 1);
    }
    void paintPlayers(juce::Graphics& g) const
    {
        for (int i = 0; i < PnordeChordDiagram::instrumentCount; ++i)
            chip(g, playerChip(i), PnordeChordDiagram::instrumentName(i), i == shownOn, font(11.0f, true));
    }
    PnordeDiagramView::Look pictureLook() const
    {   // fixed, high contrast: the same in every theme and at any DARKNESS
        return { juce::Colour(0xff111a2b), juce::Colours::white, accent.brighter(0.35f), juce::Colour(0xffffb347), accent.brighter(0.6f) };
    }
    // The simple page: roots, kinds and colours as buttons.
    void paintSimple(juce::Graphics& g)
    {
        for (int i = 0; i < 12; ++i)
            chip(g, rootChip(i), juce::String::fromUTF8(PnordeChordBuilder::rootName(i)), i == selectedRoot, pnordeChordSymbolFont(15.0f, true));
        for (int i = 0; i < PnordeChordBuilder::qualityCount(); ++i)
            chip(g, typeChip(i), juce::String::fromUTF8(PnordeChordBuilder::recipes[i].name), i == selectedQuality, font(11.5f, i == selectedQuality));
        const bool linked = processor.getStrumLinked();
        for (int side = 0; side < 2; ++side) chip(g, feelArrow(side), side == 0 ? "<" : ">", false, font(14.0f, true));
        const auto chord = createPreviewChord();
        for (int i = 0; i < feelsShown; ++i)
        {
            const int k = feelPage * feelsShown + i;
            if (k >= static_cast<int>(feels.size())) break;
            const int index = feels[static_cast<size_t>(k)];
            const bool on = linked && index == selectedStrum;
            const auto card = feelCard(i);
            g.setColour(on ? accent.withAlpha(0.45f) : background.interpolatedWith(accent, 0.10f));
            g.fillRoundedRectangle(card, 5.0f);
            g.setColour(on ? accent.brighter(0.3f) : accent.withAlpha(0.4f));
            g.drawRoundedRectangle(card, 5.0f, on ? 2.0f : 1.0f);
            const auto ink = textColour.withAlpha(linked ? 1.0f : 0.4f);
            g.setColour(ink); g.setFont(font(10.5f, true));
            PnordeText::fitted(g, PnordeStrum::pattern(index).name, card.toNearestInt().withHeight(20).reduced(4, 0), juce::Justification::centred, 1);
            if (!chord.valid) continue;
            PnordeDiagramView::Picture mini;
            const int family = PnordeStrum::pattern(index).family;
            mini.set(chord.notes.data(), chord.count, family == PnordeStrum::arp ? shownOn : PnordeChordDiagram::forFamily(family), PnordeStrum::pack(index, -1));
            const auto look = pictureLook();
            PnordeDiagramView::strokes(g, card.withTrimmedTop(20.0f).reduced(5.0f, 3.0f), mini.strip, { background, ink, accent, look.left.darker(background.getPerceivedBrightness() > 0.5f ? 0.3f : 0.0f), ink });
        }
    }
    // The chord as it will sound (transposed, following the scale), on the chosen instrument.
    void paintPicture(juce::Graphics& g)
    {
        const auto box = pictureBox();
        g.setColour(pictureLook().paper);
        g.fillRoundedRectangle(box, 8.0f);
        g.setColour(accent.brighter(0.25f));
        g.drawRoundedRectangle(box, 8.0f, 1.5f);
        const auto generated = createPreviewChord();
        if (!generated.valid) { picture = {}; return; }
        const int octaveStep = processor.getLaneCurrentStep(4);
        const int octaveValue = processor.getChordFollowOctave(step)
            ? processor.getLaneValue(4,juce::jlimit(0,127,octaveStep)) : 0;
        auto sounding = PnordeChordNaming::sounding(generated.notes,
            generated.count, builderSemitones, builderOctaves,
            processor.getChordFollowOctave(step), octaveValue,
            false, processor.getKey(),
            processor.getKey(), processor.getScale());
        if (builderScaleFollowing && processor.getScale() != 0)
        {   // v0.25.1: as it will sound (PnordeChordFollow.h)
            const auto plain = std::exchange(sounding, {});
            for (int i = 0; i < plain.count; ++i)
            {
                const double exact = PnordeChordFollow::exact(plain.notes[static_cast<size_t>(i)], processor.getKey(), PnordeChordFollow::fromOf(processor.getScale()), processor.getKey(), processor.getScale());
                const int note = static_cast<int>(std::lround(exact));
                if (note < 0 || note > 127) continue;
                sounding.micro = sounding.micro || (processor.getScale() >= 32 && std::abs(exact - note) > 0.001);
                if (std::find(sounding.notes.begin(), sounding.notes.begin() + sounding.count, note) == sounding.notes.begin() + sounding.count) sounding.notes[static_cast<size_t>(sounding.count++)] = note;
            }
        }
        const auto detected = PnordeChordNaming::detect(sounding.notes.data(), sounding.count, sounding.micro);
        // The chosen symbol is right unless the scale / transposing changed the pitches.
        const bool moved = builderSemitones % 12 != 0 || (builderScaleFollowing && processor.getScale() != 0);
        pictureName = juce::String::fromUTF8((sounding.micro ? std::string("MIC")
            : moved && detected.recognised ? detected.compact : generated.symbol).c_str());
        const bool linked = processor.getStrumLinked();
        picture.set(sounding.notes.data(), sounding.count, shownOn, linked ? (strumTouched ? PnordeStrum::pack(selectedStrum, -1) : processor.getStrumStep(step)) : -1, processor.getStringSetup(shownOn), processor.getStrumNoteLength());
        g.setColour(juce::Colours::white);
        g.setFont(pnordeChordSymbolFont(22.0f));
        PnordeText::fitted(g, pictureName, juce::Rectangle<float>(box.getX() + 12.0f, box.getY() + 4.0f, 150.0f, 26.0f).toNearestInt(), juce::Justification::centredLeft, 1);
        juce::String noteList;
        for (int i = 0; i < picture.count; ++i) noteList << (i ? "  " : "") << picture.noteText(i);
        g.setColour(juce::Colours::white.withAlpha(0.72f)); g.setFont(font(11.0f));
        PnordeText::fitted(g, noteList, juce::Rectangle<float>(box.getX() + 160.0f, box.getY() + 4.0f, 164.0f, 26.0f).toNearestInt(), juce::Justification::centredLeft, 1);
        PnordeDiagramView::paintTuningBar(g, tuningBar(), shownOn, picture.setup, pictureLook());
        PnordeDiagramView::paintSheetChip(g, sheetChip(), pictureLook());
        PnordeDiagramView::draw(g, box.withTrimmedTop(picture.stringed() ? 54.0f : 32.0f).reduced(10.0f, 6.0f), picture, pictureLook());
    }
    void paint(juce::Graphics& g) override
    {
        g.fillAll(background);
        g.setColour(accent);
        g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(1), 9.0f, 1.5f);
        // The tabs belong to the same contained overlay as the recorder.
        // This means the host's HPPD darkness never fades them.
        if (builderVisible) { paintBuilder(g); return; }
        juce::Graphics::ScopedSaveState saveState(g);
        g.addTransform(juce::AffineTransform::translation(0.0f,
                         static_cast<float>(tabHeight)));
        // TOPMOST LIVE CHORD DISPLAY. This panel is in the modal overlay,
        // painted after PNORDE/HPPD and independent of the darkness meter.
        std::array<int, PnordeChordMemory::maxNotes> liveNotes {};
        int count = 0;
        if (recording)
            count = processor.copyCapturedChordNotes(liveNotes);
        else
        {
            count = juce::jlimit(0, PnordeChordMemory::maxNotes,
                                 processor.getChordNoteCount(step));
            for (int i=0; i<count; ++i)
                liveNotes[static_cast<size_t>(i)] = processor.getChordNote(step, i);
        }
        const auto liveName = recording
            ? PnordeChordNaming::detect(liveNotes.data(), count)
            : pnordeChordAnalysis(processor, step);
        g.setColour(juce::Colour(0xff121929));
        g.fillRoundedRectangle(17.0f, 8.0f, 506.0f, 69.0f, 10.0f);
        g.setColour(accent.brighter(0.3f));
        g.drawRoundedRectangle(17.0f, 8.0f, 506.0f, 69.0f, 10.0f, 2.0f);
        g.setColour(juce::Colours::white.withAlpha(0.80f));
        g.setFont(font(10.0f,true));
        juce::String caption = recording ? "LIVE CHORD DETECTION" : "CURRENT CHORD";
        if (PnordeNumerals::on() && liveName.recognised)                 // v0.25.0
            caption << "   =   " << juce::String::fromUTF8(PnordeNumerals::of(liveName.compact, processor.getKey()).c_str())
                    << "  IN THE KEY OF " << juce::String::fromUTF8(PnordeSpelling::plain(processor.getKey()).c_str());
        PnordeText::draw(g, caption, 27, 12, 480, 14, juce::Justification::centred);
        g.setColour(juce::Colours::white);
        g.setFont(pnordeChordSymbolFont(38.0f));
        PnordeText::fitted(g, juce::String::fromUTF8(liveName.compact.c_str()),
            24, 27, 490, 44, juce::Justification::centred, 1, 0.50f);
        g.setColour(textColour);g.setFont(font(18.0f,true));
        PnordeText::draw(g, "CHORD - STEP " + juce::String(step+1),20,99,500,28,
                   juce::Justification::centredLeft);
        g.setFont(font(12.5f));
        const auto noteCountText = juce::String(count) + " distinct note" + (count==1?"":"s");
        PnordeText::draw(g, recording ? "RECORDING: " + noteCountText + " (max 12 saved)"
                             : "STORED: " + noteCountText,
                   20,138,500,22,juce::Justification::centredLeft);
        // v0.10.0: the notes on a keyboard, as you play them.
        g.setColour(accent.withAlpha(0.30f));
        g.fillRoundedRectangle(20.0f,165.0f,500.0f,50.0f,5.0f);
        if (count > 0)
        {
            std::sort(liveNotes.begin(), liveNotes.begin() + count);
            PnordeDiagramView::keyboard(g, { 24.0f, 167.0f, 492.0f, 46.0f }, liveNotes.data(), count, pictureLook(), true, 1.0f, nullptr, nullptr, true);
        }
        else
        {
            g.setColour(textColour); g.setFont(font(13.0f,true));
            PnordeText::fitted(g, recording ? "Play MIDI notes to build your chord" : "EMPTY - PITCH lane plays normally",
                             25,174,490,30,juce::Justification::centred,1);
        }
        // Always show the recording prerequisite, even after a note is saved.
        // DAWs differ: arming the PNORDE MIDI track or enabling monitoring
        // can both permit incoming keyboard notes to reach the plugin.
        g.setColour(textColour.withAlpha(0.92f)); g.setFont(font(11.5f,true));
        PnordeText::fitted(g, "To record notes, arm PNORDE's track or enable MIDI monitoring in your DAW.",
                         20,218,500,19,juce::Justification::centredLeft,1);
        g.setColour(textColour.withAlpha(0.72f));g.setFont(font(11.0f));
        PnordeText::draw(g, status.isEmpty() ? "Exact MIDI pitches, independent of key and scale." : status,
                   20,244,500,20,juce::Justification::centredLeft);
        g.setColour(textColour); g.setFont(font(12.0f,true));
        PnordeText::draw(g, "Semitones",28,319,140,29,juce::Justification::centredLeft);
        PnordeText::draw(g, "Octaves",28,361,140,29,juce::Justification::centredLeft);
        g.setColour(accent); g.setFont(font(16.0f,true));
        PnordeText::draw(g, juce::String(processor.getChordSemitones(step)),245,319,80,29,
                   juce::Justification::centred);
        PnordeText::draw(g, juce::String(processor.getChordOctaves(step)),245,361,80,29,
                   juce::Justification::centred);
        // Naming is done ONLY on the GUI thread. Show the saved name and the
        // resulting playback name together, so key/scale following is clear.
        std::array<int,12> recorded {};
        const int sourceCount = processor.getChordNoteCount(step);
        for (int i = 0; i < juce::jmin(sourceCount,12); ++i)
            recorded[static_cast<size_t>(i)] = processor.getChordNote(step,i);
        const auto originalName = PnordeChordNaming::detect(recorded.data(), sourceCount);
        const auto playbackName = pnordeChordAnalysis(processor, step);
        g.setColour(textColour.withAlpha(0.95f));
        g.setFont(pnordeChordSymbolFont(12.0f));
        const auto label = juce::String("Recorded: ") +
            juce::String::fromUTF8(originalName.compact.c_str()) +
            "     Playback: " + juce::String::fromUTF8(playbackName.compact.c_str());
        PnordeText::fitted(g, label, 20, 495, 500, 20,
                         juce::Justification::centredLeft, 1, 0.76f);
        if (!liveName.alternative.empty())
        {
            g.setColour(textColour.withAlpha(0.83f));
            g.setFont(pnordeChordSymbolFont(10.0f));
            PnordeText::fitted(g, "Also possible: " + juce::String::fromUTF8(
                liveName.alternative.c_str()), 20, 518, 500, 17,
                juce::Justification::centredLeft, 1);
        }
        else if (playbackName.micro)
        {
            g.setFont(font(9.0f));
            PnordeText::fitted(g, "MIC: microtonal tuning requested; MIDI chord pitches are rounded.",
                20, 518, 500, 17, juce::Justification::centredLeft, 1);
        }
    }
private:
    // Ends the recording of a chord. save = keep what was played.
    void finishCapture(bool save)
    {
        if (!recording) return;
        recording = false;
        const bool permitted = processor.getSelectedProgram() == programAtOpen;
        const bool saved = save && permitted && processor.finishChordRecording();
        if (!saved) processor.cancelChordRecording();
        if (saved && initiallyEmpty && defaultFollowScale)
            processor.setChordFollowScale(step, true);
        if (onAfterEdit) onAfterEdit();
        status = saved ? "Chord saved!" : (save && permitted
            ? "No notes captured. Previous chord kept." : "Recording cancelled.");
        repaint();
    }
    void timerCallback() override
    {
        if (builderVisible) return; // builder preview changes on selection
        repaint(0,8+tabHeight,getWidth(),260); // live note list + current symbol
        repaint(0,492+tabHeight,getWidth(),50); // transformed name
    }
    PolyrhythmMIDIProcessor& processor;
    int step;
    juce::Colour background, textColour, accent;
    static constexpr int tabHeight = 54;
    juce::PropertiesFile* computerPreferences = nullptr;
    bool builderAdvanced = false;
    bool builderVisible = false;
    juce::TextButton recordTab, buildTab, simpleMode, advancedMode;
    juce::TextButton addColumn;
    PnordeChordColumns::Order columnOrder=PnordeChordColumns::defaults;
    bool extensionsVisible=false, bassVisible=false;
    int selectedBass=-1; // -1 = no additional bass, root 0..11 otherwise
    int draggingColumn=-1;
    juce::Point<float> columnDragPosition;
    int selectedQuality = static_cast<int>(PnordeChordBuilder::Quality::Major);
    int selectedRoot = 0;
    int selectedInversion = 0;
    ChoiceModel typeModel { *this, 0 };
    ChoiceModel rootModel { *this, 1 };
    ChoiceModel voicingModel { *this, 2 };
    juce::ListBox typeChoices { "Chord Types", &typeModel };
    juce::ListBox rootChoices { "Chord Roots", &rootModel };
    juce::ListBox voicingChoices { "Chord Voicings", &voicingModel };
    BassModel bassModel { *this };
    juce::ListBox bassChoices { "Bass / Pedal", &bassModel };
        PnordeChordExtensions::Mask extensionMask = 0;
        ExtensionModel extensionModel { *this };
        juce::ListBox extensionChoices { "Chord Extensions", &extensionModel };
    juce::TextButton applyChord, copyTab;
    bool instrumentTold = false;
    int shownOn = PnordeChordDiagram::guitar, selectedStrum = 0, feelPage = 0;
    bool strumTouched = false;
    std::vector<int> feels;
    PnordeDiagramView::Picture picture;
    juce::String pictureName;
    int builderSemitones = 0, builderOctaves = 0;
    bool builderScaleFollowing = false;
    juce::TextButton builderSemitoneDown, builderSemitoneUp;
    juce::TextButton builderOctaveDown, builderOctaveUp;
    PnordeChordOptionToggle builderFollow;
    juce::String builderStatus;
    juce::TooltipWindow builderTooltipWindow { this, 550 };
    juce::TextButton record,stop,erase,done;
    juce::TextButton semitoneDown, semitoneUp, octaveDown, octaveUp;
    PnordeChordOptionToggle followOctave, moveOctave, followScale, followSlide;
    bool defaultFollowScale = false, initiallyEmpty = false;
    bool autoSaveOnClose = true;
    int programAtOpen = 0;
    bool recording=false;
    juce::String status;
};

// Preferences use the SAME PropertiesFile as PNORDE's preset-folder setting.
// Changes apply to new plugin instances unless they are explicitly described
// as interface-only toggles. Never save a computer keyboard mapping in a
// project, since different machines (Mac/Windows) may need different keys.
class PnordeCaptureButton final : public juce::TextButton
{
public:
    std::function<void(const juce::KeyPress&)> onCaptured;
    PnordeCaptureButton() : juce::TextButton("Record shortcut")
    { setWantsKeyboardFocus(true); onClick = [this]
        { recording = true; setButtonText("PRESS KEY... (ESC to cancel)"); grabKeyboardFocus(); }; }
    bool keyPressed(const juce::KeyPress& key) override
    {
        if (!recording) return juce::TextButton::keyPressed(key);
        recording = false;
        if (key.getKeyCode() == juce::KeyPress::escapeKey)
        { if (onCancelled) onCancelled(); return true; }
        if (onCaptured) onCaptured(key);
        return true;
    }
    std::function<void()> onCancelled;
private:
    bool recording = false;
};

// ---- WINDOW: PREFERENCES ----------------------------------------------------
// Settings of this computer (shortcuts, start size, start theme, painting with ALT). They are kept in
// PNORDE.settings, not in the song.
class PnordePreferencesPanel final : public juce::Component
{
public:
    PnordePreferencesPanel(juce::PropertiesFile& prefs, const juce::Array<juce::MidiDeviceInfo>& ports, bool program,
                           std::function<void()> changed,
                           std::function<void(int, const juce::KeyPress&)> setBinding)
        : settings(prefs), onChanged(std::move(changed)), onBinding(std::move(setBinding))
    {
        // NEVER call setSize here: it synchronously invokes resized(),
        // which expects every shortcut button to be allocated first.
        auto addSwitch = [this](juce::ToggleButton& c, const juce::String& label,
                                const juce::String& prop, bool def)
        {
            c.setButtonText(label); c.setToggleState(settings.getBoolValue(prop, def), juce::dontSendNotification);
            c.getProperties().set("darkPanel", true);      // v0.19.0: this panel is dark in every theme, so its words are light
            c.onClick = [this, &c, prop]
            { settings.reload(); settings.setValue(prop, c.getToggleState()); settings.saveIfNeeded(); if (onChanged) onChanged(); };
            addAndMakeVisible(c);
        };
        addSwitch(numbers, "Enable Quick Program keyboard shortcuts", "enableProgramKeys", true);
        addSwitch(altPages, "Alt / Option + vertical wheel changes lane page", "altWheelPages", true);
        addSwitch(altPainting, "Alt / Option + drag paints cells", "altPainting", true);
        addSwitch(defaultChordScale, "New chord recordings: follow key + scale", "defaultChordScaleFollow", false);
        addSwitch(autoSaveChordClose, "Chord recorder: save captured notes on close", "autoSaveChordOnClose", true);
        addSwitch(leftHanded, "Left-handed: mirror every guitar picture", "leftHanded", false);      // v0.19.0
        addSwitch(sheetMusic, "Sheet music instead of chord diagrams", "sheetMusic", false);        // v0.20.0
        addSwitch(chordColours, "Every chord in its own colour (CHORD lane)", "chordColours", true);   // v0.23.0
        addSwitch(numerals, "Chords as Roman numerals: ii7 instead of Dm7", "romanNumerals", false);   // v0.25.0
        addSwitch(cable, "PNORDE MIDI CABLE: to knobs and synths in your DAW", "cableOn", false);
        cable.onClick = [this, save = cable.onClick] { save(); followCable(); };
       #if JUCE_WINDOWS      // Microsoft asks for it: who uses its preview should know that it is one
        cable.setTooltip("It uses the new MIDI of Windows 11, which is still a preview of Microsoft.");
       #endif
        auto select = [this](juce::ComboBox& c, const juce::String& property)
        {
            c.onChange = [this, &c, property]
            { settings.reload(); settings.setValue(property, c.getSelectedId()); settings.saveIfNeeded(); if (onChanged) onChanged(); };      // reload: another PNORDE may have saved something meanwhile
            addAndMakeVisible(c);
        };
        for (int i = 4; i <= 32; i += 4) steps.addItem(juce::String(i) + " columns", i);
        steps.setSelectedId(PnordeLimits::columns.keep(settings.getIntValue("defaultVisibleColumns", 16)), juce::dontSendNotification);
        select(steps, "defaultVisibleColumns");
        window.addItem("Large (1720 x 1080)", 1);
        window.addItem("Extra large (1920 x 1200)", 2);
        window.addItem("Compact (1560 x 980)", 3);
        window.setSelectedId(PnordeLimits::preferredWindow.keep(settings.getIntValue("defaultWindowSize", 1)), juce::dontSendNotification);
        select(window, "defaultWindowSize");
        theme.addItem("PNORDE default", 1);
        for (int i = 0; i < themeCount; ++i) theme.addItem(themes[i].name, i + 2);
        theme.setSelectedId(PnordeLimits::preferredTheme.keep(settings.getIntValue("defaultTheme", 1)), juce::dontSendNotification);
        select(theme, "defaultTheme");
        // Where a new PNORDE plays: 1 = the DAW, 2 = PNORDE MIDI CABLE, then the MIDI ports of this computer.
        midiOut.addItem("HOST / DAW", 1);
        midiOut.addItem(PnordeCable::portName(), 2);
        portIds = { juce::String(), PnordeCable::portName() };
        for (const auto& d : ports) if (d.name != PnordeCable::portName()) { portIds.add(d.identifier); midiOut.addItem(d.name, portIds.size()); }
        const auto liked = settings.getValue("defaultMidiOut");
        if (!portIds.contains(liked)) { portIds.add(liked); midiOut.addItem(settings.getValue("defaultMidiOutName", "A MIDI port") + "   (not connected)", portIds.size()); }
        midiOut.setSelectedId(portIds.indexOf(liked) + 1, juce::dontSendNotification);
        midiOut.setEnabled(!program);
        midiOut.setTooltip(program ? "This program remembers the MIDI OUT you chose last." : "Where the notes of every new PNORDE go. Songs keep their own.");
        midiOut.onChange = [this]
        {
            settings.reload(); settings.setValue("defaultMidiOut", portIds[midiOut.getSelectedId() - 1]); settings.setValue("defaultMidiOutName", midiOut.getText()); settings.saveIfNeeded();
            if (onChanged) onChanged();
        };
        addAndMakeVisible(midiOut);
        cableChannel.addItem("The next free one", 1);
        for (int c = 1; c <= PnordeCable::channels; ++c) cableChannel.addItem("Channel " + juce::String(c), c + 1);
        cableChannel.setSelectedId(PnordeLimits::preferredCableChannel.keep(settings.getIntValue("defaultCableChannel", 0)) + 1, juce::dontSendNotification);
        cableChannel.onChange = [this] { settings.reload(); settings.setValue("defaultCableChannel", cableChannel.getSelectedId() - 1); settings.saveIfNeeded(); if (onChanged) onChanged(); };
        addAndMakeVisible(cableChannel);
        macroWay.addItem("The synth", 1);
        macroWay.addItem(PnordeCable::portName(), 2);
        macroWay.setSelectedId(PnordeLimits::preferredMacroWay.keep(settings.getIntValue("defaultMacroWay", 1)), juce::dontSendNotification);
        select(macroWay, "defaultMacroWay");
        followCable();
        for (int i = 0; i < PnordeHppd::modeCount; ++i) hppd.addItem(PnordeHppd::modeName(i), i + 1);
        hppd.setSelectedId(PnordeLimits::preferredVibes.keep(settings.getIntValue("defaultHppdMode", 5)), juce::dontSendNotification);
        select(hppd, "defaultHppdMode");
        hppd.setVisible(PnordeSecrets::hppd());       // v0.24.0: only for whoever has found HPPD MODE
        fps.addItem("12 FPS (default)", 12); fps.addItem("6 FPS", 6);
        fps.addItem("24 FPS", 24); fps.addItem("30 FPS", 30); fps.addItem("60 FPS", 60);
        fps.setSelectedId(PnordeLimits::picturesPerSecond.keep(settings.getIntValue("defaultHppdFps", 12)), juce::dontSendNotification);
        select(fps, "defaultHppdFps");
        fps.setVisible(PnordeSecrets::hppd());
        // v0.19.0: how big everything is drawn. A combo box cannot have the number 0, so AUTO is 1 here.
        interfaceSize.addItem("AUTO (fits this screen)", 1);
        for (int c : PnordeInterfaceSize::choices) interfaceSize.addItem(juce::String(c) + " %", c);
        interfaceSize.setSelectedId(juce::jmax(1, PnordeLimits::interfaceSize.keep(settings.getIntValue("interfaceSize", 0))), juce::dontSendNotification);
        interfaceSize.setTooltip("Bigger or smaller letters and buttons. A size that does not fit your screen becomes the largest one that does.");
        interfaceSize.onChange = [this]
        {
            const int id = interfaceSize.getSelectedId();
            settings.reload(); settings.setValue("interfaceSize", id == 1 ? 0 : id); settings.saveIfNeeded();
            if (onChanged) onChanged();
        };
        addAndMakeVisible(interfaceSize);
        for (int i = 0; i < PnordeUserPreferences::shortcutCount; ++i)
        {
            shortcuts[static_cast<size_t>(i)] = std::make_unique<PnordeCaptureButton>();
            auto& b = *shortcuts[static_cast<size_t>(i)];
            b.setTooltip("Click and press a combination to remap. Escape cancels. The shortcut works whenever the PNORDE editor has focus.");
            b.onCaptured = [this, i](const juce::KeyPress& key)
            {
                if (PnordeUserPreferences::reservedShortcut(key))
                { juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                    "Shortcut reserved", "That key is reserved for DAW, operating-system or text editing use.");
                    updateBindings(); return; }
                for (int other = 0; other < PnordeUserPreferences::shortcutCount; ++other)
                    if (i != other && PnordeUserPreferences::sameShortcut(key,
                        PnordeUserPreferences::readKey(settings, other)))
                    { juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                        "Shortcut already in use", "That combination is assigned to " +
                        PnordeUserPreferences::actionName(other) + ". Choose another.");
                        updateBindings(); return; }
                if (onBinding) onBinding(i, key);
                updateBindings();
            };
            b.onCancelled = [this] { updateBindings(); };
            addAndMakeVisible(b);
        }
        reset.setButtonText("RESTORE DEFAULT KEYBOARD SHORTCUTS...");
        addAndMakeVisible(reset);
        reset.onClick = [this]
        {
            juce::Component::SafePointer<PnordePreferencesPanel> safe(this);
            juce::AlertWindow::showOkCancelBox(
                juce::MessageBoxIconType::QuestionIcon, "Reset shortcuts?",
                "Are you sure? Your customised PNORDE keyboard shortcuts will be replaced by software defaults.",
                "Yes", "No", nullptr,
                juce::ModalCallbackFunction::create([safe](int answer)
                {
                    if (safe == nullptr || answer != 1) return;
                    for (int i = 0; i < PnordeUserPreferences::shortcutCount; ++i)
                        safe->settings.removeValue(PnordeUserPreferences::keyProperty(i));
                    safe->settings.saveIfNeeded();
                    if (safe->onChanged) safe->onChanged();
                    safe->updateBindings();
                }));
        };
        updateBindings();
        // All child controls now exist; resized() can safely lay them out.
        setSize(518, 1010 + here);                 // here is less while HPPD MODE is hidden
    }
    void resized() override
    {
        steps.setBounds(268, 105, 218, 26);
        window.setBounds(268, 139, 218, 26);
        theme.setBounds(268, 173, 218, 26);
        hppd.setBounds(268, 207, 218, 26);
        fps.setBounds(268, 241, 218, 26);
        midiOut.setBounds(268, 275 - less, 218, 26);
        cableChannel.setBounds(268, 309 - less, 218, 26);
        macroWay.setBounds(268, 343 - less, 218, 26);
        interfaceSize.setBounds(268, 308 + more, 218, 26);
        leftHanded.setBounds(24, 340 + more, 465, 27);
        sheetMusic.setBounds(24, 368 + more, 465, 27);
        chordColours.setBounds(24, 396 + more, 465, 27);
        numerals.setBounds(24, 424 + more, 465, 27);
        cable.setBounds(24, 452 + more, 465, 27);
        numbers.setBounds(24, 305 + here, 465, 27);
        altPages.setBounds(24, 338 + here, 465, 27);
        altPainting.setBounds(24, 371 + here, 465, 27);
        defaultChordScale.setBounds(24, 404 + here, 465, 25);
        autoSaveChordClose.setBounds(24, 430 + here, 465, 25);
        for (int i = 0; i < PnordeUserPreferences::shortcutCount; ++i)
            shortcuts[static_cast<size_t>(i)]->setBounds(275, 457 + here + 45 * i, 210, 28);
        reset.setBounds(24, 922 + here, 460, 35);
    }
    void paint(juce::Graphics& g) override
    {
        g.fillAll(juce::Colour(0xff18142b));
        g.setColour(juce::Colour(0xffff83c4));
        g.setFont(PnordeFonts::ui(20.0f, false));
        PnordeText::draw(g, "PREFERENCES", 24, 14, 470, 30, juce::Justification::centredLeft);
        g.setColour(juce::Colours::white);
        g.setFont(PnordeFonts::ui(12.0f, false));
        PnordeText::draw(g, "Defaults for NEW instances (projects/presets retain their values):",24,45,470,20,juce::Justification::centredLeft);
        g.setFont(PnordeFonts::ui(10.5f, false));
        PnordeText::draw(g, "Visible Steps now stays in the footer (no floating overlay).",24,72,470,20,juce::Justification::centredLeft);
        g.setFont(PnordeFonts::ui(12.0f, false));
        PnordeText::draw(g, "Visible columns",24,105,235,26,juce::Justification::centredLeft);
        PnordeText::draw(g, "Initial window size",24,139,235,26,juce::Justification::centredLeft);
        PnordeText::draw(g, "Theme",24,173,235,26,juce::Justification::centredLeft);
        if (less == 0)
        {
            PnordeText::draw(g, "HPPD picture",24,207,235,26,juce::Justification::centredLeft);
            PnordeText::draw(g, "HPPD frame rate",24,241,235,26,juce::Justification::centredLeft);
        }
        PnordeText::draw(g, "MIDI OUT",24,275 - less,235,26,juce::Justification::centredLeft);
        g.setColour(juce::Colours::white.withAlpha(cable.getToggleState() ? 1.0f : 0.45f));
        PnordeText::draw(g, "Channel on PNORDE MIDI CABLE",24,309 - less,240,26,juce::Justification::centredLeft);
        PnordeText::draw(g, "New MACRO lanes (CC) go to",24,343 - less,235,26,juce::Justification::centredLeft);
        g.setColour(juce::Colour(0xff81e0d5));
        PnordeText::draw(g, "THIS COMPUTER (at once, in every song)",24,283 + more,475,18,juce::Justification::centredLeft);
        PnordeText::draw(g, "KEYBOARD / MOUSE (active when PNORDE editor has focus)",24,283 + here,475,18,juce::Justification::centredLeft);
        g.setColour(juce::Colours::white);
        PnordeText::draw(g, "Interface size",24,308 + more,235,26,juce::Justification::centredLeft);
        for (int i = 0; i < PnordeUserPreferences::shortcutCount; ++i)
            PnordeText::draw(g, PnordeUserPreferences::actionName(i),24,457 + here + 45 * i,245,28,juce::Justification::centredLeft);
        g.setFont(PnordeFonts::ui(10.5f, false));
        PnordeText::draw(g, "Click a shortcut to record a new key. Press Esc to cancel recording.",24,968 + here,470,22,juce::Justification::centredLeft);
    }
private:
    // The cable's two choices only count while the cable is on.
    void followCable()
    {
        const bool on = cable.getToggleState();
        midiOut.setItemEnabled(2, on || midiOut.getSelectedId() == 2);
        for (auto* c : { &cableChannel, &macroWay }) c->setEnabled(on);
        cableChannel.setTooltip(on ? "Every new PNORDE takes this channel on the cable. With THE NEXT FREE ONE, several PNORDEs never get into each other's way." : "First switch on PNORDE MIDI CABLE, below.");
        macroWay.setTooltip(on ? "Where a MACRO lane goes when you add it. You can change it on the lane at any time." : "First switch on PNORDE MIDI CABLE, below.");
        repaint();
    }
    void updateBindings()
    {
        for (int i = 0; i < PnordeUserPreferences::shortcutCount; ++i)
        {
            auto key = PnordeUserPreferences::readKey(settings, i);
            shortcuts[static_cast<size_t>(i)]->setButtonText(key.getTextDescription());
        }
    }
    juce::PropertiesFile& settings;
    std::function<void()> onChanged;
    std::function<void(int, const juce::KeyPress&)> onBinding;
    const int less = PnordeSecrets::hppd() ? 0 : 68;     // v0.24.0: the two lines about HPPD are hidden
    const int more = 102 - less;                         // the three lines about MIDI, for what is below them
    const int here = 204 + more;                         // room for the part THIS COMPUTER (v0.19.0)
    juce::ToggleButton numbers, altPages, altPainting, defaultChordScale, autoSaveChordClose, leftHanded, sheetMusic, chordColours, numerals, cable;
    juce::ComboBox steps, window, theme, hppd, fps, interfaceSize, midiOut, cableChannel, macroWay;
    juce::StringArray portIds;                           // what the lines of MIDI OUT stand for
    std::array<std::unique_ptr<PnordeCaptureButton>, PnordeUserPreferences::shortcutCount> shortcuts;
    juce::TextButton reset;
};

// ================================================================
// EDIT HISTORY: COMPLETED USER ACTIONS ONLY
// ================================================================
// This runs on JUCE's MESSAGE (GUI) thread, never in processBlock().
// Saving the state is comparatively expensive; doing it in the real-time
// MIDI callback could make Ableton stutter. We store at most 32 snapshots.
void PolyrhythmMIDIEditor::beginEdit()
{
    if (restoringEdit || editInProgress) return;
    processor.writeSong(editBefore);
    editInProgress = true;
}
// End of a change. When something really is different, one UNDO step is kept.
void PolyrhythmMIDIEditor::finishEdit()
{
    if (!editInProgress) return;
    editInProgress = false;
    juce::MemoryBlock after;
    processor.writeSong(after);
    // Mouse-down and mouse-up without a changed value should NOT add a
    // meaningless Undo step. Compare the actual stored binary data.
    if (after == editBefore) { editBefore = juce::MemoryBlock(); return; }
    if (undoStates.size() >= 32) undoStates.erase(undoStates.begin());
    undoStates.push_back(std::move(editBefore));
    redoStates.clear();
    updateUndoButtons();
    unsaved.know(after.getData(), after.getSize());
    processor.tellHostSongChanged();          // v0.19.0
}

// ---- UNSAVED CHANGES (v0.19.0) ------------------------------------------------
// Not every change goes through beginEdit() and finishEdit(). PnordeUnsaved.h explains how the rest is found.
void PolyrhythmMIDIEditor::noteSong()
{
    juce::MemoryBlock song;
    processor.lookAtSong(song);
    unsaved.know(song.getData(), song.getSize());
}
void PolyrhythmMIDIEditor::lookForChanges(bool closing)
{
    if (const int loads = processor.songsLoaded(); loads != songsSeen) { songsSeen = loads; noteSong(); return; }      // your DAW opened a song: not a change
    // A name you typed is written when its field loses the keyboard; a field you are typing in counts all the time.
    auto* focus = juce::Component::getCurrentlyFocusedComponent();
    if (focus != focusSeen || (dynamic_cast<juce::TextEditor*>(focus) != nullptr && isParentOf(focus))) { focusSeen = focus; ++keyInputs; }
    auto& desktop = juce::Desktop::getInstance();
    const int inputs = desktop.getMouseButtonClickCounter() + desktop.getMouseWheelMoveCounter() + keyInputs;
    // A PROGRAM lane swaps the whole pattern while it plays. That is the song itself, not a change by you.
    const bool busy = editInProgress || juce::ModifierKeys::getCurrentModifiers().isAnyMouseButtonDown()
                   || (processor.getProgramLaneEnabled() && processor.isHostPlaying());
    if (closing ? !unsaved.pending(inputs) : !unsaved.due(inputs, busy, juce::Time::getMillisecondCounterHiRes())) return;
    juce::MemoryBlock song;
    processor.lookAtSong(song);
    if (unsaved.changed(song.getData(), song.getSize())) processor.tellHostSongChanged();
}

// UNDO and REDO are grey when there is nothing to go back to.
void PolyrhythmMIDIEditor::updateUndoButtons()
{
    undoButton.setEnabled(!undoStates.empty());
    redoButton.setEnabled(!redoStates.empty());
}
// One change back.
void PolyrhythmMIDIEditor::undoEdit()
{
    finishEdit();
    if (undoStates.empty()) return;
    juce::MemoryBlock current;
    processor.writeSong(current);
    auto previous = undoStates.back();
    undoStates.pop_back();
    restoringEdit = true;
    const bool loaded = processor.loadValidatedState(previous.getData(),
        static_cast<int>(previous.getSize()));
    restoringEdit = false;
    if (loaded)
    {
        if (redoStates.size() >= 32) redoStates.erase(redoStates.begin());
        redoStates.push_back(std::move(current));
        syncFromProcessor(true); // Undo is not a request to jump to page 1.
        processor.tellHostSongChanged();
    }
    else say("THIS STEP CANNOT BE UNDONE", "PNORDE cannot read the data it stored for this step. Nothing was changed, and earlier steps still work.");
    // A step that cannot be loaded is dropped: kept, it would block every older step behind it.
    updateUndoButtons();
}
// v0.24.1: the change that is going on right now never happened: the song is as beginEdit() found it, nothing is left for UNDO.
void PolyrhythmMIDIEditor::takeBackEdit()
{
    if (!editInProgress) return;
    editInProgress = false;
    const auto before = std::exchange(editBefore, juce::MemoryBlock());
    const juce::ScopedValueSetter<bool> restoring(restoringEdit, true);
    if (processor.loadValidatedState(before.getData(), static_cast<int>(before.getSize()))) syncFromProcessor(true);
    updateUndoButtons();
}
// One change forward again.
void PolyrhythmMIDIEditor::redoEdit()
{
    finishEdit();
    if (redoStates.empty()) return;
    juce::MemoryBlock current;
    processor.writeSong(current);
    // The next saved edit state is not the unrelated class member named next.
    auto nextEditState = redoStates.back();
    redoStates.pop_back();
    restoringEdit = true;
    const bool loaded = processor.loadValidatedState(nextEditState.getData(),
        static_cast<int>(nextEditState.getSize()));
    restoringEdit = false;
    if (loaded)
    {
        if (undoStates.size() >= 32) undoStates.erase(undoStates.begin());
        undoStates.push_back(std::move(current));
        syncFromProcessor(true); // Keep the current scroll/page after Redo.
        processor.tellHostSongChanged();
    }
    else say("THIS STEP CANNOT BE REPEATED", "PNORDE cannot read the data it stored for this step. Nothing was changed.");
    updateUndoButtons();   // the same as in undoEdit: a step that cannot be loaded is dropped
}
// ---- THE MAIN WINDOW IS CREATED ---------------------------------------------
// Creates every control once, says what a click does, loads the preferences and starts the
// timer. Positions are set later, in resized().
PolyrhythmMIDIEditor::PolyrhythmMIDIEditor(PolyrhythmMIDIProcessor& p)
    : AudioProcessorEditor(&p), processor(p)
{
    const auto& palette = themes[0];
    const auto paper = palette.paper, ink = palette.ink, teal = palette.teal;
    setResizable(true, true);
    // v0.7.8: 960 px minimum (was 800) so the header and a 16-step grid
    // never collide. Older projects saved narrower are widened on open.
    setResizeLimits(PnordeLayout::minWidth, PnordeLayout::minHeight,
                    PnordeLayout::maxWidth, PnordeLayout::maxHeight);
    // Unlocked width: extra room outside the fixed grid reveals more HPPD.
    initialisePresetDirectory(); // Also owns global keyboard/visual defaults.
    PnordeCable::switchState().store(presetPreferences != nullptr && presetPreferences->getBoolValue("cableOn", false) ? 1 : 0);
    processor.keepCableReady();
    cablePlaced = PnordeCable::isOn();
    applyUserPreferencesToNewInstance();
    const int initialWidth = juce::jlimit(PnordeLayout::minWidth, PnordeLayout::maxWidth,
                                          processor.getEditorWidth());
    refreshBassStrip();                // v0.17.0: a song with a bass line opens with its strip in place
    setSize(initialWidth, juce::jlimit(760, 1620, processor.getEditorHeight()));
    applyInterfaceSize();              // v0.19.0
    PnordeHandedness::left() = presetPreferences != nullptr && presetPreferences->getBoolValue("leftHanded", false);
    PnordeSheetMusic::on() = presetPreferences != nullptr && presetPreferences->getBoolValue("sheetMusic", false);
    PnordeChordColour::on() = presetPreferences == nullptr || presetPreferences->getBoolValue("chordColours", true);      // v0.23.0
    PnordeNumerals::on() = presetPreferences != nullptr && presetPreferences->getBoolValue("romanNumerals", false);       // v0.25.0
    readAccess();                      // v0.23.1
    readGraphics();                    // v1.0.0
    // The project/preset wins when it supplies its own viewport size.
    visibleSteps = processor.getVisibleColumns() == 0 ? 16 : processor.getVisibleColumns();
    loadShortcutPreferences();
    // Explicit 4..32 column viewport selector. The outer arrows change
    // the visible page width; clicking the readout offers direct selection.
    // The toolbar stays outside scrollContent and never covers the grid.
    setWantsKeyboardFocus(true);
    // A click on the step grid or empty editor area should focus PNORDE,
    // without demanding another click on STEPS or a Quick Program button.
    setMouseClickGrabsKeyboardFocus(true);
    columnsPrevious.onClick = [this] { setVisibleSteps(
        PnordeUIViewport::changedColumns(visibleSteps, -1)); };
    columnsNext.onClick = [this] { setVisibleSteps(
        PnordeUIViewport::changedColumns(visibleSteps, +1)); };
    columnsDisplay.onClick = [this]
    {
        juce::PopupMenu menu;
        for (int n = PnordeUIViewport::minimumColumns;
             n <= PnordeUIViewport::maximumColumns;
             n += PnordeUIViewport::columnIncrement)
            menu.addItem(n, juce::String(n) + " visible steps", true, n == visibleSteps);
        auto safe = juce::Component::SafePointer<PolyrhythmMIDIEditor>(this);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&columnsDisplay),
            [safe](int chosen)
            {
                if (safe == nullptr || chosen <= 0) return;
                safe->setVisibleSteps(chosen);
                // Return focus to the PNORDE editor after closing the popup;
                // the shortcut does not depend on the STEPS control itself.
                safe->grabKeyboardFocus();
            });
    };
    columnsDisplay.onRightClick = columnsDisplay.onClick;
    // A focused JUCE TextButton can consume arrow keys before an ancestor
    // sees them. Give these buttons an early path into the SAME global editor
    // shortcut handler. Focusing a particular button is NOT required.
    for (auto* b : std::array<PnordeShortcutButton*, 3>{ {
             &columnsPrevious, &columnsDisplay, &columnsNext } })
    {
        b->onFocusedShortcut = [this](const juce::KeyPress& key)
            { return routeEditorShortcut(key); };
        b->setTooltip("Visible columns (4-32). Keyboard shortcuts work anywhere in the focused PNORDE editor. Does not alter MIDI patterns.");
    }
    columnsPrevious.setEnabled(true);
    columnsNext.setEnabled(true);
    // Permanent footer control. Legacy machines may have showStepsOverlay=false;
    // deliberately ignore it so keyboard focus and visual controls never vanish.
    addAndMakeVisible(stepsToolbar);
    // v0.7.9: HPPD lives permanently in the footer.
    addAndMakeVisible(hppdButton);
    hppdButton.onToggle = [this]
    {
        const bool on = !processor.getPsychedelicEnabled();
        processor.setPsychedelicEnabled(on);
        if (on && processor.getPsychedelicIntensity() == 0) processor.setPsychedelicIntensity(20);
        repaint();
    };
    hppdButton.onOpen = [this] { showHppdPanel(); };
    PnordeSecrets::setHppd(presetPreferences != nullptr && presetPreferences->getBoolValue("hppdMode", false));      // v0.24.0
    hppdSeen = processor.getPsychedelicEnabled();
    placeHppdButton();
    syncHppdConfigFromProcessor();
    refreshShortcutHints();

    // No UNDO keyboard shortcuts: these clicks affect PNORDE only, not Live Undo.
    undoButton.setTooltip("Undo the last completed PNORDE edit (32-step history)");
    redoButton.setTooltip("Redo the last undone PNORDE edit");
    undoButton.onClick = [this] { undoEdit(); };
    redoButton.onClick = [this] { redoEdit(); };
    addAndMakeVisible(undoButton);
    addAndMakeVisible(redoButton);
    updateUndoButtons();
    // Parent clipping is applied to native controls, not just the painted lanes.
    addAndMakeVisible(scrollViewport);
    scrollViewport.setInterceptsMouseClicks(false, true);
    scrollViewport.addAndMakeVisible(scrollContent);
    scrollContent.setInterceptsMouseClicks(false, true);

    const char* keys[] {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    for (int i = 0; i < PnordeScales::count; ++i)
        scaleSelect.addItem(PnordeScales::names[i], i + 1);
    for (auto* box : { &keySelect, &scaleSelect })
    {
        box->setColour(juce::ComboBox::backgroundColourId, paper);
        box->setColour(juce::ComboBox::textColourId, ink);
        // These legacy ComboBoxes synchronise parameter values but are hidden;
        // the rotary dials are the actual mouse-accessible controls.
    }
    keySelect.setSelectedId(processor.getKey() + 1, juce::dontSendNotification);
    scaleSelect.setSelectedId(processor.getScale() + 1, juce::dontSendNotification);
    keySelect.onChange = [this]
    {
        const int id = keySelect.getSelectedId();
        if (id < 1 || id > 12) return;
        beginEdit(); processor.setKey(id - 1); finishEdit();
        repaint();
    };
    scaleSelect.onChange = [this]
    {
        const int id = scaleSelect.getSelectedId();
        if (id < 1 || id > PnordeScales::count) return;
        beginEdit(); processor.beforeScaleTurns(); processor.setScale(id - 1); finishEdit();
        // Quantisation is applied at note generation, not destructively to stored pitch steps.
        repaint();
    };
    for (int i = 0; i < 5; ++i) globalClockSelect.addItem(
        juce::StringArray { "1/4x", "1/2x", "1x", "2x", "4x" }[i], i + 1);
    for (int i = 0; i < 4; ++i) bendRangeSelect.addItem(
        juce::StringArray { "+/-2", "+/-12", "+/-24", "+/-48" }[i], i + 1);
    for (auto* box : std::array<juce::ComboBox*, 2>{ { &globalClockSelect, &bendRangeSelect } })
    {
        box->setColour(juce::ComboBox::backgroundColourId, paper);
        box->setColour(juce::ComboBox::textColourId, ink);
        // Replaced by compact rotary dials for Global Clock.
    }
    addAndMakeVisible(bendRangeSelect);
    globalClockSelect.setSelectedId(processor.getGlobalClockIndex() + 1, juce::dontSendNotification);
    bendRangeSelect.setSelectedId(processor.getEffectiveBendRangeIndex() + 1, juce::dontSendNotification);
    bendRangeSelect.setEnabled(!processor.isMicrotonalScaleSelected());
    globalClockSelect.onChange = [this] { beginEdit(); processor.setGlobalClockIndex(globalClockSelect.getSelectedId() - 1); finishEdit(); };
    globalClockSelect.onReset = [this]
    {
        globalClockSelect.setSelectedId(3, juce::sendNotificationSync); // 1x
    };
    bendRangeSelect.onChange = [this]
    {
        if (!processor.isMicrotonalScaleSelected())
        { beginEdit(); processor.setBendRangeIndex(bendRangeSelect.getSelectedId() - 1); finishEdit(); }
        else
            bendRangeSelect.setSelectedId(1, juce::dontSendNotification);
    };
    // Dedicated, discrete top-bar dials. All bounds are set in resized().
    octaveDial.setChoices(juce::StringArray {"-3", "-2", "-1", "0", "+1", "+2", "+3"},
                         processor.getGlobalOctave() + 3);
    octaveDial.setDescription("GLOBAL OCTAVE: transpose notes within MIDI 0-127");
    octaveDial.onChange = [this](int idx) { beginEdit(); processor.setGlobalOctave(idx-3); finishEdit(); repaint(); };
    addAndMakeVisible(octaveDial);
    keyDial.setChoices(juce::StringArray {"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"}, processor.getKey());
    keyDial.setDescription("KEY: transposes MIDI notes without changing PITCH cell values");
    keyDial.onChange = [this](int idx) { beginEdit(); processor.setKey(idx); finishEdit(); repaint(); };
    addAndMakeVisible(keyDial);
    juce::StringArray allScales;
    for (int i = 0; i < PnordeScales::count; ++i)
        allScales.add(PnordeScales::names[i]);
    scaleDial.setChoices(allScales, processor.getScale());
    // v0.9.3: grouped SCALE menu (families, jazz, world, maqam / makam).
    scaleDial.buildMenu = [](juce::PopupMenu& menu, int current) { pnordeAddScaleMenu(menu, current, 1); };
    scaleDial.setDescription("SCALE: snap displayed PITCH intervals and MIDI notes; preserve originals");
    scaleDial.onChange = [this](int idx)
    {
        beginEdit();
        processor.beforeScaleTurns();                        // v0.25.1: the chords note where they come from
        processor.setScale(idx);
        finishEdit();
        bendRangeSelect.setSelectedId(processor.getEffectiveBendRangeIndex() + 1,
                                      juce::dontSendNotification);
        bendRangeSelect.setEnabled(!processor.isMicrotonalScaleSelected());
        // Changing SCALE may change the PITCH cell's displayed interval;
        // changing KEY must never do that. Both controls leave the saved
        // original PITCH values untouched. The MIDI output still includes KEY.
        repaint();
    };
    addAndMakeVisible(scaleDial);
    globalClockDial.setChoices(juce::StringArray {"1/4x","1/2x","1x","2x","4x"}, processor.getGlobalClockIndex());
    globalClockDial.setDescription("GLOBAL CLOCK");
    globalClockDial.onChange = [this](int idx) { beginEdit(); processor.setGlobalClockIndex(idx); finishEdit(); repaint(); };
    addAndMakeVisible(globalClockDial);
    manualTempoToggle.setToggleState(processor.getManualTempoEnabled(), juce::dontSendNotification);
    manualTempoToggle.setTooltip("Override the BPM of your DAW while following its transport start/stop and seek.");
    if (processor.runsAlone())                               // v1.0.0: no DAW, so this box is always the tempo
    {
        manualTempoToggle.setButtonText("TEMPO");
        manualTempoToggle.setTooltip("The tempo of PNORDE. Type it into the box beside this.");
    }
    manualTempoToggle.onClick = [this] {
        if (processor.runsAlone()) { manualTempoToggle.setToggleState(true, juce::dontSendNotification); return; }
        beginEdit(); processor.setManualTempoEnabled(manualTempoToggle.getToggleState()); finishEdit();
        manualTempoInput.setEnabled(manualTempoToggle.getToggleState());
    };
    addAndMakeVisible(manualTempoToggle);
    manualTempoInput.setInputRestrictions(6, "0123456789.");
    manualTempoInput.setText(juce::String(processor.getManualTempoBpm(), 1), false);
    manualTempoInput.setTooltip("Manual tempo in BPM (20.0 to 300.0). Enter to apply.");
    manualTempoInput.onReturnKey = [this] {
        beginEdit(); processor.setManualTempoBpm(manualTempoInput.getText().getDoubleValue()); finishEdit();
        manualTempoInput.setText(juce::String(processor.getManualTempoBpm(), 1), false);
        manualTempoInput.giveAwayKeyboardFocus();
    };
    manualTempoInput.onFocusLost = [this] {
        manualTempoInput.setText(juce::String(processor.getManualTempoBpm(), 1), false);
    };
    manualTempoInput.setEnabled(processor.getManualTempoEnabled());
    addAndMakeVisible(manualTempoInput);
    // Only modulation-oriented, non-channel-mode CCs are offered here.
    for (int slot = 0; slot < optionalLanes; ++slot)
    {
        auto& laneType = laneTypeSelect[slot];
        laneType.addItem("CC MACRO", 1);
        // Macro CC numbers are chosen ONLY with ccSelect, not this type menu.
        laneType.addSeparator();
        laneType.addItem("MOD WHEEL  (CC1)", 2);
        laneType.addItem("EXPRESSION PEDAL  (CC11)", 3);
        laneType.addItem("VIBRATO  (CC76/77)", 4);
        laneType.addItem("PAN  (CC10)", 5);
        laneType.addItem("SUSTAIN PEDAL  (CC64)", 6);
        laneType.addItem("MIDI CHANNEL SELECT", 7);
        laneType.addItem("RATCHET  (rolls)", 8);
        laneType.setSelectedId(processor.getOptionalLaneType(slot + 7) + 1, juce::dontSendNotification);
        laneType.onChange = [this, slot]
        {
            const int row = slot + 7;
            const int selected = laneTypeSelect[slot].getSelectedId();
            if (selected < 1 || selected > PnordeLane::savedTypeCount) return;      // MUTATE comes only with + ADD LANE
            const int desired = selected - 1;
            beginEdit();
            if (!processor.setOptionalLaneType(row, desired))
            {
                finishEdit(); // Failed operation: no history entry.
                laneTypeSelect[slot].setSelectedId(processor.getOptionalLaneType(row) + 1,
                                                   juce::dontSendNotification);
                juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                    "PNORDE lane type", "Each fixed parameter can be used only once, and there can be at most eight CC Macros.");
                return;
            }
            startRatchetLane(row);                                                      // v0.22.0: only when it became one
            startMacroLane(row);
            finishEdit();
            laneTypeSelect[slot].setSelectedId(desired + 1, juce::dontSendNotification);
            // Reuse existing vertical values; discard vibrato's horizontal
            // depth when changing role. The processor enforces uniqueness.
            for (int step = 0; step < 128; ++step)
            {
                auto& l = lane[row];
                l.values[step] = processor.getLaneValue(row, step);
                l.visualFill[step] = desired == 6 ? l.values[step] / 16.0f :
                    desired == 4 ? l.values[step] / 127.0f : l.values[step] / 100.0f;
            }
            if (ccPopupRow == row) { ccPopupRow = -1; ccPopupAlpha = 0.0f; }
            syncCCVisibility(); resized(); repaint();
        };
        laneType.setColour(juce::ComboBox::backgroundColourId, paper);
        laneType.setColour(juce::ComboBox::textColourId, ink);
        scrollContent.addAndMakeVisible(laneType);
        auto& select = ccSelect[slot];
        for (int cc : PnordeSafeCC::numbers)              // v0.23.0: every number the MIDI standard leaves free
        {
            if (cc == 20 || cc == 14) select.addSeparator();
            select.addItem("CC " + juce::String(cc), cc + 1);
        }
        select.setSelectedId(processor.getCustomCCNumber(slot) + 1, juce::dontSendNotification);
        select.onChange = [this, slot]
        {
            const int selectedCC = ccSelect[slot].getSelectedId() - 1;
            if (PnordeSafeCC::allowed(selectedCC))
            {
                beginEdit(); processor.setCustomCCNumber(slot, selectedCC); finishEdit();      // v0.23.1: one UNDO step
                applyTooltips();
                syncLaneNames();
            }
        };
        select.setColour(juce::ComboBox::backgroundColourId, paper);
        select.setColour(juce::ComboBox::textColourId, ink);
        scrollContent.addAndMakeVisible(select);
        learnCC[slot].setButtonText("LEARN");              // v0.23.0
        learnCC[slot].onClick = [this, slot]
        {
            if (processor.isOnCable(slot) && !PnordeCable::isOn()) { cableCC[slot].onClick(); return; }      // it cannot learn: offer the switch
            processor.sendLearn(slot);                         // one wiggle for every click
            learnClicked = juce::Time::getMillisecondCounter();
            showLearning();
        };
        scrollContent.addChildComponent(learnCC[slot]);
        cableCC[slot].onClick = [this, slot]
        {
            const juce::Component::SafePointer<PolyrhythmMIDIEditor> safe(this);
            cableMenu(slot).showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&cableCC[slot]), [safe, slot](int id) { if (safe != nullptr && id > 0) safe->cableChosen(slot, id); });
        };
        scrollContent.addChildComponent(cableCC[slot]);
        auto& labelEditor = ccLabelEditors[slot];
        labelEditor.onDirectionMenu = [this,slot] { showLaneDirectionMenu(slot+7); };
        // Updated by refreshMacroPlaceholders() using the visible Macro ordinal.
        labelEditor.setTextToShowWhenEmpty("MACRO", ink.withAlpha(0.88f));
        labelEditor.setText(processor.getCustomCCLabel(slot), false);
        committedCCLabels[slot] = processor.getCustomCCLabel(slot);
        labelEditor.setInputRestrictions(12);
        labelEditor.setColour(juce::TextEditor::backgroundColourId, paper);
        labelEditor.setOpaque(true); // Never show a painted label underneath.
        labelEditor.setColour(juce::TextEditor::textColourId, juce::Colours::black);
        labelEditor.setColour(juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
        labelEditor.setColour(juce::TextEditor::highlightedTextColourId, juce::Colours::black);
        labelEditor.setColour(juce::TextEditor::focusedOutlineColourId, teal);
        labelEditor.setFont(laneLabelFont(getHeight() * 0.0185f));
        labelEditor.setJustification(juce::Justification::centred);
        labelEditor.setSelectAllWhenFocused(true);
        labelEditor.setTooltip("Click to rename this CC Macro. Press Enter to save, Escape to cancel.");
        // Do not forward TextEditor clicks into the lane drag handler.
        // The coloured rail has its own dedicated hit target.
        // Only Return commits. Clicking elsewhere discards uncommitted edits.
        labelEditor.onReturnKey = [this, slot]
        {
            auto& editor = ccLabelEditors[slot];
            const auto text = editor.getText().trim().substring(0, 12);
            processor.setCustomCCLabel(slot, text);
            committedCCLabels[slot] = text;
            editor.setText(text, false);
            editor.giveAwayKeyboardFocus();
        };
        labelEditor.onEscapeKey = [this, slot]
        {
            ccLabelEditors[slot].setText(committedCCLabels[slot], false);
            ccLabelEditors[slot].giveAwayKeyboardFocus();
        };
        labelEditor.onFocusLost = [this, slot]
        {
            ccLabelEditors[slot].setText(committedCCLabels[slot], false);
        };
        scrollContent.addAndMakeVisible(labelEditor);

        deleteCC[slot].setButtonText("X");
        deleteCC[slot].setTooltip("Remove this optional lane");
        deleteCC[slot].onClick = [this, slot]
        {
            beginEdit();
            processor.removeOptionalLane(slot + 7);
            finishEdit();
            ccPopupRow = -1; ccPopupAlpha = 0.0f;
            for (int i = 0; i < optionalLanes; ++i)
            {
                laneTypeSelect[i].setSelectedId(processor.getOptionalLaneType(i + 7) + 1, juce::dontSendNotification);
                ccSelect[i].setSelectedId(processor.getCustomCCNumber(i) + 1, juce::dontSendNotification);
                committedCCLabels[i] = processor.getCustomCCLabel(i);
                ccLabelEditors[i].setText(committedCCLabels[i], false);
            }
            for (int row = 7; row < lanes; ++row)
            {
                lane[row].page = 0;
                lane[row].length = processor.getLaneLength(row);
            }
            targetScrollY = juce::jmin(targetScrollY, maxScroll());
            syncCCVisibility(); resized(); repaint();
        };
        scrollContent.addAndMakeVisible(deleteCC[slot]);
    }
    makeMutateControls();                                  // v0.25.0
    deleteChord.setButtonText("X");                        // v0.23.0: in the same place as the X of the lanes you added
    deleteChord.onClick = [this] { hideChordLane(); };
    scrollContent.addChildComponent(deleteChord);
    addCCButton.onClick = [this] { showAddLaneMenu(-1); };
    settingsButton.onClick = [this] { showSettingsMenu(); };
    addAndMakeVisible(settingsButton);
    helpButton.onClick = [this] { showHelpPanel(); };
    helpButton.setTooltip("New here? SHOW ME AROUND explains this window step by step. Below it: every mouse and keyboard gesture.");
    addAndMakeVisible(helpButton);
    darknessSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    darknessSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 45, 20);
    darknessSlider.setRange(0.0, 75.0, 1.0);
    darknessSlider.setValue(processor.getDarknessPercent(), juce::dontSendNotification);
    darknessSlider.setTextValueSuffix("%");
    darknessSlider.setTooltip("Dim the interface up to 75%; clock accents stay bright.");
    darknessSlider.onValueChange = [this]
    {
        processor.setDarknessPercent(juce::roundToInt(darknessSlider.getValue()));
        repaint();
    };
    addChildComponent(darknessSlider); // Hidden legacy control; Settings owns the visible slider.
    // v0.7.8: always-visible footer meter, same processor value as Settings.
    darknessMeter.setRange(75);
    darknessMeter.setValue(processor.getDarknessPercent());
    darknessMeter.setEnabled(processor.getExperimentalLightsEnabled());
    darknessMeter.onChange = [this](int percent)
    {
        processor.setDarknessPercent(percent);
        darknessSlider.setValue(percent, juce::dontSendNotification);
        repaint();
    };
    addAndMakeVisible(darknessMeter);
    presetFolderButton.onClick = [this] { showPresetFolderMenu(); };
    presetFolderButton.setTooltip("Open, choose, or reset the PNORDE preset folder");
    addAndMakeVisible(presetFolderButton);
    savePresetButton.onClick = [this] { savePreset(); };
    loadPresetButton.onClick = [this] { showLoadPresetMenu(); };
    makeFooter();                                            // v0.25.1: PnordeFooter.inl
    globalReverseButton.setButtonText("REVERSE: OFF");
    globalReverseButton.setTooltip("Global Reverse is a 0/1 parameter your DAW can automate. Flips all lane travel without jumping cells. The chords reverse too (right-click CHORD > Direction to keep them forwards).");
    globalReverseButton.onClick = [this]
    { beginEdit();
      // v0.14.0: in a song from before, the chords join in the first time you click this yourself.
      if (processor.getChordReverse() == PolyrhythmMIDIProcessor::undecided) processor.setChordReverse(PolyrhythmMIDIProcessor::withReverse);
      processor.setGlobalReverse(!processor.getGlobalReverse()); finishEdit();
      globalReverseButton.setButtonText(processor.getGlobalReverse() ? "REVERSE: ON" : "REVERSE: OFF");
      const auto& t = themes[themeIndex];
      globalReverseButton.setColour(juce::TextButton::buttonColourId,
          processor.getGlobalReverse() ? t.coral.brighter(0.25f) : t.paper); };
    addAndMakeVisible(globalReverseButton);
    // v0.9.9 DRAG SEQUENCE
    addAndMakeVisible(sequenceDrag);
    sequenceDrag.render = [this] { return writeSequenceMidi(); };
    sequenceDrag.onMenu = [this] { showSequenceDragMenu(); };
    refreshSequenceDrag();
    for (int i = 0; i < 4; ++i)
    {
        auto& button = quickPrograms[static_cast<size_t>(i)];
        button.setButtonText(juce::String(i+1));
        button.setWantsKeyboardFocus(true);
        // All program buttons forward to the same editor-wide handler.
        // Numbers also work when an unrelated PNORDE control has focus.
        button.onFocusedShortcut = [this](const juce::KeyPress& key)
        {
            return routeEditorShortcut(key);
        };
        button.setTooltip("Quick program " + juce::String(i + 1) +
            ": complete scene. Saved with the PNORDE preset. Automatable via PNORDE Quick Program.");
        button.onClick = [this, i]
        {
            // A deliberate Quick Program selection is undoable too; all
            // four bank contents are included in the binary snapshot.
            beginEdit(); processor.selectProgram(i); finishEdit();
            syncFromProcessor();
            lastDisplayedProgram = -1;
            refreshProgramButtons();
        };
        button.onContext = [this, i] { showProgramMenu(i); };
        addAndMakeVisible(button);
    }
    columnsDisplay.setButtonText(juce::String(visibleSteps));
    columnsPrevious.setEnabled(visibleSteps > PnordeUIViewport::minimumColumns);
    columnsNext.setEnabled(visibleSteps < PnordeUIViewport::maximumColumns);
    refreshShortcutHints();
    refreshProgramButtons();
    programClockDial.setValue(processor.getProgramLaneDivision());
    programClockDial.onChange = [this](int division)
    {
        beginEdit(); processor.setProgramLaneDivision(division); finishEdit();
        repaint();
    };
    programClockDial.onContextMenu = [this] { showProgramLaneMenu(); };
    programTimingDial.setValue(processor.getProgramLaneTiming());
    programTimingDial.onChange = [this](int timing)
    {
        beginEdit(); processor.setProgramLaneTiming(timing); finishEdit();
        repaint();
    };
    programTimingDial.onContextMenu = [this] { showProgramLaneMenu(); };
    scrollContent.addAndMakeVisible(programClockDial);
    scrollContent.addAndMakeVisible(programTimingDial);
    chordClockDial.setValue(processor.getChordLaneDivision());
    chordClockDial.onChange = [this](int value)
    { beginEdit(); processor.setChordLaneDivision(value); finishEdit(); repaint(); };
    chordClockDial.onContextMenu = [this] { showChordLaneMenu(); };
    chordTimingDial.setValue(processor.getChordLaneTiming());
    chordTimingDial.onChange = [this](int value)
    { beginEdit(); processor.setChordLaneTiming(value); finishEdit(); repaint(); };
    chordTimingDial.onContextMenu = [this] { showChordLaneMenu(); };
    scrollContent.addAndMakeVisible(chordClockDial);
    scrollContent.addAndMakeVisible(chordTimingDial);
    // v0.20.0: the volume of the chords, beside a melody. One drag = one Undo step.
    chordFader.onStart = [this] { beginEdit(); };
    chordFader.onChange = [this](int value) { processor.setChordVolume(value); };
    chordFader.onEnd = [this] { finishEdit(); };
    chordFader.onContextMenu = [this] { showChordLaneMenu(); };
    chordFader.setValue(processor.getChordVolume());
    scrollContent.addChildComponent(chordFader);
    // v0.9.0: the STRUM strip's own clock, shown only when it is FREE.
    strumClockDial.setValue(processor.getStrumDivision());
    strumClockDial.onChange = [this](int value)
    { beginEdit(); processor.setStrumDivision(value); finishEdit(); repaint(); };
    strumClockDial.onContextMenu = [this] { showStrumLaneMenu(); };
    strumTimingDial.setValue(processor.getStrumTiming());
    strumTimingDial.onChange = [this](int value)
    { beginEdit(); processor.setStrumTiming(value); finishEdit(); repaint(); };
    strumTimingDial.onContextMenu = [this] { showStrumLaneMenu(); };
    scrollContent.addChildComponent(strumClockDial);
    scrollContent.addChildComponent(strumTimingDial);
    randomiseButton.onClick = [this] { showGenerateMenu(); };
    // v0.6.30: A pop-up panel owns its own APPLY/UNDO transaction. We no
    // longer start a generic undo edit just for opening the Generate menu.
    for (auto* control : { &savePresetButton, &loadPresetButton, &randomiseButton })
        addAndMakeVisible(*control);


    addCCButton.setColour(juce::TextButton::buttonColourId, teal);
    addCCButton.setColour(juce::TextButton::textColourOffId, ink);
    addAndMakeVisible(addCCButton);
    for (int row = 0; row < lanes; ++row)
    {
        auto& l = lane[static_cast<size_t>(row)];
        l.length = processor.getLaneLength(row);
        l.division = processor.getLaneDivision(row);
        auto& timing = timings[static_cast<size_t>(row)];
        timing.addItem("Straight", 1); timing.addItem("Triplet", 2); timing.addItem("Dotted", 3);
        timing.setSelectedId(processor.getLaneTiming(row) + 1, juce::dontSendNotification);
        timing.setColour(juce::ComboBox::backgroundColourId, paper);
        timing.setColour(juce::ComboBox::textColourId, ink);
        timing.onChange = [this, row]
        {
            beginEdit();
            processor.setLaneTiming(row, timings[static_cast<size_t>(row)].getSelectedId() - 1);
            finishEdit();
        };
        // Clock dial replaces timing + division ComboBoxes in the work area.
        for (int i = 0; i < 128; ++i)
            l.values[static_cast<size_t>(i)] = processor.getLaneValue(row, i);
        for (int i = 0; i < 128; ++i) l.visualFill[i] = isSixteenLane(row) ? l.values[i] / 16.0f : isLaneType(row, PnordeLane::Type::pan) ? l.values[i] / 127.0f : row == 1 || row == 4 ? 0.5f : row == 5 || row == 6 ? 0.0f : cellFill(row, l.values[i]);
        for (int i = 0; i < 11; ++i)
            divisions[static_cast<size_t>(row)].addItem(divisionsText[i], i + 1);
        auto& box = divisions[static_cast<size_t>(row)];
        box.setSelectedId(l.division + 1, juce::dontSendNotification);
        box.setColour(juce::ComboBox::backgroundColourId, paper);
        box.setColour(juce::ComboBox::textColourId, ink);
        box.setColour(juce::ComboBox::outlineColourId,
            palette.coral); // applyTheme() sets the selected lane colour below
        box.onChange = [this, row]
        {
            const int value = divisions[static_cast<size_t>(row)].getSelectedId() - 1;
            if (value < 0 || value > 10) return;
            beginEdit();
            lane[static_cast<size_t>(row)].division = value;
            processor.setLaneDivision(row, value);
            finishEdit();
            repaint();
        };
        box.onReset = [this, row]
        {
            divisions[row].setSelectedId(3, juce::sendNotificationSync); // 1/8 default
        };
        auto& dial = clockDials[static_cast<size_t>(row)];
        dial.setValue(l.division);
        dial.onContextMenu = [this, row] { showClocksMenu(row); };
        dial.onChange = [this, row](int divisionIndex)
        {
            beginEdit();
            processor.setLaneDivision(row, divisionIndex);
            finishEdit();
            lane[row].division = divisionIndex;
            divisions[row].setSelectedId(divisionIndex+1, juce::dontSendNotification);
            repaint();
        };
        scrollContent.addAndMakeVisible(dial);
        auto& timingDial = timingDials[static_cast<size_t>(row)];
        timingDial.setValue(processor.getLaneTiming(row));
        timingDial.onChange = [this, row](int mode)
        {
            beginEdit();
            processor.setLaneTiming(row, mode);
            finishEdit();
            timings[row].setSelectedId(mode+1, juce::dontSendNotification);
            repaint();
        };
        scrollContent.addAndMakeVisible(timingDial);
        auto& left = prev[static_cast<size_t>(row)];
        auto& right = next[static_cast<size_t>(row)];
        left.setButtonText("<"); right.setButtonText(">");
        left.setColour(juce::TextButton::buttonColourId, paper);
        right.setColour(juce::TextButton::buttonColourId, paper);
        left.setColour(juce::TextButton::textColourOffId, ink);
        right.setColour(juce::TextButton::textColourOffId, ink);
        left.onClick = [this, row]
        {
            auto& a = lane[static_cast<size_t>(row)];
            a.page = juce::jmax(0, a.page - 1);
            a.displayX = -1.0f; updateButtons(); repaint();
        };
        right.onClick = [this, row]
        {
            auto& a = lane[static_cast<size_t>(row)];
            a.page = juce::jmin((a.length - 1) / visibleSteps, a.page + 1);
            a.displayX = -1.0f; updateButtons(); repaint();
        };
        scrollContent.addAndMakeVisible(left); scrollContent.addAndMakeVisible(right);
        auto& minus = removePage[static_cast<size_t>(row)];
        auto& plus = addPage[static_cast<size_t>(row)];
        minus.setButtonText("-"); plus.setButtonText("+");
        minus.onClick = [this, row]
        {
            auto& a = lane[static_cast<size_t>(row)];
            // Sequence storage is still 16-step pages; viewport pages may be 4/8/12.
            processor.deletePage(row, (a.page * visibleSteps) / 16);
            a.length = processor.getLaneLength(row);
            a.page = juce::jmin(a.page, (a.length - 1) / visibleSteps);
            a.displayX = -1.0f; updateButtons(); repaint();
        };
        plus.onClick = [this, row]
        {
            auto& a = lane[static_cast<size_t>(row)];
            processor.appendPage(row);
            a.length = processor.getLaneLength(row);
            a.page = (a.length - 1) / visibleSteps;
            a.displayX = -1.0f; updateButtons(); repaint();
        };
        scrollContent.addAndMakeVisible(minus); scrollContent.addAndMakeVisible(plus);
    }
    themeIndex = juce::jlimit(0, themeCount - 1, processor.getThemeIndex());
    for (int i = 0; i < themeCount; ++i) themeSelect.addItem(themes[i].name, i + 1);
    themeSelect.setLookAndFeel(&themeLookAndFeel);
    // v0.7.7: the theme picker keeps its swatch rendering; every other child
    // inherits the editor-wide HUD LookAndFeel set below.
    themeSelect.getProperties().set("pnordeThemePicker", true);
    setLookAndFeel(&themeLookAndFeel);
    tooltipWindow.setLookAndFeel(&themeLookAndFeel);
    // Free-standing PopupMenus (lane menus, settings cog, right-click banks)
    // take the process default LookAndFeel, not the editor's. JUCE holds the
    // default as a weak reference, and the destructor below only clears it
    // if it is still ours, so several open editors cannot leave it dangling.
    juce::LookAndFeel::setDefaultLookAndFeel(&themeLookAndFeel);
    themeSelect.setSelectedId(themeIndex + 1, juce::dontSendNotification);
    themeSelect.onChange = [this]
    {
        const int wanted = juce::jlimit(0, themeCount - 1, themeSelect.getSelectedId() - 1);
        processor.setThemeIndex(wanted);
        changeColours(wanted);                      // v0.24.0: the old colours fade into the new ones
    };
    addAndMakeVisible(themeSelect);          // v0.24.0: on the main page. SETTINGS has the theme of every new PNORDE
    addAndMakeVisible(midiOutputSelect);
    midiOutputSelect.onChange = [this]
    {
        if (const int id = midiOutputSelect.getSelectedId(); id >= 999)
        {   // no port of its own: the list shows again where the notes go
            refreshMidiOutputMenu();
            showCableSettings();
            return;
        }
        const int index = midiOutputSelect.getSelectedId() - 1;
        if (!juce::isPositiveAndBelow(index, midiOutputIds.size())) return;
        const bool toCable = midiOutputIds[index] == PnordeCable::portName(), fromCable = processor.getMidiOutputIdentifier() == PnordeCable::portName();
        if (toCable != fromCable) cableChosen(-1, 10);                              // the same as EVERYTHING in the settings of the cable
        const auto error = toCable ? juce::String() : processor.setMidiOutputIdentifier(midiOutputIds[index]);
        if (error.isNotEmpty())
        {
            juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                "MIDI Output", error);
            midiOutputSelect.setSelectedId(1, juce::dontSendNotification);
        }
        else if (PnordeStandalone::portChosen) PnordeStandalone::portChosen(midiOutputIds[index]);        // v1.0.0: for the next start of the program
    };
    // The channel on the cable. It is only here while the cable is on.
    cableChannelButton.onClick = [this]
    {
        const juce::Component::SafePointer<PolyrhythmMIDIEditor> safe(this);
        auto menu = cableChannelMenu(100);
        openMenu(menu, juce::PopupMenu::Options().withTargetComponent(&cableChannelButton), [safe](int id)
        { if (safe != nullptr && id > 0) safe->cableChosen(-1, id); });
    };
    addChildComponent(cableChannelButton);
    cableChannelButton.setVisible(cablePlaced);
    refreshMidiOutputs.setButtonText({});
    refreshMidiOutputs.onClick = [this] { refreshMidiOutputMenu(); };
    addAndMakeVisible(refreshMidiOutputs);
    // KEYS: what does your MIDI keyboard do? A click opens its window (PnordeKeysPanel.inl, v0.25.0).
    keysButton.onClick = [this] { showKeysPanel(); };
    keysButton.setTooltip("What your MIDI keyboard does: play along, play the notes yourself (THRU), or move the whole sequence with the key you press (MOVE).");
    addAndMakeVisible(keysButton);
    // v0.15.0: back to the first steps when the DAW stops, or stay in place. Also in the cog's menu.
    stopButton.onClick = [this] { switchStop(); };
    addAndMakeVisible(stopButton);
    // v0.9.4 OUTPUT + EXPRESS (moved out of Settings onto the main page).
    for (int m = 0; m < PnordeTuningOutput::modeCount; ++m)
        outputSelect.addItem(juce::String("OUT: ") + PnordeTuningOutput::modeName(m), m + 1);
    outputSelect.addSeparator();
    outputSelect.addItem("DETAILS ...", 50);
    outputSelect.setTooltip("OUTPUT: how notes reach your synth. STANDARD works everywhere. With POLY AT or MPE every note of a chord can move by itself. "
        "MPE and KEYMAP can play chords with notes between the piano keys. DETAILS shows all four as pictures.");
    outputSelect.onChange = [this]
    {
        if (outputSelect.getSelectedId() == 50) { syncOutputControls(); showOutputPanel(false); return; }
        const int mode = outputSelect.getSelectedId() - 1;
        if (mode >= 0 && mode != processor.getOutputMode()) processor.setOutputMode(mode);
        syncOutputControls();
    };
    addAndMakeVisible(outputSelect);
    expressButton.setTooltip("EXPRESS: chords that move. A held chord can grow, breathe, pump or shimmer instead of standing still. "
        "This button appears when there is a CHORD lane (or with KEYS: THRU).");
    expressButton.onClick = [this] { showExpressPanel(); };
    addAndMakeVisible(expressButton);
    refreshMidiOutputMenu();
    // The theme of this song: themeSelect in the footer (v0.24.0).
    applyTheme();
    applyTooltips();
    syncCCVisibility();
    for (int row = 0; row < lanes; ++row)
    {
        auto& editor = laneNameEditors[static_cast<size_t>(row)];
        editor.onDirectionMenu = [this, row] { showLaneDirectionMenu(row); };
        editor.onDirectionDial = [this, row] { showLaneDirectionPanel(row); };
        savedLaneNames[static_cast<size_t>(row)] = processor.getLaneName(row);
        editor.setText(savedLaneNames[static_cast<size_t>(row)], false);
        editor.setInputRestrictions(24);
        editor.setFont(laneLabelFont(getHeight() * 0.016f));
        editor.setSelectAllWhenFocused(true);
        editor.setJustification(juce::Justification::centred);
        editor.setColour(juce::TextEditor::backgroundColourId,
                         juce::Colours::transparentBlack);
        editor.setEditingTextColour(themes[themeIndex].ink);
        editor.setColour(juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
        editor.setColour(juce::TextEditor::focusedOutlineColourId, themes[themeIndex].teal);
        editor.onReturnKey = [this, row]
        { if (renamingRow == row) endRename(true); };
        editor.onEscapeKey = [this, row] { if (renamingRow == row) endRename(false); };
        editor.onFocusLost = [this, row] { if (renamingRow == row) endRename(true); };      // v0.23.0: a click elsewhere keeps it, too
        scrollContent.addChildComponent(editor);
    }
    syncLaneNames();
    updateButtons();
    animationTimerHz = processor.getExperimentalLightsEnabled() ? 30 : 24;
    startTimerHz(animationTimerHz); // Fast effects opt-in; MIDI timing unaffected.
    themeLookAndFeel.motion = &motion;                                               // v0.24.0
    screen = std::make_unique<juce::VBlankAttachment>(this, [this](double) { beatOfScreen(); });
    useLayers(layersHelp(PnordeMotion::clock()));                                    // v1.0.0: where they always help, already with the first picture
    tellNews();                     // v0.13.1: a song that could not be read says so at once
    tellAboutBridge();              // v1.0.0
    songsSeen = processor.songsLoaded();
    noteSong();                     // v0.19.0: from here on a change is a change
}

// The + between two lanes: which kind of lane to add.
void PolyrhythmMIDIEditor::showAddLaneMenu(int afterLaneRow)
{
        juce::PopupMenu menu;
        const char* types[] { "CC MACRO  -  any knob of your synth", "MOD WHEEL", "EXPRESSION PEDAL",
                              "VIBRATO", "PAN  -  left / right", "SUSTAIN PEDAL", "MIDI CHANNEL  -  send steps to other tracks",
                              "RATCHET  -  rolls: several hits in one step", "MUTATE  -  other lanes change by themselves, and come back" };
        const auto add = [&](int kind)
        {
            const bool permitted = processor.roomForLane(kind), used = kind > 0 && processor.hasActiveLaneType(kind);      // v0.25.0: all rows can be in use
            menu.addItem(kind + 1, juce::String(types[kind]) + (permitted ? "" : used ? "  (already added)" : kind == 0 && processor.activeCCMacroCount() >= 8 ? "  (all 8 in use)" : "  (no room for another lane)"), permitted);
        };
        menu.addSectionHeader("NOTES");
        menu.addItem(101, juce::String("CHORD + STRUM  -  chords and strumming") + (processor.getChordLaneShown() ? "  (already added)" : ""),
                     !processor.getChordLaneShown());
        add(7);
        add(8);
        menu.addSectionHeader("SOUND");
        for (int kind : { 0, 1, 2, 3, 4, 5 }) add(kind);
        menu.addSectionHeader("SWITCHING");
        add(6);
        menu.addItem(100, juce::String("PROGRAM  -  changes Quick Program by itself") + (processor.getProgramLaneEnabled() ? "  (already added)" : ""),
                     !processor.getProgramLaneEnabled());
        static_assert(PnordeLane::typeCount == 9, "add new lane types to a group above");
        auto safe = juce::Component::SafePointer<PolyrhythmMIDIEditor>(this);
        openMenu(menu, juce::PopupMenu::Options().withTargetComponent(this).withTargetScreenArea(
                afterLaneRow < 0 ? addCCButton.getScreenBounds()
                : localAreaToGlobal(insertLaneButton(afterLaneRow).toNearestInt())),
            [safe, afterLaneRow](int id)
            {
                if (safe == nullptr) return;
                if (id == 100 || id == 101)
                {
                    const int row = PolyrhythmMIDIEditor::lanes + (id - 100);
                    safe->beginEdit();
                    if (id == 100) safe->processor.setProgramLaneEnabled(true);
                    else safe->processor.setChordLaneShown(true);
                    safe->processor.setLaneMuted(row, false);                        // v0.25.0
                    if (afterLaneRow >= 0)
                        safe->processor.moveVisualLaneAfter(row, afterLaneRow);
                    safe->finishEdit();
                    if (afterLaneRow < 0) safe->targetScrollY = safe->maxScroll();
                    safe->syncCCVisibility();
                    safe->resized(); safe->repaint();
                    return;
                }
                if (id < 1 || id > PnordeLane::typeCount) return;
                safe->beginEdit();
                const int row = safe->processor.addOptionalLane(id - 1);
                if (row >= 0) { safe->startRatchetLane(row); safe->startMacroLane(row); }
                if (row >= 0 && afterLaneRow >= 0)
                    safe->processor.moveVisualLaneAfter(row, afterLaneRow);
                safe->finishEdit();
                if (row < 0) return;
                const int slot = row - 7;
                if (id == 1) safe->processor.setCustomCCLabel(slot, {});
                safe->laneTypeSelect[slot].setSelectedId(id, juce::dontSendNotification);
                safe->committedCCLabels[slot] = safe->processor.getCustomCCLabel(slot);
                safe->ccLabelEditors[slot].setText(safe->committedCCLabels[slot], false);
                safe->syncCCVisibility();
                if (afterLaneRow < 0) safe->targetScrollY = safe->maxScroll();
                safe->resized(); safe->repaint();
            });
}

// ---- WHERE EVERYTHING SITS --------------------------------------------------
// Painting, mouse and tooltips all ask these functions, so they always agree.
// Positions are fractions of the window height, so the window can have any size.
// Is this lane shown at all?
bool PolyrhythmMIDIEditor::rowVisible(int row) const noexcept
{
    if (row == lanes) return processor.getProgramLaneEnabled();
    if (row == lanes + 1) return processor.getChordLaneShown();
    if (row < 0 || row >= lanes) return false;
    return row < 7 || processor.isOptionalLaneEnabled(row);
}
// Its place, counting only shown lanes.
int PolyrhythmMIDIEditor::visibleIndex(int row) const noexcept
{
    int index=0;
    for (int i=0; i<PolyrhythmMIDIProcessor::visualLaneCount; ++i)
    {
        const int id=processor.getVisualLaneAt(i);
        if (id==row) return index;
        if (rowVisible(id)) ++index;
    }
    return index;
}
// How many lanes are shown.
int PolyrhythmMIDIEditor::visibleRowCount() const noexcept
{
    int count=0;
    for(int row=0;row<PolyrhythmMIDIProcessor::visualLaneCount;++row)
        if(rowVisible(row)) ++count;
    return count;
}
// The upper edge of a lane, scrolling included.
float PolyrhythmMIDIEditor::visualLaneTop(int row) const noexcept
{
    const int index = visibleIndex(row);
    // STRUM and BASS are strips between the lanes: everything below them moves down.
    float extra = 0.0f;
    if (const float strum = strumExtra(); strum > 0.0f && index > visibleIndex(stripLane(0))) extra += strum;
    if (const float low = bassExtra(); low > 0.0f && index > visibleIndex(stripLane(1))) extra += low;
    return getHeight() * (0.155f + index * 0.110f) + extra - scrollY;
}
// The + button below a lane.
juce::Rectangle<float> PolyrhythmMIDIEditor::insertLaneButton(int preceding) const noexcept
{
    const float h=static_cast<float>(getHeight());
    const float centreX=workLeft()+115.5f; // CENTRE of 137px lane-label length box
    const float centreY=juce::jmin(visualLaneTop(preceding)+h*0.095f
                                    +underRow(preceding),
                                    h*0.918f-12.0f);
    return {centreX-11.0f, centreY-11.0f,22.0f,22.0f};
}
// Is the mouse on one of those? Returns the lane above it, or -1.
int PolyrhythmMIDIEditor::insertionLaneAt(juce::Point<float> point) const noexcept
{
    if(point.y < getHeight()*0.110f || point.y >= getHeight()*0.918f) return -1;
    for(int pos=0;pos<PolyrhythmMIDIProcessor::visualLaneCount;++pos)
    {
        const int row=processor.getVisualLaneAt(pos);
        if(!rowVisible(row)) continue;
        int nextVisiblePosition=pos+1;
        while(nextVisiblePosition<PolyrhythmMIDIProcessor::visualLaneCount &&
              !rowVisible(processor.getVisualLaneAt(nextVisiblePosition))) ++nextVisiblePosition;
        // The final lane also has an insert gap between its body and footer.
        // This is deliberately allowed even when there is no later lane.
        const auto b=insertLaneButton(row);
        // Wide enough for users to discover the button without crossing grid.
        if(point.x>=b.getX()-12.0f && point.x<b.getRight()+12.0f &&
           point.y>=b.getY()-5.0f && point.y<b.getBottom()+5.0f) return row;
    }
    return -1;
}
// The name to show: the user's own, or the normal one.
juce::String PolyrhythmMIDIEditor::laneDisplayName(int row) const
{
    if (row < 0 || row >= lanes) return {};
    const auto custom = processor.getLaneName(row);
    if (custom.isNotEmpty()) return custom;
    if (row < 7) return names[row];
    if (isLaneType(row, PnordeLane::Type::ccMacro))
    {
        const auto label = processor.getCustomCCLabel(row - 7).trim();
        if (label.isNotEmpty()) return label;
        int ordinal = 0;
        for (int i = 0; i < PolyrhythmMIDIProcessor::visualLaneCount; ++i)
        {
            const int r = processor.getVisualLaneAt(i);
            if (r >= 7 && r < lanes && rowVisible(r)
                && isLaneType(r, PnordeLane::Type::ccMacro)) ++ordinal;
            if (r == row) break;
        }
        return "MACRO " + juce::String(juce::jmax(1, ordinal));
    }
    if (isRatchet(row)) return "RATCHET";
    return PnordeLane::label(static_cast<PnordeLane::Type>(processor.getOptionalLaneType(row)));
}

// v0.23.0 RENAME: a box over the name of a MACRO lane. It is only there while you type.
void PolyrhythmMIDIEditor::startRename(int row)
{
    if (!rowVisible(row) || !isLaneType(row, PnordeLane::Type::ccMacro)) return;
    if (renamingRow >= 0) endRename(true);
    renamingRow = row;
    const auto& t = themes[themeIndex];
    auto& box = laneNameEditors[static_cast<size_t>(row)];
    box.setColour(juce::TextEditor::backgroundColourId, t.paper.contrasting(0.06f));
    box.setColour(juce::TextEditor::outlineColourId, t.teal);
    box.setColour(juce::TextEditor::highlightColourId, t.teal.withAlpha(0.35f));
    box.setColour(juce::TextEditor::highlightedTextColourId, t.ink);
    box.setEditingTextColour(t.ink);
    box.setText(laneDisplayName(row), false);
    box.setVisible(true);
    box.toFront(false);
    box.grabKeyboardFocus();
    box.selectAll();
    repaint();
}
void PolyrhythmMIDIEditor::endRename(bool keep)
{
    const int row = std::exchange(renamingRow, -1);        // first: hiding the box takes the keyboard away from it and calls this again
    if (row < 0) return;
    auto& box = laneNameEditors[static_cast<size_t>(row)];
    const auto text = box.getText().trim().substring(0, 24);
    if (keep && text != laneDisplayName(row))
    {
        beginEdit(); processor.setLaneName(row, text); finishEdit();
        savedLaneNames[static_cast<size_t>(row)] = processor.getLaneName(row);
    }
    box.setVisible(false);
    syncLaneNames();
    repaint();
}

// ---- v0.22.0 THE RATCHET LANE (PnordeRatchet.h) ------------------------------
// How a cell is split at today's speed and tempo: exactly what the player does.
PnordeRatchet::Split PolyrhythmMIDIEditor::ratchetSplit(int row, int step) const noexcept
{
    return PnordeRatchet::split(processor.getRatchet(), processor.getRatchetCell(step), processor.getLaneValue(row, step), processor.getLaneTiming(row), step,
                                processor.ratchetClock(row).step, PnordeRatchet::shortestMs * processor.getHostBpm() / 60000.0);
}
// "3 hits, each 1/8 triplet".
juce::String PolyrhythmMIDIEditor::ratchetWords(int row, int step) const
{
    const auto parts = ratchetSplit(row, step);
    if (parts.count < 2) return "no roll";
    const int hits = parts.count - parts.lead;             // v0.23.0: a note may stand before the roll
    auto words = juce::String(hits) + " hits";
    const auto own = processor.getRatchetCell(step);
    const auto first = static_cast<size_t>(parts.lead);
    const double gap = parts.at[first + 1] - parts.at[first];
    const bool dots = (own.hits > 0 ? own.hits - 1 : processor.getRatchet().hits) == PnordeRatchet::dotted;
    if (hits >= 2 && std::abs((parts.at[first + 2] - parts.at[first + 1]) - gap) > 1.0e-6 && !dots) return words;      // faster or slower: no single note value
    const juce::String name(PnordeRatchet::noteName(gap * processor.ratchetClock(row).step));
    if (name.isEmpty()) return words;
    return words + ", each " + (name.endsWithChar('T') ? name.dropLastCharacters(1) + " triplet" : name.endsWithChar('.') ? name.dropLastCharacters(1) + " dotted" : name);
}
// Every hit is a bar where it plays, as high as it is loud.
// v0.24.1: they are drawn twice, like the bars of the other lanes: in the lane, and once more as light above the dimmer
// (`light`). The hit that sounds right now flashes, the ones before it fade out.
void PolyrhythmMIDIEditor::paintRatchetHits(juce::Graphics& g, juce::Rectangle<float> cellArea, const PnordeRatchet::Split& parts, const PnordeRatchet::Own& own, juce::Colour colour, const HitLight* light) const
{
    if (parts.count < 2) return;
    const auto inner = cellArea.reduced(3.0f, 2.0f);
    const auto space = inner.withTop(inner.getY() + inner.getHeight() * 0.44f);          // the number stands above
    const auto shade = light != nullptr ? PnordeLights::fillLight(colour, light->darkness, light->motion, light->pulse) : colour.withAlpha(0.92f);
    g.setColour(shade.withMultipliedAlpha(0.30f)); g.fillRect(space);                    // the glow between the hits
    g.setColour(shade);
    for (int i = 0; i < parts.count; ++i)
    {
        const auto k = static_cast<size_t>(i);
        const float x = space.getX() + space.getWidth() * static_cast<float>(parts.at[k]), gap = space.getWidth() * static_cast<float>(parts.at[k + 1] - parts.at[k]);
        const float high = space.getHeight() * juce::jlimit(0.15f, 1.0f, parts.level[k]);
        const juce::Rectangle<float> bar(x, space.getBottom() - high, juce::jmax(0.7f, gap - juce::jmin(gap * 0.4f, juce::jmax(1.0f, gap * 0.22f))), high);
        if (PnordeRatchet::silent(own, i, parts.count)) { g.setColour(shade.withMultipliedAlpha(0.5f)); g.drawRect(bar, 0.8f); g.setColour(shade); continue; }      // v0.23.0
        const float since = light != nullptr && light->phase >= 0.0f ? light->phase - static_cast<float>(parts.at[k]) : -1.0f;
        const float flash = since >= 0.0f ? std::exp(-9.0f * since) : 0.0f;
        if (flash < 0.04f) { g.fillRect(bar); continue; }
        g.setColour(colour.withAlpha(0.34f * flash)); g.fillRect(bar.expanded(2.0f));
        g.setColour(shade.interpolatedWith(juce::Colours::white, 0.85f * flash).withAlpha(juce::jmax(shade.getFloatAlpha(), flash))); g.fillRect(bar);
        g.setColour(shade);
    }
}
// A new MACRO lane goes to the synth, or at once to PNORDE MIDI CABLE: PREFERENCES.
void PolyrhythmMIDIEditor::startMacroLane(int row)
{   // the cable must be on, or the new lane would be silent
    if (isLaneType(row, PnordeLane::Type::ccMacro) && PnordeCable::isOn() && presetPreferences != nullptr && PnordeLimits::preferredMacroWay.keep(presetPreferences->getIntValue("defaultMacroWay", 1)) == 2)
        processor.setOnCable(row - 7, true);
}
// A new RATCHET lane is empty and as fast as SEQ: one cell for each of its steps.
void PolyrhythmMIDIEditor::startRatchetLane(int row)
{
    if (!isRatchet(row)) return;
    processor.clearLane(row);
    processor.setLaneLength(row, processor.getLaneLength(0)); processor.setLaneDivision(row, processor.getLaneDivision(0)); processor.setLaneTiming(row, processor.getLaneTiming(0));
    processor.setLaneBegin(row, processor.getLaneBegin(0));
    processor.setLaneStartStep(row, processor.getLaneStartStep(0)); processor.setLaneDirection(row, processor.getLaneDirection(0)); processor.setLaneRotation(row, 0);
    processor.setLaneSwing(row, PnordeSwing::straight);                                  // straight = it goes along with SEQ's swing
    syncFromProcessor(true);
}
// HITS, LOUDNESS, SPEED: one step back with UNDO.
void PolyrhythmMIDIEditor::setRatchet(const PnordeRatchet::Setting& s)
{
    beginEdit(); processor.setRatchet(s); finishEdit();
    syncFromProcessor(true); syncLaneNames(); syncCCVisibility(); repaint();
}

// How many steps are shown at once (4 to 32).
void PolyrhythmMIDIEditor::setVisibleSteps(int count)
{
    const int columns = PnordeUIViewport::clampedColumns(count);
    if (columns == visibleSteps) return;
    const int oldColumns = visibleSteps;
    visibleSteps = columns;
    processor.setVisibleColumns(visibleSteps);
    for (auto& ln : lane)
    {
        // Page numbers are view coordinates. Map the old FIRST visible
        // musical step onto the new page rather than jumping to step one.
        ln.page = PnordeUIViewport::pageForFirstStep(
            ln.page * oldColumns, ln.length, visibleSteps);
        ln.displayX = -1.0f;
    }
    programLanePage = PnordeUIViewport::pageForFirstStep(
        programLanePage * oldColumns, processor.getProgramLaneLength(), visibleSteps);
    chordPage = PnordeUIViewport::pageForFirstStep(
        chordPage * oldColumns, processor.getChordLaneLength(), visibleSteps);
    columnsDisplay.setButtonText(juce::String(visibleSteps));
    columnsPrevious.setEnabled(visibleSteps > PnordeUIViewport::minimumColumns);
    columnsNext.setEnabled(visibleSteps < PnordeUIViewport::maximumColumns);
    // This is not a sequencer edit: don't add Undo, change saved MIDI
    // patterns, reset transport, or modify Quick Programs.
    updateButtons();
    resized();
    repaint();
}
// From one cell to the next.
float PolyrhythmMIDIEditor::stepStride() const noexcept
{
    // 454 px is reserved for the always-present left labels/page controls
    // plus the clock/timing controls on the right (PnordeLayout::laneChrome).
    // v0.7.8: the lane panel also keeps the shared outer margin from both
    // window edges; at small widths cells become compact instead.
    return PnordeLayout::stepStride(getWidth(), visibleSteps);
}
// The width used by the lanes.
float PolyrhythmMIDIEditor::workWidth() const noexcept
{
    return PnordeLayout::workWidth(getWidth(), visibleSteps);
}
// Their left edge.
float PolyrhythmMIDIEditor::workLeft() const noexcept
{
    return PnordeLayout::workLeft(getWidth(), visibleSteps);
}
// From left to right: labels, cells, clock, timing, pages.
float PolyrhythmMIDIEditor::gridStartX() const noexcept { return workLeft() + 250.0f; }
float PolyrhythmMIDIEditor::clockStartX() const noexcept { return gridStartX() + visibleSteps * stepStride() + 8.0f; }
float PolyrhythmMIDIEditor::timingStartX() const noexcept { return clockStartX() + 76.0f; }
float PolyrhythmMIDIEditor::pageStartX() const noexcept { return timingStartX() + 66.0f; }
// A control of the header (0..3 dials, 4..7 the small ones).
juce::Rectangle<int> PolyrhythmMIDIEditor::headerBounds(int control) const noexcept
{
    // Controls 0-3: global dials; 4-7: utility (bend, manual, BPM, add lane).
    // v0.7.8: all positions come from PnordeLayout::header (tested for
    // overlaps at every supported size).
    const auto H = PnordeLayout::header(getWidth(), getHeight());
    const auto& r = control < 4 ? H.globals[juce::jlimit(0, 3, control)]
                                : H.utility[juce::jlimit(0, 3, control - 4)];
    return {r.x, r.y, r.w, r.h};
}
// What a lane sends, in words.
juce::String PolyrhythmMIDIEditor::midiDescription(int row) const
{
    if (row == 0) return "Note gate on/off (no MIDI CC).";
    if (row == 1) return "Pitch notes; microtonal pitch bend when required.";
    if (row == 2) return "Note velocity (not a MIDI CC).";
    if (row == 3) return "Note gate length (not a MIDI CC).";
    if (row == 4) return "Note octave / pitch (not a MIDI CC).";
    if (row == 5) return "Slide / pitch bend.";
    if (row == 6) return "Channel aftertouch / pressure (not CC).";
    const auto kind = static_cast<PnordeLane::Type>(processor.getOptionalLaneType(row));
    if (kind == PnordeLane::Type::ccMacro)
        return "MIDI CC" + juce::String(processor.getCustomCCNumber(row - 7));
    if (kind == PnordeLane::Type::vibrato) return "Vibrato rate CC76, depth CC77";
    if (kind == PnordeLane::Type::midiChannel) return "MIDI channel select (not CC)";
    if (kind == PnordeLane::Type::mutate) return "Lets other lanes change by themselves, and brings them back. What you wrote is never overwritten";      // v0.25.0
    if (kind == PnordeLane::Type::noteRepeat) return isRatchet(row) ? "Rolls: each step is split into several hits (not CC)" : "Note repeat: even hits per SEQ step (not CC)";
    const int cc = PnordeLane::cc(kind);
    return cc >= 0 ? "MIDI CC" + juce::String(cc) : "No dedicated MIDI CC";
}

// The tooltip of a lane name.
juce::String PolyrhythmMIDIEditor::laneHoverDescription(int row) const
{
    const int start = processor.getLaneStartStep(row) + 1;
    return laneDisplayName(row) + ". " + midiDescription(row)
        + (isLaneType(row, PnordeLane::Type::ccMacro) ? ". Double-click to rename it" : "")
        + ". Ctrl/Cmd-click a step NUMBER to set the start marker (inside the lane length). Current start step: "
        + juce::String(start) + ".";
}

// Take over lane names after loading, undo or a program change.
void PolyrhythmMIDIEditor::syncLaneNames()
{
    for (int row = 0; row < lanes; ++row)
    {
        auto& e = laneNameEditors[static_cast<size_t>(row)];
        const auto stored = processor.getLaneName(row);
        savedLaneNames[static_cast<size_t>(row)] = stored;
        if (renamingRow != row) e.setText(stored, false);
        const auto& pal = themes[themeIndex];
        const auto colours = pnordeNormalLaneColours(pal);
        // No local dark-mode flag is needed here; lane name colours
        // are handled in the painting pass.
        // The final text pass paints the placeholder too: keep JUCE's own
        // placeholder invisible to prevent doubled names.
        e.setTextToShowWhenEmpty(laneDisplayName(row), juce::Colours::transparentBlack);
        e.setTooltip(processor.getTooltipsEnabled()
            ? juce::String("Type a name. Enter keeps it, Escape does not. Empty = the usual name.")
            : juce::String());
    }
}
// The upper edge of the PROGRAM lane.
float PolyrhythmMIDIEditor::programLaneTop() const noexcept
{
    return visualLaneTop(lanes);
}
// One cell of it.
juce::Rectangle<float> PolyrhythmMIDIEditor::programLaneCell(int localStep) const noexcept
{
    const float stride = stepStride();
    return {gridStartX() + localStep * stride + slides[lanes].x,
        programLaneTop() + getHeight() * 0.048f,
        juce::jmin(52.0f, stride - juce::jmax(1.0f, stride * 0.12f)), getHeight() * 0.040f};
}
// The upper edge of the CHORD lane.
float PolyrhythmMIDIEditor::chordLaneTop() const noexcept
{
    return visualLaneTop(lanes+1);
}
// One cell of it.
juce::Rectangle<float> PolyrhythmMIDIEditor::chordCell(int localStep) const noexcept
{
    const float stride = stepStride();
    return {gridStartX() + localStep * stride + slides[lanes + 1].x,
        chordLaneTop() + getHeight() * 0.048f,
        juce::jmin(52.0f, stride - juce::jmax(1.0f, stride * 0.12f)),
        getHeight() * 0.040f};
}
// The upper edge of the cells of a normal lane.
float PolyrhythmMIDIEditor::rowTop(int row) const
{
    return visualLaneTop(row);
}
// One cell of a normal lane. `step` counts from the left edge of the page.
juce::Rectangle<float> PolyrhythmMIDIEditor::cell(int row, int step) const
{
    const float stride = stepStride();
    const float width = juce::jmin(52.0f, stride - juce::jmax(1.0f, stride * 0.12f));
    return {gridStartX() + step * stride + slides[static_cast<size_t>(row)].x, rowTop(row) + getHeight() * 0.048f,
            width, getHeight() * 0.040f};
}
// The box with the length ("16").
juce::Rectangle<float> PolyrhythmMIDIEditor::lengthBox(int row) const
{
    return {workLeft() + 47.0f, rowTop(row) + getHeight() * 0.049f,
            137.0f, getHeight() * 0.034f};
}

// The dots on the left: drag them to move the lane.
juce::Rectangle<float> PolyrhythmMIDIEditor::reorderHandle(int row) const
{
    // The visible rail is 4 px wide at x = 0.055 * width.
    // This much larger hit target ends before the Macro text editor at 0.068.
    // Delete buttons end at 0.046, so neither interaction overlaps.
    // v0.25.2: STRUM and BASS have one, too. GATE ON has none: it stays at the top.
    if (row == strumStrip) return strumStripVisible() ? juce::Rectangle<float>(workLeft() + 14.0f, strumTop(), 25.0f, getHeight() * 0.054f) : juce::Rectangle<float>();
    if (row == bassStrip) return bassStripVisible() ? juce::Rectangle<float>(workLeft() + 14.0f, bassTop(), 25.0f, getHeight() * 0.044f) : juce::Rectangle<float>();
    if (!rowVisible(row)) return {};
    return {workLeft() + 14.0f, visualLaneTop(row) - getHeight() * 0.011f,
            27.0f, getHeight() * 0.097f};
}
// Where the end-of-lane handle would be for this length.
float PolyrhythmMIDIEditor::markerXFor(int row, int length) const
{
    const int local = juce::jlimit(1, visibleSteps,
        length - lane[static_cast<size_t>(row)].page * visibleSteps);
    return cell(row, local - 1).getRight() + 4.0f;
}
// Where it is now.
float PolyrhythmMIDIEditor::markerX(int row) const
{
    return markerXFor(row, lane[static_cast<size_t>(row)].length);
}
// The area that can be grabbed with the mouse.
juce::Rectangle<float> PolyrhythmMIDIEditor::markerBox(int row) const
{
    return {markerX(row) - 16.0f, rowTop(row) + getHeight() * 0.015f,
            32.0f, getHeight() * 0.050f};
}
// What the list of MIDI OUT says about the cable. When this changes, the list is made again.
juce::String PolyrhythmMIDIEditor::cableKey() const
{
    return !PnordeCable::isOn() ? "off " + processor.getMidiOutputIdentifier()
                                : "on " + juce::String(processor.getCableChannel()) + (processor.isCableChannelPicked() ? "! " : " ") + (processor.getTooltipsEnabled() ? "? " : " ") + processor.getMidiOutputIdentifier();
}
// Look for MIDI ports again (R in the footer).
void PolyrhythmMIDIEditor::refreshMidiOutputMenu()
{
    const auto previous = processor.getMidiOutputIdentifier();
    midiOutputSelect.clear(juce::dontSendNotification);
    midiOutputIds.clear();
    midiOutputSelect.addItem(processor.runsAlone() ? "NO PORT" : "HOST / DAW", 1);
    midiOutputIds.add(juce::String());
    int selected = 1;
    cableInMidiOut = cableKey();
    if (PnordeCable::isOn())
    {
        midiOutputIds.add(PnordeCable::portName());
        midiOutputSelect.addItem(PnordeCable::portName(), 2);
        if (previous == PnordeCable::portName()) selected = 2;
    }
    for (const auto& device : processor.getAvailableMidiOutputs())
    {
        if (device.name == PnordeCable::portName()) continue;      // that is the same one, seen from outside
        midiOutputIds.add(device.identifier);
        const int id = midiOutputIds.size();
        midiOutputSelect.addItem(device.name, id);
        if (device.identifier == previous) selected = id;
    }
    if (PnordeCable::isOn())
    {   // the channel has its own button beside this list
        midiOutputSelect.addSeparator();
        midiOutputSelect.addItem("What goes through the cable...", 999);
    }
    midiOutputSelect.setSelectedId(selected, juce::dontSendNotification);
    const int mine = processor.getCableChannel();
    cableChannelButton.setButtonText("CH " + (mine > 0 ? juce::String(mine) : juce::String("-")));
    cableChannelButton.setTooltip(!processor.getTooltipsEnabled() ? juce::String()
        : mine > 0 ? "The channel of this PNORDE on PNORDE MIDI CABLE. Choose the same one in your DAW. Click to change it."
                   : "PNORDE MIDI CABLE: nothing of this PNORDE goes through it yet. Then it takes the next free channel, or the one you choose here.");
}
// The channels of the cable, for a menu.
juce::PopupMenu PolyrhythmMIDIEditor::cableChannelMenu(int first)
{
    juce::PopupMenu channels;
    const bool picked = processor.isCableChannelPicked();
    channels.addItem(first, "The next free one", true, !picked);
    channels.addSeparator();
    for (int c = 1; c <= PnordeCable::channels; ++c)
        channels.addItem(first + c, "Channel " + juce::String(c) + (processor.othersOnCableChannel(c) > 0 ? "   (another PNORDE is here)" : ""), true, picked && c == processor.getCableChannel());
    return channels;
}
// The cable was switched on or off: the footer makes room for its channel, or takes it away.
void PolyrhythmMIDIEditor::placeCableChannel()
{
    cablePlaced = PnordeCable::isOn();
    cableChannelButton.setVisible(cablePlaced);
    resized(); repaint();
}

// v0.7.9 credit lockup. Type sizes follow a golden-ratio modular scale:
// label = wordmark / phi^2 (0.382), never below 9 px. The wordmark fills the
// lockup height (two footer rows) unless the width runs out first; the label
// sits one label-height above it. Both lines share one right edge.
static PnordeCreditLockup pnordeCreditLockup(juce::Rectangle<float> area)
{
    PnordeCreditLockup out;
    const auto word = juce::String::fromUTF8("LДNTERNS");
    float wordSize = area.getHeight() * 0.56f;
    auto wordFont = font(wordSize, true);
    float width = juce::GlyphArrangement::getStringWidth(wordFont, word);
    if (width > area.getWidth() && width > 0.0f)
    {
        wordSize *= area.getWidth() / width;
        wordFont = font(wordSize, true);
        width = juce::GlyphArrangement::getStringWidth(wordFont, word);
    }
    const float labelSize = juce::jmax(9.0f, wordSize * 0.382f);
    const float labelH = labelSize * 1.15f, gap = labelSize * 0.20f, wordH = wordSize * 1.05f;
    const float top = area.getCentreY() - (labelH + gap + wordH) * 0.5f;
    out.labelFont = font(labelSize, true);
    out.wordFont = wordFont;
    out.wordWidth = width;
    out.label = { area.getX(), top, area.getWidth(), labelH };
    out.word = { area.getX(), top + labelH + gap, area.getWidth(), wordH };
    return out;
}

// The credit line.
juce::Rectangle<float> PolyrhythmMIDIEditor::footerCreditBounds() const noexcept
{
    const auto rect = PnordeFooterGeometry::compute(getWidth(), getHeight()).credit;
    return {float(rect.x),float(rect.y),float(rect.w),float(rect.h)};
}

// WHAT HAPPENS HERE: UI LAYOUT: JUCE calls this whenever the editor changes size; arrange child controls here, not in the MIDI callback.
void PolyrhythmMIDIEditor::resized()
{
    // The user controls visibleSteps; resizing must not silently change it.
    vibes.resize(getWidth(), getHeight());
    processor.setEditorSize(getWidth(), getHeight());
    const int w = getWidth(), h = getHeight();
    const int clipTop = juce::roundToInt(h * 0.110f);
    const int clipBottom = juce::roundToInt(h * 0.918f);
    scrollViewport.setBounds(0, clipTop, w, clipBottom - clipTop);
    const int scrollOffset = juce::roundToInt(scrollY);
    // scrollContent is taller than the visible viewport. Parent clips every child.
    scrollContent.setBounds(0, -scrollOffset, w,
                            juce::roundToInt(h * 2.80f));
    // Header controls are grouped independently of the stretchable window.
    octaveDial.setBounds(headerBounds(0));
    keyDial.setBounds(headerBounds(1));
    scaleDial.setBounds(headerBounds(2));
    globalClockDial.setBounds(headerBounds(3));
    bendRangeSelect.setBounds(headerBounds(4));
    manualTempoToggle.setBounds(headerBounds(5));
    manualTempoInput.setBounds(headerBounds(6));
    addCCButton.setBounds(headerBounds(7));
    {
        const auto H = PnordeLayout::header(w, h);
        auto put = [](juce::Component& c, const PnordeLayout::Rect& r)
        { c.setBounds(r.x, r.y, r.w, r.h); };
        put(globalReverseButton, H.rev);
        put(undoButton, H.undo);
        put(redoButton, H.redo);
        for (int i = 0; i < 4; ++i)
            put(quickPrograms[static_cast<size_t>(i)], H.programs[i]);
        put(sequenceDrag, H.drag);   // v0.9.9
    }
    if (popupOverlay != nullptr)
    {
        popupOverlay->setBounds(getLocalBounds());
        popupOverlay->toFront(false);
    }
    const auto footer = PnordeFooterGeometry::compute(w, h, hppdPlaced, cablePlaced);
    auto place=[](juce::Component& c, const PnordeFooterGeometry::Rect& r)
    { c.setBounds(r.x,r.y,r.w,r.h); };
    place(midiOutputSelect,footer.midi);
    place(cableChannelButton,footer.channel);
    place(refreshMidiOutputs,footer.refresh);
    {
        placeFooter(footer);                                 // v0.25.1: PnordeFooter.inl
    }
    place(settingsButton,footer.settings);
    place(stepsToolbar,footer.zoom);
    darknessSlider.setBounds(0, 0, 0, 0); // Legacy slider stays hidden.
    place(darknessMeter, footer.dim);
    place(themeSelect, footer.theme);
    if (hppdPlaced) place(hppdButton, footer.hppd);
    for (int row = 0; row < lanes; ++row)
    {
        // Native controls are positioned in the unscrolled content coordinate system.
        const float rowY = rowTop(row) + scrollY - clipTop;
        timings[static_cast<size_t>(row)].setBounds(0,0,0,0);
        divisions[static_cast<size_t>(row)].setBounds(0,0,0,0);
        // Separate compact dials fit between the step grid (ends at 0.828)
        // and the page buttons (begin at 0.939); no overlap at 1120px.
        clockDials[row].setBounds(juce::roundToInt(clockStartX()),
            juce::roundToInt(rowY + h*0.015f),
            70, juce::roundToInt(h*0.050f));
        timingDials[row].setBounds(juce::roundToInt(timingStartX()),
            juce::roundToInt(rowY + h*0.020f),
            54, juce::roundToInt(h*0.040f));
        prev[static_cast<size_t>(row)].setBounds(
            juce::roundToInt(workLeft() + 210.0f),
            juce::roundToInt(rowY + getHeight() * 0.051f),
            30, juce::roundToInt(getHeight() * 0.034f));
        removePage[static_cast<size_t>(row)].setBounds(
            juce::roundToInt(workLeft() + 210.0f), juce::roundToInt(rowY + getHeight() * 0.010f),
            30, juce::roundToInt(getHeight() * 0.029f));
        addPage[static_cast<size_t>(row)].setBounds(
            juce::roundToInt(pageStartX()), juce::roundToInt(rowY + getHeight() * 0.010f),
            34, juce::roundToInt(getHeight() * 0.029f));
        next[static_cast<size_t>(row)].setBounds(
            juce::roundToInt(pageStartX()),
            juce::roundToInt(rowY + getHeight() * 0.051f),
            34, juce::roundToInt(getHeight() * 0.034f));
        if (row >= 7)
        {
            const int slot = row - 7;
            ccLabelEditors[slot].setFont(laneLabelFont(h * 0.0152f));
            ccLabelEditors[slot].setBounds(juce::roundToInt(workLeft() + 43.0f),
                juce::roundToInt(rowY + h * 0.003f), 141, juce::roundToInt(h * 0.029f));
            // Delete lives in the LEFT GUTTER, outside the lane panel.
            deleteCC[slot].setBounds(juce::roundToInt(workLeft() + 3.0f),
                juce::roundToInt(rowY + h * 0.002f), 29, juce::roundToInt(h * 0.031f));
            // Compact role selectors remain in the upper (non-step) band.
            // One left-aligned, tightly grouped selector unit. The grid's
            // numbered header starts at rowY + .025h; leave >=6 px gap.
            const int selectX = juce::roundToInt(gridStartX());
            const int selectY = juce::roundToInt(rowY - h * 0.008f);
            const int selectH = juce::jmax(16, juce::roundToInt(h * 0.019f));
            laneTypeSelect[slot].setBounds(selectX, selectY, 126, selectH);
            ccSelect[slot].setBounds(selectX + 132, selectY, 82, selectH);
            learnCC[slot].setBounds(selectX + 220, selectY, 74, selectH);
            cableCC[slot].setBounds(selectX + 300, selectY, 104, selectH);
            if (row == processor.getMutateRow()) placeMutateControls(selectX, selectY, selectH);
        }
        laneNameEditors[row].setFont(laneLabelFont(h * (row < 7 ? 0.018f : 0.015f)));
        laneNameEditors[row].setBounds(juce::roundToInt(workLeft() + 42.0f),
            juce::roundToInt(rowY + h * 0.003f), 142,
            juce::roundToInt(h * 0.033f));
    }
    const float programYInContent = programLaneTop() + scrollY - clipTop;
    programClockDial.setBounds(juce::roundToInt(clockStartX()),
        juce::roundToInt(programYInContent + h * 0.015f),
        70, juce::roundToInt(h * 0.050f));
    programTimingDial.setBounds(juce::roundToInt(timingStartX()),
        juce::roundToInt(programYInContent + h * 0.020f),
        54, juce::roundToInt(h * 0.040f));
    const float chordYInContent = chordLaneTop() + scrollY - clipTop;
    chordClockDial.setBounds(juce::roundToInt(clockStartX()),
        juce::roundToInt(chordYInContent + h * 0.015f),
        70, juce::roundToInt(h * 0.050f));
    chordTimingDial.setBounds(juce::roundToInt(timingStartX()),
        juce::roundToInt(chordYInContent + h * 0.020f),
        54, juce::roundToInt(h * 0.040f));
    placeChordFader();
    deleteChord.setBounds(juce::roundToInt(workLeft() + 3.0f), juce::roundToInt(chordYInContent + h * 0.002f), 29, juce::roundToInt(h * 0.031f));
    const float strumYInContent = strumTop() + scrollY - clipTop;
    strumClockDial.setBounds(juce::roundToInt(clockStartX()),
        juce::roundToInt(strumYInContent + h * 0.004f),
        70, juce::roundToInt(h * 0.046f));
    strumTimingDial.setBounds(juce::roundToInt(timingStartX()),
        juce::roundToInt(strumYInContent + h * 0.008f),
        54, juce::roundToInt(h * 0.038f));
    syncCCVisibility();
    if (guide != nullptr && guide->isVisible()) guide->setBounds(getLocalBounds());
    if (noticeOpen()) { notice->setBounds(getLocalBounds()); notice->toFront(false); }
}
// Texts and colours of the footer buttons.
void PolyrhythmMIDIEditor::updateButtons()
{
    for (int row = 0; row < lanes; ++row)
    {
        const auto& l = lane[static_cast<size_t>(row)];
        prev[static_cast<size_t>(row)].setEnabled(l.page > 0);
        next[static_cast<size_t>(row)].setEnabled(l.page < (l.length - 1) / visibleSteps);
        addPage[static_cast<size_t>(row)].setEnabled(l.length < 128);
        removePage[static_cast<size_t>(row)].setEnabled(l.length > 16);
    }
}
// Drag the end of a lane. `follow` turns the page along.
void PolyrhythmMIDIEditor::setLength(int row, int length, bool follow)
{
    auto& l = lane[static_cast<size_t>(row)];
    l.length = juce::jlimit(juce::jmin(128, processor.getLaneBegin(row) + 1), 128, length);      // v0.23.0: never in front of the BEGINNING marker
    processor.setLaneLength(row, l.length);
    if (follow) l.page = (l.length - 1) / visibleSteps;
    else l.page = juce::jmin(l.page, (l.length - 1) / visibleSteps);
    updateButtons(); repaint();
}
// WHAT HAPPENS HERE: UI PAINT: Called to render visuals. Heavy work here can slow the interface but is not the same measurement as plugin audio CPU.
// v0.11.0 PARTIAL REDRAWS. While playing, only the cells that light up are
// redrawn (not whole lanes). Two halves must agree: the timer asks for an area
// at least as big as the glow (glowReach), and the painters skip every cell
// that no requested area touches. clipRegionIntersects() checks the real list
// of areas; getClipBounds() is only the box around all of them.
static bool pnordeTouches(const juce::Graphics& g, juce::Rectangle<float> area)
{
    return g.clipRegionIntersects(area.getSmallestIntegerContainer());
}
// Where the lanes are, between header and footer. No light leaves it.
juce::Rectangle<int> PolyrhythmMIDIEditor::workArea() const
{ return { 0, juce::roundToInt(getHeight() * 0.110f), getWidth(), juce::roundToInt(getHeight() * 0.808f) }; }
// How far a lit cell's glow can reach from the cell's centre.
float PolyrhythmMIDIEditor::glowReach(float cellWidth, bool auxiliary) const
{
    const float strength = processor.getHypnosis() / 100.0f;
    if (!processor.getExperimentalLightsEnabled() && !auxiliary) return 0.0f;
    if (!glowOn() || strength <= 0.01f) return 0.0f;
    return auxiliary ? juce::jmax(cellWidth * 1.95f, 33.0f) + 2.0f
                     : juce::jmax(10.0f, cellWidth * (0.95f + 0.46f * juce::jmin(1.0f, strength))) + 2.0f;
}
// A step's whole column: number, start arrow, cell and its outline.
juce::Rectangle<float> PolyrhythmMIDIEditor::columnArea(juce::Rectangle<float> box, float laneTop) const
{
    const float h = static_cast<float>(getHeight());
    const float top = juce::jmin(box.getY() - 14.0f, laneTop + h * 0.012f);
    return { box.getX() - 15.0f, top, box.getWidth() + 30.0f, box.getBottom() + 14.0f - top };
}

// ---- PAINTING ---------------------------------------------------------------
// Only what changed is drawn again. repaintRail and repaintColumn ask for small areas;
// paint() draws the lanes, the controls draw themselves, paintOverChildren() draws on top.
// Draw the small strip at the left of a lane again.
void PolyrhythmMIDIEditor::repaintRail(float laneTop, int which)
{
    const float h = static_cast<float>(getHeight());
    const auto area = juce::Rectangle<float>(workLeft() + 17.0f, laneTop - h * 0.005f - 8.0f, 20.0f, h * 0.085f + 16.0f)
        .getIntersection({ 0.0f, h * 0.110f, static_cast<float>(getWidth()), h * 0.808f });
    if (!area.isEmpty()) repaintLayers(area.getSmallestIntegerContainer(), which);
}
// v0.24.0: draw this area again, but only in these layers (PnordeLayers::one(...)). Without layers: everything of it.
void PolyrhythmMIDIEditor::repaintLayers(juce::Rectangle<int> area, int which)
{
    if (layers == nullptr) repaint(area); else layers->only(which, [&] { repaint(area); });
}
// Draw one cell again, with its light. Its light reaches further than the cell, so the lanes need less of it than the lights.
void PolyrhythmMIDIEditor::repaintColumn(juce::Rectangle<float> box, float laneTop, float reach, int which)
{
    if (layers != nullptr && which != PnordeLayers::all && reach > 0.0f && (layers->glowsApart() || (which & PnordeLayers::one(PnordeLayers::front)) != 0))
    {
        // Where glows are laid in later (PnordeOnePass.h), the lights do not need it either: it is only shown again.
        const int small = layers->glowsApart() ? which : which & ~PnordeLayers::one(PnordeLayers::light);
        repaintColumn(box, laneTop, 0.0f, small);
        which &= ~small;
    }
    const float h = static_cast<float>(getHeight());
    auto area = columnArea(box, laneTop);
    if (reach > 0.0f)
        area = area.getUnion(juce::Rectangle<float>(reach * 2.0f, reach * 2.0f).withCentre(box.getCentre()));
    area = area.getIntersection({ 0.0f, h * 0.110f, static_cast<float>(getWidth()), h * 0.808f });
    if (!area.isEmpty()) repaintLayers(area.getSmallestIntegerContainer(), which);
}

// v0.11.0: what is drawn differently because the mouse is at this point, and
// how far that drawing reaches. zone tells two parts of one step apart (cell,
// number, copy handle); -1 = page buttons and lane headers, always redrawn.
juce::Rectangle<int> PolyrhythmMIDIEditor::hoverArea(juce::Point<float> p, int& zone) const
{
    zone = 0;
    const float h = static_cast<float>(getHeight()), left = gridStartX() - 6.0f, right = pageStartX() - 2.0f;
    if (p.y < h * 0.110f || p.y >= h * 0.918f) return {};
    const juce::Rectangle<float> work(0.0f, h * 0.110f, static_cast<float>(getWidth()), h * 0.808f);
    if (processor.getChordLaneShown() && strumToggleChip().contains(p))
    { zone = 99; return strumToggleChip().expanded(4.0f).getIntersection(work).getSmallestIntegerContainer(); }
    if (bassStripVisible() && bassChip().contains(p))
    { zone = 98; return bassChip().expanded(4.0f).getIntersection(work).getSmallestIntegerContainer(); }
    if (bassStripVisible() && p.y >= bassTop() && p.y < bassTop() + h * 0.047f)      // nothing in it lights up but the grip
    {
        const bool grip = reorderHandle(bassStrip).withRight(left - 6.0f).contains(p);
        zone = grip ? 96 : 97;
        return grip ? reorderHandle(bassStrip).getIntersection(work).getSmallestIntegerContainer() : juce::Rectangle<int>();
    }
    if (strumExtra() > 0.0f && p.y >= strumTop() && p.y < strumTop() + strumExtra())      // v0.25.2: STRUM can be below any lane
    {
        if (p.x < left || p.x >= right)
        {
            zone = -1;
            const float x = p.x < left ? workLeft() : right, width = p.x < left ? left - workLeft() + 4.0f : work.getWidth() - right;
            return juce::Rectangle<float>(x, strumTop() - h * 0.010f, width, strumExtra() + h * 0.014f).getIntersection(work).getSmallestIntegerContainer();
        }
        for (int i = 0; i < visibleSteps; ++i)
        {
            const auto box = strumCell(i);
            if (p.x < box.getX() - 6.0f || p.x >= box.getX() - 6.0f + stepStride()) continue;
            zone = 17 + (box.contains(p) ? 1 : 0) + (p.y < box.getY() ? 2 : 0) + (emptyButton(box).expanded(3.0f).contains(p) ? 4 : 0);
            return box.expanded(18.0f).getIntersection(work).getSmallestIntegerContainer();
        }
        return {};
    }
    for (int row = 0; row < PolyrhythmMIDIProcessor::visualLaneCount; ++row)
    {
        if (!rowVisible(row)) continue;
        const float top = visualLaneTop(row);
        if (p.y < top - h * 0.016f || p.y >= top + h * 0.094f) continue;
        if (p.x < left || p.x >= right)
        {
            zone = -1;
            const float x = p.x < left ? workLeft() : right, width = p.x < left ? left - workLeft() + 4.0f : work.getWidth() - right;
            return juce::Rectangle<float>(x, top - h * 0.020f, width, h * 0.120f).getIntersection(work).getSmallestIntegerContainer();
        }
        for (int i = 0; i < visibleSteps; ++i)
        {
            const auto box = row == lanes + 1 ? chordCell(i) : row == lanes ? programLaneCell(i) : cell(row, i);
            if (p.x < box.getX() - 6.0f || p.x >= box.getX() - 6.0f + stepStride()) continue;
            zone = 1 + (box.contains(p) ? 1 : 0) + (p.y < box.getY() ? 2 : 0) + (copyHandle(box).expanded(3.0f).contains(p) ? 4 : 0)
                 + ((row == 1 ? pitchPowerHandle(box) : row == lanes + 1 ? emptyButton(box) : juce::Rectangle<float>()).expanded(3.0f).contains(p) ? 8 : 0);
            const float reach = glowReach(box.getWidth(), row >= lanes) * 2.0f;
            return (columnArea(box, top).getUnion(juce::Rectangle<float>(reach, reach).withCentre(box.getCentre())))
                .getIntersection(work).getSmallestIntegerContainer();
        }
        return {};
    }
    return {};
}
// The mouse moved: draw the old and the new hover area again, nothing else.
void PolyrhythmMIDIEditor::trackMouse(juce::Point<float> p)
{
    int zone = 0;
    const auto area = hoverArea(p, zone);
    mousePoint = p;
    if (area == hoverBounds && zone == hoverZone && zone >= 0) return;
    if (!hoverBounds.isEmpty()) repaint(hoverBounds);
    if (!area.isEmpty()) repaint(area);
    hoverBounds = area; hoverZone = zone;
}
// One lane while a value is dragged or painted, with the big value bubble above it.
void PolyrhythmMIDIEditor::repaintEditedLane(int row)
{
    const float h = static_cast<float>(getHeight()), top = rowTop(row), reach = glowReach(cell(row, 0).getWidth(), false);
    // Near the edges the bubble is pushed back into the window.
    const float from = juce::jlimit(0.0f, h, juce::jmin(top - 104.0f, h - 100.0f)), to = juce::jlimit(0.0f, h, juce::jmax(top + h * 0.112f + reach, 100.0f));
    repaint(juce::Rectangle<float>(0.0f, from, static_cast<float>(getWidth()), to - from).getSmallestIntegerContainer());
}

// This lane is not in the area being drawn: skip it.
bool PolyrhythmMIDIEditor::rowOutsideClip(const juce::Graphics& g, int row, float reach) const
{
    const float h = static_cast<float>(getHeight());
    const juce::Rectangle<float> strip(0.0f, rowTop(row) - h * 0.016f - reach,
                                       static_cast<float>(getWidth()), h * 0.128f + reach * 2.0f);
    return !pnordeTouches(g, strip);
}

// The background and all lanes.
// v0.24.0: in layers (PnordeLayers.h) this draws only the lanes; the background is a picture of its own.
void PolyrhythmMIDIEditor::paintGround(juce::Graphics& g)
{
    const int w = getWidth(), h = getHeight();
    const auto& palette = themes[themeIndex];
    const auto paper = palette.paper, cream = palette.cream, ink = palette.ink;
    const auto coral = palette.coral, lavender = palette.lavender, teal = palette.teal;
    // No animated colour shifts: the header and footer stay static.
    juce::ColourGradient bg(paper, 0.0f, 0.0f, cream,
                            static_cast<float>(w), static_cast<float>(h), false);
    bg.addColour(0.5, palette.middle);
    g.setGradientFill(bg); g.fillAll();
    if (!hudDotGrid.isValid()) rebuildHudTextures();
    const bool hudDark = paper.getPerceivedBrightness() < 0.50f;
    // v0.7.7: faint dot-matrix "circuit board" under the whole work area.
    PnordeStyle::fillTiled(g, hudDotGrid,
        {0, juce::roundToInt(h * 0.105f), w, h - juce::roundToInt(h * 0.105f)},
        hudDark ? 0.20f : 0.16f);
    const int headerH = juce::roundToInt(h * 0.105f);
    const bool headerDirty = g.clipRegionIntersects({ 0, 0, w, headerH + 12 });
    if (headerDirty)
    {
        // Header: glass band (lighter top edge), fine scanlines, hairline
        // base with a coral data segment and ruler ticks instead of one
        // flat 2px stripe.
        juce::ColourGradient band(paper.brighter(hudDark ? 0.10f : 0.02f).withAlpha(0.97f), 0.0f, 0.0f,
                                  paper.darker(hudDark ? 0.10f : 0.04f).withAlpha(0.95f), 0.0f,
                                  (float) headerH, false);
        g.setGradientFill(band);
        g.fillRect(0, 0, w, headerH);
        PnordeStyle::fillTiled(g, hudScanlines, {0, 0, w, headerH}, hudDark ? 0.35f : 0.10f);
        const int baseY = juce::roundToInt(h * 0.103f);
        g.setColour(teal.withAlpha(0.55f));
        g.fillRect(0, baseY + 1, w, 1);
        // v0.7.8: decorations follow the identity block and the shared margin.
        const auto id = PnordeLayout::header(w, h).identity;
        const int segEnd = juce::jmin(w, id.right() + 16);
        g.setColour(coral);
        g.fillRect(0, baseY, segEnd, 2);
        g.fillRect(juce::jmin(w, segEnd + 6), baseY, 10, 2);
        g.fillRect(juce::jmin(w, segEnd + 20), baseY, 4, 2);
        PnordeStyle::ticks(g, (float) segEnd + 40.0f,
                           (float) (w - PnordeLayout::margin(w)), (float) baseY - 4.0f,
                           ink.withAlpha(hudDark ? 0.22f : 0.18f), 8.0f, 8);
        // Corner brackets frame the identity block (logo itself unchanged).
        PnordeStyle::brackets(g, {(float) id.x, (float) id.y, (float) id.w, (float) id.h},
                              coral.withAlpha(0.75f), 9.0f, 1.5f);
    }
    // Header identity block: anchored at the outer margin.
    if (headerDirty)
    {
        const int ix = PnordeLayout::header(w, h).identity.x;
        g.setColour(coral);
        g.fillRoundedRectangle(ix + 9.0f, h * 0.018f, 4.0f, h * 0.067f, 2.0f);
        g.setColour(teal); g.fillRect(ix + 21, juce::roundToInt(h * 0.090f), 44, 2);
        g.setColour(coral); g.fillRect(ix + 72, juce::roundToInt(h * 0.090f), 16, 2);
        g.setColour(lavender); g.fillRect(ix + 95, juce::roundToInt(h * 0.090f), 9, 2);
    }
}
// One cached Vibes effect, over the ENTIRE window behind native controls. The picture itself is made in animationTick().
void PolyrhythmMIDIEditor::paintHppdBehind(juce::Graphics& g)
{
    if (!processor.getPsychedelicEnabled() || processor.getPsychedelicIntensity() <= 0 || PnordeGraphics::retro()) return;
    juce::Graphics::ScopedSaveState vibesState(g);
    vibes.paintBackground(g, getLocalBounds(), processor.getPsychedelicIntensity());
}
void PolyrhythmMIDIEditor::paint(juce::Graphics& g)
{
    if (paintPart == everything) { uiCost.paintStarted(); motion.sharpness = g.getInternalContext().getPhysicalPixelScaleFactor(); }   // timed until paintOverChildren() ends
    struct OwnDone { PnordeUiCost& c; ~OwnDone() { c.ownPaintDone(); } } ownDone { uiCost };
    if (paintPart == everything) { paintGround(g); paintHppdBehind(g); }
    const int w = getWidth(), h = getHeight();
    const auto& palette = themes[themeIndex];
    const auto paper = palette.paper, cream = palette.cream, ink = palette.ink;
    const auto coral = palette.coral, blue = palette.blue, sage = palette.sage;
    const auto lavender = palette.lavender, amber = palette.amber, teal = palette.teal;
    const auto pink = palette.pink, cyan = palette.cyan;
    const auto colours = pnordeNormalLaneColours(palette);
    // Neon lane outlines are ordinary static graphics.
    g.saveState();
    g.reduceClipRegion(0, juce::roundToInt(h * 0.110f), w, juce::roundToInt(h * 0.815f));
    for (int row = 0; row < lanes; ++row)
    {
        if (!rowVisible(row)) continue;
        const float top = rowTop(row);
        if (top > h * 0.918f || top + h * 0.105f < h * 0.110f) continue;
        if (rowOutsideClip(g, row)) continue;
        auto& l = lane[static_cast<size_t>(row)];
        const auto colour = colours[row];
        const auto laneBody = juce::Rectangle<float>(workLeft() + 15.0f,
            top - h * 0.012f, workWidth() - 20.0f, h * 0.099f);
        const float hoverAmount = PnordeLaneHover::ease(l.hoverFade);
        const bool darkPalette = paper.getPerceivedBrightness() < 0.50f;
        PnordeLaneVisual::laneBackdrop(g, laneBody, paper, colour, l.hoverFade);
        // Static rail lives in the lane paint; the shared light renderer adds
        // the beat-boundary attack AFTER the darkness overlay.
        const auto accent = juce::Rectangle<float>(workLeft() + 25.0f, top - h * 0.005f,
                                                   4.0f, h * 0.085f);
        g.setColour(colour);
        g.fillRoundedRectangle(accent, 2.0f);
        // Lane names and sequence-length captions are drawn in the light pass.
        const auto length = lengthBox(row);
        // Fully coloured, steady length control: only the vertical rail pulses.
        if (pnordeTouches(g, length.expanded(2.0f)))
        {
            g.setColour(colour.withAlpha(0.93f)); g.fillRoundedRectangle(length, 6.0f);
            g.setColour(colour.brighter(0.28f)); g.drawRoundedRectangle(length, 6.0f, 1.3f);
        }
        // The counter-pulsing length value is drawn above the dimmer.
        // The four-step grouping is dark/light/dark/light, not an opacity
        // wash. Parity uses the absolute step so pagination stays consistent.
        for (int i = 0; i < visibleSteps; ++i)
        {
            const auto b = cell(row, i);
            if (!pnordeTouches(g, columnArea(b, top))) continue;
            const int stepIndex = l.page * visibleSteps + i;
            const auto strip = juce::Rectangle<float>(b.getX() - 3.0f,
                top + h * 0.016f, stepStride() - 2.0f, h * 0.074f);
            g.setColour(pnordeStepColumnBackground(paper, colour, stepIndex));
            g.fillRoundedRectangle(strip, PnordeStyle::stripRadius);
        }
        const int pageStart = l.page * visibleSteps;
        for (int i = 0; i < visibleSteps; ++i)
        {
            const int display = pageStart + i;
            const int index = storedStepAt(row, display);
            const bool inRange = display < l.length;
            const bool enabled = row == 0 && inRange && processor.getStepEnabled(index);
            const auto bounds = cell(row, i);
            if (!pnordeTouches(g, columnArea(bounds, top))) continue;
            const bool editing = l.valueDrag && l.draggedStep == index;
            const float wiggle = editing ? static_cast<float>(std::sin(pulse * 2.3) * 0.035) : 0.0f;
            const float scale = editing ? 1.055f + wiggle : 1.0f;
            const auto drawBounds = bounds.withSizeKeepingCentre(bounds.getWidth() * scale,
                                                                  bounds.getHeight() * scale);
            const bool darkTheme = paper.getPerceivedBrightness() < 0.50f;
            // One-to-two-notch stronger constant lane-coloured backlight.
            const float activity = display < PolyrhythmMIDIProcessor::maxSteps
                ? l.cellLight[display] : 0.0f;
            const auto lit = paper.interpolatedWith(colour,
                darkTheme ? (0.32f + 0.30f * activity) : (0.19f + 0.22f * activity));
            // Slightly brighten step backlights as part of the row hover,
            // without changing the stored value or the lane's accent hue.
            const auto hoveredLit = lit.interpolatedWith(juce::Colours::white,
                hoverAmount * (darkPalette ? 0.065f : 0.04f));
            const bool pitchDisabled = row==1 && inRange &&
                !processor.getPitchCellEnabled(index);
            g.setColour(!inRange ? ink.withAlpha(0.08f)
                : pitchDisabled ? paper.interpolatedWith(colour,
                    darkPalette ? (0.10f + 0.26f * activity)
                                : (0.09f + 0.25f * activity))
                : hoveredLit);
            g.fillRoundedRectangle(drawBounds, PnordeStyle::cellRadius);
            // All column gradation is behind the buttons, never inside them.
            if (inRange)
            {
                if (row == 0)
                {
                    if (enabled) { g.setColour(colour); g.fillRoundedRectangle(drawBounds, PnordeStyle::cellRadius); }
                }
                else
                {
                    const bool pitchOff = row==1 && !processor.getPitchCellEnabled(index);
                    const float f = pitchOff ? 0.0f
                        : juce::jlimit(0.0f, 1.0f, l.visualFill[index]);
                    const auto inner = drawBounds.reduced(2.0f);
                    if ((row == 1 && !pitchOff) || row == 4)
                    {
                        // v0.7.8: zero line as two ticks so it never strikes
                        // through the value text in the middle of the cell.
                        g.setColour(ink.withAlpha(0.28f));
                        const float tick = juce::jmax(2.0f, inner.getWidth() * 0.16f);
                        g.fillRect(inner.getX(), inner.getCentreY(), tick, 1.0f);
                        g.fillRect(inner.getRight() - tick, inner.getCentreY(), tick, 1.0f);
                    }
                    else if (isLaneType(row, PnordeLane::Type::pan))
                    {
                        g.setColour(ink.withAlpha(0.40f));
                        g.fillRect(inner.getCentreX(), inner.getY(), 1.0f, inner.getHeight());
                    }
                    else if (isLaneType(row, PnordeLane::Type::vibrato))
                    {
                        const float depth = processor.getVibratoDepth(index) / 100.0f;
                        g.setColour(colour.withAlpha(0.30f));
                        g.fillRoundedRectangle(inner.withWidth(inner.getWidth() * depth), 2.0f);
                    }
                    if (isRatchet(row)) paintRatchetHits(g, drawBounds, ratchetSplit(row, index), processor.getRatchetCell(index), colour);
                    else if (!pitchOff)
                    {
                        g.setColour(colour.withAlpha(0.84f));
                        const auto bar = parameterFillBounds(row, drawBounds, f, processor.getOptionalLaneType(row));
                        if (!bar.isEmpty()) g.fillRoundedRectangle(bar, 3.0f);
                    }
                }
            }
            if ((row == 6 || (row >= 7 &&
                !isLaneType(row, PnordeLane::Type::sustain) &&
                !isMutate(row) && !isSixteenLane(row))) && inRange)
            {
                const int glidePercent = row == 6 ? processor.getAftertouchGlide(index)
                    : isLaneType(row, PnordeLane::Type::ccMacro) ? processor.getCCTransitionMs(row-7,index)
                    : processor.getOptionalGlide(row,index);
                const float glide = juce::jlimit(0.0f, 1.0f, glidePercent / 100.0f);
                const juce::Rectangle<float> meter(bounds.getX() + 2.5f,
                    bounds.getBottom() - 8.0f,
                    juce::jmax(0.0f, bounds.getWidth() - 5.0f), 5.0f);
                // Opaque dark track remains legible over pale AND filled bars.
                g.setColour(ink.withAlpha(0.82f));
                g.fillRoundedRectangle(meter, 2.5f);
                g.setColour(juce::Colours::white.withAlpha(0.8f));
                g.drawRoundedRectangle(meter, 2.5f, 0.9f);
                if (glide > 0.0f)
                {
                    const auto fill = meter.reduced(1.0f).withWidth(
                        juce::jmax(0.0f, (meter.getWidth() - 2.0f) * glide));
                    g.setColour(glideColour(colour, glide));
                    g.fillRoundedRectangle(fill, 1.6f);
                }
            }
            g.setColour(colour.withAlpha(inRange ? 0.65f : 0.18f));
            g.drawRoundedRectangle(drawBounds, PnordeStyle::cellRadius, 1.0f);
            // Active text is rendered ONCE in the emissive overlay. Only the
            // off-page placeholders live in the static pass, avoiding hundreds
            // of duplicate glyph layouts on every LED animation frame.
            if (!inRange)
            {
                g.setFont(font(juce::jmin(h * 0.014f,
                    juce::jmax(6.0f, stepStride() * 0.73f)), true));
                g.setColour(ink.withAlpha(0.25f));
                PnordeText::draw(g, stepNumberLabel(display),
                    juce::Rectangle<int> {juce::roundToInt(bounds.getX()),
                     juce::roundToInt(top + h * 0.029f),
                     juce::roundToInt(bounds.getWidth()), juce::roundToInt(h * 0.020f)},
                    juce::Justification::centred);
                g.setFont(font(juce::jmin(h * 0.015f,
                    juce::jmax(6.0f, stepStride() * 0.73f)), true));
                PnordeText::draw(g, "--", bounds.toNearestInt(), juce::Justification::centred);
            }
        }
        // Number-hover preview: ghost boundary, no MIDI length change until click.
        if (l.hovered >= 0)
        {
            const float previewX = cell(row, l.hovered).getRight() + 4.0f;
            g.setColour(colour.withAlpha(0.38f));
            const float dashes[] {3.0f, 3.0f};
            g.drawDashedLine(juce::Line<float>(previewX, top + h * 0.041f,
                previewX, top + h * 0.103f), dashes, 2, 1.5f);
        }
        if (l.page == (l.length - 1) / visibleSteps)
        {
            const float x = l.displayX < 0.0f ? markerX(row) : l.displayX;
            g.setColour(colour.brighter(0.65f).withAlpha(0.95f));
            g.fillRect(x - 1.5f, top + h * 0.040f, 3.0f, h * 0.060f);
            if (l.rippleProgress < 1.0f)
            {
                const float t = l.rippleProgress;
                const float r = 5.0f + 29.0f * t;
                g.setColour(colour.withAlpha((1.0f - t) * 0.55f));
                g.drawEllipse(l.rippleX - r, top + h * 0.025f - r,
                              r * 2.0f, r * 2.0f, 2.0f);
            }
            juce::Path triangle;
            triangle.addTriangle(-9.0f, -7.0f, 9.0f, -7.0f, 0.0f, 8.0f);
            const float scale = l.markerDrag ? 1.18f : 1.0f;
            const float wiggle = l.markerDrag ? static_cast<float>(std::sin(pulse * 2.0) * 0.10) : 0.0f;
            g.setColour(colour);
            g.fillPath(triangle, juce::AffineTransform::scale(scale)
                        .rotated(wiggle).translated(x, top + h * 0.025f));
        }
        if (isLaneType(row, PnordeLane::Type::pan))
        {
            g.setColour(ink.withAlpha(0.65f)); g.setFont(font(h * 0.009f, true));
            PnordeText::draw(g, "L    C    R", juce::roundToInt(workLeft() + 116.0f),
                juce::roundToInt(top + h * 0.075f), 160,
                juce::roundToInt(h * 0.014f), juce::Justification::centred);
        }
        g.setColour(ink.withAlpha(0.76f)); g.setFont(font(h * 0.012f));
        paintLaneCaptions(g, top, l.page, l.length, processor.getLaneTiming(row));
    }
    // PROGRAM is a real lane, not a separate post-darkness white overlay.
    // Its background and cells enter the same clip + darkness pipeline.
    if (processor.getProgramLaneEnabled()) paintProgramLane(g);
    if (processor.getChordLaneShown()) { paintChordLane(g); paintStrumStrip(g); paintBassStrip(g); }
    g.restoreState();
    // Theme-coloured feathering at the scroll viewport edges.
    if (processor.getScrollFadesEnabled())
    {
        const float topEdge = h * 0.110f;
        const float bottomEdge = h * 0.918f;
        const float fadeHeight = h * 0.027f;
        if (scrollY > 0.5f)
        {
            juce::ColourGradient gradient(paper.withAlpha(0.86f), 0.0f, topEdge,
                paper.withAlpha(0.0f), 0.0f, topEdge + fadeHeight, false);
            g.setGradientFill(gradient);
            g.fillRect(0.0f, topEdge, static_cast<float>(w), fadeHeight);
        }
        if (scrollY + 0.5f < maxScroll())
        {
            juce::ColourGradient gradient(paper.withAlpha(0.0f), 0.0f, bottomEdge - fadeHeight,
                paper.withAlpha(0.86f), 0.0f, bottomEdge, false);
            g.setGradientFill(gradient);
            g.fillRect(0.0f, bottomEdge - fadeHeight, static_cast<float>(w), fadeHeight);
        }
    }
    // Fixed footer, independent of scroll position. CC rows clip above it.
    if (g.clipRegionIntersects({ 0, juce::roundToInt(h * 0.918f), w, h }))
    {
    g.setColour(paper.withAlpha(0.96f));
    g.fillRect(0, juce::roundToInt(h * 0.918f), w, h - juce::roundToInt(h * 0.918f));
    g.setColour(coral.withAlpha(0.75f));
    g.fillRect(0, juce::roundToInt(h * 0.918f), w, 2);
    }
    // Static typography is shared by normal and experimental modes.
    // Paint BEFORE native child controls so labels can never cover editors.
    paintStaticLabels(g);
}

// v0.7.7: cell values and step numbers use fixed-width digits.
// v0.7.8: they shrink with the cell (mono advance ~0.6 em). Below a legible size nothing is written, instead of spilling over
// the neighbours at narrow widths or high column counts.
static void pnordeCellNumber(juce::Graphics& g, const juce::String& value, juce::Rectangle<int> bounds, juce::Colour colour, float size, bool strong)
{
    const float fit = (static_cast<float>(bounds.getWidth()) - 4.0f) / (0.61f * static_cast<float>(juce::jmax(1, value.length())));
    const float fontSize = juce::jmin(size * 1.06f, fit);
    if (fontSize < 6.5f) return;
    g.setColour(colour); g.setFont(PnordeFonts::mono(fontSize, strong));
    PnordeText::draw(g, value, bounds, juce::Justification::centred, false);
}
// v0.25.0: how high the bar of a cell with this value is, 0 to 1 (six places used to work it out for themselves).
float PolyrhythmMIDIEditor::cellFill(int row, int value) const noexcept
{
    if (isSixteenLane(row)) return static_cast<float>(value) / 16.0f;
    if (isLaneType(row, PnordeLane::Type::pan)) return static_cast<float>(value) / 127.0f;
    if (isMutate(row) && value > PnordeMutate::most) return 0.0f;                         // RESTORE has no bar, only its arrow
    return row == 1 ? (static_cast<float>(value) + 120.0f) / 240.0f : row == 4 ? (static_cast<float>(value) + 4.0f) / 8.0f : static_cast<float>(value) / 100.0f;
}
// How dark the lanes are made (DARKNESS), 0 = not at all.
float PolyrhythmMIDIEditor::cellsDimmed() const { return processor.getExperimentalLightsEnabled() ? static_cast<float>(processor.getDarknessPercent()) / 100.0f : 0.0f; }
// The number of a step and the value written in its cell. `lit`: above the dimmer, in light colours, so they stay readable in dark mode (v0.24.1).
void PolyrhythmMIDIEditor::paintCellWords(juce::Graphics& g, int row, int i, juce::Colour colour, bool lit)
{
    const auto& t = themes[themeIndex]; const auto& l = lane[static_cast<size_t>(row)]; const float h = static_cast<float>(getHeight()), dark = cellsDimmed();
    const int display = l.page * visibleSteps + i; const auto rect = cell(row, i);
    const int index = storedStepAt(row, display);
    const int val = l.values[index];
    const auto box = roomForWords(row, index, rect);         // v0.25.0: above the strip that says what MUTATE plays here now
    juce::String content, noteValue;
    if (row == 0) content = processor.getStepEnabled(index) ? "ON" : "OFF";
    else if (isLaneType(row, PnordeLane::Type::midiChannel)) content = val ? juce::String(val) : "D";
    else if (isRatchet(row))
    {
        const auto parts = ratchetSplit(row, index);
        content = parts.count >= 2 ? juce::String::fromUTF8("\xc3\x97") + juce::String(parts.count - parts.lead) : "-";
        const auto first = static_cast<size_t>(parts.lead); const double gap = parts.at[first + 1] - parts.at[first];
        if (parts.count >= 2 + parts.lead && std::abs(parts.at[first + 2] - parts.at[first + 1] - gap) < 1.0e-6)
            noteValue = PnordeRatchet::noteName(gap * processor.ratchetClock(row).step);
    }
    else if (isLaneType(row, PnordeLane::Type::noteRepeat)) content = val >= 2 ? juce::String::fromUTF8("\xc3\x97") + juce::String(val) : "-";
    else if (isLaneType(row, PnordeLane::Type::pan))
        content = val == 64 ? "C" : val < 64 ? "L" + juce::String(64 - val) : "R" + juce::String(val - 64);
    else if (isLaneType(row, PnordeLane::Type::vibrato))
        content = "R" + juce::String(val) + "/D" + juce::String(processor.getVibratoDepth(index));
    else if (isLaneType(row, PnordeLane::Type::sustain)) content = val >= 50 ? "ON" : "OFF";
    else if (isMutate(row)) content = val > PnordeMutate::most ? juce::String() : val == 0 ? juce::String("-") : juce::String(val) + "%";      // no words: the round arrow
    else if (row == 1)
    {
        if (!processor.getPitchCellEnabled(index)) content = "OFF";
        else
        // PITCH cells display the distance from the CURRENT KEY,
        // not an absolute pitch relative to C. Changing KEY must
        // NEVER make the numbers here jump up or down.
        //
        // Changing SCALE may move the displayed number to the
        // nearest allowed interval, e.g. +4.0 -> +3.0 in Minor.
        // This is only a preview: 'val' keeps the original value,
        // so changing back to Major restores the +4.0 display.
        // OCTAVE is separate and is not included in this label.
        content = juce::String(
            processor.getDisplayedPitchOffsetSemitones(val), 1);
    }
    else if (row == 4) content = juce::String(val);
    else content = juce::String(val) + "%";
    const bool activeNumber = processor.isHostPlaying() && l.activeStep == display;
    const juce::Rectangle<int> above(juce::roundToInt(rect.getX()), juce::roundToInt(rowTop(row) + h * 0.029f), juce::roundToInt(rect.getWidth()), juce::roundToInt(h * 0.017f));
    if (!lit) pnordeCellNumber(g, stepNumberLabel(display), above, PnordeLaneVisual::number(colour, 0.0f, activeNumber), h * 0.0135f, activeNumber);
    else if (!(activeNumber && animationsOn()))              // paintLights() writes the number of the playing cell itself, brighter
    {   // with only a little darkness a light theme is still light: then the number stays dark
        const auto under = t.paper.interpolatedWith(juce::Colours::black, juce::jmin(0.75f, dark));
        const auto number = PnordeStyle::readableOn(under, PnordeLaneVisual::number(colour, dark, true), 3.0f);
        pnordeCellNumber(g, stepNumberLabel(display), above, activeNumber ? number : number.interpolatedWith(under, 0.28f), h * 0.0135f, activeNumber);
    }
    const bool pitchOffText = row==1 && !processor.getPitchCellEnabled(index);
    const auto wanted = pitchOffText ? (t.paper.getPerceivedBrightness() < 0.5f
            ? colour.brighter(0.24f) : t.ink.withAlpha(0.78f))
        : t.paper.getPerceivedBrightness() < 0.50f ? colour.brighter(0.45f) : colour;
    // v0.7.8: resolve what is actually BEHIND the text: the value
    // bar (where it covers the centre), the ON fill, or the lit
    // cell, then keep the lane hue only if it stays readable.
    const bool darkTheme = t.paper.getPerceivedBrightness() < 0.50f;
    auto behind = t.paper.interpolatedWith(colour, darkTheme ? 0.40f : 0.25f);
    if (row == 0 && processor.getStepEnabled(index)) behind = colour;
    else if (row != 0 && !pitchOffText && !isRatchet(row))
    {
        const auto bar = parameterFillBounds(row, rect,
            juce::jlimit(0.0f, 1.0f, l.visualFill[index]),
            processor.getOptionalLaneType(row));
        if (bar.contains(box.getCentre())) behind = behind.overlaidWith(colour.withAlpha(0.84f));
    }
    // v0.24.1, dark mode: light words. Where a bright bar lies behind all of a word it is dark, where the bar cuts through it it gets an edge.
    bool cut = false; auto ink = wanted;
    if (lit)
    {
        behind = t.paper.interpolatedWith(colour, 0.2f).interpolatedWith(juce::Colours::black, juce::jmin(0.75f, dark));
        const auto bright = colour.interpolatedWith(juce::Colours::white, 0.72f); ink = pitchOffText ? bright.withMultipliedAlpha(0.75f) : bright;
        const auto bar = row == 0 ? (processor.getStepEnabled(index) ? rect : juce::Rectangle<float>()) : pitchOffText || isRatchet(row) ? juce::Rectangle<float>()
            : parameterFillBounds(row, rect, juce::jlimit(0.0f, 1.0f, l.visualFill[index]), processor.getOptionalLaneType(row));
        const auto word = box.withSizeKeepingCentre(juce::jmin(rect.getWidth() - 4.0f, h * 0.0088f * static_cast<float>(content.length())), h * 0.011f);
        if (bar.expanded(1.0f).contains(word)) { behind = behind.overlaidWith(PnordeLights::fillLight(colour, dark, 0.0f, 0.0f)); ink = behind.getPerceivedBrightness() > 0.42f ? juce::Colours::black : juce::Colours::white; }
        else cut = bar.intersects(word);
    }
    auto words = box;
    if (isRatchet(row) && content != "-")
    {   // v0.22.0: how many, and which note value, above its hits
        words = rect.withHeight(rect.getHeight() * 0.47f);
        const float tall = juce::jmin(static_cast<float>(h), 900.0f), count = tall * 0.0145f * 0.64f * static_cast<float>(content.length()) + 5.0f, room = rect.getWidth() - count - 2.0f;
        if (noteValue.isNotEmpty() && room >= 26.0f)
        {
            const auto right = words.withLeft(words.getX() + count).withTrimmedRight(3.0f);
            g.setColour(PnordeStyle::readableOn(behind, ink, 3.6f).withMultipliedAlpha(0.85f)); g.setFont(PnordeFonts::mono(juce::jmin(tall * 0.0125f, right.getWidth() / (0.61f * static_cast<float>(noteValue.length()))), false));
            PnordeText::draw(g, noteValue, right.toNearestInt(), juce::Justification::centredRight, false);
            words = words.withWidth(count);
        }
    }
    const bool edged = !lit && PnordeAccess::now().contrast && row != 0 && !isRatchet(row);      // v0.23.1: half on the bar, half above it: an edge around the letters
    if (edged || cut)
        for (const auto& by : { juce::Point<int>(-1, 0), juce::Point<int>(1, 0), juce::Point<int>(0, -1), juce::Point<int>(0, 1) })
            pnordeCellNumber(g, content, words.toNearestInt() + by, cut ? juce::Colours::black.withAlpha(0.72f) : darkTheme ? juce::Colours::black : juce::Colours::white, static_cast<float>(h) * (isLaneType(row, PnordeLane::Type::vibrato) ? 0.009f : 0.0135f), true);
    pnordeCellNumber(g, content, words.toNearestInt(),
        edged ? t.ink : cut ? juce::Colours::white : PnordeStyle::readableOn(behind, ink, 3.6f),
        (isRatchet(row) ? juce::jmin(static_cast<float>(h), 900.0f) : static_cast<float>(h)) * (isLaneType(row, PnordeLane::Type::vibrato) ? 0.009f : 0.0135f), true);
    if (isMutate(row) && val > PnordeMutate::most) paintBackArrow(g, rect, PnordeStyle::readableOn(behind, ink, 3.6f));
}

// Names, lengths and clocks of the lanes.
void PolyrhythmMIDIEditor::paintStaticLabels(juce::Graphics& g)
{
    // Default public-alpha renderer: clean theme colours, crisp neon outlines,
    // no multi-pass text halos, off-screen buffers or whole-window darkness.
    const auto& t = themes[themeIndex];
    const int w = getWidth(), h = getHeight();
    const auto colours = pnordeNormalLaneColours(t);
    const auto label = [&](const juce::String& value, juce::Rectangle<int> bounds,
                           juce::Colour colour, float size, bool strong = false)
    {
        g.setColour(colour);
        g.setFont(font(size, strong));
        PnordeText::draw(g, value, bounds, juce::Justification::centred, false);
    };
    if (g.clipRegionIntersects({ 0, 0, w, juce::roundToInt(h * 0.110f) }))
    {
    // Draw the header's identity once. Native dropdowns and buttons retain
    // their ordinary JUCE text (no bloom pass).
    // Identity typography is ALWAYS ON, regardless of Experimental.
    // Load embedded Audiowide once, not once per repaint.
    static const auto face = PnordeFonts::audiowide();
    auto logoFont = face != nullptr
        ? juce::Font(juce::FontOptions(face).withHeight(h * 0.038f))
        : font(h * 0.038f, true);
    logoFont.setHorizontalScale(1.10f);
    g.setColour(t.coral);
    g.setFont(logoFont);
    const auto layout = PnordeLayout::header(w, h);
    const int ix = layout.identity.x;
    PnordeText::draw(g, "Pnorde", juce::Rectangle<int>{ix + 18, juce::roundToInt(h * 0.012f), 200,
        juce::roundToInt(h * 0.052f)}, juce::Justification::centredLeft, false);
    label("D R E A M   S E Q U E N C E R",
        {ix + 21, juce::roundToInt(h * 0.064f), 195, juce::roundToInt(h * 0.017f)},
        t.teal, h * 0.011f);
    // v0.7.8 captions come from the same layout as their controls. Single-row
    // header: caption centred ABOVE the control. Compact header: a shorter
    // caption right-aligned to the LEFT of the control on the same row.
    const char* header[] {"GLOBAL OCTAVE", "KEY", "SCALE", "GLOBAL CLOCK",
                          "BEND RANGE", processor.runsAlone() ? "" : "MANUAL", "BPM", "ADD LANE"};      // a program has no DAW to override
    const char* compactHeader[] {"OCT", "KEY", "SCALE", "CLOCK", "BEND", "", "BPM", ""};
    const bool lightPalette = t.paper.getPerceivedBrightness() >= 0.50f;
    // Captions sit on the header band (paper): use ink on light palettes and
    // the teal accent on dark ones, so contrast holds on every theme.
    const auto captionInk = lightPalette ? t.ink.withAlpha(0.78f) : t.teal;
    for (int i = 0; i < 8; ++i)
    {
        const auto& c = i < 4 ? layout.globalCaptions[i] : layout.utilityCaptions[i - 4];
        if (c.empty()) continue;
        g.setColour(captionInk);
        g.setFont(font(h * (layout.compact ? 0.0115f : 0.0105f), true));
        PnordeText::draw(g, layout.compact ? compactHeader[i] : header[i],
                   juce::Rectangle<int>(c.x, c.y, c.w, c.h),
                   layout.compact ? juce::Justification::centredRight
                                  : juce::Justification::centred, false);
    }
    {
        const auto st = layout.status;
        const bool playing = processor.isHostPlaying();
        g.setColour(playing ? t.sage : captionInk.withMultipliedAlpha(0.8f));
        g.fillEllipse((float) st.right() - 6.0f, st.y + st.h * 0.5f - 2.5f, 5.0f, 5.0f);
        g.setFont(font(juce::jmax(8.5f, h * 0.0095f), true));
        PnordeText::draw(g, playWords(),
                   juce::Rectangle<int>(st.x, st.y, st.w - 10, st.h),
                   juce::Justification::centredRight, false);
    }
    }
    {
        juce::Graphics::ScopedSaveState clip(g);
        g.reduceClipRegion(0, juce::roundToInt(h * 0.110f), w,
                           juce::roundToInt(h * 0.808f));
        const bool lit = cellsDimmed() > 0.005f;
        for (int row = 0; row < lanes; ++row)
        {
            if (!rowVisible(row) || rowOutsideClip(g, row)) continue;
            const float top = rowTop(row);
            if (top + h * 0.110f < h * 0.11f || top > h * 0.918f) continue;
            const auto colour = colours[row];
            const auto& l = lane[row];
            // All titles are composed LAST, after the darkness/HPPD passes.
            // Painting them here caused washed-out text and rectangular holes.
            // No permanent SEQ LENGTH caption: the length box gives contextual help.
            auto lengthRect = lengthBox(row).toNearestInt();
            if (g.clipRegionIntersects(lengthRect.expanded(2)))
            {
            const auto numeralColour = colour.getPerceivedBrightness() > 0.53f
                ? juce::Colours::black : juce::Colours::white;
            label(juce::String(l.length), lengthRect, numeralColour, h * 0.020f, true);
            // Neon arrows are constant (not polyrhythmically animated).
            g.setColour(colour.brighter(0.65f));
            g.setFont(font(h * 0.017f, true));
            PnordeText::draw(g, "<", lengthRect.removeFromLeft(juce::jmax(13, lengthRect.getWidth()/5)), juce::Justification::centred);
            auto rightArrowRect = lengthBox(row).toNearestInt();
            PnordeText::draw(g, ">", rightArrowRect.removeFromRight(juce::jmax(13, rightArrowRect.getWidth()/5)), juce::Justification::centred);
            }
            for (int i = 0; i < visibleSteps; ++i)
            {
                const int display = i + l.page * visibleSteps;
                if (display >= l.length) continue;
                const auto rect = cell(row, i);
                if (!pnordeTouches(g, columnArea(rect, top))) continue;
                if (!lit) paintCellWords(g, row, i, colour, false);      // v0.24.1: in dark mode paintLights() writes them, above the dimmer
                // Start markers are drawn in the last light pass below.
                if (l.activeStep == display && processor.isHostPlaying())
                {
                    g.setColour(colour.brighter(0.35f));
                    g.drawRoundedRectangle(rect.expanded(1.3f), 4.5f, 1.9f);
                }
            }
        }
    }
    if (!g.clipRegionIntersects({ 0, juce::roundToInt(h * 0.910f), w, h })) return;
    // Label MIDI OUT from the actual component bounds (not stale percentages).
    const auto midiBounds = midiOutputSelect.getBounds();
    label("MIDI OUT", {midiBounds.getX() - 44, midiBounds.getY(), 42, midiBounds.getHeight()},
          t.teal, h * 0.0095f, true);
    // v0.7.9 credit LOCKUP: "Designed by" sits directly above the wordmark,
    // both flush to the same right edge (the footer margin).
    {
        const auto lockup = pnordeCreditLockup(footerCreditBounds());
        g.setColour(t.pink.brighter(0.12f).withAlpha(0.9f));
        g.setFont(lockup.labelFont);
        PnordeText::draw(g, "DESIGNED BY", lockup.label, juce::Justification::bottomRight, false);
        g.setColour(t.pink.brighter(0.22f));
        g.setFont(lockup.wordFont);
        PnordeText::draw(g, juce::String::fromUTF8("LДNTERNS"), lockup.word, juce::Justification::centredRight, false);
    }
    juce::Path resizeHint;
    const auto leftHandle = bottomLeftResizeBounds().toFloat();
    resizeHint.addLineSegment({leftHandle.getX() + 4.0f, leftHandle.getBottom() - 4.0f,
                               leftHandle.getRight() - 3.0f, leftHandle.getY() + 4.0f}, 1.2f);
    resizeHint.addLineSegment({leftHandle.getX() + 4.0f, leftHandle.getBottom() - 9.0f,
                               leftHandle.getRight() - 8.0f, leftHandle.getY() + 4.0f}, 1.2f);
    resizeHint.addLineSegment({leftHandle.getX() + 4.0f, leftHandle.getBottom() - 14.0f,
                               leftHandle.getRight() - 13.0f, leftHandle.getY() + 4.0f}, 1.2f);
    g.setColour(t.teal.withAlpha(0.85f));
    g.strokePath(resizeHint, juce::PathStrokeType(1.2f));
}

// v0.7.8: ONE face for every lane's page buttons (standard lanes' native
// buttons in the light pass, CHORD and PROGRAM) so the lanes match.
// neutral = prev/next (paper face, lane-coloured glyph); otherwise the
// colour tints the face (+ sage, - coral).
static void pnordePaintPageFace(juce::Graphics& g, juce::Rectangle<float> b,
    const juce::String& text, bool enabled, juce::Colour colour,
    const ThemeDefinition& t, bool neutral, bool hover = false)
{
    const bool dark = t.paper.getPerceivedBrightness() < 0.50f;
    const auto face = neutral ? (dark ? t.cream.interpolatedWith(t.ink, 0.16f) : t.paper)
                              : (dark ? colour.interpolatedWith(t.ink, 0.30f)
                                      : t.paper.interpolatedWith(colour, 0.18f));
    const auto shape = PnordeStyle::chamfer(b, juce::jmin(PnordeStyle::controlCut, b.getHeight() * 0.3f));
    g.setColour(face);
    g.fillPath(shape);
    g.setColour(colour.withAlpha(enabled ? (hover ? 1.0f : 0.83f) : 0.32f));
    g.strokePath(shape, juce::PathStrokeType(hover ? 1.6f : 1.0f));
    const auto glyph = PnordeStyle::readableOn(face,
        dark ? colour.brighter(0.85f) : colour.darker(0.22f));
    g.setColour(enabled ? glyph : glyph.withAlpha(0.38f));
    g.setFont(font(juce::jmax(12.0f, b.getHeight() * 0.64f), true));
    PnordeText::draw(g, text, b.toNearestInt(), juce::Justification::centred);
}

// v0.25.2 The round warm buttons in the corner of a cell: POWER in PITCH, EMPTY in CHORD and STRUM.
// They are always the theme's red, made strong enough that a white sign on it is easy to see.
static void pnordeWarmButton(juce::Graphics& g, juce::Rectangle<float> b, juce::Colour coral, bool over, bool filled)
{
    auto warm = coral.withSaturation(juce::jmax(0.62f, coral.getSaturation()));
    while (warm.getPerceivedBrightness() > 0.66f) warm = warm.darker(0.10f);
    if (over) { g.setColour(warm.withAlpha(0.35f)); g.fillEllipse(b.expanded(3.0f)); }
    g.setColour(juce::Colour(0xff0b0b14).withAlpha(0.85f)); g.fillEllipse(b.expanded(1.2f));
    g.setColour(filled ? (over ? warm.brighter(0.18f) : warm) : warm.darker(1.1f)); g.fillEllipse(b);
    if (!filled) { g.setColour(warm.brighter(0.15f)); g.drawEllipse(b.reduced(0.6f), 1.2f); }
}
// The power sign: an open ring with a line in the gap.
static void pnordePowerSign(juce::Graphics& g, juce::Rectangle<float> b, juce::Colour colour)
{
    const auto c = b.getCentre(); const float r = b.getWidth() * 0.27f, thick = juce::jmax(1.1f, b.getWidth() * 0.115f);
    juce::Path ring; ring.addCentredArc(c.x, c.y + r * 0.12f, r, r, 0.0f, 0.75f, juce::MathConstants<float>::twoPi - 0.75f, true);
    g.setColour(colour); g.strokePath(ring, juce::PathStrokeType(thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.drawLine(c.x, c.y - r * 1.25f, c.x, c.y + r * 0.10f, thick);
}
// The CHORD lane: cells, names, playhead.
void PolyrhythmMIDIEditor::paintChordLane(juce::Graphics& g)
{
    // This is now a full musical lane with its own 1..128-step length and
    // division. SEQ supplies note-on triggers; CHORD selects which memory.
    const float h = static_cast<float>(getHeight());
    const float top = chordLaneTop();
    if (top > h * 0.918f || top + h * 0.105f < h * 0.110f) return;
    const auto& theme = themes[themeIndex];
    const auto accent = PnordeLaneVisual::accent(theme, true);
    const auto body = juce::Rectangle<float>(workLeft() + 15.0f,
        top - h * 0.012f, workWidth() - 20.0f, h * 0.099f);
    // v0.7.8: same backdrop as every lane; the outline appears on hover only.
    PnordeLaneVisual::laneBackdrop(g, body, theme.paper, accent, chordHoverFade);
    const bool colourful = PnordeChordColour::on();       // v0.23.0: the whole wheel in the header, every chord in its own colour
    g.setColour(chordHue(processor.isHostPlaying() ? processor.getChordLaneCurrentStep() : -1));
    g.fillRoundedRectangle(workLeft() + 25.0f, top - h * 0.005f, 4.0f,
                           h * 0.085f, 2.0f);
    // Same filled, theme-coloured SET LANE LENGTH control as the other lanes.
    const auto length = chordLengthBox();
    if (colourful) g.setGradientFill(chordWheel(0.93f, false)); else g.setColour(accent.withAlpha(0.93f));
    g.fillRoundedRectangle(length, 6.0f);
    g.setColour(colourful ? juce::Colours::white.withAlpha(0.45f) : accent.brighter(0.28f)); g.drawRoundedRectangle(length, 6.0f, 1.3f);

    const int len = processor.getChordLaneLength();
    const int current = processor.getChordLaneCurrentStep();
    const float progress = processor.getChordLaneProgress();
    // The CHORD lane intentionally has no separate hovered-cell index member.
    // Read the cursor once for this GUI paint pass, then test each cell's bounds.
    // This avoids requiring mouseMove() bookkeeping and never touches audio state.
    const auto mousePosition = mousePoint;
    for (int local = 0; local < visibleSteps; ++local)
    {
        const int step = chordPage * visibleSteps + local;
        if (step >= PolyrhythmMIDIProcessor::maxSteps) break;
        const auto bounds = chordCell(local);
        if (!pnordeTouches(g, columnArea(bounds, top))) continue;
        g.setColour(pnordeStepColumnBackground(theme.paper, accent, step));
        g.fillRoundedRectangle(juce::Rectangle<float>(bounds.getX() - 3.0f,
            top + h * 0.016f, stepStride() - 2.0f, h * 0.074f), PnordeStyle::stripRadius);
        const bool inRange = step < len;
        const int notes = inRange ? processor.getChordNoteCount(step) : 0;
        const bool active = inRange && step == current && processor.isHostPlaying();
        PnordeLaneVisual::auxCell(g, bounds, theme.paper, notes > 0 ? chordHue(step) : accent,
            inRange, notes > 0, active, bounds.contains(mousePosition), progress,
            false);                                        // v0.23.0: the moving bar is drawn on top (paintChordLaneForeground)
    }
}

// Matches the springing end-marker geometry of standard PNORDE lanes.
// The movement is updated on the GUI timer, never on the MIDI thread.
static void pnordeDrawIndependentEndMarker(juce::Graphics& g, float x,
    float top, float height, juce::Colour colour)
{
    const float y = top + height * 0.025f;
    g.setColour(colour.brighter(0.65f).withAlpha(0.95f));
    g.fillRoundedRectangle(x-2.0f, top + height * 0.039f,
        4.0f, height*0.051f, 1.7f);
    juce::Path triangle;
    triangle.addTriangle(x-7.0f,y-5.0f,x+7.0f,y-5.0f,x,y+7.0f);
    g.setColour(colour.brighter(0.20f));
    g.fillPath(triangle);
}

// v0.11.0: every lane header has a small drop-down button. It opens the same
// menu as a right-click, so nothing is hidden behind the right mouse button.
juce::Rectangle<float> PolyrhythmMIDIEditor::laneMenuButton(int row) const noexcept
{
    const float h = static_cast<float>(getHeight());
    return { workLeft() + 187.0f, row == lanes + 2 ? strumTop() + h * 0.030f : visualLaneTop(row) + h * 0.002f, 19.0f, 19.0f };
}
// Does this lane have a menu button right now?
bool PolyrhythmMIDIEditor::laneMenuShown(int row) const
{
    return row == lanes + 2 ? processor.getChordLaneShown() && processor.getStrumShown() : rowVisible(row);
}
// Which menu button is under the mouse, -1 = none.
int PolyrhythmMIDIEditor::laneMenuAt(juce::Point<float> point) const
{
    if (point.y < getHeight() * 0.110f || point.y >= getHeight() * 0.918f) return -1;
    for (int row = 0; row < PolyrhythmMIDIProcessor::visualLaneCount + 1; ++row)
        if (laneMenuShown(row) && laneMenuButton(row).contains(point)) return row;
    return -1;
}
// The three choices next to CHORD: chord first, melody first, both.
juce::Rectangle<float> PolyrhythmMIDIEditor::chordModeBox(int mode) const noexcept
{
    const float h = static_cast<float>(getHeight());
    return { workLeft() + 47.0f + 53.0f * static_cast<float>(mode), chordLaneTop() + h * 0.0245f, 53.0f, h * 0.0215f };
}
// v0.20.0: the length of the CHORD lane. With BOTH it makes room for the VOLUME slider below it.
juce::Rectangle<float> PolyrhythmMIDIEditor::chordLengthBox() const noexcept
{
    const float h = static_cast<float>(getHeight());
    return { workLeft() + 47.0f, chordLaneTop() + h * 0.049f, restoreShown() ? 56.0f : 100.0f, h * (processor.getChordPlayMode() == 1 ? 0.0185f : 0.034f) };
}
// v0.20.0 VOLUME of the chords: only there while chords and melody play together. Called whenever something
// may have changed it (a click, UNDO, a song or a Quick Program that was opened), and by the timer.
void PolyrhythmMIDIEditor::refreshChordFader()
{
    const bool shown = processor.getChordLaneShown() && processor.getChordPlayMode() == 1;
    chordFader.setValue(processor.getChordVolume());
    if (shown == chordFader.isVisible()) return;
    placeChordFader();
    chordFader.setVisible(shown);
    repaint(juce::Rectangle<float>(workLeft() + 30.0f, chordLaneTop(), 230.0f, getHeight() * 0.1f).toNearestInt());
}
// At the bottom of the header, in the part of the window that scrolls.
void PolyrhythmMIDIEditor::placeChordFader()
{
    const float h = static_cast<float>(getHeight()), top = chordLaneTop() + scrollY - h * 0.110f;
    chordFader.setBounds(juce::Rectangle<float>(workLeft() + 47.0f, top + h * 0.0692f, 159.0f, h * 0.0175f).toNearestInt());
}
// Which one is active.
int PolyrhythmMIDIEditor::chordMode() const noexcept { return processor.getChordPlayMode() == 1 ? 2 : processor.getChordPriority() ? 0 : 1; }
// Choose one.
void PolyrhythmMIDIEditor::setChordMode(int mode)
{
    beginEdit();
    processor.setChordPlayMode(mode == 2 ? 1 : 0);
    if (mode < 2) processor.setChordPriority(mode == 0);
    finishEdit();
    refreshChordFader();
    repaint();
}
// The menu of a lane.
void PolyrhythmMIDIEditor::openLaneMenu(int row)
{
    if (row == lanes) showProgramLaneMenu();
    else if (row == lanes + 1) showChordLaneMenu();
    else if (row == lanes + 2) showStrumLaneMenu();
    else showLaneDirectionMenu(row);
}
// Under the two dials: what they are (or the page, when a lane has several).
void PolyrhythmMIDIEditor::paintLaneCaptions(juce::Graphics& g, float top, int page, int length, int timing) const
{
    const float h = static_cast<float>(getHeight());
    const int pages = (length - 1) / juce::jmax(1, visibleSteps) + 1, y = juce::roundToInt(top + h * 0.072f), high = juce::roundToInt(h * 0.014f);
    if (!g.clipRegionIntersects({ juce::roundToInt(clockStartX()) - 12, y - 3, 170, high + 6 })) return;       // v0.24.0
    PnordeText::draw(g, pages > 1 ? "PAGE " + juce::String(page + 1) + "/" + juce::String(pages) : juce::String("SPEED"),
                     juce::roundToInt(clockStartX()), y, 75, high, juce::Justification::centred);
    const char* words[] { "STRAIGHT", "TRIPLET", "DOTTED" };
    PnordeText::draw(g, words[juce::jlimit(0, 2, timing)], juce::roundToInt(timingStartX()) - 6, y, 66, high, juce::Justification::centred);
}
// Those buttons.
void PolyrhythmMIDIEditor::paintLaneMenuButtons(juce::Graphics& g)
{
    const float h = static_cast<float>(getHeight());
    const auto& theme = themes[themeIndex];
    const auto colours = pnordeNormalLaneColours(theme);
    chordPalette.use(PnordeLaneVisual::accent(theme, true));
    juce::Graphics::ScopedSaveState guard(g);
    g.reduceClipRegion(0, juce::roundToInt(h * 0.110f), getWidth(), juce::roundToInt(h * 0.808f));
    for (int row = 0; row < PolyrhythmMIDIProcessor::visualLaneCount + 1; ++row)
    {
        if (!laneMenuShown(row)) continue;
        const auto box = laneMenuButton(row);
        if (!pnordeTouches(g, box.expanded(2.0f))) continue;
        const auto accent = row == lanes + 2 ? PnordeLaneVisual::strum(theme, processor.getStrumLinked()) : row == lanes + 1 ? (PnordeChordColour::on() ? chordPalette.at(1.0f) : PnordeLaneVisual::accent(theme, true)) : row == lanes ? PnordeLaneVisual::accent(theme, false) : colours[static_cast<size_t>(row)];
        const bool over = box.contains(mousePoint);
        const auto face = theme.paper.interpolatedWith(accent, over ? 0.90f : 0.20f);
        g.setColour(face); g.fillRect(box);
        g.setColour(accent.withAlpha(over ? 1.0f : 0.70f)); g.drawRect(box, 1.0f);
        juce::Path arrow;
        const auto c = box.getCentre();
        arrow.startNewSubPath(c.x - 4.0f, c.y - 2.0f); arrow.lineTo(c.x, c.y + 2.5f); arrow.lineTo(c.x + 4.0f, c.y - 2.0f);
        g.setColour(over ? PnordeStyle::readableOn(face, juce::Colours::white) : theme.ink.withAlpha(0.85f));
        g.strokePath(arrow, juce::PathStrokeType(1.7f));
    }
}

// v0.23.0: the notes on top of the plain chord as stripes at its lower edge, each in the colour of its own note. A
// dissonant chord also has a brighter edge.
void PolyrhythmMIDIEditor::paintChordNotes(juce::Graphics& g, juce::Rectangle<float> bounds, const PnordeChordColour::Look& look, float darkness)
{
    if (look.tension > 0.15f)
    {
        const auto light = chordPalette.of(look).interpolatedWith(juce::Colours::white, 0.35f + 0.35f * look.tension);
        if (glowOn()) PnordeLights::outline(g, bounds.expanded(1.0f), light, 0.25f + 0.55f * look.tension, darkness);
        g.setColour(light.withAlpha(0.35f + 0.60f * look.tension));
        g.drawRoundedRectangle(bounds.reduced(0.6f), PnordeStyle::cellRadius, 1.0f + look.tension);
    }
    if (look.stripes == 0) return;
    auto line = bounds.reduced(2.5f, 2.0f); line = line.removeFromBottom(juce::jlimit(3.0f, 5.0f, bounds.getHeight() * 0.13f));
    g.setColour(juce::Colours::black.withAlpha(0.62f)); g.fillRect(line.expanded(1.0f));
    const float wide = line.getWidth() / static_cast<float>(look.stripes);
    for (int i = 0; i < look.stripes; ++i)
    {
        g.setColour(chordPalette.of(look.stripe[static_cast<size_t>(i)]).brighter(0.2f));
        g.fillRect(line.withX(line.getX() + wide * static_cast<float>(i)).withWidth(wide - (i + 1 < look.stripes ? 1.0f : 0.0f)));
    }
}
// v0.23.0: the bar that moves through the playing chord, the same as in the other lanes.
void PolyrhythmMIDIEditor::paintChordBar(juce::Graphics& g, juce::Rectangle<float> bounds, juce::Colour hue, float darkness)
{
    const float phase = juce::jlimit(0.0f, 1.0f, processor.getChordLaneProgress());
    const bool still = PnordeAccess::now().calm;                         // v0.23.1
    const float led = still ? 0.30f : std::exp(-8.0f * phase), shimmer = still ? 0.5f : PnordeLights::shimmer(phase, lanes + 1, 1.0);
    PnordeLights::outline(g, bounds.expanded(1.5f), hue, juce::jlimit(0.0f, 1.0f, 0.42f + led * 0.44f + 0.12f * shimmer), darkness);
    PnordeStyle::brackets(g, bounds.expanded(3.5f + 2.5f * led), hue.interpolatedWith(juce::Colours::white, 0.30f + 0.40f * led)
        .withAlpha(juce::jlimit(0.0f, 1.0f, 0.55f + 0.45f * led)), juce::jmin(7.0f, bounds.getWidth() * 0.30f), 1.5f);
    g.setColour(hue.interpolatedWith(juce::Colours::white, 0.40f + 0.42f * led).withAlpha(0.48f + 0.45f * shimmer));
    g.fillRect(bounds.getX() + 2.0f, bounds.getY() + 1.0f, juce::jmax(1.0f, bounds.getWidth() * phase - 4.0f), 2.0f);
    if (animationsOn()) PnordeStyle::laser(g, bounds, phase, hue, 0.55f + 0.45f * led);
}

// Notes, ropes and marks on top of the chord cells.
void PolyrhythmMIDIEditor::paintChordLaneForeground(juce::Graphics& g)
{
    // Draw glyphs and markers AFTER darkness, as the ordinary lanes do.
    const float h = static_cast<float>(getHeight());
    const float top = chordLaneTop();
    if (top + h * 0.105f < h * 0.110f || top > h * 0.918f) return;
    juce::Graphics::ScopedSaveState guard(g);
    g.reduceClipRegion(0, juce::roundToInt(h * 0.110f), getWidth(),
                       juce::roundToInt(h * 0.808f));
    const auto& theme = themes[themeIndex];
    const auto accent = PnordeLaneVisual::accent(theme, true);
    const float darkness = PnordeLaneVisual::darkness(processor);
    const auto readable = PnordeLaneVisual::title(accent, theme.paper, darkness);
    g.setFont(laneLabelFont(h * 0.018f));
    const bool colourful = PnordeChordColour::on();
    const juce::Rectangle<int> keyBox(juce::roundToInt(workLeft() + 39.0f), juce::roundToInt(top), 145, juce::roundToInt(h * 0.024f));
    // v0.25.0: numerals say nothing without their key, so it stands beside the name of the lane: "CHORD  KEY C"
    const auto keyFont = font(juce::jmin(11.0f, h * 0.0118f), true);
    const auto keyText = PnordeNumerals::on() ? "KEY " + laneKeyWords() : juce::String();
    const int keyWide = keyText.isEmpty() ? 0 : juce::roundToInt(juce::GlyphArrangement::getStringWidth(keyFont, keyText)) + 7;
    const auto titleBox = keyBox.withTrimmedRight(keyWide);
    if (keyWide > 0)
    {
        juce::Graphics::ScopedSaveState beside(g);
        const float word = juce::GlyphArrangement::getStringWidth(g.getCurrentFont(), "CHORD");
        g.setFont(keyFont); g.setColour(readable.withAlpha(0.86f));
        PnordeText::draw(g, keyText, titleBox.withX(juce::roundToInt(titleBox.toFloat().getCentreX() + word * 0.5f) + 7).withWidth(keyWide + 4), juce::Justification::centredLeft);
    }
    if (!colourful) PnordeLaneVisual::drawTitle(g, "CHORD", titleBox, accent, theme.paper, darkness, processor.getExperimentalLightsEnabled());
    else
    {   // v0.23.0
        const auto word = juce::String("CHORD");
        const float wide = juce::GlyphArrangement::getStringWidth(g.getCurrentFont(), word), left = titleBox.toFloat().getCentreX() - wide * 0.5f;
        chordPalette.use(accent);
        const auto wheel = [&](float strength) { return chordPalette.rainbow(left, left + wide, [&](juce::Colour c) { return PnordeLaneVisual::title(c, theme.paper, darkness).withAlpha(strength); }); };
        if (const float glow = PnordeVisualPolicy::emission(theme.paper.getPerceivedBrightness(), darkness); processor.getExperimentalLightsEnabled() && glow > 0.10f)
        {
            g.setGradientFill(wheel(0.25f * glow));
            for (int dx : { -1, 1 }) PnordeText::draw(g, word, titleBox.translated(dx, 0), juce::Justification::centred);
        }
        g.setGradientFill(wheel(0.99f)); PnordeText::draw(g, word, titleBox, juce::Justification::centred);
    }
    // v0.11.0: who plays, as one switch: CHORDS | MELODY | BOTH.
    const char* modeNames[] { "CHORDS", "MELODY", "BOTH" };
    for (int mode = 0; mode < 3; ++mode)
    {
        const auto box = chordModeBox(mode);
        const bool on = chordMode() == mode, over = box.contains(mousePoint);
        const auto here = colourful ? chordPalette.at((box.getCentreX() - workLeft() - 40.0f) / 166.0f) : accent;      // v0.23.0
        const auto face = on ? here.withAlpha(0.95f) : theme.paper.interpolatedWith(here, over ? 0.34f : 0.12f);
        g.setColour(face); g.fillRect(box.reduced(0.75f));
        if (colourful) { g.setGradientFill(chordWheel(on ? 0.95f : over ? 0.34f : 0.12f, false)); g.fillRect(box.reduced(0.75f)); }
        g.setColour(on ? here.brighter(0.4f) : here.withAlpha(over ? 0.95f : 0.55f));
        if (colourful && !on) g.setGradientFill(chordWheel(over ? 0.95f : 0.65f, false));
        g.drawRect(box.reduced(0.75f), 1.0f);
        g.setColour(on ? PnordeStyle::readableOn(face, juce::Colours::white) : readable.withAlpha(over ? 1.0f : 0.8f));
        if (colourful && !on) g.setGradientFill(chordPalette.rainbow(workLeft() + 40.0f, workLeft() + 206.0f, [&](juce::Colour c) { return PnordeStyle::readableOn(theme.paper.interpolatedWith(c, over ? 0.34f : 0.12f), c, 5.0f); }));
        g.setFont(font(juce::jmin(10.5f, h * 0.0112f), on));
        PnordeText::draw(g, modeNames[mode], box.toNearestInt(), juce::Justification::centred);
    }
    const auto length = chordLengthBox();
    if (processor.getExperimentalLightsEnabled() && processor.getDarknessPercent() > 0)
    {
        if (colourful) g.setGradientFill(chordWheel(0.93f, false)); else g.setColour(accent.withAlpha(0.93f));
        g.fillRoundedRectangle(length, 6.0f);
        g.setColour(colourful ? juce::Colours::white.withAlpha(0.45f) : accent.brighter(0.28f));
        g.drawRoundedRectangle(length, 6.0f, 1.3f);
    }
    g.setColour(PnordeStyle::readableOn((colourful ? chordPalette.at(0.45f) : accent).withAlpha(0.93f), juce::Colours::white));
    g.setFont(font(juce::jmin(h * 0.020f, length.getHeight() * 0.80f), true));
    PnordeText::draw(g, juce::String(processor.getChordLaneLength()),
        length.toNearestInt(), juce::Justification::centred);
    paintChordSwitches(g, colourful ? chordPalette.at(0.72f) : accent);      // v0.25.1

    const int len = processor.getChordLaneLength();
    const int start = processor.getChordLaneStart();
    const int current = processor.getChordLaneCurrentStep();
    const bool activeTransport = processor.isHostPlaying();
    const auto auxGlow = [&](juce::Rectangle<float> b)
    { const float r = glowReach(b.getWidth(), true) * 2.0f; return juce::Rectangle<float>(r, r).withCentre(b.getCentre()); };
    for (int i = 0; i < visibleSteps; ++i)
    {
        const int step = chordPage * visibleSteps + i;
        const auto bounds = chordCell(i);
        if (step >= PolyrhythmMIDIProcessor::maxSteps) break;
        if (!pnordeTouches(g, columnArea(bounds, top).getUnion(auxGlow(bounds)))) continue;
        const bool inRange = step < len;
        const bool active = inRange && step == current && activeTransport;
        const int notes = inRange ? processor.getChordNoteCount(step) : 0;
        const auto look = notes > 0 && colourful ? chordLookOf(step) : PnordeChordColour::Look {};      // v0.23.0
        const auto hue = look.valid ? chordPalette.of(look) : accent;
        PnordeLaneVisual::reilluminate(g, bounds, theme.paper, hue, darkness,
            inRange, notes > 0, active, processor.getChordLaneProgress(),
            animationsOn(), glowOn(),
            processor.getHypnosis() / 100.0f);
        if (look.valid) paintChordNotes(g, bounds, look, darkness);
        if (active) paintChordBar(g, bounds, hue, darkness);
        g.setColour(PnordeLaneVisual::number(accent, darkness, active)
            .withAlpha(inRange ? 1.0f : 0.36f));
        g.setFont(PnordeFonts::mono(juce::jmin(h * 0.0143f,
            (bounds.getWidth() - 4.0f) / (0.61f * 3.0f)), active));
        PnordeText::draw(g, juce::String(step + 1), juce::Rectangle<int>(
            juce::roundToInt(bounds.getX()), juce::roundToInt(top + h * 0.025f),
            juce::roundToInt(bounds.getWidth()), juce::roundToInt(h * 0.019f)),
            juce::Justification::centred);
        g.setColour(!inRange ? readable.withAlpha(0.48f)
            : look.valid ? PnordeStyle::readableOn(hue.brighter(0.54f).interpolatedWith(hue, 0.30f), juce::Colours::black, 6.0f)
            : PnordeLaneVisual::valueText(theme.paper, theme.ink, darkness, notes > 0));
        // Chord detection is visual only. An exact, transformed MIDI chord
        // drives the compact symbol. Unknown jazz clusters retain an N label.
        juce::String cellText = !inRange ? "--" : "OFF";
        if (inRange && notes > 0)
        {
            const auto& chordName = shownChordLabel(step);
            cellText = juce::String::fromUTF8(chordName.c_str());
        }
        const float symbolSize = cellText.length() >= 9 ? h * 0.0105f
            : cellText.length() >= 7 ? h * 0.0115f
            : PnordeNumerals::on() && cellText.length() <= 5 && notes > 0 ? h * 0.0156f : h * 0.0132f;      // v0.25.0: small letters like "ii" need a bit more
        g.setFont(pnordeChordSymbolFont(symbolSize));
        PnordeText::fitted(g, cellText, (stripShown(PnordeMutate::chordTarget, step) ? roomForWords(PnordeMutate::chordTarget, step, bounds) : look.stripes > 0 ? bounds.withTrimmedBottom(3.0f) : bounds).toNearestInt(),
            juce::Justification::centred, 1, 0.52f);
        if (inRange && step == start && step != processor.getLaneBegin(lanes + 1))
        {
            // Tiny play arrow and vertical start rail.
            const float x = bounds.getX() - 2.0f;
            const float y = bounds.getY() - h * 0.016f;
            g.setColour(readable);
            g.fillRoundedRectangle(x, y, 2.4f, bounds.getBottom() - y, 1.0f);
            juce::Path arrow;
            arrow.addTriangle(x + 3.0f, y - 3.0f,
                              x + 3.0f, y + 3.0f, x + 9.0f, y);
            g.fillPath(arrow);
        }

    }
    if ((len - 1)/visibleSteps == chordPage)
    {
        const int local = (len - 1) - chordPage * visibleSteps;
        pnordeDrawIndependentEndMarker(g,
            chordMarkerX < 0 ? chordCell(local).getRight()+4.0f : chordMarkerX,
            top, h, accent);
    }
    const int lastPage = (len - 1) / visibleSteps;
    const auto pageButton = [&](float x, float y, float width, float height,
                                 const juce::String& title, bool enabled,
                                 juce::Colour colour, bool neutral)
    {
        const juce::Rectangle<float> bounds(x, y, width, height);
        pnordePaintPageFace(g, bounds.reduced(0.9f), title, enabled, colour, theme, neutral,
                            bounds.contains(mousePoint));
    };
    pageButton(workLeft() + 210.0f, top + h * 0.010f, 30.0f, h * 0.029f,
               "-", len > 16, theme.coral, false);
    pageButton(workLeft() + 210.0f, top + h * 0.051f, 30.0f, h * 0.034f,
               "<", chordPage > 0, accent, true);
    pageButton(pageStartX(), top + h * 0.010f, 34.0f, h * 0.029f,
               "+", len < PolyrhythmMIDIProcessor::maxSteps, theme.sage, false);
    pageButton(pageStartX(), top + h * 0.051f, 34.0f, h * 0.034f,
               ">", chordPage < lastPage, accent, true);
    g.setColour(readable);
    g.setFont(font(h * 0.011f, true));
    paintLaneCaptions(g, top, chordPage, len, processor.getChordLaneTiming());
}

// The PROGRAM lane.
void PolyrhythmMIDIEditor::paintProgramLane(juce::Graphics& g)
{
    if (!processor.getProgramLaneEnabled()) return;
    const int h = getHeight(), w = getWidth();
    const float top = programLaneTop();
    if (top + h * 0.103f < h * 0.110f || top > h * 0.918f) return;
    juce::Graphics::ScopedSaveState clipped(g);
    g.reduceClipRegion(0, juce::roundToInt(h * 0.110f), w,
                       juce::roundToInt(h * 0.808f));
    const auto& t = themes[themeIndex];
    const auto colour = PnordeLaneVisual::accent(t, false);
    // Match the fixed lane rail, body, length-control and columns exactly.
    const auto laneBody = juce::Rectangle<float>(workLeft() + 15.0f,
        top - h * 0.012f, workWidth() - 20.0f, h * 0.099f);
    PnordeLaneVisual::laneBackdrop(g, laneBody, t.paper, colour, programHoverFade);
    g.setColour(colour);
    g.fillRoundedRectangle(workLeft() + 25.0f, top - h * 0.005f,
                           4.0f, h * 0.085f, 2.0f);
    const juce::Rectangle<float> length(workLeft() + 47.0f,
                                         top + h * 0.049f, 137.0f, h * 0.034f);
    // The PROGRAM length control receives the same luminous fill treatment
    // as the coloured lane length boxes, with visible bloom in both themes.
    // v0.7.8: identical to the standard lanes' length box.
    g.setColour(colour.withAlpha(0.93f)); g.fillRoundedRectangle(length, 6.0f);
    g.setColour(colour.brighter(0.28f)); g.drawRoundedRectangle(length, 6.0f, 1.3f);

    const int lengthValue = processor.getProgramLaneLength();
    const int current = processor.getProgramLaneCurrentStep();
    const float progress = processor.getProgramLaneProgress();
    for (int i = 0; i < visibleSteps; ++i)
    {
        const int index = programLanePage * visibleSteps + i;
        const auto bounds = programLaneCell(i);
        if (!pnordeTouches(g, columnArea(bounds, top))) continue;
        g.setColour(pnordeStepColumnBackground(t.paper, colour, index));
        g.fillRoundedRectangle(juce::Rectangle<float>(bounds.getX() - 3.0f,
            top + h * 0.016f, stepStride() - 2.0f, h * 0.074f), PnordeStyle::stripRadius);

        const int target = index < lengthValue
            ? processor.getProgramLaneValue(storedProgramStepAt(index)) : 0;
        const bool active = index == current && processor.isHostPlaying();
        const bool hovered = i == programHoverStep;
        const bool alert = active && target > 0 && progress > 0.65f;
        // An ordinary playhead step is bright, irrespective of whether it
        // contains a change; the pending change receives extra-wide bloom.
        PnordeLaneVisual::auxCell(g, bounds, t.paper, colour,
            index < lengthValue, target > 0, active, hovered, progress,
            animationsOn());
        if (alert && animationsOn())
        {
            // sin() calculates with double precision; explicitly convert its
            // visual-only result to a float after calculation.
            const float flash = 0.60f + 0.40f * static_cast<float>(std::abs(std::sin(pulse * 5.2)));
            g.setColour(colour.withAlpha(0.18f * flash));
            g.fillRoundedRectangle(bounds.expanded(13.0f), 14.0f);
            g.setColour(colour.withAlpha(0.49f * flash));
            g.fillRoundedRectangle(bounds.expanded(5.0f), 9.0f);
        }
    }
}

// The final text pass is shared with other lane titles/step numbers. Text is
// always legible in light/dark modes; unlike the old PROGRAM overlay, it does
// NOT draw opaque white backing panels above the darkness layer.
void PolyrhythmMIDIEditor::paintProgramLaneForeground(juce::Graphics& g)
{
    if (!processor.getProgramLaneEnabled()) return;
    const int h = getHeight(), w = getWidth();
    const float top = programLaneTop();
    if (top + h * 0.103f < h * 0.110f || top > h * 0.918f) return;
    juce::Graphics::ScopedSaveState clipped(g);
    g.reduceClipRegion(0, juce::roundToInt(h * 0.110f), w,
                       juce::roundToInt(h * 0.808f));
    const auto& t = themes[themeIndex];
    const auto colour = PnordeLaneVisual::accent(t, false);
    const float darkness = PnordeLaneVisual::darkness(processor);
    const auto readable = PnordeLaneVisual::title(colour, t.paper, darkness);
    g.setFont(laneLabelFont(h * 0.018f));
    PnordeLaneVisual::drawTitle(g, "PROGRAM",
        {juce::roundToInt(workLeft() + 39.0f), juce::roundToInt(top), 156,
         juce::roundToInt(h * 0.024f)}, colour, t.paper, darkness,
        processor.getExperimentalLightsEnabled());
    // The lane's visible ON/OFF control now determines whether program
    // changes are sequenced. There is no redundant AUTO/MANUAL mode label.
    const juce::Rectangle<float> length(workLeft() + 47.0f,
        top + h * 0.049f, 137.0f, h * 0.034f);
    // Important: in DARKNESS mode the large dimming pass occurs AFTER the
    // ordinary paintProgramLane() call. Refill the length box HERE, in the
    // final light pass, just like every other lane's neon length box.
    if (processor.getExperimentalLightsEnabled() &&
        processor.getDarknessPercent() > 0)
    {
        g.setColour(colour.withAlpha(0.93f));
        g.fillRoundedRectangle(length, 6.0f);
        g.setColour(colour.brighter(0.28f));
        g.drawRoundedRectangle(length, 6.0f, 1.3f);
    }
    g.setColour(PnordeStyle::readableOn(colour.withAlpha(0.93f), juce::Colours::white));
    g.setFont(font(h * 0.020f, true));
    PnordeText::draw(g, juce::String(processor.getProgramLaneLength()),
        length.toNearestInt(), juce::Justification::centred);
    const int lengthValue = processor.getProgramLaneLength();
    const int current = processor.getProgramLaneCurrentStep();
    for (int i = 0; i < visibleSteps; ++i)
    {
        const int index = programLanePage * visibleSteps + i;
        const auto bounds = programLaneCell(i);
        const float glow = glowReach(bounds.getWidth(), true) * 2.0f;
        if (!pnordeTouches(g, columnArea(bounds, top).getUnion(juce::Rectangle<float>(glow, glow).withCentre(bounds.getCentre())))) continue;
        const int target = index < lengthValue
            ? processor.getProgramLaneValue(storedProgramStepAt(index)) : 0;
        const bool active = index == current && processor.isHostPlaying();
        const bool hovered = i == programHoverStep;
        PnordeLaneVisual::reilluminate(g, bounds, t.paper, colour, darkness,
            index < lengthValue, target > 0, active,
            processor.getProgramLaneProgress(), animationsOn(),
            glowOn(), processor.getHypnosis() / 100.0f);
        // A pending PROGRAM change emits a wide, high-contrast warning ring.
        // It belongs to the foreground light pass, so darkness cannot hide it.
        if (active && target > 0 && animationsOn()
            && processor.getProgramLaneProgress() > 0.65f)
        {
            // As above, make the animation-only double-to-float conversion explicit.
            const float flicker = 0.65f + 0.35f * static_cast<float>(std::abs(std::sin(pulse * 6.1)));
            g.setColour(colour.brighter(0.6f).withAlpha(0.31f * flicker));
            g.drawRoundedRectangle(bounds.expanded(11.0f), 13.0f, 5.0f);
            g.setColour(colour.brighter(0.9f).withAlpha(0.94f * flicker));
            g.drawRoundedRectangle(bounds.expanded(3.0f), 7.0f, 2.6f);
        }
        if (active || hovered)
        {
            g.setColour(colour.brighter(0.6f).withAlpha(active ? 0.95f : 0.72f));
            g.drawRoundedRectangle(bounds.expanded(2.0f), 7.0f,
                                   active ? 2.4f : 1.4f);
            if (active)
            {
                const float progress = juce::jlimit(0.0f, 1.0f,
                    processor.getProgramLaneProgress());
                g.fillRoundedRectangle(bounds.getX() + 3.0f,
                    bounds.getBottom() - 6.0f,
                    juce::jmax(1.0f, (bounds.getWidth() - 6.0f) * progress),
                    3.0f, 1.5f);
            }
        }
        g.setColour(PnordeLaneVisual::number(colour, darkness, active || hovered));
        g.setFont(PnordeFonts::mono(juce::jmin(h * 0.0143f,
            (bounds.getWidth() - 4.0f) / (0.61f * 3.0f)), active));
        PnordeText::draw(g, juce::String(index + 1), juce::Rectangle<int>(
            juce::roundToInt(bounds.getX()), juce::roundToInt(top + h * 0.025f),
            juce::roundToInt(bounds.getWidth()), juce::roundToInt(h * 0.019f)),
            juce::Justification::centred);
        g.setColour(index >= lengthValue ? readable.withAlpha(0.50f)
            : PnordeLaneVisual::valueText(t.paper, t.ink, darkness, target > 0));
        g.setFont(font(h * 0.0135f, true));
        PnordeText::draw(g, index >= lengthValue ? "--" : target > 0
            ? "P" + juce::String(target) : "OFF",
            bounds.toNearestInt(), juce::Justification::centred);
        if (index == processor.getProgramLaneStart() && index != processor.getLaneBegin(lanes))
        {
            const float x = bounds.getX() - 2.5f;
            const float y = bounds.getY() - h * 0.016f;
            g.setColour(readable);
            g.fillRoundedRectangle(x, y, 2.4f, bounds.getBottom() - y, 1.0f);
            juce::Path arrow;
            arrow.addTriangle(x + 3.0f, y - 3.0f,
                              x + 3.0f, y + 3.0f, x + 9.0f, y);
            g.fillPath(arrow);
        }

    }
    // PROGRAM pagination matches the other lanes, with neon filled controls.
    // Clock/timing are real draggable dials (laid out in resized()).
    if ((lengthValue-1)/visibleSteps == programLanePage)
    {
        const int local=(lengthValue-1)-programLanePage*visibleSteps;
        pnordeDrawIndependentEndMarker(g,
            programMarkerX < 0 ? programLaneCell(local).getRight()+4.0f : programMarkerX,
            top, static_cast<float>(h), colour);
    }
    const int lastPage = (lengthValue - 1) / visibleSteps;
    const auto drawPageAction = [&](float x, float y, int width, float height,
                                    const juce::String& symbol, bool enabled,
                                    juce::Colour actionColour, bool neutral)
    {
        const juce::Rectangle<float> button(x, y, static_cast<float>(width), height);
        pnordePaintPageFace(g, button.reduced(0.9f), symbol, enabled, actionColour, t, neutral,
                            button.contains(mousePoint));
    };
    drawPageAction(workLeft() + 210.0f, top + h * 0.010f, 30,
        h * 0.029f, "-", lengthValue > 16, t.coral, false);
    drawPageAction(workLeft() + 210.0f, top + h * 0.051f, 30,
        h * 0.034f, "<", programLanePage > 0, colour, true);
    drawPageAction(pageStartX(), top + h * 0.010f, 34,
        h * 0.029f, "+", lengthValue < PolyrhythmMIDIProcessor::maxSteps, t.sage, false);
    drawPageAction(pageStartX(), top + h * 0.051f, 34,
        h * 0.034f, ">", programLanePage < lastPage, colour, true);
    g.setColour(readable);
    g.setFont(font(h * 0.011f, true));
    paintLaneCaptions(g, top, programLanePage, lengthValue, processor.getProgramLaneTiming());
}

// Everything that must be on top: playheads, lights, drag pictures, HPPD.
void PolyrhythmMIDIEditor::paintOverChildren(juce::Graphics& g)
{
    paintOverLanes(g);
    if (paintPart == PnordeLayers::front) return;        // v0.24.0: the rest belongs to the layer on top
    // v0.13.0: SHOW ME AROUND explains what was drawn just now, so it comes last.
    if (auto* shown = dynamic_cast<PnordeGuide*>(guide.get()); shown != nullptr && shown->isVisible()) shown->paintLast(g);
    // v0.13.1: and a message lies over everything.
    if (noticeOpen()) if (auto* card = dynamic_cast<PnordeNotice*>(notice.get())) card->paintLast(g);
    if (paintPart == everything && motion.on) cursor.paint(g, themes[themeIndex].teal);      // v0.24.0: the brackets around what the mouse is over
}
// Everything of the lanes that lies over their controls: lights, names, handles, the dimmer.
void PolyrhythmMIDIEditor::paintOverLanes(juce::Graphics& g)
{
    // Stops the paint clock however this function returns.
    if (paintPart != PnordeLayers::top) uiCost.childrenDone();
    if (paintPart == PnordeLayers::front) return;        // v0.24.0: the lights are a layer of their own
    struct PaintDone { PnordeUiCost& c; bool all; ~PaintDone() { if (all) c.paintFinished(); } } paintDone { uiCost, paintPart == everything };
    juce::Graphics::ScopedSaveState restoreAll(g);
    keepWindowsClear(g);
    if (paintPart == everything) { paintLights(g); paintHppdOver(g); }
    paintNames(g);
}
// Every window and card that is open in front of the lanes.
juce::RectangleList<int> PolyrhythmMIDIEditor::windowsInFront() const
{
    juce::RectangleList<int> list;
    // Editor-owned popup is drawn above the grid, with no transparent bleed.
    // v0.7.8: exclude only the PANEL. Excluding the full-window overlay
    // switched DARKNESS off behind every popup.
    if (popupOverlay != nullptr && popupOverlay->isVisible() && !windowGliding())
        list.add(popupOverlay->getPanelBounds().expanded(2));
    if (askBox.open() && askBox.getParentComponent() == this) list.add(askBox.box().expanded(1));       // v0.23.0
    if (ratchetCell != nullptr) list.add(ratchetCellBox().expanded(3));
    // v0.13.0: nor over the big chord picture, which may reach past its window.
    for (auto* child : getChildren())
        if (child->isVisible() && dynamic_cast<PnordeChordZoom*>(child) != nullptr) list.add(child->getBounds().withTrimmedRight(6).withTrimmedBottom(7));
    if (chordStrip != nullptr && chordStrip->isVisible()) list.add(chordStrip->getBounds());      // v0.14.0
    // Parent paintOverChildren is composited after its children. Never repaint
    // over the CallOutBox, including its border, even if it overlaps lanes.
    if (settingsCallout != nullptr)
        list.add(settingsCallout->getBounds());
    if (infoCallout != nullptr)
        list.add(infoCallout->getBounds());
    if (directionCallout != nullptr)
        list.add(directionCallout->getBounds());
    // TooltipWindow is an owned child in some hosts: protect its full opaque
    // rectangle from any subsequent foreground dimmer/HPPD pass.
    if (tooltipWindow.isShowing())
        list.add(tooltipWindow.getBounds());
    return list;
}
// The rest of what is drawn now stays out of all of them.
void PolyrhythmMIDIEditor::keepWindowsClear(juce::Graphics& g) const
{
    for (const auto& window : windowsInFront()) g.excludeClipRegion(window);
}
// DARKNESS over the lanes, and what shines through it all the time: the dials and the page buttons.
void PolyrhythmMIDIEditor::paintDimmer(juce::Graphics& g)
{
    const float darkness = processor.getDarknessPercent() / 100.0f;
    if (!processor.getExperimentalLightsEnabled() || darkness <= 0.001f) return;
    const auto& palette = themes[themeIndex];
    const auto colours = pnordeNormalLaneColours(palette);
    const int w = getWidth(), h = getHeight();
    juce::Graphics::ScopedSaveState laneClip(g);
    g.reduceClipRegion(0, juce::roundToInt(h * 0.110f), w,
                       juce::roundToInt(h * 0.808f));
    // v0.5.6.1: Restore the full-width v0.5.5 work-area dimmer.
    // v0.5.6 restricted it to the step grid; light-theme side panels
    // therefore stayed glaringly bright when DARKNESS was enabled.
    // Keep only the four kinds of interactive lane dropdowns and Macro
    // text editors clear. Exclusions apply ONLY to this darkness pass,
    // never to the step-light pass that follows.
    {
        juce::Graphics::ScopedSaveState dimmerClip(g);
        const int contentToEditorY = juce::roundToInt(h * 0.110f - scrollY);
        const auto protectControl = [&g, contentToEditorY](const juce::Component& control)
        {
            if (!control.isVisible()) return;
            auto bounds = control.getBounds();
            bounds.translate(0, contentToEditorY);
            if (!bounds.isEmpty()) g.excludeClipRegion(bounds);
        };
        for (int row = 0; row < lanes; ++row)
        {
            if (!rowVisible(row) || rowOutsideClip(g, row)) continue;
            const float top = rowTop(row);
            if (top > h * 0.918f || top + h * 0.105f < h * 0.110f)
                continue;
            // Only editable optional-lane labels punch through the darkness layer.
            if (renamingRow == row)
                protectControl(laneNameEditors[row]);
            // Do not cut a rectangular hole in the darkness for a round dial.
            // The circles/rings are rendered over the dark mask below.
            if (row >= 7)
            {
                const int slot = row - 7;
                protectControl(laneTypeSelect[slot]);
                protectControl(ccSelect[slot]);
                protectControl(learnCC[slot]);
                protectControl(cableCC[slot]);
                if (isMutate(row)) for (auto* c : std::initializer_list<const juce::Component*> { &mutateWhich, &mutateLockButton, &mutateReroll, &mutateBack }) protectControl(*c);
                // Preserve native Macro editing/caret visibility. The
                // editor's text must not be drawn a second time.
                protectControl(ccLabelEditors[slot]);
                if (deleteCC[slot].isMouseOver()) protectControl(deleteCC[slot]);
            }
        }
        if (deleteChord.isVisible() && deleteChord.isMouseOver()) protectControl(deleteChord);
        g.setColour(juce::Colours::black.withAlpha(darkness));
        g.fillRect(0, juce::roundToInt(h * 0.110f), w,
                   juce::roundToInt(h * 0.808f));
    }
    // Overlay only the two small luminous dial faces after darkness.
    // No excluded rectangular regions, no animated control bloom.
    for (int row = 0; row < lanes; ++row)
    {
        if (!rowVisible(row) || rowOutsideClip(g, row)) continue;
        const float top = rowTop(row);
        if (top > h * 0.918f || top + h * 0.105f < h * 0.110f) continue;
        const int translateY = juce::roundToInt(h * 0.110f - scrollY);
        const auto a = clockDials[row].getBounds();
        const auto b = timingDials[row].getBounds();
        if (g.clipRegionIntersects(a.translated(0, translateY).expanded(6))) clockDials[row].drawIllumination(g, (float)a.getX(), (float)(a.getY()+translateY));
        if (g.clipRegionIntersects(b.translated(0, translateY).expanded(6))) timingDials[row].drawIllumination(g, (float)b.getX(), (float)(b.getY()+translateY));
    }
    if (processor.getProgramLaneEnabled())
    {
        const int translateY = juce::roundToInt(h * 0.110f - scrollY);
        const auto clock = programClockDial.getBounds();
        const auto timing = programTimingDial.getBounds();
        programClockDial.drawIllumination(g, static_cast<float>(clock.getX()),
            static_cast<float>(clock.getY() + translateY));
        programTimingDial.drawIllumination(g, static_cast<float>(timing.getX()),
            static_cast<float>(timing.getY() + translateY));
    }
    if (processor.getChordLaneShown())
    {
        const int translateY = juce::roundToInt(h * 0.110f - scrollY);
        const auto clock = chordClockDial.getBounds();
        const auto timing = chordTimingDial.getBounds();
        chordClockDial.drawIllumination(g, static_cast<float>(clock.getX()),
            static_cast<float>(clock.getY() + translateY));
        chordTimingDial.drawIllumination(g, static_cast<float>(timing.getX()),
            static_cast<float>(timing.getY() + translateY));
        if (chordFader.isVisible()) chordFader.drawIllumination(g, static_cast<float>(chordFader.getX()), static_cast<float>(chordFader.getY() + translateY));
        if (strumClockDial.isVisible())
        {
            const auto sClock = strumClockDial.getBounds();
            const auto sTiming = strumTimingDial.getBounds();
            strumClockDial.drawIllumination(g, static_cast<float>(sClock.getX()),
                static_cast<float>(sClock.getY() + translateY));
            strumTimingDial.drawIllumination(g, static_cast<float>(sTiming.getX()),
                static_cast<float>(sTiming.getY() + translateY));
        }
    }
    // Page buttons are native children painted BEFORE the dimmer. Restore
    // crisp, low-cost neon faces AFTER it, without full-screen blur passes.
    for (int row = 0; row < lanes; ++row)
    {
        if (!rowVisible(row) || rowOutsideClip(g, row)) continue;
        const int translateY = juce::roundToInt(h * 0.110f - scrollY);
        const auto drawPage = [&](const PnordePageButton& btn, juce::Colour accent)
        {
            if (!btn.isVisible()) return;
            auto b = btn.getBounds().toFloat().translated(0.0f, (float) translateY).reduced(1.2f);
            if (b.getBottom() < h * 0.110f || b.getY() > h * 0.918f || !pnordeTouches(g, b.expanded(3.0f))) return;
            const float enabled = btn.isEnabled() ? 1.0f : 0.42f;
            const float hover = btn.isMouseOver() ? 1.0f : 0.0f;
            const auto fill = accent.brighter(0.25f + 0.28f * hover)
                .withAlpha((0.66f + 0.27f * hover) * enabled);
            const auto shape = PnordeStyle::chamfer(b,
                juce::jmin(PnordeStyle::controlCut, b.getHeight() * 0.3f));
            g.setColour(fill);
            g.fillPath(shape);
            g.setColour(accent.brighter(0.88f)
                .withAlpha((0.84f + 0.16f * hover) * enabled));
            g.strokePath(shape, juce::PathStrokeType(hover > 0.0f ? 1.8f : 1.2f));
            // v0.7.8: label contrast is measured against the actual
            // fill (over the theme paper), never guessed.
            const auto readable = PnordeStyle::readableOn(fill, juce::Colours::white);
            g.setColour(enabled < 0.5f ? readable.withAlpha(0.45f) : readable);
            g.setFont(font(juce::jmax(12.0f, b.getHeight() * 0.69f), true));
            PnordeText::draw(g, btn.getButtonText(), b.toNearestInt(), juce::Justification::centred);
        };
        drawPage(prev[row], colours[row]);
        drawPage(next[row], colours[row]);
        drawPage(addPage[row], palette.sage);
        drawPage(removePage[row], palette.coral);
    }
}
// How bright a cell is now: because it plays, because it was changed, because the mouse is over it.
PolyrhythmMIDIEditor::CellFlash PolyrhythmMIDIEditor::flashOf(int row, int display, int index) const
{
    const auto& l = lane[static_cast<size_t>(row)];
    const bool steps = PnordeGraphics::retro();              // v1.0.0: exactly what animationTick() has asked for
    return { !processor.isHostPlaying() ? 0.0f : steps && display < 128 ? l.cellLight[display] : l.rangeOpacity[display],
             steps ? shownActivity(l.interactionFlash[index]) : l.interactionFlash[index],
             l.hoverStep == display - l.page * visibleSteps ? 0.23f : 0.0f };
}
// v1.0.0: all glows lie under all cells. So none of them makes the number beside it pale, and PnordeOnePass.h can lay them in
// between two layers: then a glow that fades makes nothing be drawn again.
std::vector<PnordePictures::Glow> PolyrhythmMIDIEditor::glows() const
{
    std::vector<PnordePictures::Glow> list;
    const float strength = processor.getHypnosis() / 100.0f, darkness = processor.getDarknessPercent() / 100.0f;
    if (!processor.getExperimentalLightsEnabled() || !glowOn() || strength <= 0.01f) return list;
    const auto colours = pnordeNormalLaneColours(themes[themeIndex]);
    const float h = static_cast<float>(getHeight());
    for (int row = 0; row < lanes; ++row)
    {
        const float top = rowTop(row);
        if (!rowVisible(row) || top > h * 0.918f || top + h * 0.105f < h * 0.110f) continue;
        const auto& l = lane[static_cast<size_t>(row)];
        for (int i = 0; i < visibleSteps && l.page * visibleSteps + i < l.length; ++i)
        {
            const int display = l.page * visibleSteps + i, index = storedStepAt(row, display);
            const float flash = flashOf(row, display, index).all();
            if (flash <= 0.04f || (row == 0 && !processor.getStepEnabled(index))) continue;
            if (const auto glow = PnordeLights::haloOf(cell(row, i), colours[row], flash, darkness, strength); glow.strength > 0.0f) list.push_back(glow);
        }
    }
    return list;
}
void PolyrhythmMIDIEditor::paintGlows(juce::Graphics& g)
{
    juce::Graphics::ScopedSaveState laneClip(g);
    g.reduceClipRegion(workArea());
    const PnordePictures::Shared pictures;
    for (const auto& glow : glows()) if (pnordeTouches(g, glow.area())) pictures->drawLight(g, glow);
}
// Everything on the lanes that moves or glows: the playing step, the values, the arrows.
void PolyrhythmMIDIEditor::paintLights(juce::Graphics& g)
{
    const auto& palette = themes[themeIndex];
    const auto ink = palette.ink;
    const auto colours = pnordeNormalLaneColours(palette);
    const int w = getWidth(), h = getHeight();

    // The lighting bus is restricted to the sequencer rectangle. Header,
    // footer, normal labels and native controls do not participate.
    if (processor.getExperimentalLightsEnabled())
    {
        juce::Graphics::ScopedSaveState laneClip(g);
        g.reduceClipRegion(0, juce::roundToInt(h * 0.110f), w,
                           juce::roundToInt(h * 0.808f));
        const float darkness = processor.getDarknessPercent() / 100.0f;
        if (layers == nullptr || !layers->glowsApart()) { paintDimmer(g); paintGlows(g); }      // otherwise paintLayer() and PnordeOnePass.h do it
        const bool playingLights = animationsOn() && processor.isHostPlaying();
        for (int row = 0; row < lanes; ++row)
        {
            if (!rowVisible(row)) continue;
            const float top = rowTop(row);
            if (top > h * 0.918f || top + h * 0.105f < h * 0.110f) continue;
            if (rowOutsideClip(g, row)) continue;
            const auto& l = lane[static_cast<size_t>(row)];
            const auto colour = colours[row];
            const float led = l.stepLed;
            // Cached exponential coefficients: only the continuous phase
            // attenuation needs a single exp() per row, not per step cell.
            // The 3rd cell behind is drawn once per step only (the timer redraws the two before it
            // all the time), so its rest of light is a fixed number: fading, it would be out of date.
            constexpr float behindWeights[] { 1.0f, 0.24659696f };
            constexpr float thirdBehind = 0.03f;
            constexpr float aheadWeights[] { 1.0f, 0.16529889f };
            const float phaseAttenuation = std::exp(-1.4f * l.stepPhase);
            // Circuit-board light mask: every current-page step gets a faint
            // backlight. Filled controls remain theme-coloured above DARKNESS.
            // A short trail moves at this lane's real clock division, with
            // different lane phases supplied by their independent MIDI clocks.
            for (int i = 0; i < visibleSteps; ++i)
            {
                const int display = l.page * visibleSteps + i;
                if (display >= l.length) continue;
                const auto bounds = cell(row, i);
                if (!pnordeTouches(g, columnArea(bounds, top))) continue;
                const int index = storedStepAt(row, display);
                const int length = juce::jmax(1, l.length);
                const int current = l.activeStep;
                const int behind = current < 0 ? length
                    : (current - display + length) % length;
                const int ahead = current < 0 ? length
                    : (display - current + length) % length;
                // The row's phase has already been used to calculate
                // phaseAttenuation above; no second unused copy is needed.
                // Only nearby cells can have a perceptible travelling halo.
                // Avoid dozens of unnecessary exponential calls per repaint.
                const float trail = current < 0 ? 0.0f :
                    juce::jlimit(0.0f, 1.0f,
                        (behind < 2 ? behindWeights[behind] * phaseAttenuation : behind == 2 ? thirdBehind : 0.0f)
                        + (ahead < 2 ? 0.13f * aheadWeights[ahead] : 0.0f));
                const float motion = animationsOn() ? trail : 0.0f;
                const bool gateOn = row == 0 && processor.getStepEnabled(index);
                const auto flash = flashOf(row, display, index);
                const float editFlash = flash.edit, hoverLift = flash.hover, activeFlash = flash.all();
                const float glowStrength = processor.getHypnosis() / 100.0f;
                // v0.24.1: a RATCHET cell with a roll is as bright as a filled cell of another lane
                const bool ratchet = isRatchet(row);
                const auto hitsHere = ratchet ? ratchetSplit(row, index) : PnordeRatchet::Split {};
                PnordeLights::cellBackdrop(g, bounds, colour, darkness,
                    juce::jlimit(0.0f, 1.0f, motion + activeFlash * glowStrength * 0.55f), gateOn || (ratchet && hitsHere.count >= 2));
                if (row == 0)
                {
                    if (gateOn)
                        PnordeLights::cellFill(g, bounds.reduced(1.6f), colour,
                            darkness, motion, current == display ? juce::jmax(led, activeFlash * glowStrength) :
                                editFlash * glowStrength);
                    else if (editFlash > 0.04f || hoverLift > 0.01f)
                        PnordeLights::outline(g, bounds.reduced(2.0f), colour,
                            juce::jlimit(0.0f, 1.0f, (editFlash + hoverLift) * glowStrength), darkness);
                }
                else if (ratchet)
                {
                    const HitLight light { darkness, motion, current == display ? juce::jmax(led, activeFlash * glowStrength) : editFlash * glowStrength,
                                           current == display && playingLights ? l.stepPhase : -1.0f };
                    paintRatchetHits(g, bounds, hitsHere, processor.getRatchetCell(index), colour, &light);
                }
                else       // v0.24.1: MIDI CHANNEL and an older NOTE REPEAT, too. Their bars used to stay behind the dimmer
                {
                    const bool pitchOff = row==1 && !processor.getPitchCellEnabled(index);
                    const float f = pitchOff ? 0.0f
                        : juce::jlimit(0.0f, 1.0f, l.visualFill[index]);
                    const auto fill = parameterFillBounds(row, bounds, f, processor.getOptionalLaneType(row));
                    if (pitchOff)
                    {
                        // OFF is a subdued version of the lane's fill, not a
                        // black hole. Playback/hover glows still work normally.
                        g.setColour(colour.withAlpha(0.10f));
                        g.fillRoundedRectangle(bounds.reduced(2.0f), 3.0f);
                    }
                    else PnordeLights::cellFill(g, fill, colour, darkness,
                        motion, current == display ? juce::jmax(led, activeFlash * glowStrength) :
                                editFlash * glowStrength);
                    if (isLaneType(row, PnordeLane::Type::vibrato))
                    {
                        const auto inner = bounds.reduced(2.0f);
                        const float depth = processor.getVibratoDepth(index) / 100.0f;
                        PnordeLights::cellFill(g,
                            inner.withWidth(inner.getWidth() * depth).withHeight(3.0f),
                            colour, darkness, motion * 0.65f,
                            current == display ? led * 0.6f : 0.0f);
                    }
                }
            }
            if (darkness > 0.005f)                 // v0.24.1: the numbers, on top of the bars
                for (int i = 0; i < visibleSteps && l.page * visibleSteps + i < l.length; ++i)
                    if (pnordeTouches(g, columnArea(cell(row, i), top))) paintCellWords(g, row, i, colour, true);
            PnordeLights::draw(g,
                {workLeft() + 25.0f, top - h * 0.005f, 4.0f, h * 0.085f},
                colour, 0.13f + 0.87f * led, darkness, 1.0f, 2.0f);

            // Enabled gate indicators shine steadily, then flash white when
            // the gate is the current step. Only one SEQ row has these LEDs.
            if (row == 0)
            {
                for (int i = 0; i < visibleSteps; ++i)
                {
                    const int display = l.page * visibleSteps + i;
                    const int index = storedStepAt(row, display);
                    if (display >= l.length || !processor.getStepEnabled(index)) continue;
                    const auto b = cell(row, i);
                    if (!pnordeTouches(g, columnArea(b, top))) continue;
                    const float intensity = display == l.activeStep
                        ? juce::jlimit(0.0f, 1.0f, 0.72f + led * 0.50f
                              + l.rangeOpacity[index] * (0.12f + processor.getHypnosis() / 150.0f))
                        : 0.23f;
                    PnordeLights::draw(g,
                        {b.getRight() - 6.0f, b.getY() + 2.0f, 3.0f, 5.0f},
                        colour, intensity, darkness, 0.35f, 1.0f);
                }
            }

            // Step outlines chase the currently selected beat, advancing at
            // each lane's own division. No per-step animation allocations.
            if (l.activeStep >= 0 && l.activeStep < l.length)
            {
                const int localStep = l.activeStep - l.page * visibleSteps;
                if (localStep >= 0 && localStep < visibleSteps)
                {
                    const auto bounds = cell(row, localStep);
                    const float phase = l.stepPhase;
                    const float shimmer = PnordeLights::shimmer(phase, row, 1.0);
                    const float outlineIntensity = juce::jlimit(0.0f, 1.0f,
                        0.42f + led * 0.44f + 0.12f * shimmer);
                    PnordeLights::outline(g, bounds.expanded(1.5f), colour,
                        outlineIntensity, darkness);
                    // v0.7.7 HUD target lock: corner brackets pulse outward
                    // on the beat attack, then settle around the cell.
                    PnordeStyle::brackets(g, bounds.expanded(3.5f + 2.5f * led),
                        colour.interpolatedWith(juce::Colours::white, 0.30f + 0.40f * led)
                              .withAlpha(juce::jlimit(0.0f, 1.0f, 0.55f + 0.45f * led)),
                        juce::jmin(7.0f, bounds.getWidth() * 0.30f), 1.5f);
                    // Bright beat-progress trace on the current step outline.
                    const float travel = bounds.getWidth() * phase;
                    g.setColour(colour.interpolatedWith(juce::Colours::white,
                        0.40f + 0.42f * led).withAlpha(0.48f + 0.45f * shimmer));
                    g.fillRect(bounds.getX() + 2.0f, bounds.getY() + 1.0f,
                        juce::jmax(1.0f, travel - 4.0f), 2.0f);
                    // Scanning "laser" at the leading edge of the beat.
                    if (animationsOn())
                        PnordeStyle::laser(g, bounds, phase, colour, 0.55f + 0.45f * led);

                    // Illuminated per-parameter level slider tip.
                    if (row != 0 && !isRatchet(row))
                    {
                        const int index = storedStepAt(row, l.activeStep);
                        const bool pitchOff = row==1 && !processor.getPitchCellEnabled(index);
                        const float f = pitchOff ? 0.0f
                            : juce::jlimit(0.0f, 1.0f, l.visualFill[index]);
                        const float y = bounds.getBottom() - 2.0f - f * (bounds.getHeight() - 4.0f);
                        const float side = 2.0f + (0.7f * led);
                        if (!pitchOff) PnordeLights::draw(g,
                            {bounds.getRight() - 5.0f, y - side * 0.5f, 3.5f, side},
                            colour, juce::jlimit(0.0f, 1.0f,
                                0.32f + 0.45f * PnordeLights::shimmer(phase, row, 2.0)),
                            darkness, 0.42f, 1.0f);
                    }
                }
            }
            // The current step number must be luminous ABOVE Experimental Darkness.
            // Redraw only one label per visible lane; the other numbers stay static.
            if (playingLights && l.activeStep >= 0 && l.activeStep < l.length)
            {
                const int localStep = l.activeStep - l.page * visibleSteps;
                if (localStep >= 0 && localStep < visibleSteps)
                {
                    const auto b = cell(row, localStep);
                    g.setColour(PnordeLaneVisual::number(colour,
                        PnordeLaneVisual::darkness(processor), true));
                    g.setFont(font(h * 0.0145f, true));
                    PnordeText::draw(g, stepNumberLabel(l.activeStep),
                        juce::Rectangle<int>(juce::roundToInt(b.getX()),
                            juce::roundToInt(top + h * 0.029f),
                            juce::roundToInt(b.getWidth()), juce::roundToInt(h * 0.017f)),
                        juce::Justification::centred);
                }
            }
            // The draggable end-of-sequence marker is always bright, not tempo-pulsed.
            if (l.page == (l.length - 1) / visibleSteps)
            {
                const auto x = l.displayX < 0.0f ? markerX(row) : l.displayX;
                const auto y = top + h * 0.025f;
                g.setColour(colour.brighter(0.55f).withAlpha(0.92f));
                g.fillRoundedRectangle(x-2.0f, top + h*0.039f,
                    4.0f, h*0.051f, 1.7f);
                juce::Path triangle;
                triangle.addTriangle(x-7.0f,y-5.0f,x+7.0f,y-5.0f,x,y+7.0f);
                g.fillPath(triangle);
            }
            // PAGE captions must remain readable after the darkness mask.
            if (darkness >= 0.35f)
            {
                g.setColour(juce::Colours::white.withAlpha(0.93f));
                g.setFont(font(h * 0.012f, true));
                paintLaneCaptions(g, top, l.page, l.length, processor.getLaneTiming(row));
            }
            // Clock division, lane type and CC number controls are statically
            // backlit through their native JUCE themed backgrounds, not animated.

            // Bright, steady label/length controls. The narrow vertical rail
            // above is the ONLY polyrhythmically flashing lane-header element.
            if (const auto box = lengthBox(row); darkness > 0.005f && pnordeTouches(g, box.expanded(2.0f)))
            {
                g.setColour(colour.withAlpha(0.96f));
                g.fillRoundedRectangle(box, 6.0f);
                g.setFont(font(h * 0.020f, true));
                g.setColour(colour.getPerceivedBrightness() > 0.53f
                    ? juce::Colours::black : juce::Colours::white);
                PnordeText::draw(g, juce::String(l.length), box.toNearestInt(), juce::Justification::centred);
                g.setColour(colour.brighter(0.65f));
                g.setFont(font(h * 0.017f, true));
                auto left = box.toNearestInt(); auto right = left;
                PnordeText::draw(g, "<", left.removeFromLeft(juce::jmax(13, left.getWidth()/5)), juce::Justification::centred);
                PnordeText::draw(g, ">", right.removeFromRight(juce::jmax(13, right.getWidth()/5)), juce::Justification::centred);
            }

        }
    }

    // Critical z-order contract: both auxiliary rails and their glow halos
    // remain *inside* the sequencer viewport. The fixed footer is never a
    // destination for lane painting, even during scroll or large HPPD glow.
    {
        juce::Graphics::ScopedSaveState workingAreaClip(g);
        g.reduceClipRegion(0, juce::roundToInt(h * 0.110f), w,
                           juce::roundToInt(h * 0.808f));
    const float auxiliaryDarkness = processor.getExperimentalLightsEnabled()
        ? processor.getDarknessPercent() / 100.0f : 0.0f;
    // The special lanes use the SAME PnordeLights beat-rail painter as the
    // 21 normal lanes. Draw after DARKNESS so the rail can visibly pulse at
    // each independent clock division; there is no new MIDI or timer here.
    if (processor.getExperimentalLightsEnabled() &&
        processor.getProgramLaneEnabled() &&
        programLaneTop() + h * 0.105f >= h * 0.110f &&
        programLaneTop() < h * 0.918f)
        PnordeLaneVisual::rail(g,
            {workLeft() + 25.0f, programLaneTop() - h * 0.005f,
             4.0f, h * 0.085f},
            PnordeLaneVisual::accent(palette, false),
            processor.getProgramLaneProgress(), processor.isHostPlaying(),
            animationsOn(), auxiliaryDarkness);
    if (processor.getExperimentalLightsEnabled() && processor.getChordLaneShown() &&
        chordLaneTop() + h * 0.105f >= h * 0.110f &&
        chordLaneTop() < h * 0.918f)
        PnordeLaneVisual::rail(g,
            {workLeft() + 25.0f, chordLaneTop() - h * 0.005f,
             4.0f, h * 0.085f},
            chordHue(processor.isHostPlaying() ? processor.getChordLaneCurrentStep() : -1),
            processor.getChordLaneProgress(), processor.isHostPlaying(),
            animationsOn(), auxiliaryDarkness);

    }

    // Drag guide changes only the lane DISPLAY permutation; audio routing is fixed.
    if (laneDragActive && dragTargetRow > 0 && rowVisible(dragTargetRow))
    {
        int sourcePosition=0, targetPosition=0;
        for (int i=0; i<PolyrhythmMIDIProcessor::visualLaneCount; ++i)
        {
            if (processor.getVisualLaneAt(i)==dragFromRow) sourcePosition=i;
            if (processor.getVisualLaneAt(i)==dragTargetRow) targetPosition=i;
        }
        const float y = visualLaneTop(dragTargetRow)
            + (targetPosition > sourcePosition ? h*0.092f + underRow(dragTargetRow) : -h*0.012f);
        g.setColour(palette.cyan.withAlpha(0.88f));
        g.fillRoundedRectangle(workLeft() + 18.0f, y, workWidth() - 30.0f, 3.0f, 1.5f);
    }
    if (laneDragActive && dragFromRow >= strumStrip && dragSlot.row >= 0)      // v0.25.2: STRUM or BASS
    {
        g.setColour(palette.cyan.withAlpha(0.88f));
        g.fillRoundedRectangle(workLeft() + 18.0f, dragSlot.y, workWidth() - 30.0f, 3.0f, 1.5f);
    }
    // SLIDE is intentionally visible and interactive in microtonal mode:
    // its saved 0..100% values set the tempo-relative pitch approach time.
    // Contextual help only while a sequence-length box is pressed/dragged.
    // The lane title remains uncluttered when the control is idle.
    for (int row = 0; row < lanes; ++row)
    {
        if (!rowVisible(row) || !lane[row].lengthDrag) continue;
        const auto b = lengthBox(row);
        const float helpW = juce::jmin(210.0f, 220.0f);
        const float x = juce::jlimit(8.0f, w - helpW - 8.0f, b.getX());
        const float y = juce::jlimit(h * 0.115f, h * 0.918f - 28.0f,
                                   b.getBottom() + 5.0f);
        const juce::Rectangle<float> popup(x, y, helpW, 24.0f);
        g.setColour(palette.paper.contrasting(0.14f));
        g.fillRoundedRectangle(popup, 4.0f);
        g.setColour(colours[row].brighter(0.30f));
        g.drawRoundedRectangle(popup, 4.0f, 1.4f);
        g.setFont(font(12.0f, true));
        g.setColour(palette.ink);
        PnordeText::draw(g, "Set Sequence Length: " + juce::String(lane[row].length),
                   popup.toNearestInt(), juce::Justification::centred, false);
        break;
    }
}
// Translucent neon over the ENTIRE editor, AFTER darkness and lighting;
// clipped around settings. 25% hard cap preserves control legibility.
void PolyrhythmMIDIEditor::paintHppdOver(juce::Graphics& g)
{
    if (!processor.getPsychedelicEnabled() || processor.getVibesBleed() <= 0 || PnordeGraphics::retro()) return;
    juce::Graphics::ScopedSaveState vibesState(g);
    if (paintPart == everything && layers != nullptr) keepWindowsClear(g);
    vibes.paintOverlay(g, getLocalBounds(), processor.getVibesBleed(), processor.getPsychedelicIntensity());
}
// The same for PnordeOnePass.h, which lays HPPD and the glows between the layers by itself.
PnordeOnePass::Sheet PolyrhythmMIDIEditor::sheetBetween() const
{
    PnordeOnePass::Sheet sheet;
    sheet.glows = glows(); sheet.glowArea = workArea(); sheet.windows = windowsInFront();
    const int intensity = processor.getPsychedelicIntensity(), bleed = processor.getVibesBleed();
    if (!processor.getPsychedelicEnabled() || intensity <= 0 || PnordeGraphics::retro() || !vibes.picture().isValid()) return sheet;
    sheet.picture = vibes.picture(); sheet.number = vibes.pictureNumber();
    sheet.behind = vibes.strengthBehind(intensity); sheet.over = vibes.strengthOver(bleed, intensity);
    return sheet;
}
// What lies above the lanes: names, titles, the logo.
void PolyrhythmMIDIEditor::paintNames(juce::Graphics& g)
{
    const auto& palette = themes[themeIndex];
    const auto ink = palette.ink;
    const auto colours = pnordeNormalLaneColours(palette);
    const int w = getWidth(), h = getHeight();
    // Transient insertion control. Centred in the LEFT LANE-HEADER column,
    // not in the note grid. Its cubic Bezier alpha is driven by GUI timer.
    if (insertAfterRow >= 0 && insertPlusFade > 0.005f)
    {
        const auto box=insertLaneButton(insertAfterRow);
        if (box.getCentreY() >= h*0.110f+10.0f &&
            box.getCentreY() < h*0.918f-10.0f)
        {
            juce::Graphics::ScopedSaveState insertionClip(g);
            g.reduceClipRegion(0,juce::roundToInt(h*0.110f),w,
                               juce::roundToInt(h*0.808f));
            const float alpha=PnordeLaneHover::ease(insertPlusFade);
            const auto shade=palette.cyan;
            g.setColour(shade.withAlpha(0.24f*alpha));
            g.fillEllipse(box.expanded(5.0f));
            g.setColour(shade.brighter(0.5f).withAlpha(0.96f*alpha));
            g.fillEllipse(box);
            g.setColour((shade.getPerceivedBrightness()>.5f ? juce::Colours::black
                       : juce::Colours::white).withAlpha(alpha));
            g.setFont(font(18.0f,true));
            PnordeText::draw(g, "+",box.toNearestInt(),juce::Justification::centred);
        }
    }
    // Final emission layer: titles are never dimmed, even with HPPD disabled
    // or with darkness at 75%. No opaque label rectangles / highlight holes.
    {
        juce::Graphics::ScopedSaveState titlesClip(g);
        g.reduceClipRegion(0, juce::roundToInt(h * 0.110f), w,
                           juce::roundToInt(h * 0.808f));
        for (int row = 0; row < lanes; ++row)
        {
            if (!rowVisible(row) || rowOutsideClip(g, row) ||
                renamingRow == row) continue;
            const float y = rowTop(row);
            if (y + h * 0.034f < h * 0.110f || y >= h * 0.918f) continue;
            const float nameX = lengthBox(row).getX() - 8.0f;
            const float nameW = lengthBox(row).getWidth() + 16.0f;
            const juce::Rectangle<int> nameBounds(juce::roundToInt(nameX),
                juce::roundToInt(y + h * 0.002f), juce::roundToInt(nameW),
                juce::roundToInt(h * 0.034f));
            const auto shade = colours[row];
            g.setFont(laneLabelFont(h * (row < 7 ? 0.018f : 0.015f)));
            const auto title = laneDisplayName(row).toUpperCase();
            // On light themes, pastel-on-cream is too low-contrast. Deepen
            // the lane accent while keeping the animated luminous treatment
            // for genuinely dimmed and inherently dark themes.
            const float darkness = PnordeLaneVisual::darkness(processor);
            const auto emit = PnordeLaneVisual::title(shade, palette.paper, darkness);
            if (g.clipRegionIntersects(nameBounds.expanded(6)))
                PnordeLaneVisual::drawTitle(g, title, nameBounds, shade, palette.paper,
                    darkness, processor.getExperimentalLightsEnabled());
            const int startIndex = processor.getLaneStartStep(row);
            const int localIndex = startIndex - lane[row].page * visibleSteps;
            if (localIndex >= 0 && localIndex < visibleSteps && startIndex != processor.getLaneBegin(row) &&      // v0.23.0: there the marker stands
                startIndex < processor.getLaneLength(row))
            {
                const auto b = cell(row, localIndex);
                // Small right-pointing play arrow above the cell and a vertical
                // start line on its left edge; neither enters the label gutter.
                const float x = b.getX() - 2.0f;
                // Differentiate this marker position from the row's y above.
                const float markerY = b.getY() - h * 0.016f;
                g.setColour(emit.withAlpha(0.85f));
                g.fillRoundedRectangle(x, markerY, 2.4f, b.getBottom() - markerY, 1.0f);
                juce::Path icon;
                icon.addTriangle(x + 3.0f, markerY - 3.0f, x + 3.0f, markerY + 3.0f,
                                 x + 9.0f, markerY);
                g.setColour(emit);
                g.fillPath(icon);
            }
        }
    }
    if (processor.getProgramLaneEnabled()) paintProgramLaneForeground(g); // Text over darkness.
    if (processor.getChordLaneShown())
    {   // Keep chord labels readable under darkness.
        paintChordLaneForeground(g);
        paintStrumStripForeground(g);
        paintBassStripForeground(g);
    }
    paintBeginMarkers(g);                  // v0.23.0
    paintGrips(g);                         // v0.25.2 (PnordeBassStrip.inl)
    paintEmptyButtons(g);
    paintRatchetCogs(g);
    paintMutations(g);                     // v0.25.0: what a step plays instead (PnordeMutateLane.inl)
    paintCellSigns(g);                     // v0.25.0: chance, rounds, early / late (PnordeCellWindow.inl)
    paintRests(g);                         //          SEQ rests: when does it play again?
    paintMuteVeils(g);                     // v0.25.0
    paintLaneMenuButtons(g);
    paintMuteButtons(g);
    // Animated neon identity while hovered: two gradients stay clipped to
    // their own text bounds and never touch MIDI controls or popup surfaces.
    if (logoHover || creditHover)
    {
        const float phase = static_cast<float>(std::sin(huePhase) * 0.5 + 0.5);
        const auto first = palette.coral.interpolatedWith(palette.teal, phase);
        const auto second = palette.lavender.interpolatedWith(palette.amber, 1.0f - phase);
        const auto third = palette.cyan.interpolatedWith(palette.pink, phase);
        if (logoHover)
        {
            const int ix = PnordeLayout::header(w, h).identity.x;
            const auto bounds = juce::Rectangle<int>(ix + 18, juce::roundToInt(h * 0.012f),
                200, juce::roundToInt(h * 0.052f));
            static const auto face = PnordeFonts::audiowide();
            auto textFont = face != nullptr
                ? juce::Font(juce::FontOptions(face).withHeight(h * 0.038f))
                : font(h * 0.038f, true);
            textFont.setHorizontalScale(1.10f);
            g.setFont(textFont);
            g.setColour(first.withAlpha(0.26f));
            PnordeText::draw(g, "Pnorde", bounds.translated(-1, 0), juce::Justification::centredLeft);
            PnordeText::draw(g, "Pnorde", bounds.translated(1, 0), juce::Justification::centredLeft);
            juce::ColourGradient gradient(first, ix + 18.0f, 0.0f, second, ix + 236.0f, 0.0f, false);
            gradient.addColour(0.55, third);
            g.setGradientFill(gradient);
            PnordeText::draw(g, "Pnorde", bounds, juce::Justification::centredLeft);
        }
        if (creditHover)
        {
            const auto lockup = pnordeCreditLockup(footerCreditBounds());
            const auto group = lockup.word;
            const auto bounds = group.toNearestInt();
            g.setFont(lockup.wordFont);
            const auto word = juce::String::fromUTF8("LДNTERNS");
            g.setColour(first.withAlpha(0.28f));
            PnordeText::draw(g, word, bounds.translated(-1, 0), juce::Justification::centredRight, false);
            PnordeText::draw(g, word, bounds.translated(1, 0), juce::Justification::centredRight, false);
            juce::ColourGradient gradient(second, group.getRight() - lockup.wordWidth, 0.0f,
                first, group.getRight(), 0.0f, false);
            gradient.addColour(0.53, third);
            g.setGradientFill(gradient);
            PnordeText::draw(g, word, bounds, juce::Justification::centredRight, false);
        }
    }
    // Transient widgets are UI feedback, NOT part of the Experimental bus.
    // Protect the work-area clipping but let the popup extend above the cell.
    // Slim glowing scrollbar that fades after interaction.
    if (maxScroll() > 0.5f && scrollbarOpacity > 0.01f)
    {
        const float top = h * 0.115f;
        const float trackHeight = h * 0.802f;
        const float thumbHeight = juce::jmax(25.0f, trackHeight *
            (trackHeight / (trackHeight + maxScroll())));
        const float y = top + (trackHeight - thumbHeight) *
            juce::jlimit(0.0f, 1.0f, scrollY / maxScroll());
        const float x = w - PnordeLayout::margin(w) * 0.5f - 1.5f; // inside the outer margin
        g.setColour(palette.teal.withAlpha(scrollbarOpacity * 0.15f));
        g.fillRoundedRectangle(x - 4.0f, y - 2.0f, 10.0f, thumbHeight + 4.0f, 5.0f);
        g.setColour(palette.cyan.withAlpha(scrollbarOpacity * 0.85f));
        g.fillRoundedRectangle(x, y, 3.0f, thumbHeight, 2.0f);
    }
    if (ccPopupRow >= 6 && ccPopupRow < lanes &&
        (ccPopupRow == 6 || (ccPopupRow >= 7 &&
         !isLaneType(ccPopupRow, PnordeLane::Type::sustain) &&
         !isMutate(ccPopupRow) && !isSixteenLane(ccPopupRow))) &&
        ccPopupStep >= 0 && ccPopupStep < PolyrhythmMIDIProcessor::maxSteps &&
        ccPopupAlpha > 0.0f && !lane[static_cast<size_t>(ccPopupRow)].valueDrag)
    {
        const int slot = ccPopupRow - 7;
        const int percent = ccPopupRow == 6 ? processor.getAftertouchGlide(ccPopupStep)
            : isLaneType(ccPopupRow, PnordeLane::Type::ccMacro)
                ? processor.getCCTransitionMs(slot, ccPopupStep)
                : processor.getOptionalGlide(ccPopupRow, ccPopupStep);
        const int scaled = juce::jlimit(0, 100, percent);
        const int visibleIndex = ccPopupStep - lane[static_cast<size_t>(ccPopupRow)].page * visibleSteps;
        if (visibleIndex < 0 || visibleIndex >= visibleSteps) return;
        const auto stepBounds = cell(ccPopupRow, visibleIndex);
        const float x = juce::jlimit(45.0f, w - 45.0f, stepBounds.getCentreX());
        // Anchor above the step, regardless of mouse movement. Can overlap adjacent rows.
        const float y = juce::jlimit(62.0f, h - 48.0f, stepBounds.getY() - 44.0f);
        const juce::Rectangle<float> dial(x - 32.0f, y - 32.0f, 64.0f, 64.0f);
        g.setColour(juce::Colours::white.withAlpha(ccPopupAlpha * 0.96f));
        g.fillEllipse(dial);
        g.setColour(ink.withAlpha(ccPopupAlpha * 0.18f));
        g.drawEllipse(dial.reduced(5.0f), 5.0f);
        const float start = juce::MathConstants<float>::pi * 0.75f;
        juce::Path arc;
        arc.addCentredArc(x, y, 25.0f, 25.0f, 0.0f, start,
            start + juce::MathConstants<float>::pi * 1.5f * scaled / 100.0f, true);
        const auto dialColour = glideColour(colours[static_cast<size_t>(ccPopupRow)], scaled / 100.0f);
        g.setColour(dialColour.withAlpha(ccPopupAlpha));
        g.strokePath(arc, juce::PathStrokeType(4.5f));
        g.setColour(juce::Colours::black.withAlpha(ccPopupAlpha));
        g.setFont(font(14.0f, true));
        const juce::String glideText = percent < 0 ? "AUTO"
            : percent > 100 ? juce::String((percent-101)*0.1f,1)+" s"
            : juce::String(scaled) + "%"; // New glide is tempo-relative.
        PnordeText::draw(g, glideText, dial.toNearestInt(), juce::Justification::centred);
        const juce::Rectangle<float> heading(x - 48.0f, y - 54.0f, 96.0f, 20.0f);
        g.setColour(palette.cream.withAlpha(ccPopupAlpha * 0.98f));
        g.fillRoundedRectangle(heading, 4.0f);
        g.setColour(palette.ink.withAlpha(ccPopupAlpha));
        g.setFont(font(11.0f, true));
        PnordeText::draw(g, "GLIDE TIME", heading.toNearestInt(), juce::Justification::centred);

    }

    // ================================================================
    // LARGE, READABLE CELL-VALUE POPUP (BEGINNER EXPLANATION)
    // ================================================================
    // paintOverChildren() is called by JUCE AFTER it draws normal buttons
    // and lane cells. That makes it a good place to draw a floating label
    // without changing the actual values or the MIDI engine.
    //
    // Only show this while the left mouse button is actively editing a
    // numeric cell. The popup reads the already-updated lane value; it does
    // NOT calculate pitches a second time or send MIDI of its own.
    // Every ordinary numeric lane can use it. CTRL+drag gets a caption that
    // makes it clear ALL cells on the current page are being adjusted.
    for (int row = 1; row < lanes; ++row)
    {
        const auto& editing = lane[static_cast<std::size_t>(row)];
        if (!editing.valueDrag || editing.draggedStep < 0 ||
            editing.draggedStep >= editing.length || !rowVisible(row))
            continue;

        const int index = editing.draggedStep;
        const int visibleIndex = visibleStepOf(row, index) - editing.page * visibleSteps;
        if (visibleIndex < 0 || visibleIndex >= visibleSteps) break;

        // Format the same information that the cell itself displays,
        // but with much larger type. The KEY is intentionally not applied
        // to PITCH: the cell shows an interval relative to the chosen KEY.
        const int raw = editing.values[static_cast<std::size_t>(index)];
        juce::String shown, below;
        if (row == 1)
        {
            const double note = processor.getDisplayedPitchOffsetSemitones(raw);
            shown = (note > 0.001 ? "+" : "") + juce::String(note, 1);
        }
        else if (isLaneType(row, PnordeLane::Type::midiChannel))
            shown = raw == 0 ? "DEFAULT" : juce::String(raw);
        else if (isRatchet(row))
        {   // v0.23.0: the number big, the note value small below it
            const auto words = raw >= 2 ? ratchetWords(row, index).toUpperCase() : juce::String("NO ROLL");
            shown = words.upToFirstOccurrenceOf(", ", false, false); below = words.fromFirstOccurrenceOf(", ", false, false);
        }
        else if (isLaneType(row, PnordeLane::Type::noteRepeat))
            shown = raw >= 2 ? juce::String(raw) + " HITS" : "OFF";
        else if (isLaneType(row, PnordeLane::Type::pan))
            shown = raw == 64 ? "CENTER" : raw < 64
                ? "L" + juce::String(64 - raw) : "R" + juce::String(raw - 64);
        else if (row == 4)
            shown = juce::String(raw);
        else if (isMutate(row))
        {   // v0.25.0
            shown = raw > PnordeMutate::most ? juce::String("RESTORE") : juce::String(raw) + "%";
            below = raw > PnordeMutate::most ? "BACK TO WHAT YOU WROTE" : raw == 0 ? "NOTHING CHANGES" : "OF THE STEPS CHANGE";
        }
        else
            shown = juce::String(raw) + "%";

        const bool group = groupDragRow == row && groupDragCellCount > 0;
        const juce::String caption = group ? "ALL VISIBLE CELLS"
            : "STEP " + juce::String(visibleStepOf(row, index) + 1);
        const juce::String heading = laneDisplayName(row).toUpperCase();

        // Anchor to the held cell, but keep the box entirely on-screen.
        // These dimensions deliberately dwarf the tiny numbers in a cell.
        const auto target = cell(row, visibleIndex);
        const bool dualValue = row == 6 ||
            (row >= 7 && (isLaneType(row, PnordeLane::Type::ccMacro) ||
            isLaneType(row, PnordeLane::Type::modWheel) ||
            isLaneType(row, PnordeLane::Type::expression) ||
            isLaneType(row, PnordeLane::Type::vibrato) ||
            isLaneType(row, PnordeLane::Type::pan)));
        // v0.23.0: as wide and as high as its text needs
        const auto wideOf = [](const juce::Font& f, const juce::String& text) { return juce::GlyphArrangement::getStringWidth(f, text) + 6.0f; };
        const float needed = juce::jmax(wideOf(font(32.0f, true), shown), wideOf(font(12.0f, true), heading), juce::jmax(wideOf(font(11.0f, true), caption), wideOf(font(15.0f, true), below)));
        const float width = juce::jmin(w - 18.0f, juce::jmax(dualValue ? 145.0f : 158.0f, needed) + 16.0f + (dualValue ? 81.0f : 0.0f));
        const float textW = dualValue ? width - 97.0f : width - 16.0f, more = below.isEmpty() ? 0.0f : 19.0f;
        const float height = 78.0f + more;
        const float x = juce::jlimit(9.0f, juce::jmax(9.0f, w - width - 9.0f),
            target.getCentreX() - width * 0.5f);
        const float y = juce::jlimit(9.0f, juce::jmax(9.0f, h - height - 9.0f),
            target.getY() - height - 12.0f);
        const juce::Rectangle<float> box(x, y, width, height);

        // Solid background and high-contrast text stay readable in both
        // bright and dark PNORDE themes and under the visual effects.
        g.setColour(juce::Colours::black.withAlpha(0.92f));
        g.fillRoundedRectangle(box, 11.0f);
        g.setColour(colours[static_cast<std::size_t>(row)].brighter(0.4f));
        g.drawRoundedRectangle(box.reduced(1.0f), 10.0f, 2.0f);
        g.setColour(juce::Colours::white.withAlpha(0.85f));
        g.setFont(font(12.0f, true));
        PnordeText::draw(g, heading, juce::Rectangle<float>(x + 8, y + 4, width - 16, 16).toNearestInt(),
            juce::Justification::centred);
        g.setColour(juce::Colours::white);
        g.setFont(font(32.0f, true));
        PnordeText::draw(g, shown, juce::Rectangle<float>(x + 8, y + 19, textW, 40).toNearestInt(),
            juce::Justification::centred);
        g.setFont(font(15.0f, true));
        if (below.isNotEmpty()) PnordeText::draw(g, below, juce::Rectangle<float>(x + 8, y + 57, textW, 18).toNearestInt(), juce::Justification::centred);
        g.setColour(juce::Colours::white.withAlpha(0.75f));
        g.setFont(font(11.0f, true));
        PnordeText::draw(g, caption, juce::Rectangle<float>(x + 8, y + 58 + more,
            textW, 15).toNearestInt(),
            juce::Justification::centred);
        if (dualValue)
        {
            // A tiny dial INSIDE the large popup replaces the OLD separate
            // dial that used to be hidden behind the large value readout.
            // Show both dimensions at once; neither obscures the other.
            const int second = isLaneType(row, PnordeLane::Type::vibrato)
                ? processor.getVibratoDepth(index)
                : row == 6 ? processor.getAftertouchGlide(index)
                : isLaneType(row, PnordeLane::Type::ccMacro)
                    ? processor.getCCTransitionMs(row - 7, index)
                    : processor.getOptionalGlide(row, index);
            const float cx = x + width - 47.0f, cy = y + 40.0f;
            const float radius = 24.0f;
            g.setColour(juce::Colours::white.withAlpha(0.25f));
            g.drawEllipse(cx-radius, cy-radius, radius*2, radius*2, 4.0f);
            juce::Path arc;
            const float start = juce::MathConstants<float>::pi * 0.75f;
            arc.addCentredArc(cx, cy, radius, radius, 0.0f, start,
                start + juce::MathConstants<float>::pi * 1.5f *
                    juce::jlimit(0, 100, second) / 100.0f, true);
            g.setColour(colours[static_cast<size_t>(row)].brighter(0.6f));
            g.strokePath(arc, juce::PathStrokeType(4.0f));
            g.setColour(juce::Colours::white);
            g.setFont(font(14.0f, true));
            PnordeText::draw(g, juce::String(second) + "%",
                juce::Rectangle<float>(cx - 25, cy - 12, 50, 24).toNearestInt(),
                juce::Justification::centred);
            g.setFont(font(9.0f, true));
            PnordeText::draw(g, isLaneType(row, PnordeLane::Type::vibrato) ? "DEPTH" : "GLIDE",
                juce::Rectangle<float>(cx - 28, y + 66, 56, 10).toNearestInt(),
                juce::Justification::centred);
        }
        break; // One mouse, one active edit and one popup at a time.
    }
    // GUI-only cell copy bus. One drawing path for ALL lanes (ordinary,
    // PROGRAM and CHORD); do not allow the copy glow into header/footer.
    {
        juce::Graphics::ScopedSaveState clip(g);
        g.reduceClipRegion(0,juce::roundToInt(h*0.110f),w,
                           juce::roundToInt(h*0.808f));
        const auto& pal=themes[themeIndex];
        const auto standard=pnordeNormalLaneColours(pal);
        auto colourFor=[&](int row) -> juce::Colour {
            return row==lanes+1 ? PnordeLaneVisual::accent(pal,true)
                 : row==lanes ? PnordeLaneVisual::accent(pal,false)
                 : standard[static_cast<size_t>(row)];
        };
        const auto mouse=mousePoint;
        for (int row=0; row<PolyrhythmMIDIProcessor::visualLaneCount; ++row)
        {
            if (row<lanes && !rowVisible(row)) continue;
            if (row>=lanes && !rowVisible(row)) continue;
            const int length=row==lanes+1 ? processor.getChordLaneLength()
                : row==lanes ? processor.getProgramLaneLength()
                : lane[static_cast<size_t>(row)].length;
            const int page=row==lanes+1 ? chordPage : row==lanes ? programLanePage
                : lane[static_cast<size_t>(row)].page;
            for (int i=0; i<visibleSteps; ++i)
            {
                const int visible=page*visibleSteps+i;
                if (visible>=length || visible>=PolyrhythmMIDIProcessor::maxSteps) break;
                const auto b=row==lanes+1 ? chordCell(i)
                    : row==lanes ? programLaneCell(i) : cell(row,i);
                if (!pnordeTouches(g, b.expanded(14.0f))) continue;
                const int step=row==lanes+1 ? visible
                    : row==lanes ? storedProgramStepAt(visible) : storedStepAt(row,visible);
                const auto hue=colourFor(row);
                if (row==copyFlashRow && step==copyFlashStep && copyFlashIntensity>0.01f)
                {
                    const float level=copyFlashIntensity;
                    g.setColour(hue.brighter(0.6f).withAlpha(0.13f*level));
                    g.fillRoundedRectangle(b.expanded(13.0f),14.0f);
                    g.setColour(juce::Colours::white.withAlpha(0.62f*level));
                    g.fillRoundedRectangle(b.expanded(2.5f),7.0f);
                    g.setColour(hue.brighter(0.8f).withAlpha(0.95f*level));
                    g.drawRoundedRectangle(b.expanded(3.0f),8.0f,2.0f);
                }
                if (!hasCopySource(row,step)) continue;
                // v0.25.2 POWER, upper left in a PITCH cell. v0.25.3: only in the cell under the mouse. A cell that is off says OFF.
                if (row==1 && b.contains(mouse))
                {
                    const auto power=pitchPowerHandle(b);
                    pnordeWarmButton(g,power,pal.coral,power.expanded(3.0f).contains(mouse),processor.getPitchCellEnabled(step));
                    pnordePowerSign(g,power,juce::Colours::white.withAlpha(processor.getPitchCellEnabled(step)?1.0f:0.85f));
                }
                const auto handle=copyHandle(b);
                const bool hover=handle.expanded(3.0f).contains(mouse);
                const bool active=copySourceRow==row && copySourceStep==step;
                const bool cellHover = b.contains(mouse);
                if (!hover && !active && !cellHover) continue;
                const float alpha=active ? 1.0f : hover ? 1.0f : 0.62f;
                // Dual-contrast rim remains visible on pale OR vivid cell fills.
                g.setColour((pal.paper.getPerceivedBrightness()>0.5f
                    ? juce::Colours::black : juce::Colours::white).withAlpha(alpha*0.85f));
                g.fillEllipse(handle.expanded(3.0f));
                g.setColour(hue.brighter(0.9f).withAlpha(alpha));
                g.drawEllipse(handle,1.1f);
                g.drawLine(handle.getCentreX()-2.0f,handle.getCentreY(),
                    handle.getCentreX()+2.0f,handle.getCentreY(),1.0f);
                g.drawLine(handle.getCentreX(),handle.getCentreY()-2.0f,
                    handle.getCentreX(),handle.getCentreY()+2.0f,1.0f);
            }
        }
        if (copySourceRow>=0)
        {
            const auto hue=colourFor(copySourceRow);
            const auto start=copyHandle(copySourceBounds).getCentre();
            const auto finish=copyCursor;
            // Cubic Bezier: the glow trails behind the cursor rather than
            // drawing a stiff straight line across unrelated lane controls.
            juce::Path curve;
            curve.startNewSubPath(start);
            const float dx=finish.x-start.x;
            curve.cubicTo(start.x+dx*0.32f,start.y-13.0f,
                finish.x-dx*0.32f,finish.y-13.0f,finish.x,finish.y);
            g.setColour(hue.withAlpha(0.16f));
            g.strokePath(curve,juce::PathStrokeType(7.0f));
            g.setColour(hue.brighter(0.65f).withAlpha(0.86f));
            g.strokePath(curve,juce::PathStrokeType(1.7f));
            g.setColour(juce::Colours::white);
            g.fillEllipse(finish.x-3.2f,finish.y-3.2f,6.4f,6.4f);
            if (copyTargetRow>=0)
            {
                const auto box=copyTargetBounds;
                const float a=juce::jlimit(0.0f,1.0f,copyTargetGlow);
                g.setColour(hue.withAlpha(0.19f*a));
                g.fillRoundedRectangle(box.expanded(12.0f),12.0f);
                g.setColour(hue.brighter(0.7f).withAlpha(0.97f*a));
                g.drawRoundedRectangle(box.expanded(3.0f),7.0f,2.0f);
            }
        }
    }
}

// ===========================================================================
// v0.6.25 -- READ THE RIGHT CELL WHEN A PATTERN IS ROTATED
// ===========================================================================
// "visibleStep" is the position printed above the cell (0 means step one).
// "storedStep" is where its ORIGINAL data lives in the 128-value array.
// A positive rotation of 2 means visible step 2 reads original step 0.
// This applies equally to pitches, gate ON/OFF, probability and other values.
// We never touch cells beyond the lane's current length.
int PolyrhythmMIDIEditor::storedStepAt(int row, int visibleStep) const noexcept
{
    if (row < 0 || row >= lanes) return visibleStep;
    const int length = processor.getLaneLength(row);
    return visibleStep >= 0 && visibleStep < length
        ? PnordeRotation::sourceFrom(visibleStep, processor.getLaneBegin(row), length,
                                     processor.getLaneRotation(row))
        : visibleStep;
}

// ---- MOUSE AND KEYBOARD -----------------------------------------------------
// mouseDown finds out WHAT was grabbed and remembers it, mouseDrag changes the value,
// mouseUp ends the change (one UNDO step).
// From a stored cell to the place where it is drawn (rotation).
int PolyrhythmMIDIEditor::visibleStepOf(int row, int storedStep) const noexcept
{
    if (row < 0 || row >= lanes) return storedStep;
    const int length = processor.getLaneLength(row);
    return storedStep >= 0 && storedStep < length
        ? PnordeRotation::visibleFrom(storedStep, processor.getLaneBegin(row), length,
                                      processor.getLaneRotation(row))
        : storedStep;
}
// The opposite, for the PROGRAM lane.
int PolyrhythmMIDIEditor::storedProgramStepAt(int visibleStep) const noexcept
{
    const int length = processor.getProgramLaneLength();
    return visibleStep >= 0 && visibleStep < length
        ? PnordeRotation::sourceFrom(visibleStep, processor.getLaneBegin(PolyrhythmMIDIProcessor::programRow), length,
                                     processor.getProgramLaneRotation())
        : visibleStep;
}
// Shift a lane by one step, or back to 0.
void PolyrhythmMIDIEditor::changeLaneRotation(int row, int delta, bool reset)
{
    if (row < 0 || row >= lanes) return;
    beginEdit(); // one right-click menu action = one undoable step
    // With a BEGINNING marker only the steps behind it go round (v0.25.3: the count goes round with them)
    const int current = processor.getLaneRotation(row), turning = processor.getLaneLength(row) - processor.getLaneBegin(row);
    processor.setLaneRotation(row, reset ? 0 : PnordeRotation::wrap(current + delta, turning));
    finishEdit();
    repaint();
}
// The same for the PROGRAM lane.
void PolyrhythmMIDIEditor::changeProgramRotation(int delta, bool reset)
{
    beginEdit();
    const int current = processor.getProgramLaneRotation(), turning = processor.getProgramLaneLength() - processor.getLaneBegin(PolyrhythmMIDIProcessor::programRow);
    processor.setProgramLaneRotation(reset ? 0 : PnordeRotation::wrap(current + delta, turning));
    finishEdit();
    repaint();
}

// ===========================================================================
// ALT + LEFT-DRAG PAINTING -- ONE STROKE, ONE UNDO ITEM
// ===========================================================================
// The cursor can cross several cells between two mouse messages. We paint
// EVERY step between the last visited position and the new one, avoiding
// gaps when the user moves the mouse quickly. We keep the original second
// controls (glide/depth) and probability untouched.
void PolyrhythmMIDIEditor::updateAltPainting(const juce::MouseEvent& e)
{
    if (paintRow < 0) return;
    const auto position = e.getEventRelativeTo(this).position;
    const bool isProgram = paintRow == lanes;
    const int length = isProgram ? processor.getProgramLaneLength()
                                 : processor.getLaneLength(paintRow);
    const int page = isProgram ? programLanePage
                               : lane[static_cast<size_t>(paintRow)].page;
    // The stroke remains locked to paintRow even if the cursor moves up or
    // down far enough to reach another row. We intentionally do NOT limit Y:
    // that lets a PITCH brush climb through more than three scale degrees.
    // X still decides which cell of the ORIGINAL lane to paint.
    int localStep = -1;
    for (int i = 0; i < visibleSteps; ++i)
    {
        const auto bounds = isProgram ? programLaneCell(i) : cell(paintRow, i);
        if (position.x >= bounds.getX() && position.x < bounds.getRight())
        { localStep = i; break; }
    }
    if (localStep < 0) return;
    const int visible = page * visibleSteps + localStep;
    if (visible < 0 || visible >= length) return;
    const int start = paintLastVisibleStep < 0 ? visible : paintLastVisibleStep;
    const int first = juce::jmin(start, visible);
    const int last = juce::jmax(start, visible);

    if (isProgram || paintRow == 0)
    {
        // Binary SEQ cells and Program slots paint the initial selected value.
        for (int v = first; v <= last; ++v)
        {
            if (v / visibleSteps != page) continue;
            if (isProgram)
                processor.setProgramLaneValue(storedProgramStepAt(v), paintGateOrProgram);
            else
                processor.setStepEnabled(storedStepAt(0, v), paintGateOrProgram != 0);
        }
    }
    else
    {
        // Every numeric lane uses its own safe minimum/maximum.
        const int row = paintRow;
        const int amount = juce::roundToInt((paintStartY - e.getPosition().y)
                        / (e.mods.isShiftDown() ? 12.0f : 3.5f));
        const int lower = row == 1 ? -120 : row == 4 ? -4 : row >= 5 ? 0 : 1;
        const int upper = isRatchet(row) ? (processor.getRatchet().open ? PnordeRatchet::most : PnordeRatchet::usualMost) : isSixteenLane(row) ? 16
            : row == 1 ? 120 : row == 4 ? 4 : 100;
        int value = isMutate(row) ? draggedMutate(paintBaseValue, amount) : juce::jlimit(lower, upper, paintBaseValue + amount);
        if (row == 1 && paintAllowedPitches.count > 0)
        {
            // PITCH paints SCALE DEGREES, not arbitrary off-scale semitones.
            // FREE uses 0.1-semitone resolution; Chromatic uses semitones.
            const float sensitivity = processor.getScale() == 13
                ? (e.mods.isShiftDown() ? 12.0f : 1.8f)
                : (e.mods.isShiftDown() ? 48.0f : 28.0f);
            const int shift = juce::roundToInt((paintStartY - e.getPosition().y)
                                                 / sensitivity);
            const int degree = juce::jlimit(0, paintAllowedPitches.count - 1,
                                          paintBaseDegree + shift);
            // New painted cells are ALWAYS scale-correct. The untouched
            // starting cell retains its raw source value for reversibility.
            value = paintAllowedPitches.values[static_cast<size_t>(degree)];
        }
        for (int v = first; v <= last; ++v)
        {
            if (v / visibleSteps != page) continue;
            const int source = storedStepAt(row, v);
            // In PAN, the vertical axis is glide. Painting it must never
            // accidentally change CC10's LEFT/CENTRE/RIGHT value.
            if (isLaneType(row, PnordeLane::Type::pan))
                processor.setOptionalGlide(row, source, value);
            else
                processor.setLaneValue(row, source, value);
            auto& l = lane[static_cast<size_t>(row)];
            if (!isLaneType(row, PnordeLane::Type::pan))
                l.values[static_cast<size_t>(source)] = value;
            l.draggedStep = source; // The large popup follows the brushed cell.
            l.interactionFlash[static_cast<size_t>(source)] = 1.0f;
            const float fill = cellFill(row, value);
            if (!isLaneType(row, PnordeLane::Type::pan))
                l.visualFill[static_cast<size_t>(source)] = juce::jlimit(0.0f, 1.0f, fill);
        }
    }
    paintLastVisibleStep = visible;
    repaintEditedLane(paintRow);
}

// All lane types use the SAME copy-handle geometry and target highlighting.
// A click elsewhere is ordinary step editing; dragging from the tiny handle
// NEVER toggles a gate, opens a chord panel, or changes a value on mouse-down.
juce::Rectangle<float> PolyrhythmMIDIEditor::copyHandle(
    juce::Rectangle<float> bounds) const noexcept
{
    const float side=juce::jlimit(5.0f,7.5f,bounds.getWidth()*0.20f);
    return {bounds.getRight()-side-3.0f,bounds.getBottom()-side-2.0f,side,side};
}
// The power mark in the corner of a PITCH cell.
juce::Rectangle<float> PolyrhythmMIDIEditor::pitchPowerHandle(
    juce::Rectangle<float> bounds) const noexcept
{
    const float side=juce::jlimit(8.0f,11.0f,bounds.getWidth()*0.25f);      // v0.25.3: a bit smaller; the mouse has 3 pixels more around it
    return {bounds.getX()+1.5f,bounds.getY()+1.5f,side,side};
}
// The same corner in CHORD and STRUM: empty this cell.
juce::Rectangle<float> PolyrhythmMIDIEditor::emptyButton(
    juce::Rectangle<float> bounds) const noexcept
{
    const float side=juce::jlimit(9.0f,13.0f,bounds.getWidth()*0.30f);
    return {bounds.getX()+1.5f,bounds.getY()+1.5f,side,side};
}
PolyrhythmMIDIEditor::CopyCell PolyrhythmMIDIEditor::emptyButtonAt(juce::Point<float> point) const
{
    if (!processor.getChordLaneShown() || point.y < getHeight()*0.110f || point.y >= getHeight()*0.918f) return {};
    for (int i=0; i<visibleSteps; ++i)
    {
        const int step=chordPage*visibleSteps+i;
        if (step<processor.getChordLaneLength() && processor.getChordNoteCount(step)>0 && emptyButton(chordCell(i)).expanded(1.5f).contains(point)) return {lanes+1,step,chordCell(i)};
        if (strumStripVisible() && step<processor.getStrumLength() && processor.getStrumStep(step)!=0 && emptyButton(strumCell(i)).expanded(1.5f).contains(point)) return {lanes+2,step,strumCell(i)};
    }
    return {};
}
// Only in the cell under the mouse, so the lane stays calm. Warm like the power button of PITCH.
void PolyrhythmMIDIEditor::paintEmptyButtons(juce::Graphics& g)
{
    if (!processor.getChordLaneShown() || copySourceRow >= 0) return;
    juce::Graphics::ScopedSaveState guard(g);
    g.reduceClipRegion(0, juce::roundToInt(getHeight() * 0.110f), getWidth(), juce::roundToInt(getHeight() * 0.808f));
    for (int i=0; i<visibleSteps; ++i)
    {
        const int step=chordPage*visibleSteps+i;
        const auto draw=[&](juce::Rectangle<float> cellBox)
        {
            if (!cellBox.contains(mousePoint)) return;
            const auto b=emptyButton(cellBox);
            pnordeWarmButton(g,b,themes[themeIndex].coral,b.expanded(1.5f).contains(mousePoint),true);
            const auto c=b.getCentre(); const float r=b.getWidth()*0.20f;
            g.setColour(juce::Colours::white);
            g.drawLine(c.x-r,c.y-r,c.x+r,c.y+r,1.6f); g.drawLine(c.x-r,c.y+r,c.x+r,c.y-r,1.6f);
        };
        if (step<processor.getChordLaneLength() && processor.getChordNoteCount(step)>0) draw(chordCell(i));
        if (strumStripVisible() && step<processor.getStrumLength() && processor.getStrumStep(step)!=0) draw(strumCell(i));
    }
}
// Which of them is under the mouse?
PolyrhythmMIDIEditor::CopyCell PolyrhythmMIDIEditor::pitchPowerAt(
    juce::Point<float> point) const
{
    CopyCell hit;
    if (!rowVisible(1) || point.y < getHeight()*0.110f ||
        point.y >= getHeight()*0.918f) return hit;
    const auto& pitch = lane[1];
    for (int i=0; i<visibleSteps; ++i)
    {
        const int visible = pitch.page*visibleSteps+i;
        if (visible >= pitch.length) break;
        const auto bounds = cell(1,i);
        if (bounds.contains(point) && pitchPowerHandle(bounds).expanded(3.0f).contains(point))      // only where you see it
            return {1,storedStepAt(1,visible),bounds};
    }
    return hit;
}
// Is there something to copy in this cell? Only then the round handle appears.
bool PolyrhythmMIDIEditor::hasCopySource(int row,int step) const noexcept
{
    if (step<0 || step>=PolyrhythmMIDIProcessor::maxSteps) return false;
    if (row==lanes+1) return processor.getChordNoteCount(step)>0;
    if (row==lanes) return processor.getProgramLaneValue(step)>0;
    // Binary controls don't need a copy handle. Only continuous/note-like
    // parameters do; PITCH uses a separate power icon in the opposite corner.
    if (row==0 || (row>=7 && isLaneType(row,PnordeLane::Type::sustain))) return false;
    return row>0 && row<lanes;
}
// The cell under the mouse, and with `requireHandle` only its round copy handle.
PolyrhythmMIDIEditor::CopyCell PolyrhythmMIDIEditor::copyCellAt(
    juce::Point<float> point,bool requireHandle) const
{
    CopyCell result;
    // Never allow a copy gesture to interact with fixed headers or footer.
    if (point.y < getHeight()*0.110f || point.y >= getHeight()*0.918f)
        return result;
    for (int row=0; row<PolyrhythmMIDIProcessor::visualLaneCount; ++row)
    {
        if (row<lanes && !rowVisible(row)) continue;
        if (row>=lanes && !rowVisible(row)) continue;
        const int length = row==lanes+1 ? processor.getChordLaneLength()
            : row==lanes ? processor.getProgramLaneLength() : lane[static_cast<size_t>(row)].length;
        const int page = row==lanes+1 ? chordPage : row==lanes ? programLanePage
            : lane[static_cast<size_t>(row)].page;
        for (int i=0; i<visibleSteps; ++i)
        {
            const int visible=page*visibleSteps+i;
            if (visible>=length || visible>=PolyrhythmMIDIProcessor::maxSteps) continue;
            const auto bounds=row==lanes+1 ? chordCell(i)
                : row==lanes ? programLaneCell(i) : cell(row,i);
            const int stored=row==lanes+1 ? visible
                : row==lanes ? storedProgramStepAt(visible) : storedStepAt(row,visible);
            if (!bounds.contains(point)) continue;
            if (requireHandle && (!hasCopySource(row,stored) ||
                !copyHandle(bounds).expanded(2.0f).contains(point))) continue;
            return {row,stored,bounds};
        }
    }
    return result;
}
// The rope was dropped: copy the cell with everything that belongs to it.
void PolyrhythmMIDIEditor::commitCellCopy(int row,int source,int destination)
{
    if (row<0 || source==destination || source<0 || destination<0) return;
    beginEdit();
    if (row==lanes+1)
    {
        processor.copyChordStep(source,destination);
    }
    else if (row==lanes)
    {
        processor.setProgramLaneValue(destination,processor.getProgramLaneValue(source));
        processor.setCellProbability(lanes,destination,
            processor.getCellProbability(lanes,source));
        processor.setCellRounds(lanes,destination,processor.getCellRounds(lanes,source));
    }
    else
    {   // v0.25.0: the cell with everything that belongs to it, also the own roll of a RATCHET cell
        processor.copyCell(row,source,destination);
        if (row!=0) lane[static_cast<size_t>(row)].values[static_cast<size_t>(destination)]=processor.getLaneValue(row,source);
    }
    finishEdit();
    copyFlashRow=row;
    copyFlashStep=destination;
    copyFlashIntensity=1.0f;
    repaint();
}

// What was clicked? The checks run from the smallest thing to the biggest.
void PolyrhythmMIDIEditor::mouseDown(const juce::MouseEvent& e)
{
    if (chordStrip != nullptr) chordStrip->leave(true);
    if (bottomLeftResizeBounds().contains(e.getPosition()))
    {
        bottomLeftResizeActive = true;
        bottomLeftResizeOrigin = e.getPosition();
        return;
    }
    const auto clickPoint = e.getEventRelativeTo(this).position;
    if (e.mods.isLeftButtonDown() && !e.mods.isPopupMenu())
    {
        const auto power = pitchPowerAt(clickPoint);
        if (power.row==1)
        {
            beginEdit();
            processor.setPitchCellEnabled(power.step,!processor.getPitchCellEnabled(power.step));
            finishEdit(); repaint(); return;
        }
    }
    if (e.mods.isLeftButtonDown() && !e.mods.isPopupMenu())
    {
        const auto source=copyCellAt(clickPoint,true);
        if (source.row>=0)
        {
            copySourceRow=source.row;
            copySourceStep=source.step;
            copySourceBounds=source.bounds;
            copyTargetRow=copyTargetStep=-1;
            copyCursor=clickPoint;
            copyTargetGlow=0.0f;
            repaint();
            return;
        }
    }
    if (e.mods.isLeftButtonDown() && !e.mods.isPopupMenu()
        && insertPlusFade > 0.18f && insertAfterRow >= 0
        && insertionLaneAt(clickPoint) == insertAfterRow
        && insertLaneButton(insertAfterRow).expanded(5.0f).contains(clickPoint))
    {
        showAddLaneMenu(insertAfterRow);
        return;
    }
    if (e.mods.isLeftButtonDown() && !e.mods.isPopupMenu() &&
        clickPoint.y >= getHeight()*0.110f && clickPoint.y < getHeight()*0.918f)
    {
        if (const int row = laneMenuAt(clickPoint); row >= 0) { openLaneMenu(row); return; }
        if (const int row = muteAt(clickPoint); row >= 0) { switchMute(row); return; }                      // v0.25.0
        for (int row=1; row<=bassStrip;++row)
        {
            if(reorderHandle(row).contains(clickPoint))
            {
                dragFromRow=dragTargetRow=row;
                dragSlot={};
                laneDragActive=false;
                laneDragOrigin=clickPoint;
                repaint();
                return;
            }
        }
    }
    if (e.mods.isPopupMenu())
        if (const int row = muteAt(clickPoint); row >= 0) { openLaneMenu(row); return; }                    // v0.25.0
    if (processor.getChordLaneShown() && bassMouseDown(e, e.getEventRelativeTo(this).position)) return;
    if (e.mods.isLeftButtonDown() && !e.mods.isAnyModifierKeyDown())
        if (const auto hit = emptyButtonAt(clickPoint); hit.row >= 0)
        {   // v0.25.2: the x in the corner
            beginEdit(); if (hit.row == lanes + 1) processor.emptyChordCell(hit.step); else processor.emptyStrumCell(hit.step); finishEdit();
            repaint();
            return;
        }
    if (processor.getChordLaneShown() && strumMouseDown(e, e.getEventRelativeTo(this).position)) return;
    if (beginMarkerDown(e)) return;                        // v0.23.0
    if (e.mods.isLeftButtonDown() && !e.mods.isPopupMenu())
    {   // v0.25.0: only the corner with the cog. The cell can be dragged there as well: mouseUp() opens the window when it was a click
        cogPressed = e.mods.isAltDown() || e.mods.isCommandDown() ? std::pair<int, int>(-1, -1) : ratchetCellAt(e.getEventRelativeTo(this).position, true);
    }
    if (e.mods.isPopupMenu())
        if (const auto place = stepNumberAt(e.getEventRelativeTo(this).position); place.first >= 0) { showStepMenu(place.first, place.second); return; }
    // CHORD uses the same page/length/start conventions as the other rows.
    // Step-number clicks set the end; Ctrl/Cmd+step-number sets the start.
    const auto chordPoint = e.getEventRelativeTo(this).position;
    const float chordTop = chordLaneTop();
    const float chordH = static_cast<float>(getHeight());
    if (processor.getChordLaneShown() && chordPoint.y >= chordTop - chordH * 0.008f &&
        chordPoint.y < chordTop + chordH * 0.100f)
    {
        if (e.mods.isPopupMenu())
        {   // v0.25.2: on a chord its own window (chance, every Nth time), everywhere else the menu of the lane
            if (const auto hit = cellUnder(chordPoint); hit.row >= 0) showCellWindow(hit.row, hit.step, hit.area.toNearestInt()); else showChordLaneMenu();
            return;
        }
        // CHORDS | MELODY | BOTH (per Quick Program). The notes never change.
        for (int mode = 0; mode < 3; ++mode)
            if (chordModeBox(mode).contains(chordPoint)) { if (chordMode() != mode) setChordMode(mode); return; }
        const bool upper = chordPoint.y >= chordTop + chordH * 0.010f &&
                           chordPoint.y <= chordTop + chordH * 0.039f;
        const bool lower = chordPoint.y >= chordTop + chordH * 0.051f &&
                           chordPoint.y <= chordTop + chordH * 0.085f;
        if (chordPoint.x >= workLeft() + 210.0f && chordPoint.x < workLeft() + 240.0f)
        {
            if (upper && processor.getChordLaneLength() > 16)
            {
                beginEdit(); processor.setChordLaneLength(juce::jmax(16,
                    processor.getChordLaneLength() - 16)); finishEdit();
                chordPage = juce::jmin(chordPage, (processor.getChordLaneLength() - 1) / visibleSteps);
            }
            else if (lower) chordPage = juce::jmax(0, chordPage - 1);
            repaint(); return;
        }
        if (chordPoint.x >= pageStartX() && chordPoint.x < pageStartX() + 34.0f)
        {
            if (upper && processor.getChordLaneLength() < 128)
            { beginEdit(); processor.setChordLaneLength(juce::jmin(128,
                processor.getChordLaneLength() + 16)); finishEdit(); }
            else if (lower) chordPage = juce::jmin(
                (processor.getChordLaneLength() - 1) / visibleSteps, chordPage + 1);
            repaint(); return;
        }
        if (clickChordSwitch(chordPoint)) return;            // v0.25.1
        if (chordLengthBox().contains(chordPoint))
        { showChordLaneMenu(); return; }
        for (int i = 0; i < visibleSteps; ++i)
        {
            const int step = chordPage * visibleSteps + i;
            if (step >= PolyrhythmMIDIProcessor::maxSteps) break;
            const auto cellBounds = chordCell(i);
            const juce::Rectangle<float> numberHit(cellBounds.getX(),
                chordTop + chordH * 0.025f, cellBounds.getWidth(), chordH * 0.023f);
            if (numberHit.contains(chordPoint))
            {
                if (!e.mods.isCommandDown() && numberBringsBegin(lanes + 1, step)) return;
                beginEdit();
                if (e.mods.isCommandDown())
                {
                    if (step < processor.getChordLaneLength())
                        processor.setChordLaneStart(step);
                }
                else processor.setChordLaneLength(step + 1);
                finishEdit();
                chordPage = juce::jmin(chordPage,
                    (processor.getChordLaneLength() - 1) / visibleSteps);
                repaint(); return;
            }
            if (e.mods.isCommandDown() && cellBounds.contains(chordPoint))
            {
                if (step < processor.getChordLaneLength())
                { beginEdit(); processor.setChordLaneStart(step); finishEdit(); repaint(); }
                return;
            }
            if (step < processor.getChordLaneLength() && cellBounds.contains(chordPoint))
            { showChordRecorder(step); return; }
        }
    }
    if (e.mods.isCommandDown() && e.mods.isLeftButtonDown())
    {
        const auto pt = e.getEventRelativeTo(this).position;
        for (int row = 0; row < lanes; ++row)
        {
            if (!rowVisible(row)) continue;
            const auto label = juce::Rectangle<float>(workLeft() + 42.0f,
                rowTop(row) - getHeight()*0.001f, 160.0f, getHeight()*0.034f);
            if (label.contains(pt)) { showLaneDirectionPanel(row); return; }
        }
    }
    if (e.mods.isPopupMenu())
    {
        const auto pt=e.getEventRelativeTo(this).position;
        // A right-click ON a cell opens its own window (PnordeCellWindow.inl). A right-click on
        // the lane NAME still opens the familiar direction/length menu.
        if (const auto hit = cellUnder(pt); hit.row >= 0) { showCellWindow(hit.row, hit.step, hit.area.toNearestInt()); return; }
        if (processor.getProgramLaneEnabled() &&
            pt.y >= programLaneTop() - getHeight()*0.008f &&
            pt.y < programLaneTop() + getHeight()*0.099f)
        { showProgramLaneMenu(); return; }
        for (int row=0; row<lanes; ++row)
        {
            if (!rowVisible(row)) continue;
            const auto labelRect=juce::Rectangle<float>(workLeft()+42.0f,
                rowTop(row)-getHeight()*0.001f,160.0f,getHeight()*0.034f);
            if (labelRect.contains(pt)) {showLaneDirectionMenu(row); return;}
        }
        return;
    }
    if (!e.mods.isLeftButtonDown()) return;
    // For events forwarded from the editable Macro label, coordinates are
    // relative to the editor, not to the TextEditor child.
    const auto local = e.getEventRelativeTo(this).position;
    // Dedicated PROGRAM lane: normal click cycles OFF->P1->P2->P3->P4;
    // Ctrl/Cmd-click a cell sets the start marker. Right-click offers bounded
    // length / clock / timing / navigation controls. No MIDI output here.
    if (processor.getProgramLaneEnabled() &&
        local.y >= programLaneTop() - getHeight() * 0.008f &&
        local.y < programLaneTop() + getHeight() * 0.099f)
    {
        if (e.mods.isPopupMenu()) { showProgramLaneMenu(); return; }
        if (e.mods.isLeftButtonDown())
        {
            const float top = programLaneTop(), hh = static_cast<float>(getHeight());
            const bool atTop = local.y >= top + hh * 0.010f &&
                local.y <= top + hh * 0.039f;
            const bool atBottom = local.y >= top + hh * 0.051f &&
                local.y <= top + hh * 0.085f;
            if (local.x >= workLeft() + 210.0f && local.x < workLeft() + 240.0f)
            {
                if (atTop && processor.getProgramLaneLength() > 16)
                {
                    beginEdit();
                    processor.setProgramLaneLength(
                        juce::jmax(16, processor.getProgramLaneLength() - 16));
                    finishEdit();
                    programLanePage = juce::jmin(programLanePage,
                        (processor.getProgramLaneLength() - 1) / visibleSteps);
                }
                else if (atBottom) programLanePage = juce::jmax(0, programLanePage - 1);
                repaint(); return;
            }
            if (local.x >= pageStartX() && local.x < pageStartX() + 34.0f)
            {
                if (atTop && processor.getProgramLaneLength() < 128)
                { beginEdit();
                    processor.setProgramLaneLength(
                        juce::jmin(128, processor.getProgramLaneLength() + 16));
                  finishEdit(); }
                else if (atBottom)
                    programLanePage = juce::jmin((processor.getProgramLaneLength() - 1)
                        / visibleSteps, programLanePage + 1);
                repaint(); return;
            }
            if (local.x > workLeft()+47.0f && local.x < workLeft()+184.0f)
            { showProgramLaneMenu(); return; }
            for (int i = 0; i < visibleSteps; ++i)
            {
                const int index = programLanePage * visibleSteps + i;
                if (index >= PolyrhythmMIDIProcessor::maxSteps) continue;
                const auto b = programLaneCell(i);
                const juce::Rectangle<float> numberHit(b.getX(),
                    top + hh * 0.025f, b.getWidth(), hh * 0.023f);
                if (numberHit.contains(local))
                {
                    if (!e.mods.isCommandDown() && numberBringsBegin(lanes, index)) return;
                    beginEdit();
                    if (e.mods.isCommandDown()) processor.setProgramLaneStart(index);
                    else processor.setProgramLaneLength(index + 1);
                    finishEdit(); repaint(); return;
                }
                if (!b.contains(local) || index >= processor.getProgramLaneLength()) continue;
                if (e.mods.isCommandDown())
                { beginEdit(); processor.setProgramLaneStart(index); finishEdit(); }
                else
                {
                    const int source = storedProgramStepAt(index);
                    beginEdit();
                    const int choice = (processor.getProgramLaneValue(source) + 1) % 5;
                    processor.setProgramLaneValue(source, choice);
                    if (e.mods.isAltDown() && altPaintingEnabled())
                    {
                        // ALT paints the same PROGRAM choice across the stroke.
                        paintRow = lanes; paintLastVisibleStep = index;
                        paintGateOrProgram = choice;
                    }
                    else finishEdit();
                }
                repaint(); return;
            }
        }
        return;
    }
    // Clickable identity text: dismiss-on-outside-click, with no overlay timers.
    if (e.eventComponent == this)
    {
        // Only the height is needed to position the logo hit area.
        const auto h = static_cast<float>(getHeight());
        const juce::Rectangle<float> logo(20.0f, h*0.010f, 220.0f, h*0.080f);
        const auto credit = footerCreditBounds();
        const auto& t = themes[themeIndex];
        if (logo.contains(local) || credit.contains(local))
        {
            const bool bandcamp = credit.contains(local);
            auto content = std::make_unique<PnordeInfoPanel>(
                bandcamp ? PnordeInfoPanel::Kind::bandcamp
                         : PnordeInfoPanel::Kind::about,
                t.paper, t.ink, t.teal);
            openContainedPanel(std::move(content),
                (bandcamp ? credit : logo).toNearestInt());
            return;
        }
    }
    if (e.eventComponent != this) return;
    if (local.y < getHeight() * 0.110f || local.y >= getHeight() * 0.918f) return;
    for (int row = 0; row < lanes; ++row)
    {
        if (!rowVisible(row)) continue;
        auto& l = lane[static_cast<size_t>(row)];
        if (lengthBox(row).contains(e.position))
        {
            beginEdit();
            l.lengthDrag = true; l.startLength = l.length; l.dragOrigin = e.getPosition();
            repaint(); // Show Set Sequence Length help immediately on click-and-hold.
            return;
        }
        // Ctrl (Windows/Linux) or Cmd (macOS) + step NUMBER selects a start
        // within the CURRENT lane length, without changing sequence length.
        // The number hit has priority over the draggable end-of-lane marker.
        if (e.mods.isCommandDown())
        {
            for (int i = 0; i < visibleSteps; ++i)
            {
                const auto b = cell(row, i);
                const int absoluteStep = l.page * visibleSteps + i;
                const juce::Rectangle<float> numberHit(b.getX(),
                    rowTop(row) + getHeight() * 0.027f,
                    b.getWidth(), getHeight() * 0.023f);
                if (numberHit.contains(e.position))
                {
                    if (absoluteStep < l.length)
                    {
                        beginEdit(); processor.setLaneStartStep(row, absoluteStep); finishEdit();
                        repaint();
                    }
                    return; // Never shorten the lane via a modified click.
                }
            }
        }
        // Clicking the tiny play-arrow region resets a custom start to 1.
        // The ordinary number click outside the arrow still changes length.
        if (!e.mods.isCommandDown())
        {
            const int localStart = processor.getLaneStartStep(row) == processor.getLaneBegin(row) ? -1 : processor.getLaneStartStep(row) - l.page * visibleSteps;
            if (localStart >= 0 && localStart < visibleSteps)
            {
                const auto b = cell(row, localStart);
                const juce::Rectangle<float> startHit(b.getX() - 9.0f,
                    b.getY() - getHeight() * 0.024f, 14.0f,
                    getHeight() * 0.023f);
                if (startHit.contains(e.position))
                {
                    beginEdit(); processor.setLaneStartStep(row, 0); finishEdit();
                    repaint();
                    return;
                }
            }
        }
        if (l.page == (l.length - 1) / visibleSteps && markerBox(row).contains(e.position))
        {
            beginEdit();
            l.markerDrag = true; l.rippleX = markerX(row); l.rippleProgress = 0.0f; return;
        }
        // Clicking a step NUMBER (not its value bar) sets the lane length.
        // The audio/MIDI length changes immediately; the boundary arrow springs
        // visually toward its new position in timerCallback().
        for (int i = 0; i < visibleSteps; ++i)
        {
            const auto bounds = cell(row, i);
            const juce::Rectangle<float> numberHit(bounds.getX(),
                rowTop(row) + getHeight() * 0.027f,
                bounds.getWidth(), getHeight() * 0.023f);
            if (numberHit.contains(e.position))
            {
                if (numberBringsBegin(row, l.page * visibleSteps + i)) return;
                beginEdit();
                l.numberDrag = true;
                setLength(row, l.page * visibleSteps + i + 1, false);
                l.rippleX = markerX(row);
                l.rippleProgress = 0.0f;
                return;
            }
        }
        for (int i = 0; i < visibleSteps; ++i)
        {
            const int visible = l.page * visibleSteps + i;
            if (visible >= l.length || !cell(row, i).contains(e.position)) continue;
            const int index = storedStepAt(row, visible);
            l.interactionFlash[index] = 1.0f;
            if (row == 0)
            {
                beginEdit();
                const bool enabled = !processor.getStepEnabled(index);
                processor.setStepEnabled(index, enabled);
                if (e.mods.isAltDown() && altPaintingEnabled())
                {
                    paintRow = 0; paintLastVisibleStep = visible;
                    paintGateOrProgram = enabled ? 1 : 0;
                }
                else finishEdit();
            }
            else
            {
                beginEdit();
                if (isMutate(row) && !e.mods.isAnyModifierKeyDown()) mutatePressed = index;      // v0.25.0: a click opens its list
                l.valueDrag = true;
                l.draggedStep = index;
                l.dragStartValue = l.values[static_cast<size_t>(index)];
                l.dragOrigin = e.getPosition();
                if (e.mods.isAltDown() && altPaintingEnabled())
                {
                    // ALT means "draw across cells", not "drag one cell".
                    // Remember the selected lane and starting value, and
                    // leave all probability/secondary values unchanged.
                    paintRow = row;
                    paintLastVisibleStep = visible;
                    paintStartY = e.getPosition().y;
                    // PAN is special: its vertical control is GLIDE, while
                    // horizontal position is the separate CC10 pan setting.
                    // An ALT brush edits only the VERTICAL control.
                    paintBaseValue = isLaneType(row, PnordeLane::Type::pan)
                        ? processor.getOptionalGlide(row, index)
                        : l.dragStartValue;
                    paintAllowedPitches = PnordeScaleDegreeEdit::buildAllowedPitches(
                        processor.getScale());
                    paintBaseDegree = PnordeScaleDegreeEdit::nearestIndex(
                        paintAllowedPitches, paintBaseValue);
                }

                // A new numeric drag takes priority over an old fading CC
                // glide dial. Only dual-value lanes re-enable that dial below.
                ccPopupAlpha = 0.0f;
                ccPopupRow = -1;

                // Prepare the SAME complete musical staircase for both
                // ordinary PITCH dragging and CTRL+drag. The list contains
                // every allowed note above AND below the tonic, so moving
                // one mouse increment always reaches the next scale note.
                // KEY is deliberately absent: it only transposes MIDI output.
                if (row == 1)
                {
                    groupAllowedPitches = PnordeScaleDegreeEdit::buildAllowedPitches(
                        processor.getScale());
                    singleDragDegreeIndex = PnordeScaleDegreeEdit::nearestIndex(
                        groupAllowedPitches, l.dragStartValue);
                }

                // CTRL+left-drag on a VALUE cell edits the entire visible
                // page. It DOES NOT apply to SEQ gate or PROGRAM, and sustain
                // is an ON/OFF switch rather than a continuously editable
                // number, so sustain also keeps its normal click behaviour.
                //
                // We copy every starting value NOW. Later mouse movements
                // are always calculated from this frozen copy; dragging back
                // to where you started restores the exact original values.
                if (e.mods.isCommandDown() &&
                    !isLaneType(row, PnordeLane::Type::sustain))
                {
                    groupDragRow = row;
                    groupDragFirstStep = l.page * visibleSteps;
                    groupDragCellCount = juce::jlimit(0, visibleSteps,
                        l.length - groupDragFirstStep);
                    groupDragScale = processor.getScale();
                    if (row == 1)
                        groupAllowedPitches = PnordeScaleDegreeEdit::buildAllowedPitches(groupDragScale);
                    for (int c = 0; c < groupDragCellCount; ++c)
                    {
                        const int source = storedStepAt(row, groupDragFirstStep + c);
                        const int original = isLaneType(row, PnordeLane::Type::pan)
                            ? processor.getOptionalGlide(row, source)
                            : l.values[static_cast<std::size_t>(source)];
                        groupOriginal[static_cast<std::size_t>(c)] = original;
                        if (row == 1)
                            groupDegreeIndex[static_cast<std::size_t>(c)] =
                                PnordeScaleDegreeEdit::nearestIndex(groupAllowedPitches, original);
                    }
                }
                if (isLaneType(row, PnordeLane::Type::sustain))
                {
                    const int newValue = l.values[index] >= 50 ? 0 : 100;
                    processor.setLaneValue(row, index, newValue);
                    l.values[index] = newValue;
                    l.valueDrag = false;
                }
                if (isLaneType(row, PnordeLane::Type::vibrato))
                    l.dragStartDepth = processor.getVibratoDepth(index);
                const bool eligibleGlide = row == 6 || (row >= 7 &&
                    (isLaneType(row, PnordeLane::Type::ccMacro) ||
                     isLaneType(row, PnordeLane::Type::modWheel) ||
                     isLaneType(row, PnordeLane::Type::expression) ||
                     isLaneType(row, PnordeLane::Type::vibrato) ||
                     isLaneType(row, PnordeLane::Type::pan)));
                if (eligibleGlide)
                {
                    const int previous = row == 6 ? processor.getAftertouchGlide(index)
                        : isLaneType(row, PnordeLane::Type::ccMacro) ? processor.getCCTransitionMs(row-7, index)
                        : processor.getOptionalGlide(row, index);
                    l.dragStartTransitionMs = juce::jlimit(0, 100, previous);
                    ccPopupRow = row;
                    ccPopupStep = index;
                    ccPopupAlpha = 1.0f;
                    ccPopupPoint = e.position;
                }
            }
            repaint(); return;
        }
    }
}
// From the mouse position to the value of a cell.
void PolyrhythmMIDIEditor::updateDragValue(int row, const juce::MouseEvent& e)
{
    auto& l = lane[static_cast<size_t>(row)];
    if (!l.valueDrag || l.draggedStep < 0) return;
    const int dy = l.dragOrigin.y - e.getPosition().y;

    if (groupDragRow == row && groupDragCellCount > 0)
    {
        // ================================================================
        // CTRL+DRAG: MOVE ONE VISIBLE PAGE TOGETHER (BEGINNER EXPLANATION)
        // ================================================================
        // The vertical mouse movement becomes a single "delta": how far
        // ALL cells move. For PITCH that means SCALE DEGREES, not semitones.
        // Other lanes move their normal numeric values by the same amount.
        // Horizontal mouse movement is ignored here, so dual-value controls
        // such as Vibrato and Macros keep their second control untouched.
        // A whole scale-degree jump needs more mouse movement than a 1%
        // CC adjustment. FREE uses the smaller 0.1-semitone pitch units.
        // SHIFT always makes the gesture more precise (slower).
        const float sensitivity = isLaneType(row, PnordeLane::Type::pan)
            ? (e.mods.isShiftDown() ? 12.0f : 3.5f)
            : row == 1 && groupDragScale != 13
                ? (e.mods.isShiftDown() ? 48.0f : 28.0f)
                : row == 1 ? (e.mods.isShiftDown() ? 12.0f : 1.8f)
                           : (e.mods.isShiftDown() ? 12.0f : 3.5f);
        const int proposed = juce::roundToInt(dy / sensitivity);
        int sharedDelta = 0;
        const bool isPitch = row == 1;
        if (isPitch)
        {
            // PITCH: clamp the entire group against the first cell to
            // reach the bottom or top scale degree. ALL cells therefore
            // stay between -12 and +12 semitones, even in FREE mode.
            // At zero movement, restore original raw values exactly.
            sharedDelta = PnordeScaleDegreeEdit::boundedGroupDelta(
                groupDegreeIndex.data(), groupDragCellCount, proposed,
                0, juce::jmax(0, groupAllowedPitches.count - 1));
        }
        else
        {
            // These are the real allowed limits used by PNORDE's
            // processor: octave +/-4, MIDI channel 0..16 (0=Default),
            // velocity/gate 1..100, other controls 0..100. In PAN, the
            // VERTICAL axis is glide 0..100; CC10 pan position stays put.
            const int low = row == 4 ? -4 : row >= 5 ? 0 : 1;
            const int high = isRatchet(row) ? (processor.getRatchet().open ? PnordeRatchet::most : PnordeRatchet::usualMost) : isSixteenLane(row) ? 16
                : row == 4 ? 4 : 100;
            sharedDelta = isMutate(row) ? proposed : PnordeScaleDegreeEdit::boundedGroupDelta(
                groupOriginal.data(), groupDragCellCount, proposed, low, high);
        }

        for (int c = 0; c < groupDragCellCount; ++c)
        {
            const int visible = groupDragFirstStep + c;
            const int index = storedStepAt(row, visible);
            // Never write outside the actual lane or the 128-cell array.
            if (visible < 0 || visible >= l.length || index >= PolyrhythmMIDIProcessor::maxSteps)
                continue;
            const int original = groupOriginal[static_cast<std::size_t>(c)];
            const int value = isPitch && sharedDelta != 0
                ? groupAllowedPitches.values[static_cast<std::size_t>(
                    groupDegreeIndex[static_cast<std::size_t>(c)] + sharedDelta)]
                : !isMutate(row) ? original + sharedDelta
                : original > PnordeMutate::most ? original : draggedMutate(original, sharedDelta);      // a RESTORE stays one
            // Keep both the on-screen model and the audio engine in sync.
            // setLaneValue() applies its own final safety clamp too.
            if (isLaneType(row, PnordeLane::Type::pan))
                processor.setOptionalGlide(row, index, value);
            else
            {
                l.values[static_cast<std::size_t>(index)] = value;
                processor.setLaneValue(row, index, value);
            }
            l.interactionFlash[static_cast<std::size_t>(index)] = 1.0f;
            const float targetFill = cellFill(row, value);
            if (!isLaneType(row, PnordeLane::Type::pan))
                l.visualFill[static_cast<std::size_t>(index)] +=
                    (targetFill - l.visualFill[static_cast<std::size_t>(index)]) * 0.45f;
        }
        repaintEditedLane(row);
        return;
    }

    const bool macro = row >= 7 && isLaneType(row, PnordeLane::Type::ccMacro);
    const bool vibrato = isLaneType(row, PnordeLane::Type::vibrato);
    const bool pan = isLaneType(row, PnordeLane::Type::pan);
    const bool dedicatedGlide = row >= 7 && (
        isLaneType(row, PnordeLane::Type::modWheel) ||
        isLaneType(row, PnordeLane::Type::expression) || vibrato || pan);
    const int dx = e.getPosition().x - l.dragOrigin.x;
    // PAN: left/right -> CC10 (0..127), up/down -> Glide 0..100.
    // These two axes never influence each other.
    // VIBRATO retains horizontal depth; Shift+horizontal adjusts glide.
    if (row == 6 || macro || dedicatedGlide)
    {
        const bool editingGlide = !vibrato || e.mods.isShiftDown();
        if ((pan ? dy != 0 : dx != 0) && editingGlide)
        {
            const float glideSensitivity = e.mods.isShiftDown() ? 6.0f : 2.0f;
            const int glideDelta = pan ? dy : dx;
            const int glide = juce::jlimit(0, 100,
                l.dragStartTransitionMs + juce::roundToInt(glideDelta / glideSensitivity));
            if (row == 6) processor.setAftertouchGlide(l.draggedStep, glide);
            else if (macro) processor.setCCTransitionMs(row-7, l.draggedStep, glide);
            else processor.setOptionalGlide(row, l.draggedStep, glide);
        }
        ccPopupAlpha = 1.0f;
    }
    if (vibrato && !e.mods.isShiftDown())
        processor.setVibratoDepth(l.draggedStep,
            l.dragStartDepth + juce::roundToInt(dx / 2.5f));
    // For other numeric lanes, ordinary drag works in the original units.
    // The PITCH lane is handled separately BELOW, because merely moving by
    // semitones and snapping at display time causes duplicate/skipped notes.
    const float sensitivity = e.mods.isShiftDown() ? 12.0f : isRatchet(row) && processor.ratchetMost(l.draggedStep) > 16 ? 2.2f : 3.5f;
    const int maximum = isSixteenLane(row) ? cellMost(row, l.draggedStep) : isLaneType(row, PnordeLane::Type::pan) ? 127 : row == 1 ? 120 : row == 4 ? 4 : 100;
    const int minimum = row == 1 ? -120 : row == 4 ? -4 : row >= 5 ? 0 : 1;
    // For Pan, a vertical-only drag cannot modify the Pan value.
    const int amount = juce::roundToInt((pan ? dx : dy) /
        (pan ? (e.mods.isShiftDown() ? 6.0f : 2.0f) : sensitivity));
    const int value = isMutate(row) ? draggedMutate(l.dragStartValue, amount) : juce::jlimit(minimum, maximum, l.dragStartValue + amount);
    // ================================================================
    // ORDINARY PITCH DRAG: ONE MOUSE INCREMENT = ONE MUSICAL SCALE DEGREE
    // ================================================================
    // Before this fix, dragging +8 -> +9 on Major could DISPLAY the same
    // previous note then jump ahead. That happened because the mouse changed
    // raw semitones, while the display snapped them to a scale AFTERWARDS.
    // We now change the note by stepping directly through the allowed list.
    //
    // With C Major: upward values are 0, +2, +4, +5, +7, +9, +11, +12;
    // downward values are 0, -1, -3, -5, -7, -8, -10, -12.
    // These are BOTH C Major: the negative side repeats the notes below C.
    // With CHROMATIC each step is a semitone; FREE each step is 0.1 semitone.
    //
    // Move from the ORIGINAL mouse-down note, not the previously modified
    // note. Dragging back to the start restores the user's original data.
    int adjusted = value;
    if (row == 1 && groupAllowedPitches.count > 0)
    {
        const float degreeSensitivity = processor.getScale() == 13
            ? (e.mods.isShiftDown() ? 12.0f : 1.8f)
            : (e.mods.isShiftDown() ? 48.0f : 28.0f);
        const int degreeDelta = juce::roundToInt(dy / degreeSensitivity);
        if (degreeDelta == 0)
            adjusted = l.dragStartValue; // Restore even if raw value was off-scale.
        else
        {
            // The next musical degree is unrelated to the member 'next'.
            const int nextDegreeIndex = juce::jlimit(0, groupAllowedPitches.count - 1,
                singleDragDegreeIndex + degreeDelta);
            adjusted = groupAllowedPitches.values[static_cast<std::size_t>(nextDegreeIndex)];
        }
    }
    const auto step = static_cast<size_t>(l.draggedStep);
    l.values[step] = adjusted;
    l.interactionFlash[step] = 1.0f;
    // Keep the audio engine in sync so the timer cannot reset the dragged value.
    processor.setLaneValue(row, l.draggedStep, adjusted);
    // Animate towards the new value immediately; the timer continues the easing.
    const float targetFill = cellFill(row, adjusted);
    l.visualFill[step] += (targetFill - l.visualFill[step]) * 0.45f;
    repaintEditedLane(row);
}
// The mouse moves with the button held.
void PolyrhythmMIDIEditor::mouseDrag(const juce::MouseEvent& e)
{
    if (copySourceRow>=0)
    {
        copyCursor=e.getEventRelativeTo(this).position;
        const auto destination=copyCellAt(copyCursor,false);
        copyTargetRow=destination.row==copySourceRow &&
            destination.step!=copySourceStep ? destination.row : -1;
        copyTargetStep=copyTargetRow>=0 ? destination.step : -1;
        if (copyTargetRow>=0) copyTargetBounds=destination.bounds;
        repaint();
        return;
    }
    if (bottomLeftResizeActive)
    {
        const auto delta = e.getPosition() - bottomLeftResizeOrigin;
        // The resize limits belong to this operation, not the inherited member.
        if (auto* resizeLimits = getConstrainer())
            setSize(juce::jlimit(resizeLimits->getMinimumWidth(), resizeLimits->getMaximumWidth(), getWidth() - delta.x),
                    juce::jlimit(resizeLimits->getMinimumHeight(), resizeLimits->getMaximumHeight(), getHeight() + delta.y));
        bottomLeftResizeOrigin = e.getPosition();
        return;
    }
    if (paintRow >= 0)
    {
        updateAltPainting(e);
        return; // Do NOT run ordinary single-cell dragging as well.
    }
    if (dragFromRow > 0)
    {
        const auto pos = e.getEventRelativeTo(this).position;
        if (std::abs(pos.y - laneDragOrigin.y) > 8.0f)
            laneDragActive = true;
        if (!laneDragActive) return;
        // Smooth scrolling of the normal viewport is retained during drag.
        if (pos.y < getHeight() * 0.16f) targetScrollY -= getHeight() * 0.03f;
        if (pos.y > getHeight() * 0.87f) targetScrollY += getHeight() * 0.03f;
        if (dragFromRow >= strumStrip) { dragSlot = stripSlotAt(pos.y); repaint(); return; }      // v0.25.2
        float nearest = std::numeric_limits<float>::max();
        for (int row = 1; row < PolyrhythmMIDIProcessor::visualLaneCount; ++row)
        {
            if (!rowVisible(row)) continue;
            const float d = std::abs(pos.y - (visualLaneTop(row) + getHeight() * 0.025f));
            if (d < nearest) { nearest = d; dragTargetRow = row; }
        }
        repaint();
        return;
    }
    if (e.eventComponent != this) return;
    if (cogPressed.first >= 0 && e.getDistanceFromDragStart() > 3) cogPressed = { -1, -1 };      // v0.24.1: a drag, not a click
    if (mutatePressed >= 0 && e.getDistanceFromDragStart() > 3) mutatePressed = -1;
    if (beginDragRow >= 0) { beginMarkerDrag(e); return; }
    trackMouse(e.position);
    for (int row = 0; row < lanes; ++row)
    {
        auto& l = lane[static_cast<size_t>(row)];
        if (l.valueDrag) updateDragValue(row, e);
        if (l.numberDrag)
        {
            for (int i = 0; i < visibleSteps; ++i)
            {
                const auto bounds = cell(row, i);
                if (e.position.x >= bounds.getX() && e.position.x < bounds.getRight())
                {
                    const int length = l.page * visibleSteps + i + 1;
                    if (length != l.length) setLength(row, length, false);
                    break;
                }
            }
        }
        if (l.lengthDrag)
        {
            const auto d = e.getPosition() - l.dragOrigin;
            const float divisor = e.mods.isShiftDown() ? 28.0f : 8.0f;
            setLength(row, l.startLength + juce::roundToInt((d.x - d.y) / divisor), true);
        }
        if (l.markerDrag)
        {
            const int base = l.page * visibleSteps;
            int best = base + 1;
            float distance = std::abs(e.position.x - markerXFor(row, best));
            for (int i = 2; i <= visibleSteps; ++i)
            {
                const float candidate = std::abs(e.position.x - markerXFor(row, base + i));
                if (candidate < distance) {distance = candidate; best = base + i;}
            }
            setLength(row, best, false);
        }
    }
}
// The button was released: finish the change.
void PolyrhythmMIDIEditor::mouseUp(const juce::MouseEvent& e)
{
    if (copySourceRow>=0)
    {
        const auto dest=copyCellAt(e.getEventRelativeTo(this).position,false);
        if (dest.row==copySourceRow && dest.step!=copySourceStep)
            commitCellCopy(copySourceRow,copySourceStep,dest.step);
        copySourceRow=copySourceStep=copyTargetRow=copyTargetStep=-1;
        copyTargetGlow=0.0f;
        repaint();
        return;
    }
    // The entire mouse gesture, including CTRL edits to many cells,
    // is ONE history item, not a new snapshot for every mouse pixel.
    finishEdit();
    beginDragRow = -1;
    // ALT painting is finished; the next stroke starts with a new brush.
    paintRow = -1;
    paintLastVisibleStep = -1;
    // The next CTRL+drag must capture a NEW snapshot of the current page.
    groupDragRow = -1;
    groupDragCellCount = 0;
    bottomLeftResizeActive = false;
    if (dragFromRow > 0)
    {
        if (dragFromRow >= strumStrip) { if (laneDragActive) dropStrip(); }
        else if (laneDragActive && dragTargetRow > 0 && dragTargetRow != dragFromRow)
        {
            int originPosition=0, destinationPosition=0;
            for (int i=0;i<PolyrhythmMIDIProcessor::visualLaneCount;++i)
            {
                if (processor.getVisualLaneAt(i)==dragFromRow) originPosition=i;
                if (processor.getVisualLaneAt(i)==dragTargetRow) destinationPosition=i;
            }
            beginEdit();
            if (destinationPosition > originPosition)
                processor.moveVisualLaneAfter(dragFromRow, dragTargetRow);
            else
                processor.moveVisualLaneBefore(dragFromRow, dragTargetRow);
            finishEdit();
            // Only the visual permutation changes: same physical MIDI rows,
            // automation parameter IDs and step data remain untouched.
            refreshMacroPlaceholders();
            resized();
        }
        dragFromRow = dragTargetRow = -1;
        laneDragActive = false;
        repaint();
    }
    // Dismiss the contextual length helper immediately on mouse release,
    // including when the host transport is stopped (no animation repaint).
    bool dismissedLengthHelper = false;
    for (auto& l : lane)
    {
        dismissedLengthHelper |= l.lengthDrag;
        l.lengthDrag = false; l.markerDrag = false;
        l.numberDrag = false; l.valueDrag = false; l.draggedStep = -1;
    }
    // Repaint on every release so the large value popup disappears at once,
    // even if Ableton's transport is stopped and the animation timer is idle.
    (void) dismissedLengthHelper;
    repaint();
    if (const int stored = std::exchange(mutatePressed, -1); stored >= 0 && processor.getMutateRow() >= 0) showMutateCellMenu(stored);      // v0.25.0
    if (const auto cog = std::exchange(cogPressed, { -1, -1 }); cog.first >= 0 && rowVisible(cog.first) && isRatchet(cog.first)) openRatchetCell(cog.first, cog.second);
}
// Hover: lights, cursor, handles.
void PolyrhythmMIDIEditor::mouseMove(const juce::MouseEvent& e)
{
    const auto point = e.getEventRelativeTo(this).position;
    const auto id = PnordeLayout::header(getWidth(), getHeight()).identity;
    const bool overLogo = juce::Rectangle<float>((float) id.x, (float) id.y,
        (float) id.w, getHeight() * 0.080f).contains(point);
    const bool overCredit = footerCreditBounds().contains(point);
    if (logoHover != overLogo || creditHover != overCredit)
    {
        logoHover = overLogo; creditHover = overCredit;
        repaint(id.x, id.y, juce::jmax(id.w, 240), juce::jmax(id.h, juce::roundToInt(getHeight() * 0.07f)));
        repaint(footerCreditBounds().toNearestInt().expanded(12));
    }
    if (bottomLeftResizeBounds().contains(e.getPosition()))
    {
        setMouseCursor(juce::MouseCursor::LeftRightResizeCursor);
        return;
    }
    bool overRail = false;
    for (int row = 1; row <= bassStrip; ++row)
            if (reorderHandle(row).contains(point))
                { overRail = true; break; }
    const bool overCopyHandle=copyCellAt(point,true).row>=0;
    const bool overPitchPower=pitchPowerAt(point).row==1 || emptyButtonAt(point).row>=0;
    bool overButton = false;
    if (point.y >= getHeight() * 0.110f && point.y < getHeight() * 0.918f && point.x < gridStartX())
    {
        overButton = laneMenuAt(point) >= 0 || muteAt(point) >= 0;
        for (int mode = 0; mode < 3 && processor.getChordLaneShown(); ++mode) overButton = overButton || chordModeBox(mode).contains(point);
        overButton = overButton || (processor.getChordLaneShown() && chordSwitchHelp(point).isNotEmpty());      // v0.25.1
    }
    const int overBegin = beginMarkerAt(point);           // v0.23.0
    if (overBegin != beginHoverRow)
    {
        for (int row : { overBegin, beginHoverRow }) if (row >= 0) repaint(juce::Rectangle<float>(beginMarkerX(row) - 16.0f, visualLaneTop(row), 36.0f, getHeight() * 0.1f).toNearestInt());
        beginHoverRow = overBegin;
    }
    const bool overCog = ratchetCellAt(point, true).first >= 0;
    hoverCog(ratchetCellAt(point, false), overCog);
    overButton = overButton || overCog;
    setMouseCursor(overBegin >= 0 ? juce::MouseCursor::LeftRightResizeCursor : overButton || overPitchPower ? juce::MouseCursor::PointingHandCursor
        : overCopyHandle || overRail
        ? juce::MouseCursor::DraggingHandCursor
        : juce::MouseCursor::NormalCursor);
    programHoverStep = -1;
    if (processor.getProgramLaneEnabled())
        for (int i = 0; i < visibleSteps; ++i)
            if (programLanePage * visibleSteps + i < processor.getProgramLaneLength()
                && programLaneCell(i).contains(point))
            { programHoverStep = i; break; }
    for (int row = 0; row < lanes; ++row)
    {
        auto& l = lane[static_cast<size_t>(row)];
        l.hovered = -1;
        l.hoverStep = -1;
        if (!rowVisible(row)) continue;
        for (int i = 0; i < visibleSteps; ++i)
        {
            const auto bounds = cell(row, i);
            if (l.page * visibleSteps + i < l.length && bounds.contains(e.position))
                l.hoverStep = i;
            const juce::Rectangle<float> numberHit(bounds.getX(),
                rowTop(row) + getHeight() * 0.027f,
                bounds.getWidth(), getHeight() * 0.023f);
            if (numberHit.contains(e.position)) { l.hovered = i; break; }
        }
    }
    trackMouse(point);      // v0.11.0: only the step under the mouse, not the whole window
    offerChordArrows(point);                                               // v0.14.0
}
// The mouse left the window.
void PolyrhythmMIDIEditor::mouseExit(const juce::MouseEvent&)
{
    if (copySourceRow>=0) return;
    setMouseCursor(juce::MouseCursor::NormalCursor);
    if (logoHover || creditHover) repaint();
    logoHover = creditHover = false;
    programHoverStep = -1;
    for (auto& l : lane) { l.hovered = -1; l.hoverStep = -1; }
    trackMouse({ -1000.0f, -1000.0f });
    hoverCog({ -1, -1 }, false);                          // v0.24.1
    if (chordStrip != nullptr) chordStrip->leave();
}
// Double-click = back to the normal value, or open the editor of a chord.
void PolyrhythmMIDIEditor::mouseDoubleClick(const juce::MouseEvent& e)
{
    if (const int row = beginMarkerAt(e.getEventRelativeTo(this).position); row >= 0)      // v0.23.0: back to step 1
    { beginEdit(); processor.setLaneBegin(row, 0); finishEdit(); repaint(); return; }
    for (int row = 7; row < lanes; ++row)                  // v0.23.0: only MACRO lanes have names of their own
        if (rowVisible(row) && isLaneType(row, PnordeLane::Type::ccMacro)
            && juce::Rectangle<float>(workLeft() + 42.0f, rowTop(row) - getHeight() * 0.001f, 142.0f, getHeight() * 0.034f).contains(e.getEventRelativeTo(this).position))
        { startRename(row); return; }
    // Stage 4: double-click resets used to bypass PNORDE's own Undo history.
    // beginEdit() remembers the "before" state and finishEdit() saves one Undo
    // step ONLY if a value actually changed. Neither function runs in audio.
    for (int row = 0; row < lanes; ++row)
    {
        if (!rowVisible(row)) continue;
        if (lengthBox(row).contains(e.position))
        {
            beginEdit();
            setLength(row, 16, true);
            finishEdit();
            return;
        }
        for (int i = 0; i < visibleSteps; ++i)
        {
            const int visible = lane[row].page * visibleSteps + i;
            const int step = storedStepAt(row, visible);
            if (visible >= processor.getLaneLength(row) || !cell(row, i).contains(e.position))
                continue;
            if (e.mods.isAltDown() || e.mods.isShiftDown())
            {
                beginEdit();
                processor.setLaneStartStep(row, visible);
                finishEdit();
                repaint();
                return;
            }
            if (row == 0 || isMutate(row)) return; // Note on/off is a toggle, not a value slider. MUTATE: a click has opened its list.
            beginEdit();
            const int reset = row == 2 ? 70 : row == 3 ? 50 : isLaneType(row, PnordeLane::Type::pan) ? 64 : 0;
            processor.setLaneValue(row, step, reset);
            if (row >= 7 && isLaneType(row, PnordeLane::Type::ccMacro))
                processor.setCCTransitionMs(row - 7, step, 0);
            if (row == 6) processor.setAftertouchGlide(step, 0);
            if (isLaneType(row, PnordeLane::Type::vibrato)) processor.setVibratoDepth(step, 0);
            lane[row].values[step] = reset;
            finishEdit();
            repaint();
            return;
        }
    }
}
// ---- PNORDE MIDI CABLE -----------------------------------------------------------------
// The button of every MACRO lane: SYNTH, or the cable and the channel of this PNORDE. Cheap: it only changes what is new.
void PolyrhythmMIDIEditor::showCables()
{
    const auto trouble = cableProblem();
    for (int slot = 0; slot < optionalLanes; ++slot)
    {
        auto& b = cableCC[static_cast<size_t>(slot)];
        b.setVisible(learnCC[static_cast<size_t>(slot)].isVisible() && cableShown(slot));      // all windows follow the switch
        if (!b.isVisible()) continue;
        const bool on = processor.isOnCable(slot);
        b.setButtonText(on && !PnordeCable::isOn() ? juce::String("CABLE OFF") : !on ? juce::String("TO: SYNTH") : trouble.isNotEmpty() ? juce::String("NO PORT") : "CABLE " + juce::String(processor.getCableChannel()));
        b.setToggleState(on, juce::dontSendNotification);
        if (!processor.getTooltipsEnabled()) b.setTooltip({});
        else b.setTooltip(!on ? juce::String("Where this MACRO goes. SYNTH: along with the notes. PNORDE MIDI CABLE: to any knob of your DAW that you link with its MIDI mapping.")
                              : trouble.isNotEmpty() ? trouble
                              : "This MACRO moves a knob of your DAW: port " + juce::String(PnordeCable::portName()) + ", channel " + juce::String(processor.getCableChannel()) + ". Click for help, or to send it to the synth again.");
    }
    // MIDI OUT has the cable in its list while it is switched on, and shows it while everything goes through it.
    const auto key = cableKey();
    if (key != cableInMidiOut) refreshMidiOutputMenu();
    if (PnordeCable::isOn() != cablePlaced) placeCableChannel();
}
// Why PNORDE MIDI CABLE has no port, or "".
juce::String PolyrhythmMIDIEditor::cableProblem() const
{
    if (!PnordeCable::isOn()) return "PNORDE MIDI CABLE is switched off on this computer, so a MACRO that is set to it is silent. Switch it on in the cog menu, or send the MACRO to the synth.";
    switch (processor.getCableAnswer())
    {
        case PnordeCable::works: case PnordeCable::opening: case PnordeCable::switchedOff: return {};
        case PnordeCable::usedElsewhere: return "Another program on this computer has the PNORDE MIDI CABLE (the PNORDE program beside your DAW, for example). Close it, and the cable is here within a few seconds.";
        case PnordeCable::noCable: return "The MIDI cable \"" + processor.getCablePort() + "\" is not there. Start it, or choose another PORT (cog, PNORDE MIDI CABLE).";
        case PnordeCable::notPossible: case PnordeCable::notThere:
           #if JUCE_LINUX
            return "This Linux has no ALSA sequencer (the module snd-seq), so PNORDE cannot make a MIDI port.";
           #else
            return "A port of its own needs Windows 11, version 25H2 or newer. Another virtual MIDI cable works, too (" PNORDE_CABLE "): choose it under PORT (cog, PNORDE MIDI CABLE).";
           #endif
        default: return "The PNORDE MIDI CABLE could not be opened. PNORDE tries again every few seconds.";
    }
}
// The menu of that button. The numbers: see cableChosen().
juce::PopupMenu PolyrhythmMIDIEditor::cableMenu(int slot)
{
    const bool on = processor.isOnCable(slot);
    juce::PopupMenu menu;
    if (!PnordeCable::isOn()) { menu.addItem(6, "SWITCH THE PNORDE MIDI CABLE ON   (for this computer)"); menu.addSeparator(); }
    menu.addSectionHeader("WHERE DOES THIS MACRO GO?");
    menu.addItem(1, "SYNTH      along with the notes", true, !on);
    menu.addItem(2, "PNORDE MIDI CABLE      to any knob of your DAW", true, on);
    menu.addSeparator();
    menu.addItem(5, "HOW DO I LINK A KNOB?");
    menu.addItem(9, "CABLE SETTINGS...");
    return menu;
}
// The settings of the cable: cog, PNORDE MIDI CABLE. What is ticked goes through the cable and not to the DAW.
juce::PopupMenu PolyrhythmMIDIEditor::cableSettingsMenu()
{
    const bool on = PnordeCable::isOn();
    juce::PopupMenu menu, port;
    menu.addItem(7, "PNORDE MIDI CABLE IS ON   (for this computer)", true, on);
    if (!on) return menu;                                        // one thing to click, nothing to puzzle over
    if (cableProblem().isNotEmpty()) menu.addItem(16, "NO PORT RIGHT NOW. WHY?");
    menu.addSectionHeader("WHAT GOES THROUGH IT, NOT TO THE DAW");
    const int what = processor.getCablePasses();
    const auto [macros, there] = macrosOnCable();
    const bool along = (what & PnordeCable::controllers) != 0;      // then they go there anyway
    menu.addItem(15, "MACRO lanes" + (macros == 0 ? juce::String("   (this song has none)") : !along && there > 0 && there < macros ? "   (" + juce::String(there) + " of " + juce::String(macros) + ")" : juce::String()), macros > 0 && !along, macros > 0 && (along || there == macros));
    menu.addItem(11, "Notes", true, (what & PnordeCable::notes) != 0);
    menu.addItem(12, "Pitch bend", true, (what & PnordeCable::bends) != 0);
    menu.addItem(13, "Aftertouch", true, (what & PnordeCable::pressure) != 0);
    menu.addItem(14, "Controllers   (mod wheel, pedal, every MACRO)", true, along);
    menu.addItem(10, "EVERYTHING", true, what == PnordeCable::everything);
    menu.addSeparator();
    const int mine = processor.getCableChannel();
    menu.addSubMenu("Channel of this PNORDE" + (mine > 0 ? ": " + juce::String(mine) : juce::String()), cableChannelMenu(100));
    const auto other = processor.getCablePort();
    cablePorts.clear();
    port.addItem(3, juce::String(PnordeCable::portName()) + "   (made by PNORDE)", true, other.isEmpty());
    port.addSeparator();
    for (const auto& d : processor.getAvailableMidiOutputs())
        if (d.name != PnordeCable::portName()) { cablePorts.add(d.name); port.addItem(199 + cablePorts.size(), d.name, true, d.name == other); }
    menu.addSubMenu("Port", port);
    menu.addSeparator();
    menu.addItem(5, "How do I link a knob?");
    menu.addItem(8, "How do I play a synth through it?");
    return menu;
}
// How many MACRO lanes there are, and how many of them are on the cable.
std::pair<int, int> PolyrhythmMIDIEditor::macrosOnCable() const
{
    int macros = 0, there = 0;
    for (int row = 7; row < 7 + processor.getCustomCCCount(); ++row)
        if (isLaneType(row, PnordeLane::Type::ccMacro)) { ++macros; there += processor.isOnCable(row - 7) ? 1 : 0; }
    return { macros, there };
}
// Opens them. After a tick the menu comes back, so you can go on ticking.
void PolyrhythmMIDIEditor::showCableSettings()
{
    const juce::Component::SafePointer<PolyrhythmMIDIEditor> safe(this);
    auto menu = cableSettingsMenu();
    openMenu(menu, juce::PopupMenu::Options().withTargetComponent(&settingsButton), [safe](int id)
    {
        if (safe == nullptr || id <= 0) return;
        safe->cableChosen(-1, id);
        if (((id >= 10 && id <= 15) || id == 7) && PnordeCable::isOn() && !safe->noticeOpen()) safe->showCableSettings();
    });
}
// The switch in the settings. Off: the port closes, and the lanes lose their button. The songs keep what they have.
void PolyrhythmMIDIEditor::setCableSwitch(bool on)
{
    if (!on && processor.cableLearnSlot() >= 0) processor.stopLearn();
    saveUserPreference("cableOn", on);
    PnordeCable::switchState().store(on ? 1 : 0);
    processor.keepCableReady();                                  // the DAW finds the port at once
    showLearning(); applyTooltips(); repaint();
}
// What was clicked in one of the two menus. slot: the MACRO lane, or -1.
void PolyrhythmMIDIEditor::cableChosen(int slot, int id)
{
    // The first time on this computer PNORDE says how it is done in the DAW.
    const auto firstTime = [this](const char* name)
    {
        if (presetPreferences == nullptr || presetPreferences->getBoolValue(name, false)) return false;
        saveUserPreference(name, true);
        return true;
    };
    if ((id == 1 || id == 2) && slot >= 0)
    {
        if (processor.isOnCable(slot) == (id == 2)) return;
        beginEdit(); processor.setOnCable(slot, id == 2); finishEdit();
        if (id == 2 && firstTime("cableSeen")) explainCable();
    }
    else if (id == 3) { processor.setCablePort({}); processor.tellHostSongChanged(); }
    else if (id == 5) explainCable();
    else if (id == 6) setCableSwitch(true);
    else if (id == 7) setCableSwitch(!PnordeCable::isOn());
    else if (id == 8) explainCableMusic();
    else if (id == 9) showCableSettings();
    else if (id == 16)
        explainNoPort();
    else if (id == 15)
    {   // all of them, or none
        const auto [macros, there] = macrosOnCable();
        beginEdit();
        for (int row = 7; row < 7 + processor.getCustomCCCount(); ++row)
            if (isLaneType(row, PnordeLane::Type::ccMacro)) processor.setOnCable(row - 7, there < macros);
        finishEdit();
        if (there < macros && firstTime("cableSeen")) explainCable();
    }
    else if (id >= 10 && id <= 14)
    {
        const int before = processor.getCablePasses();
        const int all = PnordeCable::everything;
        processor.setCablePasses(id == 10 ? (before == all ? 0 : all) : before ^ (1 << (id - 11)));
        processor.tellHostSongChanged();
        if ((processor.getCablePasses() & ~before & PnordeCable::notes) != 0 && firstTime("cableMusicSeen")) explainCableMusic();
    }
    else if (id >= 200 && id - 200 < cablePorts.size()) { processor.setCablePort(cablePorts[id - 200]); processor.tellHostSongChanged(); }
    else if (id >= 100 && id <= 100 + PnordeCable::channels) { processor.setCableChannel(id - 100); processor.tellHostSongChanged(); }
    showCables(); showLearning(); repaint();
}
// LEARN of the MACRO lanes: it is lit while its controller wiggles.
void PolyrhythmMIDIEditor::showLearning()
{
    learningSlot = processor.learnSlot();
    showCables();
    for (int slot = 0; slot < optionalLanes; ++slot)
    {
        auto& b = learnCC[static_cast<size_t>(slot)];
        b.setToggleState(slot == learningSlot, juce::dontSendNotification);
    }
}
// WHAT HAPPENS HERE: MESSAGE THREAD TIMER: UI/message-thread work is deliberately separated from processBlock. Program restoration may take milliseconds; do not run it on the audio callback.
void PolyrhythmMIDIEditor::animationTick()
{
    tellNews();   // v0.13.1: a message that waits. Costs nothing when there is none.
    lookForChanges();      // v0.19.0
    if (accessSeen != PnordeAccess::revision()) applyAccess();          // v0.23.1: changed here or in another PNORDE. A hidden window, too
    if (ratchetCell != nullptr && (!rowVisible(ratchetCellRow) || !isRatchet(ratchetCellRow))) { ratchetCell.reset(); repaint(); }
    showCables();
    if (learningSlot >= 0 && juce::Time::getMillisecondCounter() - learnClicked > 3000) processor.stopLearn();      // the DAW's audio is off, so nothing went out: not much later, when nobody expects it
    if (learningSlot != processor.learnSlot()) showLearning();      // v0.23.0: it ended by itself, or this window was closed in between
    refreshChordFader();   // v0.20.0: BOTH may have been switched on in COMPOSITION or by a program change
    if (uiCost.tick(wantedHz))
    {   // twice a second: tell HPPD how busy the UI thread is (drives AUTO quality). Pictures that come late count like a busy thread
        const float share = uiCost.uiThreadShare(), smooth = uiCost.smoothness(), busy = share * 0.30f / PnordeGraphics::tight();
        vibes.reportUiShare(smooth < PnordeGraphics::Judge::late ? juce::jmax(busy, 0.5f) : smooth < PnordeGraphics::Judge::inTime ? juce::jmax(busy, 0.3f) : busy);
        uiCost.quality = vibes.qualityText();
        // v0.24.0: draw the lanes more often while there is room, less often when it gets tight
        pace.report(share, smooth, PnordeUiCost::nowMs());
        if (isShowing())
            if (const auto* display = juce::Desktop::getInstance().getDisplays().getDisplayForRect(getScreenBounds()))
            { const double hz = display->verticalFrequencyHz.value_or(0.0); monitorHz = hz >= 20.0 ? hz : 60.0; }
        if (PnordeGraphics::wish() == PnordeGraphics::automatic && processor.isHostPlaying() && onScreen() && settingsFileForTests == juce::File())      // v1.0.0
            if (const int found = graphicsJudge.report(share, smooth, PnordeUiCost::nowMs()); found != PnordeGraphics::state().found)
            { useGraphics(PnordeGraphics::automatic, found); saveUserPreference("graphicsFound", found); }      // the next time it begins there
    }
    // v0.8.2: window hidden or minimised (Ableton hides plug-in windows when
    // you switch to another app or Live Set) - nothing on screen to update,
    // so tick slowly and draw nothing. Everything catches up when it's back.
    const auto* peer = getPeer();
    if (PnordeMotion::testClock() < 0.0 && (!isShowing() || (peer != nullptr && peer->isMinimised())))
    {
        if (animationTimerHz != 4) { animationTimerHz = 4; startTimerHz(4); }
        wantedHz = 0.0;
        return;
    }
    // Host project restores can arrive after an editor is already open.
    // A Quick Program switch never changes this per-instance atomic.
    const int restoredColumns = processor.getVisibleColumns();
    if (restoredColumns >= 4 && restoredColumns != visibleSteps)
        setVisibleSteps(restoredColumns);
    if (lastDisplayedProgram != processor.getSelectedProgram())
    {
        syncFromProcessor();
        refreshProgramButtons();
        resized();
    }
    // v0.9.9: the DRAG SEQUENCE length may arrive with a project load.
    if (const int packed = (processor.getRenderBars() * 64 + processor.getRenderBeats()) * 3 + clipMutation(); packed != shownRenderLength)
    {
        shownRenderLength = packed;
        refreshSequenceDrag();
    }
    // KEYS may change from a project load / another editor. With MOVE it says which key plays now.
    if (keysButton.getButtonText() != keysWords()) syncKeysButton();
    watchShownMove();                                        // v0.25.1: the chords in the lane
    if ((stopButton.getButtonText() == "STOP: RESET") != processor.getResetOnStop()) syncStopButton();
    // v0.9.4: OUTPUT / EXPRESS may change from automation or a generator.
    syncOutputControls();
    const bool reverseOn = processor.getGlobalReverse();
    if (globalReverseButton.getButtonText() != (reverseOn ? "REVERSE: ON" : "REVERSE: OFF"))
    {
        globalReverseButton.setButtonText(reverseOn ? "REVERSE: ON" : "REVERSE: OFF");
        globalReverseButton.setColour(juce::TextButton::buttonColourId,
            reverseOn ? themes[themeIndex].coral.brighter(0.25f) : themes[themeIndex].paper);
    }
    const bool playing = processor.isHostPlaying();
    const bool animate = animationsOn();
    const bool experimentalLights = processor.getExperimentalLightsEnabled();
    const bool retro = PnordeGraphics::retro();              // v1.0.0: TOASTER draws no HPPD, and everything else 12 to 25 times a second
    const int baseHz = retro ? 12 : experimentalLights ? 30 : 24;
    const bool still = PnordeAccess::now().calm || retro;
    const bool hppdRunning = !still && processor.getPsychedelicEnabled()
        && processor.getPsychedelicIntensity() > 0 && playing;
    const int requestedFps = PnordeGraphics::level() >= PnordeGraphics::low ? juce::jmin(12, processor.getHppdFps()) : processor.getHppdFps();
    vibes.setLightestAllowed(PnordeGraphics::level() - PnordeGraphics::high);
    const int usualHz = hppdRunning
        ? juce::jmin(60, juce::jmax(baseHz, requestedFps * 2)) : baseHz;
    // v0.24.0: every picture of the screen, every second or every third
    const int desiredHz = lanePace(usualHz, playing || isMouseOver(true) || scrollY != targetScrollY || copyFlashIntensity > 0.0f || ccPopupRow >= 0);
    if (beatDrives())
    {
        beatsPerTick = juce::jmax(1, juce::roundToInt(1000.0 / (screenMs * desiredHz)));
        animationTimerHz = juce::jmax(1, juce::roundToInt(1000.0 / (screenMs * beatsPerTick)));
    }
    else if (animationTimerHz != desiredHz || getTimerInterval() != 1000 / desiredHz) { animationTimerHz = desiredHz; startTimerHz(desiredHz); }
    // v1.0.0: do they come in time (PnordeUiCost.h)? More than the screen can show is not wanted.
    wantedHz = beatDrives() && playing ? juce::jmin(static_cast<double>(desiredHz), monitorHz / juce::jmax(1, juce::roundToInt(monitorHz / desiredHz))) : 0.0;
    // Everything below was written for baseHz pictures a second. part: how much of such a step one picture is now.
    const float part = juce::jmin(1.0f, static_cast<float>(baseHz) / static_cast<float>(juce::jmax(1, animationTimerHz)));
    const auto closer = [part](float share) { return part >= 1.0f ? share : 1.0f - std::pow(1.0f - share, part); };       // the part of the way to a goal
    const auto fade = [part](float keep) { return part >= 1.0f ? keep : std::pow(keep, part); };                          // what is left of a light
    const double nowMs = juce::Time::getMillisecondCounterHiRes();
    const double sampleMs = processor.getHostClockUpdateMs();
    const double extrapolateMs = playing && sampleMs > 0.0
        ? juce::jlimit(0.0, 220.0, nowMs - sampleMs) : 0.0;
    const double bpm = juce::jmax(1.0, processor.getHostBpm());
    const double ppqNow = processor.getHostPpq() + extrapolateMs * bpm / 60000.0;
    static constexpr double divisionsBeats[] {0.125, 0.25, 0.5, 1.0, 2.0, 4.0,
        8.0, 16.0, 32.0, 64.0, 128.0};
    static constexpr double globalFactors[] {4.0, 2.0, 1.0, 0.5, 0.25};
    static constexpr double timeFactors[] {1.0, 2.0 / 3.0, 1.5};
    const double globalFactor = globalFactors[juce::jlimit(0, 4,
        processor.getGlobalClockIndex())];

    // The lane clock phases are computed below only for visible rows.

    bool shouldRepaint = (playing != lastTransportPlaying);
    const float targetCopyGlow=copySourceRow>=0 && copyTargetRow>=0 ? 1.0f : 0.0f;
    if (std::abs(copyTargetGlow-targetCopyGlow)>0.01f)
    {
        copyTargetGlow+=(targetCopyGlow-copyTargetGlow)*closer(0.34f);
        shouldRepaint=true;
    }
    if (copyFlashIntensity>0.005f)
    {
        copyFlashIntensity*=fade(0.76f);
        shouldRepaint=true;
        if (copyFlashIntensity<=0.005f)
        { copyFlashIntensity=0.0f; copyFlashRow=copyFlashStep=-1; }
    }
    if (logoHover || creditHover)
    {   // Only the shimmering word is redrawn.
        huePhase += 0.085 * part;
        if (logoHover) { const auto id = PnordeLayout::header(getWidth(), getHeight()).identity; repaint(id.x, id.y, juce::jmax(id.w, 240), juce::jmax(id.h, juce::roundToInt(getHeight() * 0.07f))); }
        if (creditHover) repaint(footerCreditBounds().toNearestInt().expanded(12));
    }
    bool fullRepaint = shouldRepaint;
    lastTransportPlaying = playing;
    syncPlayButtons();                                       // v0.25.1
    if (playWords() != playWordsSeen) { playWordsSeen = playWords(); repaint(0, 0, getWidth(), juce::roundToInt(getHeight() * 0.110f)); }
    if (animate && playing && experimentalLights) { pulse += 0.14 * part; shouldRepaint = true; }
    else if (animate && playing && processor.getProgramLaneEnabled())
        pulse += 0.14 * part; // PROGRAM trigger flash also works without dark mode.
    // HPPD frames: independently capped at user-selected 1-60 FPS on GUI thread.
    // One active renderer, one <= 1.5 MiB image; off means zero effect buffers.
    const bool vibesActive = processor.getPsychedelicEnabled()
        && processor.getPsychedelicIntensity() > 0 && !retro;
    const int vibesMode = vibesActive ? processor.getVibesMode() + 1 : 0;
    const int vibesIntensity = processor.getPsychedelicIntensity();
    const bool vibesChanged = vibesMode != lastVibesMode
        || vibesIntensity != lastVibesIntensity || vibesActive != lastVibesEnabled;
    // The scheduled frame deadline avoids quantising 40 FPS down to 30 on a
    // 60 Hz GUI timer. Missing a deadline skips frames rather than catching up
    // in a burst, so slow computers cannot accumulate a rendering backlog.
    const double frameIntervalMs = 1000.0 / requestedFps;
    const bool vibesFrame = vibesActive && nowMs + 1.0 >= nextVibesFrameMs
        && ((playing && !still) || !vibes.hasFrame());
    if (processor.getPsychedelicEnabled()) hppdSeen = true;      // v0.24.0: this song uses it, so it gets its button
    if (hppdShown() != hppdPlaced) placeHppdButton();
    syncHppdConfigFromProcessor();
    vibes.setGlow(glowOn());
    advanceHppdCycle(playing && !still);
    hppdButton.setState(vibesActive, PnordeHppd::modeName(vibes.getMode() > 0 ? vibes.getDisplayedShape()
                                                                             : processor.getVibesMode()),
        vibesActive && playing && !still ? vibes.getSignals().hit[static_cast<size_t>(PnordeHppd::sourceBeat)] : 0.0f);
    if (hppdPanel != nullptr && !vibesActive)
        vibes.updateSignalsOnly(processor);   // panel meters move even while HPPD is off
    if (vibesChanged)
    {
        vibes.setMode(vibesMode); // releases inactive subclass and image
        lastVibesMode = vibesMode;
        lastVibesIntensity = vibesIntensity;
        lastVibesEnabled = vibesActive;
        shouldRepaint = true;
        fullRepaint = true;
    }
    if (vibesFrame)
    {
        const double frameStart = PnordeUiCost::nowMs();
        vibes.update(getWidth(), getHeight(), processor);
        uiCost.addHppdFrame(PnordeUiCost::nowMs() - frameStart);
        if (nextVibesFrameMs <= 0.0 || nowMs - nextVibesFrameMs > frameIntervalMs)
            nextVibesFrameMs = nowMs + frameIntervalMs;
        else
            nextVibesFrameMs += frameIntervalMs;
        shouldRepaint = true;
    }
    if (scrollbarOpacity > 0.01f) {
        scrollbarOpacity *= fade(0.91f);
        shouldRepaint = true;
    }
    if (ccPopupRow >= 6 && ccPopupRow < lanes &&
        (ccPopupRow == 6 || (ccPopupRow >= 7 &&
         !isLaneType(ccPopupRow, PnordeLane::Type::sustain) &&
         !isMutate(ccPopupRow) && !isSixteenLane(ccPopupRow))) &&
        !lane[static_cast<size_t>(ccPopupRow)].valueDrag)
    {
        ccPopupAlpha = juce::jmax(0.0f, ccPopupAlpha - 0.075f * part);
        if (ccPopupAlpha == 0.0f) ccPopupRow = -1;
        shouldRepaint = true;
        fullRepaint = true;
    }
    targetScrollY = juce::jlimit(0.0f, maxScroll(), targetScrollY);
    if (scrollY != targetScrollY && chordStrip != nullptr) chordStrip->leave(true);      // the chords move away under it
    if (std::abs(targetScrollY - scrollY) > 0.06f)
    {
        scrollY += (targetScrollY - scrollY) * closer(0.32f);
        // Scrolling must not relayout 130+ child components on each frame.
        scrollContent.setTopLeftPosition(0, -juce::roundToInt(scrollY));
        shouldRepaint = true;
        fullRepaint = true;
    }
    else if (scrollY != targetScrollY)
    {
        scrollY = targetScrollY;
        scrollContent.setTopLeftPosition(0, -juce::roundToInt(scrollY));
        shouldRepaint = true;
        fullRepaint = true;
    }

    // Automation can change global UI parameters while the editor is open.
    const int updatedTheme = processor.getThemeIndex();
    if (updatedTheme != themeIndex)
    {
        changeColours(updatedTheme);
        shouldRepaint = true;
        fullRepaint = true;
    }
    const int darkness = processor.getDarknessPercent();
    darknessMeter.setValue(darkness);
    darknessMeter.setEnabled(processor.getExperimentalLightsEnabled());
    if (juce::roundToInt(darknessSlider.getValue()) != darkness)
    {
        darknessSlider.setValue(darkness, juce::dontSendNotification);
        shouldRepaint = true;
        fullRepaint = true;
    }
    manualTempoToggle.setToggleState(processor.getManualTempoEnabled(), juce::dontSendNotification);
    manualTempoInput.setEnabled(processor.getManualTempoEnabled());
    if (!manualTempoInput.hasKeyboardFocus(true))
    {
        const auto bpmText = juce::String(processor.getManualTempoBpm(), 1);
        if (manualTempoInput.getText() != bpmText)
            manualTempoInput.setText(bpmText, false);
    }
    octaveDial.setIndex(processor.getGlobalOctave()+3);
    keyDial.setIndex(processor.getKey());
    scaleDial.setIndex(processor.getScale());
    globalClockDial.setIndex(processor.getGlobalClockIndex());
    for (int row = 0; row < lanes; ++row)
        if (rowVisible(row))
        {
            clockDials[row].setValue(processor.getLaneDivision(row));
            timingDials[row].setValue(processor.getLaneTiming(row));
        }
    if (processor.getProgramLaneEnabled())
    {
        programClockDial.setValue(processor.getProgramLaneDivision());
        programTimingDial.setValue(processor.getProgramLaneTiming());
    }
    if (globalClockSelect.getSelectedId() != processor.getGlobalClockIndex() + 1)
        globalClockSelect.setSelectedId(processor.getGlobalClockIndex() + 1, juce::dontSendNotification);
    const int effectiveBendId = processor.getEffectiveBendRangeIndex() + 1;
    if (bendRangeSelect.getSelectedId() != effectiveBendId)
        bendRangeSelect.setSelectedId(effectiveBendId, juce::dontSendNotification);
    const bool bendEditable = !processor.isMicrotonalScaleSelected();
    if (bendRangeSelect.isEnabled() != bendEditable)
        bendRangeSelect.setEnabled(bendEditable);
    // Never change a ComboBox selection while its popup is open: doing so
    // can cancel the user's first click on Key/Scale under some hosts.
    if (!keySelect.isPopupActive() && keySelect.getSelectedId() != processor.getKey() + 1)
        keySelect.setSelectedId(processor.getKey() + 1, juce::dontSendNotification);
    if (!scaleSelect.isPopupActive() && scaleSelect.getSelectedId() != processor.getScale() + 1)
        scaleSelect.setSelectedId(processor.getScale() + 1, juce::dontSendNotification);

    const int playedChordStep = processor.getChordLaneCurrentStep();
    const auto inSight = [this](float top, float tall) { return top < getHeight() * 0.918f && top + tall > getHeight() * 0.110f; };
    if (processor.getChordLaneShown() && playing && animate && (inSight(chordLaneTop(), getHeight() * 0.105f) || inSight(strumTop(), strumExtra())))
    {
        // v0.11.0: only the playing chord (and strum) cell animates.
        const int local = playedChordStep - chordPage * visibleSteps;
        if (local >= 0 && local < visibleSteps)
        {
            const auto box = chordCell(local);
            repaintColumn(box, chordLaneTop(), glowReach(box.getWidth(), true));
        }
        if (experimentalLights && processor.getChordLaneProgress() < 0.6f)
            repaintRail(chordLaneTop());
        const int strumLocal = processor.getStrumShown() ? processor.getStrumCurrentStep() - chordPage * visibleSteps : -1;
        if (strumLocal >= 0 && strumLocal < visibleSteps)
        {
            const auto box = strumCell(strumLocal);
            repaintColumn(box, strumTop(), glowReach(box.getWidth(), true));
        }
    }
    const auto repaintChordLane = [this]
    {
        repaint(0, juce::roundToInt(chordLaneTop() - 15.0f), getWidth(),
                juce::roundToInt(getHeight() * 0.135f + underRow(lanes + 1)));
    };
    tickBassStrip();
    const int playedStrumStep = processor.getStrumShown() ? processor.getStrumCurrentStep() : -1;
    if (playedStrumStep != lastStrumPlayheadStep)
    {
        lastStrumPlayheadStep = playedStrumStep;
        repaint(juce::roundToInt(workLeft()), juce::roundToInt(strumTop() - 4.0f),
                juce::roundToInt(workWidth()), juce::roundToInt(strumExtra() + 8.0f));
    }
    if (playedChordStep != lastChordPlayheadStep)
    {
        lastChordPlayheadStep = playedChordStep;
        repaintChordLane();
    }
    const int lastChordPage = (processor.getChordLaneLength()-1)/visibleSteps;
    if (chordPage > lastChordPage)
    { chordPage = juce::jmax(0,lastChordPage); repaintChordLane(); }
    // PROGRAM receives the same lightweight dirty-row redraw cadence as
    // musical lanes; it previously advanced invisibly without full repaints.
    bool programLaneDirty = false;
    if (processor.getProgramLaneEnabled())
    {
        const int step = processor.getProgramLaneCurrentStep();
        programLaneDirty = step != lastProgramPlayheadStep;
        lastProgramPlayheadStep = step;
        if (programLaneDirty) shouldRepaint = true;
    }
    else lastProgramPlayheadStep = -2;
    if (processor.getProgramLaneEnabled() && playing && animate &&
        programLaneTop() < getHeight() * 0.918f &&
        programLaneTop() + getHeight() * 0.105f > getHeight() * 0.110f)
    {
        const int local = processor.getProgramLaneCurrentStep() - programLanePage * visibleSteps;
        if (local >= 0 && local < visibleSteps)
        {
            const auto box = programLaneCell(local);
            repaintColumn(box, programLaneTop(), glowReach(box.getWidth(), true));
        }
        if (experimentalLights && processor.getProgramLaneProgress() < 0.6f) repaintRail(programLaneTop());
    }
    // Dirty-row tracking avoids repainting untouched rows when lights are off.
    std::array<bool, lanes> rowDirty {};
    // v0.24.0: another page of a lane slides in
    for (int row = 0; row < lanes; ++row)
        if (slidePage(static_cast<size_t>(row), lane[static_cast<size_t>(row)].page, fade(0.60f))) { rowDirty[static_cast<size_t>(row)] = true; shouldRepaint = true; }
    if (slidePage(lanes, programLanePage, fade(0.60f))) { programLaneDirty = true; shouldRepaint = true; }
    if (slidePage(lanes + 1, chordPage, fade(0.60f))) repaintChordLane();

    // The mouse may be over JUCE child widgets (cell/name/clock controls),
    // so mouseMove() on this parent alone cannot reliably track row hover.
    // Polling here uses the EXISTING UI timer, never the audio thread.
    int hoveredRow = -1;
    bool hoveringProgram = false;
    // Same damped spring equation as the 21 ordinary lane end markers.
    // Skip pages that do not contain the boundary; keep each marker's
    // animation independent so PROGRAM and CHORD can have different lengths.
    const auto springMarker = [&](float desired, float& displayed, float& velocity, bool& moved)
    {
        if (displayed < 0.0f || !animate) { displayed=desired; velocity=0.0f; return; }
        velocity = (velocity + (desired-displayed)*0.17f*part)*fade(0.68f);
        displayed += velocity*part;
        if (std::abs(desired-displayed)>0.08f || std::abs(velocity)>0.08f)
            moved=true;
        else { displayed=desired; velocity=0.0f; }
    };
    {
        bool chordMoved=false, programMoved=false;
        const int last=processor.getChordLaneLength()-1;
        springMarker(chordCell((last%visibleSteps)).getRight()+4.0f,
            chordMarkerX,chordMarkerVelocity,chordMoved);
        const int lastProgram=processor.getProgramLaneLength()-1;
        springMarker(programLaneCell(lastProgram%visibleSteps).getRight()+4.0f,
            programMarkerX,programMarkerVelocity,programMoved);
        if (chordMoved && processor.getChordLaneShown()) repaintChordLane();
        if (programMoved && processor.getProgramLaneEnabled()) { programLaneDirty=true; shouldRepaint=true; }
    }
    bool hoveringChord = false;
    if (isMouseOver(true) && (popupOverlay == nullptr || !popupOverlay->isVisible())
        && settingsCallout == nullptr && infoCallout == nullptr
        && directionCallout == nullptr)
    {
        const auto p = getMouseXYRelative().toFloat();
        const float h = static_cast<float>(getHeight());
        if (p.x >= workLeft() + 15.0f && p.x < workLeft() + workWidth() - 5.0f
            && p.y >= h * 0.110f && p.y < h * 0.918f)
        {
            for (int row = 0; row < lanes; ++row)
            {
                if (!rowVisible(row)) continue;
                const float top = rowTop(row);
                if (p.y >= top - h * 0.012f && p.y < top + h * 0.087f)
                { hoveredRow = row; break; }
            }
            if (hoveredRow < 0 && processor.getProgramLaneEnabled())
            {
                const float top = programLaneTop();
                hoveringProgram = p.y >= top - h * 0.012f
                    && p.y < top + h * 0.087f;
            }
            if (hoveredRow < 0 && !hoveringProgram && processor.getChordLaneShown())
            {
                const float top = chordLaneTop();
                hoveringChord = (p.y >= top - h * 0.012f && p.y < top + h * 0.087f)
                    || (strumStripVisible() && p.y >= strumTop() && p.y < strumTop() + strumExtra()) || (bassStripVisible() && p.y >= bassTop() && p.y < bassTop() + bassExtra());
            }
        }
    }
    // Insertion + is transient: update a UI-only alpha, not the MIDI thread.
    const bool insertAllowed=isMouseOver(true)
        && (popupOverlay==nullptr || !popupOverlay->isVisible())
        && settingsCallout==nullptr && infoCallout==nullptr;
    const int insertion=insertAllowed
        ? insertionLaneAt(getMouseXYRelative().toFloat()) : -1;
    const auto repaintInsert=[this]{ if(insertAfterRow>=0) repaint(insertLaneButton(insertAfterRow).expanded(8.0f).getSmallestIntegerContainer()); };
    if (insertion >= 0 && insertion != insertAfterRow) { repaintInsert(); insertAfterRow=insertion; }
    const float insertTarget=insertion>=0 ? 1.0f : 0.0f;
    if (std::abs(insertTarget-insertPlusFade)>0.002f) { insertPlusFade += (insertTarget-insertPlusFade)*closer(0.22f); repaintInsert(); }
    if (insertPlusFade<0.015f && insertion<0)
    { insertPlusFade=0.0f; insertAfterRow=-1; }
    // A cubic Bezier (0,0)-(0,0)-(1,1)-(1,1) eases both entry and exit.
    // Keep easing even if the transport is stopped or animations are disabled.
    const float hoverFrameSeconds = 1.0f / static_cast<float>(juce::jmax(1, animationTimerHz));
    for (int row = 0; row < lanes; ++row)
    {
        auto& fade = lane[static_cast<size_t>(row)].hoverFade;
        const float updated = PnordeLaneHover::advance(fade, hoveredRow == row,
                                                        hoverFrameSeconds);
        if (updated != fade)
        {
            fade = updated;
            rowDirty[static_cast<size_t>(row)] = true;
            shouldRepaint = true;
        }
    }
    const float nextProgramFade = PnordeLaneHover::advance(
        programHoverFade, hoveringProgram, hoverFrameSeconds);
    if (nextProgramFade != programHoverFade)
    {
        programHoverFade = nextProgramFade;
        programLaneDirty = true;
        shouldRepaint = true;
    }

    const float nextChordFade = PnordeLaneHover::advance(
        chordHoverFade, hoveringChord, hoverFrameSeconds);
    if (nextChordFade != chordHoverFade)
    {
        chordHoverFade = nextChordFade;
        repaintChordLane();
    }

    watchRounds();
    watchMutes();
    watchMutation();
    const bool cellTurn = (++cellTurns & 1) == 0 || animationTimerHz <= 40;
    // Work only on visible rows and on their current 16-step page. Previously
    // this loop read and animated all 2,688 cells at 60 fps, even offscreen.
    for (int row = 0; row < lanes; ++row)
    {
        if (!rowVisible(row)) continue;
        auto& l = lane[static_cast<size_t>(row)];
        const int length = processor.getLaneLength(row);
        if (l.length != length) { l.length = length; shouldRepaint = true; rowDirty[static_cast<size_t>(row)] = true; }
        l.division = processor.getLaneDivision(row);
        const int step = processor.getLaneCurrentStep(row);
        const int stepBefore = l.activeStep;
        l.activeStep = step;
        const float top = rowTop(row);
        // v0.11.0: redraw single columns, not the whole lane.
        const float reach = glowReach(cell(row, 0).getWidth(), false);
        static constexpr int lightOnly = PnordeLayers::one(PnordeLayers::light), cellAndLight = lightOnly | PnordeLayers::one(PnordeLayers::front);
        const auto touch = [&](int displayStep, float glow, int which = cellAndLight)
        {
            const int local = displayStep - l.page * visibleSteps;
            if (local >= 0 && local < visibleSteps && displayStep < 128) repaintColumn(cell(row, local), top, glow, which);
        };
        const auto wrapped = [&](int s) { return length > 0 ? ((s % length) + length) % length : 0; };
        if (stepBefore != step)
            for (int centre : { stepBefore, step })
                if (centre >= 0)
                    for (int d = retro ? 0 : -3; d <= (retro ? 0 : 1); ++d) touch(wrapped(centre + d), d == 0 ? reach : 0.0f);      // the cells around it have a trail of light, but not in TOASTER
        if (row != 0 && (top > getHeight() * 0.918f ||
                         top + getHeight() * 0.105f < getHeight() * 0.110f))
            continue;
        // A step is a SHORT pulse when first entered, not an endlessly
        // illuminated cell for the entire duration of a slow division.
        if (playing && l.activeStep != l.lastLedStep)
        {
            if (l.activeStep >= 0 && l.activeStep < 128)
                l.rangeOpacity[l.activeStep] = 1.0f;
            l.lastLedStep = l.activeStep;
        }
        if (!playing) l.lastLedStep = -1;
        const float visualDecay = std::exp(-6.8f / juce::jmax(1, animationTimerHz));
        const int first = juce::jlimit(0, 127, l.page * visibleSteps);
        for (int i = first; i < juce::jmin(128, first + visibleSteps); ++i)
        {
            // The currently playing step remains highlighted; previous steps
            // fade smoothly to their constant idle backlight, in both modes.
            const float previous = l.rangeOpacity[i];
            const float activity = previous * visualDecay;
            l.rangeOpacity[i] = activity < 0.012f ? 0.0f : activity;
            // Rotation changes which STORED cell is visible at position i.
            // Beat glow belongs to VISIBLE i; editable values, secondary
            // controls and edit flashes belong to STORED source. Keeping
            // these separate makes the UI match the note actually played.
            const int source = storedStepAt(row, i);
            const float previousEdit = l.interactionFlash[source];
            l.interactionFlash[source] = previousEdit < 0.014f ? 0.0f : previousEdit * visualDecay;
            // The glow needs its full area only while it is bright enough to be drawn.
            // v0.24.0: the cell under it is drawn again when its brightness really looks different, the light every time.
            // At more than 40 pictures a second it follows every second time: nobody can see that, and cells are slow to draw.
            const float shown = shownActivity(l.rangeOpacity[i]);
            const bool cellChanged = shown != l.cellLight[i] && (cellTurn || previous >= 1.0f);
            if (cellChanged) l.cellLight[i] = shown;
            // v1.0.0: in TOASTER a light has few steps, so there is nothing to draw between two of them
            const bool lightChanged = retro ? shownActivity(previousEdit) != shownActivity(l.interactionFlash[source]) : previousEdit > 0.0f || previous > 0.0f;
            if (cellChanged || (experimentalLights && lightChanged))
                touch(i, juce::jmax(previousEdit, previous) > 0.035f ? reach : 0.0f, cellChanged ? cellAndLight : lightOnly);
            const int value = processor.getLaneValue(row, source);
            if (l.values[source] != value) { l.values[source] = value; touch(i, 0.0f); }
            const float targetFill = cellFill(row, value);
            if (!animate || !playing || !experimentalLights)
                l.visualFill[source] = targetFill;
            else if (std::abs(targetFill - l.visualFill[source]) > 0.001f)
            {
                l.visualFill[source] += (targetFill - l.visualFill[source]) * closer(0.42f);
                touch(i, 0.0f);
            }
        }
        if (playing && animate && experimentalLights)
        {
            const double durationBeats = divisionsBeats[juce::jlimit(0, 10, l.division)]
                * globalFactor * timeFactors[juce::jlimit(0, 2, processor.getLaneTiming(row))];
            double phase = std::fmod((ppqNow - processor.getLanePhaseOrigin(row)) /
                juce::jmax(0.00001, durationBeats), 1.0);
            if (phase < 0.0) phase += 1.0;
            l.stepPhase = static_cast<float>(phase);
            const double stepMs = durationBeats * 60000.0 / bpm;
            l.stepDurationMs = stepMs;
            const float ledBefore = l.stepLed;
            l.stepLed = PnordeLights::pulse(phase * stepMs, stepMs);
            const bool flashing = l.stepLed > 0.006f || ledBefore > 0.006f;
            if (flashing) repaintRail(top, lightOnly);
            // The sweep line crosses the cell once per step: on slow lanes it
            // moves a fraction of a pixel per frame, so wait until it shows.
            if (flashing || std::abs(l.stepPhase - l.drawnPhase) * cell(row, 0).getWidth() >= 0.5f)
            {
                l.drawnPhase = l.stepPhase;
                touch(step, l.stepLed > 0.03f ? reach : 0.0f, lightOnly);
                if (step >= 0) touch(wrapped(step - 1), 0.0f, lightOnly);
            }
        }
        else
        {
            if (l.stepLed > 0.0f || l.stepPhase > 0.0f) { repaintRail(top); touch(step, reach); }
            l.stepPhase = 0.0f;
            l.stepLed = 0.0f;
        }
        const float target = markerX(row);
        if (l.displayX < 0.0f) l.displayX = target;
        if (animate)
        {
            l.markerVelocity = (l.markerVelocity + (target - l.displayX) * 0.17f * part) * fade(0.68f);
            l.displayX += l.markerVelocity * part;
        }
        else { l.displayX = target; l.markerVelocity = 0.0f; }
        if (std::abs(target - l.displayX) > 0.08f ||
            std::abs(l.markerVelocity) > 0.08f)
        { shouldRepaint = true; rowDirty[static_cast<size_t>(row)] = true; }
        else { l.displayX = target; l.markerVelocity = 0.0f; }
        if (l.rippleProgress < 1.0f)
        {
            l.rippleProgress = juce::jmin(1.0f, l.rippleProgress + 0.12f * part);
            shouldRepaint = true; rowDirty[static_cast<size_t>(row)] = true;
        }
    }
    if (shouldRepaint)
    {
        if (fullRepaint)
        {
            repaint();
        }
        else
        {
            // No per-frame header/footer repaints: both are now static.
            // On transport/theme/layout changes the full repaint path runs.
            const float h = static_cast<float>(getHeight());
            for (int row = 0; row < lanes; ++row)
            {
                if (!rowDirty[static_cast<size_t>(row)] || !rowVisible(row)) continue;
                const float y = rowTop(row);
                if (y > h * 0.918f || y + h * 0.105f < h * 0.110f) continue;
                const int top = juce::jmax(juce::roundToInt(h * 0.110f),
                    juce::roundToInt(y - h * 0.013f));
                const int bottom = juce::jmin(juce::roundToInt(h * 0.918f),
                    juce::roundToInt(y + h * 0.108f));
                if (bottom > top) repaint(0, top, getWidth(), bottom - top);
            }
            if (programLaneDirty)
            {
                const float y = programLaneTop();
                const int top = juce::jmax(juce::roundToInt(h * 0.110f),
                    juce::roundToInt(y - h * 0.013f));
                const int bottom = juce::jmin(juce::roundToInt(h * 0.918f),
                    juce::roundToInt(y + h * 0.108f));
                if (bottom > top) repaint(0, top, getWidth(), bottom - top);
            }
            if (vibesFrame)
            {   // v0.24.0: in layers a new HPPD picture is only put behind the lanes; nothing else is drawn again
                if (layers != nullptr) layers->quietly([this] { repaint(); }); else repaint();
            }
            if (scrollbarOpacity > 0.01f)
                repaint(juce::roundToInt(getWidth() * 0.975f),
                    juce::roundToInt(h * 0.110f),
                    juce::roundToInt(getWidth() * 0.025f),
                    juce::roundToInt(h * 0.815f));
        }
    }
    if (layers != nullptr && PnordeGraphics::crt())           // v1.0.0: the glow of the CRT screen
    { const double from = PnordeUiCost::nowMs(); layers->followGlow(PnordeMotion::clock(), hppdRunning); uiCost.addWork(PnordeUiCost::nowMs() - from); }
}

// How far the lanes can be scrolled.
float PolyrhythmMIDIEditor::maxScroll() const
{
    const float h = static_cast<float>(getHeight());
    const int count = visibleRowCount();
    return juce::jmax(0.0f, h * (0.155f + (count - 1) * 0.110f + 0.105f - 0.918f) + strumExtra() + bassExtra());
}
// Show and place the controls of the lanes that exist right now.
void PolyrhythmMIDIEditor::syncCCVisibility()
{
    for (int row = 0; row < lanes; ++row)
    {
        const bool visible = rowVisible(row);
        divisions[row].setVisible(false);
        timings[row].setVisible(false);
        clockDials[row].setVisible(visible);
        timingDials[row].setVisible(visible);
        if (renamingRow == row && !(visible && isLaneType(row, PnordeLane::Type::ccMacro))) renamingRow = -1;
        laneNameEditors[row].setVisible(renamingRow == row);       // v0.23.0
        prev[row].setVisible(visible);
        next[row].setVisible(visible);
        addPage[row].setVisible(visible);
        removePage[row].setVisible(visible);
        if (row >= 7)
        {
            const int slot = row - 7;
            const bool macro = isLaneType(row, PnordeLane::Type::ccMacro);
            deleteCC[slot].setVisible(visible);
            laneTypeSelect[slot].setVisible(visible && !isMutate(row));      // v0.25.0: there it has its own controls
            laneTypeSelect[slot].changeItemText(8, isLaneType(row, PnordeLane::Type::noteRepeat) && !isRatchet(row) ? "NOTE REPEAT" : "RATCHET  (rolls)");
            laneTypeSelect[slot].setSelectedId(processor.getOptionalLaneType(row) + 1,
                                                 juce::dontSendNotification);
            ccSelect[slot].setVisible(visible && macro);
            learnCC[slot].setVisible(visible && macro);
            cableCC[slot].setVisible(visible && macro && cableShown(slot));
            ccLabelEditors[slot].setVisible(false);
        }
    }
    programClockDial.setVisible(processor.getProgramLaneEnabled());
    programTimingDial.setVisible(processor.getProgramLaneEnabled());
    chordClockDial.setVisible(processor.getChordLaneShown());
    chordTimingDial.setVisible(processor.getChordLaneShown());
    refreshChordFader();
    strumClockDial.setVisible(strumStripVisible() && !processor.getStrumLinked());
    strumTimingDial.setVisible(strumStripVisible() && !processor.getStrumLinked());
    refreshMacroPlaceholders();
    deleteChord.setVisible(processor.getChordLaneShown());
    syncLaneNames();
    bool hasCapacity = false;
    for (int kind = 0; kind < PnordeLane::typeCount; ++kind) hasCapacity = hasCapacity || processor.roomForLane(kind);
    syncMutateControls();
    addCCButton.setEnabled(hasCapacity || !processor.getProgramLaneEnabled() || !processor.getChordLaneShown());
}

// The grey hint in the name field of a CC MACRO.
void PolyrhythmMIDIEditor::refreshMacroPlaceholders()
{
    int ordinal = 0;
    const auto textColour = themes[juce::jlimit(0, themeCount - 1, themeIndex)].ink;
    for (int pos = 0; pos < optionalLanes; ++pos)
    {
        const int row = processor.getDisplayRowAt(pos);
        if (!rowVisible(row) || !isLaneType(row, PnordeLane::Type::ccMacro)) continue;
        ccLabelEditors[static_cast<size_t>(row - 7)].setTextToShowWhenEmpty(
            "MACRO " + juce::String(++ordinal), textColour.withAlpha(0.92f));
    }
}

// Tooltips on or off for every control.
void PolyrhythmMIDIEditor::applyTooltips()
{
    const bool enabled = processor.getTooltipsEnabled();
    const auto hint = [enabled](const char* value) -> juce::String
        { return enabled ? juce::String(value) : juce::String(); };
    for (auto* d : { &octaveDial, &keyDial, &scaleDial, &globalClockDial }) d->setTooltipsEnabled(enabled);
    for (auto& dial : clockDials) dial.setTooltipsEnabled(enabled);
    for (auto& dial : timingDials) dial.setTooltipsEnabled(enabled);
    programClockDial.setTooltipsEnabled(enabled);
    chordFader.setTooltip(enabled ? "VOLUME of the chords. The accents and the feel of the strums are kept. 100% = as written. Double-click = 100%, Shift = fine." : "");
    programTimingDial.setTooltipsEnabled(enabled);
    for (int slot = 0; slot < optionalLanes; ++slot)
    {
        ccLabelEditors[slot].setTooltip(hint("Rename CC Macro. Enter saves; Escape cancels."));
        ccSelect[slot].setTooltip(hint("The MIDI controller number this lane sends. All of these are free in the MIDI standard."));
        learnCC[slot].setTooltip(hint("Wiggles this controller once. First let your synth or DAW listen (its MIDI LEARN), then click here. It did not catch it? Click again. Best while the song is stopped: then nothing else can take the knob. ") + (!processor.getTooltipsEnabled() ? juce::String() : PnordeCable::isOn() ? juce::String("For a knob of your DAW instead, click TO: SYNTH and choose PNORDE MIDI CABLE.") : juce::String("For a knob of your DAW instead, switch PNORDE MIDI CABLE on in the cog menu.")));
        laneTypeSelect[slot].setTooltip(hint("Change this lane's MIDI function. Existing step values are preserved."));
        deleteCC[slot].setTooltip(hint("Remove this optional lane."));
        deleteChord.setTooltip(hint("Hide the CHORD lane. Its chords are kept: + LANE brings them back."));
    }
    for (int row = 0; row < lanes; ++row)
    {
        divisions[row].setTooltip(hint("Clock division for this lane. Double-click to reset."));
        timings[row].setTooltip(hint("Choose straight, triplet or dotted timing for this lane."));
        prev[row].setTooltip(hint("Previous page: show the preceding group of visible steps."));
        next[row].setTooltip(hint("Next page: show the next group of visible steps."));
        addPage[row].setTooltip(hint("Add page: append 16 steps to this lane, up to 128."));
        removePage[row].setTooltip(hint("Remove page: delete this page of steps (minimum 16)."));
    }
    keySelect.setTooltip(hint("Change the musical root: C to D raises every note two semitones."));
    scaleSelect.setTooltip(hint("Select the pitch scale for this sequence."));
    // v1.0.0: a program, and an AU in Live, reach a synth in the DAW only through a virtual MIDI cable
    midiOutputSelect.setTooltip(hint(dawTakesNoMidi() ? "Ableton Live takes no MIDI from an AU. Use the VST3 of PNORDE there, or choose a MIDI cable here: " PNORDE_CABLE "."
        : processor.runsAlone() ? "Choose which synth gets the notes. To play a synth inside your DAW, choose a virtual MIDI cable: " PNORDE_CABLE "."
        : "Choose where the notes go: to your DAW (HOST), or to a MIDI output device. Does your DAW take no MIDI from plug-ins? Then choose a virtual MIDI cable: " PNORDE_CABLE "."));
    refreshMidiOutputs.setTooltip(hint("Refresh the available MIDI output devices."));
    themeSelect.setTooltip(hint("The colours of this song. The theme of every new PNORDE is in SETTINGS (gear)."));
    bendRangeSelect.setTooltip(hint("Microtonal scales force +/-2 semitones; match the receiving synth. For standard scales, choose your preferred range."));
    globalClockSelect.setTooltip(hint("Global clock multiplier. Double-click to reset to 1x."));
    addCCButton.setTooltip(hint("Add a CC Macro, optional MIDI lane, or dedicated PROGRAM lane."));
    settingsButton.setTooltip(hint("Open PNORDE settings."));
    savePresetButton.setTooltip(hint("Save every pattern and setting as a .pnorde preset."));
    loadPresetButton.setTooltip(hint("Load user .pnorde presets or browse built-in factory preset categories."));
    hintsWanted = enabled;                                   // v0.25.1: these say what a click does now
    if (enabled) syncPlayButtons(); else for (auto* b : { &playButton, &withDawButton, &holdKeyButton }) b->setTooltip({});
    resetButton.setTooltip(hint("RESTART: every lane goes back to its first step, and held notes stop. MIDI mappable."));
    randomiseButton.setTooltip(hint("Make rhythms, chords and melodies: RHYTHM, COMPOSITION, and one-click ideas (each is one Undo)."));
    presetFolderButton.setTooltip(hint("Open or choose the preset library folder."));
    darknessSlider.setTooltip(enabled ? juce::String("Dark mode amount. Higher values dim the interface while keeping the active accents readable.") : juce::String());
    darknessMeter.setTooltipsEnabled(enabled);
}

// The tooltip for the place under the mouse.
juce::String PolyrhythmMIDIEditor::getTooltip()
{
    if (!processor.getTooltipsEnabled()) return {};
    const auto point = getMouseXYRelative().toFloat();
    const float h = static_cast<float>(getHeight());
    if (point.y < h * 0.110f || point.y >= h * 0.918f) return {};
    if (insertionLaneAt(point) >= 0)
        return "Add a lane here. The + is centred in the lane header column.";
    const auto power=pitchPowerAt(point);
    if (power.row==1)
        return processor.getPitchCellEnabled(power.step)
            ? "Turn this PITCH cell OFF: CHORD can take over, or the last pitch repeats."
            : "Turn this PITCH cell ON: its saved pitch value resumes.";
    if (const auto hit=emptyButtonAt(point); hit.row>=0)
        return hit.row==lanes+1 ? "Clear this cell: removes the chord. UNDO brings it back." : "Clear this step: no new strum here, the chord simply rings on. UNDO brings it back.";
    if (copyCellAt(point,true).row>=0)
        return "Drag to copy this cell's value and settings to another cell in the same lane.";
    {
        for (int strip : { strumStrip, bassStrip }) if (reorderHandle(strip).contains(point)) return "Drag the coloured rail to move this strip below any lane.";
        if (const auto bassTip = bassTooltipAt(point); bassTip.isNotEmpty()) return bassTip;
        const auto strumTip = strumTooltipAt(point);
        if (strumTip.isNotEmpty()) return strumTip;
    }
    if (const int row = beginMarkerAt(point); row >= 0)
        return processor.getLaneBegin(row) == 0 ? "Where the lane begins. Drag it to the right to skip the steps before it (they are kept)."
                                                : "The lane begins here. Drag it, or double-click to begin with step 1 again. Right-click a step number to crop.";
    if (ratchetCellAt(point, true).first >= 0) return "Settings for this roll only: loudness, speed, pitch, silent hits, up to 128 hits ...";
    if (laneMenuAt(point) >= 0) return "Lane menu (the same as right-clicking the lane's name).";
    if (const int row = muteAt(point); row >= 0) return muteHint(row);                                       // v0.25.0
    if (processor.getChordLaneShown())
        if (const auto words = chordSwitchHelp(point); words.isNotEmpty()) return words;                      // v0.25.1
    if (processor.getChordLaneShown())
        for (int mode = 0; mode < 3; ++mode)
            if (chordModeBox(mode).contains(point))
                return mode == 0 ? "CHORDS: a filled step plays its chord. Empty steps play the PITCH lane."
                     : mode == 1 ? "MELODY: the PITCH lane plays. Your chords stay stored (a switched-off PITCH cell lets one through)."
                                 : "BOTH: the chords play on their own clock while the PITCH melody plays over them.";
    if (processor.getProgramLaneEnabled())
        for (int i = 0; i < visibleSteps; ++i)
        {
            const int display = programLanePage * visibleSteps + i;
            const int step = storedProgramStepAt(display);
            if (display < processor.getProgramLaneLength() && programLaneCell(i).contains(point))
                return "PROGRAM step " + juce::String(display + 1) + ": click to choose a program." + cellHint(lanes, step);
        }
    if (rowVisible(lanes + 1))                             // v0.25.2
        for (int i = 0; i < visibleSteps; ++i)
            if (const int step = chordPage * visibleSteps + i; step < processor.getChordLaneLength() && chordCell(i).contains(point))
                return "CHORD step " + juce::String(step + 1) + (processor.getChordNoteCount(step) == 0 ? juce::String(": empty. Click to put a chord here.")
                    : ": " + juce::String::fromUTF8(shownChordLabel(step).c_str()) + ". Click to change it, drag the round handle to copy it." + cellHint(lanes + 1, step));
    for (int special : {lanes, lanes+1})
        if (reorderHandle(special).contains(point))
            return "Drag the coloured rail to reorder this lane.";
    for (int row = 0; row < lanes; ++row)
    {
        if (!rowVisible(row)) continue;
        if (row > 0 && reorderHandle(row).contains(point))
            return "Drag the coloured rail to reorder this lane (GATE ON stays first).";
        if (lengthBox(row).contains(point))
            return "Set Sequence Length: drag to change; double-click to reset to 16.";
        const auto labelRect = juce::Rectangle<float>(workLeft() + 42.0f, rowTop(row) + h * 0.002f, 170.0f, h * 0.034f);
        if (labelRect.contains(point))
            return laneHoverDescription(row);
        if (lane[row].page == (lane[row].length - 1) / visibleSteps && markerBox(row).contains(point))
            return "Drag the sequence end marker to set the number of steps.";
        for (int i = 0; i < visibleSteps; ++i)
        {
            const auto b = cell(row, i);
            const juce::Rectangle<float> numberHit(b.getX(), rowTop(row) + h * 0.027f,
                                                      b.getWidth(), h * 0.023f);
            if (numberHit.contains(point))
                return "Click/drag: sequence length. Right-click: begin or end here, crop. Ctrl-click (Mac: Cmd): start position.";
            const int start = processor.getLaneStartStep(row);
            if (lane[row].page * visibleSteps + i == start && start != processor.getLaneBegin(row))
            {
                const juce::Rectangle<float> arrowHit(b.getX() - 9.0f,
                    b.getY() - h * 0.024f, 14.0f, h * 0.023f);
                if (arrowHit.contains(point))
                    return "Lane starts here. Click the play arrow to reset the start to step 1; Ctrl/Cmd-click a different step number to move it.";
            }
            if (!b.contains(point) || lane[row].page * visibleSteps + i >= lane[row].length)
                continue;
            const juce::String probHint = mutateWords(row, storedStepAt(row, lane[row].page * visibleSteps + i)) + cellHint(row, storedStepAt(row, lane[row].page * visibleSteps + i));
            if (isMutate(row)) return mutateCellHint(storedStepAt(row, lane[row].page * visibleSteps + i)) + probHint;
            if (row == 0) return "Click to enable or disable this note gate." + probHint;
            if (row == 5 && processor.isMicrotonalScaleSelected())
                return "Pitch Approach: 0% instant, 100% takes the sounding gate duration (tempo-relative). Drag vertically." + probHint;
            if (row == 6) return "Drag vertically for Aftertouch; horizontally for Glide Time." + probHint;
            if (isLaneType(row, PnordeLane::Type::ccMacro))
                return "Drag vertically for CC value; horizontally for CC glide." + probHint;
            if (isLaneType(row, PnordeLane::Type::vibrato))
                return "Drag vertically for Vibrato rate; horizontally for depth." + probHint;
            if (isLaneType(row, PnordeLane::Type::sustain))
                return "Click to toggle the Sustain pedal." + probHint;
            if (isLaneType(row, PnordeLane::Type::pan))
                return "Pan: left/right changes CC10 (L / C / R); up/down changes glide time. Shift = fine." + probHint;
            if (isLaneType(row, PnordeLane::Type::midiChannel))
                return "Drag vertically to select MIDI channel; D uses the default." + probHint;
            if (isRatchet(row))
                return "RATCHET: " + ratchetWords(row, storedStepAt(row, lane[row].page * visibleSteps + i))
                     + ". Drag up for more hits. The roll fills this cell, so the lane's speed decides how long it is. "
                       "The small cog in its corner: settings for this roll alone. The lane menu: all rolls." + probHint;
            if (isLaneType(row, PnordeLane::Type::noteRepeat))
                return "NOTE REPEAT: drag up for 2-16 even hits inside this SEQ step (a note or chord re-struck, each hit gated). "
                       "Hits never get shorter than a 1/64 note - extra hits are dropped on short steps. - = no repeat." + probHint;
            return "Drag to edit; Alt+drag paints values across this lane. Shift gives finer control." + probHint;
        }
    }
    return {};
}

// ---- OPENING THE WINDOWS ----------------------------------------------------
// Every window is a normal component inside PnordeOverlayHost. Only one is open at a time.
// Close the open window.
void PolyrhythmMIDIEditor::dismissContainedPanel()
{
    // Deferred destruction avoids deleting a mouse-event component in its own callback.
    // If an AUTO slider drag is interrupted by a close action, retain one
    // coherent Undo transaction rather than abandoning a half-open edit.
    closeWindowSoftly();       // v0.24.0: a picture of it glides out; the window itself is gone at once
    if (popupOverlay) popupOverlay->finalizeBeforeClose();
    finishEdit();
    popupOverlay.reset();
    repaint();
}
// The name written in a chord cell: "Dm7", or "ii7" when you like numerals better (v0.25.0, PnordeNumerals.h).
const std::string& PolyrhythmMIDIEditor::chordLabelForStep(int step)
{ return PnordeNumerals::on() ? chordNumeralForStep(step) : chordLettersForStep(step); }
juce::String PolyrhythmMIDIEditor::chordOtherLabel(int step)
{
    const auto& other = PnordeNumerals::on() ? chordLettersForStep(step) : chordNumeralForStep(step);
    return other == chordLabelForStep(step) ? juce::String() : juce::String::fromUTF8(other.c_str());      // no name, no numeral
}
const std::string& PolyrhythmMIDIEditor::chordNumeralForStep(int step)
{
    const auto at = static_cast<size_t>(juce::jlimit(0, 127, step));
    const auto& from = chordLettersForStep(step);
    if (numeralPrint[at] != laneNamesPrint || numeralFrom[at] != from)
    { numeralFrom[at] = from; numeralPrint[at] = laneNamesPrint; numeralText[at] = PnordeNumerals::of(from, processor.getKey()); }
    return numeralText[at];
}
// It is remembered until the chord changes.
// v0.21.0: the name with the letters of the song's KEY and SCALE: G#m11 in B major, not Abm11.
const std::string& PolyrhythmMIDIEditor::chordLettersForStep(int step)
{
    const auto at = static_cast<size_t>(juce::jlimit(0, 127, step));
    const auto& from = plainChordLabel(step);
    const auto& names = laneNames();
    if (spelledPrint[at] != laneNamesPrint || spelledFrom[at] != from)
    { spelledFrom[at] = from; spelledPrint[at] = laneNamesPrint; spelledText[at] = PnordeSpelling::respell(from, names); }
    return spelledText[at];
}
// CHROMATIC and FREE say nothing about major or minor. Then the chords decide.
const PnordeSpelling::Names& PolyrhythmMIDIEditor::laneNames()
{
    const auto song = processor.getBassTonality();
    std::uint64_t print = 1469598103934665603ull;
    const auto add = [&print](int v) { print = (print ^ static_cast<std::uint32_t>(v)) * 1099511628211ull; };
    add(song.key); add(song.scale);
    int steps = ((song.scale >> song.key) | (song.scale << (12 - song.key))) & 0xfff;
    if (steps == 0xfff)
    {
        std::array<int, 12> heard {};
        for (int s = 0; s < processor.getChordLaneLength(); ++s)
            for (int v = 0; v < processor.getChordNoteCount(s); ++v) ++heard[static_cast<size_t>(PnordeSpelling::pc(processor.getChordNote(s, v) + processor.getChordSemitones(s) - song.key))];
        const int third = heard[4] - heard[3], sixth = heard[9] - heard[8], seventh = heard[11] - heard[10];
        const bool any = std::any_of(heard.begin(), heard.end(), [](int n) { return n > 0; });
        steps = !any ? 0xfff : 2 * third + sixth + seventh >= 0 ? 0xAB5 : 0x5AD;
        add(steps);
    }
    if (print != laneNamesPrint) { laneNamesPrint = print; laneNamesNow = { song.key, steps }; laneScaleSteps = steps; laneIsMinor = (steps >> 3 & 1) != 0 && (steps >> 4 & 1) == 0; }
    return laneNamesNow;
}
#include "PnordeChordHeader.inl"

// The chord editor of one cell.
void PolyrhythmMIDIEditor::showChordRecorder(int step)
{
    if (step < 0 || step >= PolyrhythmMIDIProcessor::maxSteps) return;
    const int originalProgram = processor.getSelectedProgram();
    const auto& t = themes[themeIndex];
    const bool defaultChordScale = presetPreferences != nullptr &&
        presetPreferences->getBoolValue("defaultChordScaleFollow", false);
    const bool autoSaveOnClose = presetPreferences == nullptr ||
        presetPreferences->getBoolValue("autoSaveChordOnClose", true);
    auto panel = std::make_unique<PnordeChordRecorderPanel>(processor, step,
        t.paper, t.ink, PnordeLaneVisual::accent(t, true),
        defaultChordScale, autoSaveOnClose, presetPreferences.get(), laneInstrument(step));
    auto* raw = panel.get();
    juce::Component::SafePointer<PolyrhythmMIDIEditor> safe(this);
    raw->onBeforeEdit = [safe, originalProgram]
    {
        if (safe != nullptr && safe->processor.getSelectedProgram() == originalProgram)
            safe->beginEdit();
    };
    raw->onAfterEdit = [safe, originalProgram]
    {
        if (safe != nullptr && safe->processor.getSelectedProgram() == originalProgram)
        { safe->finishEdit(); safe->repaint(); }
    };
    raw->onClose = [safe]
    {
        juce::MessageManager::callAsync([safe]
            { if (safe != nullptr) safe->dismissContainedPanel(); });
    };
    const int w = raw->getWidth(), h = raw->getHeight();
    openContainedPanel(std::move(panel),
        {(getWidth()-w)/2, juce::jmax(20, (getHeight()-h)/2), w, 1},
        [raw] { raw->finalizeBeforeClose(); });
}

// Take over the HPPD look after loading or undo.
void PolyrhythmMIDIEditor::syncHppdConfigFromProcessor()
{
    // Presets, undo and project loads replace the processor's text; follow it.
    const auto text = processor.getHppdConfig();
    if (text == lastHppdConfigText) return;
    lastHppdConfigText = text;
    hppdConfig = text.isEmpty() ? PnordeHppd::Config()
                                : PnordeHppd::Config::parse(text.toStdString());
    vibes.setConfig(hppdConfig);
}

// v0.8.0: CYCLE moves through the 20 variations with the song position, so
// the same bar always shows the same variation. Hand edits stay until the
// next boundary.
void PolyrhythmMIDIEditor::advanceHppdCycle(bool playing)
{
    const int bars = hppdConfig.cycleBars;
    if (bars != lastCycleBars) { lastCycleBars = bars; lastCycleIndex = -2; }
    if (bars <= 0 || !playing) return;
    const int index = PnordeHppd::variationAt(processor.getHostPpq(), bars);
    if (index == lastCycleIndex) return;
    lastCycleIndex = index;
    hppdConfig = PnordeHppd::makeVariation(index, hppdConfig);
    processor.setVibesMode(PnordeHppd::variationShape(index));
    vibes.setConfig(hppdConfig, true);
    const juce::String text(hppdConfig.serialise());
    lastHppdConfigText = text;
    processor.setHppdConfig(text);
    if (auto* panel = dynamic_cast<PnordeHppdPanel*>(hppdPanel.getComponent()))
        panel->setConfigFromOutside(hppdConfig);
}

// The HPPD window.
void PolyrhythmMIDIEditor::showHppdPanel()
{
    syncHppdConfigFromProcessor();
    const auto& t = themes[themeIndex];
    PnordeHppdTheme look;
    look.paper = t.paper; look.ink = t.ink; look.accent = t.teal;
    look.accent2 = t.coral; look.warm = t.amber;
    const auto normal = pnordeNormalLaneColours(t);
    for (int row = 0; row < 21; ++row)
    {
        look.lanes[static_cast<size_t>(row)] = normal[static_cast<size_t>(row)];
        look.laneNames[static_cast<size_t>(row)] = laneDisplayName(row).toUpperCase();
    }
    look.lanes[21] = PnordeLaneVisual::accent(t, true);
    look.laneNames[21] = "CHORD";
    auto panel = std::make_unique<PnordeHppdPanel>(processor, vibes, hppdConfig, look);
    auto* raw = panel.get();
    juce::Component::SafePointer<PolyrhythmMIDIEditor> safe(this);
    raw->onConfigChanged = [safe](const PnordeHppd::Config& c, bool glide)
    {
        if (safe == nullptr) return;
        if (c.cycleBars != safe->hppdConfig.cycleBars) safe->lastCycleIndex = -2;
        safe->hppdConfig = c;
        safe->vibes.setConfig(c, glide);
        const juce::String text(c.serialise());
        safe->lastHppdConfigText = text;
        safe->processor.setHppdConfig(text);
    };
    raw->onStateChanged = [safe] { if (safe != nullptr) safe->repaint(); };
    const int w = raw->getWidth(), h = raw->getHeight();
    openContainedPanel(std::move(panel),
        {(getWidth() - w) / 2, juce::jmax(20, (getHeight() - h) / 2), w, 1});
    hppdPanel = raw;
}

// Show any window in the overlay.
void PolyrhythmMIDIEditor::openContainedPanel(
    std::unique_ptr<juce::Component> panel, juce::Rectangle<int> anchor,
    std::function<void()> beforeClose)
{
    dismissContainedPanel();
    juce::Component::SafePointer<PolyrhythmMIDIEditor> safe(this);
    popupOverlay = std::make_unique<PnordeOverlayHost>(std::move(panel), anchor,
        [safe]
        {
            juce::MessageManager::callAsync([safe]
            { if (safe != nullptr) safe->dismissContainedPanel(); });
        }, std::move(beforeClose));
    if (chordStrip != nullptr) chordStrip->leave(true);
    addAndMakeVisible(*popupOverlay);
    popupOverlay->setBounds(getLocalBounds());
    if (movementAllowed()) { popupOverlay->setAlpha(0.0f); windowWaits = motion.hold = motion.on = true; }      // v0.24.0: its picture glides in (openWindowSoftly)
    popupOverlay->toFront(true);
}
// The four program buttons: which one is active.
void PolyrhythmMIDIEditor::refreshProgramButtons()
{
    const int selected = processor.getSelectedProgram();
    if (selected == lastDisplayedProgram) return;
    lastDisplayedProgram = selected;
    const auto& t = themes[themeIndex];
    for (int i = 0; i < 4; ++i)
    {
        auto& button = quickPrograms[static_cast<size_t>(i)];
        button.setColour(juce::TextButton::buttonColourId,
            i == selected ? t.teal.brighter(0.38f) : t.paper.contrasting(0.12f));
        button.setColour(juce::TextButton::textColourOffId,
            i == selected ? juce::Colours::black : t.ink);
    }
}

// The gear: settings, preferences, help.
void PolyrhythmMIDIEditor::showSettingsMenu()
{
    // Distinct Preferences entry within the existing Settings experience.
    juce::PopupMenu menu;
    menu.addItem(1, "Open PNORDE Settings...");
    menu.addItem(2, "Preferences / Keyboard shortcuts...");
    menu.addItem(9, "Accessibility...");                                 // v0.23.1
    menu.addSeparator();
    menu.addItem(5, "Back to the first step when the DAW stops", true, processor.getResetOnStop());      // v0.15.0
    if (processor.runsAlone()) menu.addItem(12, "Sound card and MIDI keyboard...  (SETUP)");                             // v1.0.0: PnordeStandalone.h
    else menu.addItem(12, "Only play while the DAW plays  (WITH DAW)", true, !processor.playsAlsoAlone());                 // v0.25.1: PnordeTransport.h
    menu.addItem(13, "Only play while I hold a key  (HOLD A KEY)", true, processor.playsWhileKeyIsDown());
    menu.addItem(14, "Preset folder...");
    menu.addItem(11, "What my MIDI keyboard does...  (KEYS)");                                           // v0.25.0: in a narrow window there is no room for the button
    // v0.19.0: how big everything is drawn on this screen
    juce::PopupMenu sizes;
    const auto screen = screenForWindow();
    const auto room = PnordeInterfaceSize::room(screen.getWidth(), screen.getHeight());
    const int preferred = presetPreferences == nullptr ? 0 : PnordeLimits::interfaceSize.keep(presetPreferences->getIntValue("interfaceSize", 0));
    sizes.addItem(1000, "AUTO  (" + juce::String(PnordeInterfaceSize::automatic(room)) + " % on this screen)", true, preferred == 0);
    for (int c : PnordeInterfaceSize::choices) sizes.addItem(1000 + c, juce::String(c) + " %" + (PnordeInterfaceSize::fits(c, room) ? "" : "   (too big for this screen)"), PnordeInterfaceSize::fits(c, room), preferred == c);
    menu.addSubMenu("Interface size", sizes);
    // v1.0.0: how much is drawn. 500 + the number in PnordeGraphics::Mode.
    juce::PopupMenu quality;
    static constexpr const char* about[] { "", "   everything", "   a little calmer", "   no glow, no gliding", "   a screen from 1990" };
    quality.addItem(500, juce::String("AUTO   (") + PnordeGraphics::name(PnordeGraphics::state().found) + " on this computer)", true, PnordeGraphics::wish() == PnordeGraphics::automatic);
    for (int m = PnordeGraphics::high; m < PnordeGraphics::modeCount; ++m) quality.addItem(500 + m, juce::String(PnordeGraphics::name(m)) + about[m], true, PnordeGraphics::wish() == m);
    menu.addSubMenu("Graphics quality", quality);
    menu.addItem(16, "CRT screen  (an old television)", true, PnordeGraphics::crt());                    // v1.0.0, works with every quality
    menu.addItem(6, "Left-handed guitar pictures", true, PnordeHandedness::left());
    menu.addItem(7, "Sheet music instead of chord diagrams", true, PnordeSheetMusic::on());      // v0.20.0
    menu.addItem(8, "Every chord in its own colour", true, PnordeChordColour::on());            // v0.23.0
    menu.addItem(10, "Chords as Roman numerals  (ii7 for Dm7)", true, PnordeNumerals::on());     // v0.25.0
    menu.addItem(17, "PNORDE MIDI CABLE...   (to knobs and synths in your DAW)", true, PnordeCable::isOn());
    menu.addSeparator();
    menu.addItem(4, "Show me around...");
    menu.addItem(3, "Help: mouse + keyboard...");
    menu.addItem(15, "About PNORDE, credit and licence...");                                               // v1.0.0
    auto safe = juce::Component::SafePointer<PolyrhythmMIDIEditor>(this);
    openMenu(menu, juce::PopupMenu::Options().withTargetComponent(&settingsButton),
        [safe](int result)
        {
            if (safe == nullptr) return;
            if (result == 1) safe->showPerformanceSettingsPanel();
            if (result == 2) safe->openPreferencesPanel();
            if (result == 3) safe->showHelpPanel();
            if (result == 15) safe->showAbout();
            if (result == 4) safe->showGuide();
            if (result == 5) safe->switchStop();
            if (result == 6) safe->setLeftHanded(!PnordeHandedness::left());
            if (result == 7) safe->setSheetMusic(!PnordeSheetMusic::on());
            if (result == 8) safe->setChordColours(!PnordeChordColour::on());
            if (result == 10) safe->setNumerals(!PnordeNumerals::on());
            if (result == 11) safe->showKeysPanel();
            if (result == 12) safe->withDawButton.onClick();
            if (result == 13) safe->switchPlayback(PnordeTransport::whileKeyIsDown);
            if (result == 14) safe->showPresetFolderMenu();
            if (result == 9) safe->showAccessPanel();
            if (result == 16) safe->setCrt(!PnordeGraphics::crt());
            if (result == 17) safe->showCableSettings();
            if (result >= 500 && result < 500 + PnordeGraphics::modeCount) safe->setGraphics(result - 500);
            if (result >= 1000) { safe->saveUserPreference("interfaceSize", result - 1000); safe->applyInterfaceSize(); }
        });
}

// Who made PNORDE, the licence, and where the source is (also: a click on the logo).
void PolyrhythmMIDIEditor::showAbout()
{
    const auto& t = themes[themeIndex];
    openContainedPanel(std::make_unique<PnordeInfoPanel>(PnordeInfoPanel::Kind::about, t.paper, t.ink, t.teal), settingsButton.getBounds());
}
// The ? window with all gestures.
void PolyrhythmMIDIEditor::showHelpPanel()
{
   #if JUCE_MAC
    const juce::String ctrl = "CMD", alt = "OPTION";
   #else
    const juce::String ctrl = "CTRL", alt = "ALT";
   #endif
    const auto keyName = [this](int i) { return shortcuts[static_cast<size_t>(i)].getTextDescription().toUpperCase().replace("CURSOR ", "").replace(" + ", "+"); };
    const bool wheelPages = presetPreferences == nullptr || presetPreferences->getBoolValue("altWheelPages", true);
    std::vector<PnordeHelpPanel::Group> groups;
    groups.push_back({ "STEPS", {
        { "CLICK", "SEQ: note on / off" },
        { "DRAG", "up or down: change the value" },
        { "SHIFT+DRAG", "change it slowly" },
        { ctrl + "+DRAG", "every visible step together" } } });
    if (altPaintingEnabled()) groups.back().rows.push_back({ alt + "+DRAG", "paint across steps" });
    groups.back().rows.push_back({ "DOUBLE-CLICK", "back to the default value" });
    groups.back().rows.push_back({ "RIGHT-CLICK", "chance, every 2nd time, early, late" });
    groups.push_back({ "LANES", {
        { "CLICK+LANE ARROW", "length, speed, swing, tools" },
        { "CLICK+M", "mute the lane, or bring it back" },
        { "CLICK+STEP NUMBER", "the lane ends here" },
        { ctrl + "+CLICK+NUMBER", "the lane starts here" },
        { "DRAG+LEFT MARKER", "the lane begins there" },
        { "RIGHT-CLICK+NUMBER", "begin, end, crop to this part" },
        { "DOUBLE-CLICK+MACRO NAME", "give it a name" },
        { "CLICK+RATCHET COG", "that step's own hits, speed, pitch" },
        { "CLICK+MUTATE STEP", "how much changes, or RESTORE" },
        { "DRAG+LENGTH", "change the length" },
        { "DOUBLE-CLICK+LENGTH", "back to 16 steps" },
        { ctrl + "+CLICK+NAME", "direction: forward, reverse..." },
        { "DRAG+LEFT EDGE", "move the lane up or down" } } });
    groups.push_back({ "CHORD + STRUM", {
        { "CLICK+CHORD STEP", "build or record a chord" },
        { "CLICK+STRUM STEP", "how that chord is played" },
        { "CLICK+SMALL X", "empty that chord or strum step" },
        { "REST+CHORD", "arrows: half step, scale, octave" },
        { "RIGHT-CLICK+NAME", "direction, length, speed" },
        { "MATCH KEY", "all chords follow KEY and SCALE" },
        { "CHORDS / MELODY / BOTH", "who plays (BOTH: with a volume)" },
        { "EXPRESS", "held chords grow, breathe, pulse" } } });
    groups.push_back({ "WINDOW", {
        { "WHEEL", "scroll the lanes" } } });
    if (wheelPages) groups.back().rows.push_back({ alt + "+WHEEL", "next / previous page of a lane" });
    groups.back().rows.push_back({ ctrl + "+WHEEL", "dim the window" });
    groups.back().rows.push_back({ keyName(0) + " / " + keyName(1), "fewer / more columns" });
    groups.back().rows.push_back({ keyName(2) + " / " + keyName(3) + " / " + keyName(4) + " / " + keyName(5), "Quick Program 1 - 4" });
    groups.back().rows.push_back({ "RIGHT-CLICK+PROGRAM", "copy or reset a program" });
    groups.back().rows.push_back({ "DRAG+THE DRAG BUTTON", "MIDI into your DAW" });
    groups.back().rows.push_back({ "CLICK+KEYS", "what your MIDI keyboard does" });
    if (!processor.runsAlone()) groups.back().rows.push_back({ "WITH DAW", "off: PLAY works without the DAW" });      // v0.25.1
    groups.back().rows.push_back({ "HOLD A KEY", "plays only while a key is down" });
    groups.back().rows.push_back({ "GEAR+ROMAN NUMERALS", "ii7 instead of Dm7, everywhere" });
    groups.back().rows.push_back({ "GEAR+ACCESSIBILITY", "colours, contrast, big text, calm" });
    groups.push_back({ "COMPOSITION: CHORDS", {
        { "GUIDE", "explains the page, step by step" },
        { "MORE TOOLS", "the finer controls of a page" },
        { "WHOLE SONG", "arrows: moves everything" },
        { "CLICK+CARD", "YOUR CHORDS: hear that shape" },
        { "REST+PICTURE", "see it big" },
        { "REST+CHORD", "arrows: half step, scale, octave" },
        { "DRAG+CHORD", "move it" },
        { "DRAG+ROUND HANDLE", "copy it with a rope" },
        { "DRAG+RIGHT EDGE", "make it longer or shorter" },
        { "CHANGE", "another chord, just for that one" },
        { "RIGHT-CLICK+CHORD", "kind, bass, length, strum, split" },
        { "LEFT / RIGHT", "choose and hear the next one" },
        { alt + "+LEFT / RIGHT", "move it" },
        { ctrl + "+D", "copy it" },
        { "DELETE", "take it out" },
        { ctrl + "+Z", "undo, only in this window" } } });
    groups.push_back({ "COMPOSITION: VOICES", {
        { "DRAG+NOTE", "another note, the name follows" },
        { "DRAG+NOTE TO NEXT CHORD", "a rope: it slides there" },
        { "CLICK+ROPE", "cut it" },
        { "DOUBLE-CLICK+EMPTY", "one more note" },
        { "RIGHT-CLICK+NOTE", "octave, remove" } } });
    groups.push_back({ "COMPOSITION: STRUM", {
        { "CLICK+CARD", "choose the strum of that chord" },
        { "DRAG+CARD ONTO CARD", "copy its strum" },
        { "TIME", "in the list: 3/4, 5/4, 7/8, 9/8 ..." },
        { "WHEEL", "scroll the cards" },
        { "STRUM", "beside PLAY: patterns, or BLOCK" },
        { "YOUR STRUM", "on LEARN: how to play it" },
        { "CLICK+STROKE", "there: see and hear only that" } } });
    groups.push_back({ "COMPOSITION: LEARN", {
        { "PRACTICE", "the whole song, chord by chord" },
        { "ONLY THIS CHANGE", "there: one change, round and round" },
        { "YOUR LINE", "string, fret, finger, or keys" },
        { "CLICK+NOTE", "there: choose and hear it" },
        { "START, PRACTICE", "slow first, then faster" },
        { "STEADY SPEED", "no slow start: one speed" } } });
    groups.push_back({ "RHYTHM", {
        { "DRAG+NOTE", "to another step" },
        { "CLICK+STEP", "keep it on or off" },
        { "RIGHT-CLICK+PICTURE", "everything back" },
        { ctrl + "+Z", "undo, only in this window" } } });
    if (bassStripVisible()) groups.push_back({ "RHYTHM: BASS", {
        { "CLICK+IDEA", "a bass line under your chords" },
        { "CLICK+EMPTY", "a new note, drag on: longer" },
        { "DRAG+NOTE", "move it. Right end: its length" },
        { "RIGHT-CLICK+NOTE", "take it out" },
        { "WHEEL+NOTE", "louder or softer" } } });
    groups.push_back({ "COMPOSITION: MELODY, BASS LINE", {
        { "REST+NOTE", "what it does over its chord" },
        { "CLICK+NOTE", "hear it with its chord" },
        { "FOLLOW", "which chords the line fits" } } });
    const auto& t = themes[themeIndex];
    openContainedPanel(std::make_unique<PnordeSettingsViewport>(std::make_unique<PnordeHelpPanel>(t.paper, t.ink, t.teal, std::move(groups), [safe = juce::Component::SafePointer<PolyrhythmMIDIEditor>(this)]
                       {   // the button sits in the window that closes now: wait until its click is over
                           juce::MessageManager::callAsync([safe] { if (safe != nullptr) safe->showGuide(); });
                       }), getHeight() - 90),
                       helpButton.isVisible() ? helpButton.getBounds() : settingsButton.getBounds());
}

// ---- SHOW ME AROUND (v0.13.0) -----------------------------------------------
// WHAT IT DOES: explains the main window, one part after the other (PnordeGuide.inl).
//   Opened by "?" and by the cog. It changes nothing in your song.
// HOW TO CHANGE IT: one put(control or area, title, text, try) for every part, in the order
//   a newcomer should meet them. Every part takes its place from the control itself, so it
//   moves along when the window gets another size. A hidden control is left out.
//   A part inside a lane names that lane as well (the last value of put): the window scrolls there first (v0.25.0).
//   CHORD, RATCHET and MUTATE only have a part while you use such a lane; MORE LANES says that they exist.
// BE CAREFUL: keep the texts true when a control moves or gets another job.
//   tests/test_v2500_evolve.cpp (group g) and test_v1300_window.cpp check places and sizes, not what the texts say.

// true = the lanes have moved.
bool PolyrhythmMIDIEditor::bringIntoSight(int row)
{
    if (!rowVisible(row)) return false;
    const float h = static_cast<float>(getHeight()), top = visualLaneTop(row) - h * 0.030f, bottom = visualLaneTop(row) + h * 0.105f + underRow(row);
    const float by = visibleIndex(row) == 0 ? -scrollY : top < h * 0.110f ? top - h * 0.110f : bottom > h * 0.918f ? bottom - h * 0.918f : 0.0f;      // the first lane: all the way up
    const float goal = juce::jlimit(0.0f, maxScroll(), scrollY + by);
    if (std::abs(goal - scrollY) < 0.5f) return false;
    scrollY = targetScrollY = goal;
    resized(); repaint();
    return true;
}
void PolyrhythmMIDIEditor::showGuide()
{
    dismissContainedPanel();
    const float before = scrollY;
    scrollY = targetScrollY = 0.0f;                      // it begins with the upper lanes
    resized();
    auto made = std::make_unique<PnordeGuide>(themes[themeIndex], [this]
    {
        std::vector<PnordeGuide::Stop> list;
        const auto place = [this](const juce::Component& c) { return c.isVisible() && c.getParentComponent() != nullptr ? getLocalArea(c.getParentComponent(), c.getBounds()) : juce::Rectangle<int>(); };
        const auto put = [this, &list](juce::Rectangle<int> area, const char* title, const juce::String& text, const char* tryIt = "", int lane = -1)
        {
            // a lane is seen between the header and the bottom row; the first one has its step numbers above it
            area = area.getIntersection(lane < 0 ? getLocalBounds() : getLocalBounds().withTop(juce::roundToInt(getHeight() * 0.110f)).withBottom(juce::roundToInt(getHeight() * 0.918f)));
            const bool seen = area.getWidth() > 8 && area.getHeight() > 8;
            if (lane >= 0) list.push_back({ seen ? area : juce::Rectangle<int>(), title, text, tryIt, [this, lane] { return bringIntoSight(lane); } });
            else if (seen) list.push_back({ area, title, text, tryIt, {} });
        };
        int row = 0;                                     // the lane at the top
        for (int r = 0; r < lanes; ++r) if (rowVisible(r) && (!rowVisible(row) || visualLaneTop(r) < visualLaneTop(row))) row = r;
        const auto i = static_cast<size_t>(row);
        put(place(midiOutputSelect).expanded(4), "FIRST: HOW TO HEAR IT",
            processor.runsAlone() ? "PNORDE makes the notes, a synth makes the sound. MIDI OUT chooses which one: "
             #if JUCE_MAC
              "a synth on your desk, or the IAC Driver, a cable inside your Mac, into a synth program or your DAW."
             #elif JUCE_LINUX
              "a synth program that is running, a synth on your desk, or \"Midi Through\", a cable into your DAW."
             #else
              "the simple synth of Windows, a synth on your desk, or a virtual MIDI cable into your DAW."
             #endif
              " SETUP, at the bottom, has your sound card and your keyboard. Then press play."
            : dawTakesNoMidi() ? "PNORDE makes the notes, your synth makes the sound. Ableton Live takes no MIDI from an AU like this one. Use the VST3 of PNORDE there. Or switch on the IAC Driver in Audio MIDI Setup, a MIDI cable inside your Mac: choose it here, and in Live as the MIDI input of your synth."
            : "PNORDE makes the notes, your synth makes the sound. In your DAW, load a synth on a second MIDI track. Set the MIDI input of that track to the track with PNORDE (or to PNORDE itself, if you can choose), and switch its monitoring on. Then press play.");
        put(place(randomiseButton).expanded(4), "THE QUICK START",
            "COMPOSITION: chords, strum and melody with a few clicks, and you hear them at once. RHYTHM: patterns by style, and a bass line that follows your chords. Surprise me: something new in every lane.",
            "GENERATE, then COMPOSITION. It has a GUIDE of its own.");
        put(cell(row, 0).getUnion(cell(row, visibleSteps - 1)).toNearestInt().expanded(7, 6).withTrimmedTop(-24), "A LANE",
            "Time runs from left to right, step by step. Every lane controls one thing: SEQ says when a note plays, PITCH which one, VELOCITY how loud it is. Click a step of SEQ to switch it on or off. In the other lanes, drag up and down.",
            "switch a few steps of SEQ on and off while it plays.", row);
        put(cell(row, juce::jmin(5, visibleSteps - 1)).toNearestInt().expanded(5), "NOT EVERY TIME",
            "Right-click any step. CHANCE: how likely it plays. PLAYS EVERY: only every 2nd, 3rd or 4th time around. In SEQ, a step can also play a little early or late. Small marks in the step remind you, and a pale step is silent this time around.",
            "right-click a step and choose 2nd.", row);
        put(lengthBox(row).toNearestInt().expanded(5), "EVERY LANE HAS ITS OWN LENGTH",
            "16 steps here, 7 there: the lanes meet in a new way every time around. That is what keeps PNORDE from repeating itself.",
            "drag the number and listen.", row);
        put(place(clockDials[i]).getUnion(place(timingDials[i])).expanded(3), "AND ITS OWN SPEED",
            "1/8 is two steps in every beat, 1/16 is four. The smaller dial: straight, triplet or dotted.", "", row);
        put(muteButton(row).toNearestInt().expanded(4), "M IS FOR MUTE",
            "One click silences this lane, another click brings it back. Nothing in it is lost, and its light keeps running, so it comes back in time.",
            "mute a few lanes while it plays, then bring them back one by one.", row);
        put(place(octaveDial).getUnion(place(globalClockDial)).expanded(8, 4).withTrimmedTop(-18), "THE FOUR BIG DIALS",
            "KEY and SCALE: every note is pulled into this scale, so nothing sounds wrong. GLOBAL OCTAVE moves everything up or down. GLOBAL CLOCK makes everything faster or slower.");
        put(place(addCCButton).expanded(4), "MORE LANES",
            "CHORD is a lane for chords, with a STRUM of its own. RATCHET makes rolls. MUTATE changes your lanes little by little, and brings back what you wrote. The others turn the knobs of your synth: filter, vibrato, pan, anything it lets you move.");
        if (const int chord = lanes + 1; rowVisible(chord))
            put(chordCell(0).getUnion(chordCell(visibleSteps - 1)).withHeight(chordCell(0).getHeight() + underRow(lanes + 1)).toNearestInt().expanded(5, 4), "YOUR CHORDS",
                juce::String("Click a step to build a chord, or to play it on your keyboard. ") + (strumStripVisible() ? "The strip below says how it is strummed: click it to choose. " : "") + "Right-click the name CHORD for more: length, direction, and Roman numerals instead of letters (ii7 for Dm7).",
                "rest the mouse on a chord: small arrows move it.", chord);
        for (int r = 7; r < lanes; ++r)
        {
            if (!rowVisible(r) || !(isRatchet(r) || isMutate(r))) continue;
            const auto cells = cell(r, 0).getUnion(cell(r, visibleSteps - 1)).toNearestInt().expanded(5, 4);
            if (isRatchet(r)) put(cells, "ROLLS",
                "The number says how many hits a step has. The tiny cog in its corner belongs to this one step: its own speed, pitch, loudness, silent hits and more.",
                "drag a step up, then click its cog.", r);
            else put(cells, "IT CHANGES BY ITSELF",
                "20% means: when this step begins, about one step in five in the lanes you choose gets a new idea. A bright frame marks each of them. What you wrote is never erased: RESTORE brings it back. LOCK keeps the version you hear. A clip you drag into your DAW changes in the same way.",
                "click a step and choose how much, or RESTORE.", r);
        }
        put(place(quickPrograms[0]).getUnion(place(quickPrograms[3])).expanded(3), "FOUR PARTS OF A SONG",
            "1 to 4 each hold a whole set of lanes: verse, chorus, bridge and ending, for example. Click to switch, right-click to copy one to another.");
        put(place(sequenceDrag).expanded(3), "OUT AS A MIDI CLIP",
            "Drag this button onto a track in your DAW, and everything PNORDE plays lands there as a MIDI clip. Click it to set how long the clip is.");
        put(place(outputSelect).getUnion(expressButton.isVisible() ? place(expressButton) : place(outputSelect)).expanded(3), "HOW THE NOTES LEAVE",
            juce::String("OUT: STANDARD works with every synth. With POLY AT and MPE every note of a chord can move by itself; DETAILS in the list shows how. ")
            + (expressButton.isVisible() ? "EXPRESS makes held chords grow, breathe or pulse." : "As soon as you have a CHORD lane, EXPRESS appears beside it: it makes held chords grow, breathe or pulse."));
        {
            auto area = place(playButton).getUnion(place(resetButton));
            for (auto* b : { &withDawButton, &holdKeyButton }) if (b->isVisible()) area = area.getUnion(place(*b));
            put(area.expanded(3), "WHEN IT PLAYS", (processor.runsAlone() ? juce::String("Play / pause, and back to the start. The tempo is the box at the top. SETUP: your sound card and your MIDI keyboard. HOLD A KEY: PNORDE only plays while you hold a key on your MIDI keyboard.")
                : juce::String("Play / pause, and back to the start. WITH DAW: PNORDE plays while your DAW plays. Switch it off, and the play button works without the DAW, too. HOLD A KEY: PNORDE only plays while you hold a key on your MIDI keyboard."))
                + (withDawButton.isVisible() ? "" : " In this small window, both switches are in the cog menu."));
        }
        put(place(keysButton).expanded(3), "YOUR KEYBOARD",
            "KEYS sets what your MIDI keyboard does: play along, play the notes yourself while PNORDE adds the movement, or move the whole sequence to another key with the key you press.",
            "click it and choose one of the three.");
        if (stopButton.isVisible())
            put(place(stopButton).expanded(3), "WHEN YOUR DAW STOPS",
                "RESET: every lane goes back to its first step, so the next play starts at the top. STAY: the lanes wait where they are and go on from there.");
        put(place(savePresetButton).getUnion(place(presetFolderButton)).expanded(3), "KEEP WHAT YOU LIKE", "A preset holds all lanes with their settings. Your DAW saves everything with the song anyway.");
        put(place(settingsButton).getUnion(helpButton.isVisible() ? place(helpButton) : place(settingsButton)).expanded(3), "MORE HELP",
            juce::String(helpButton.isVisible() ? "? brings you back here and lists every mouse and keyboard gesture. The cog has" : "The cog brings you back here. It has every mouse and keyboard gesture,")
            + " colours, window size, effects, sheet music and Roman numerals" + (keysButton.isVisible() ? "." : ", and what your MIDI keyboard does (KEYS).") + " And every control explains itself: rest the mouse on it.");
        return list;
    });
    made->onClose = [this, before]
    {   // the lanes are where they were
        if (const float goal = juce::jlimit(0.0f, maxScroll(), before); std::abs(goal - scrollY) >= 0.5f) { scrollY = targetScrollY = goal; resized(); }
        repaint();
    };
    made->drawLast();
    guide = std::move(made);
    addAndMakeVisible(*guide);
    guide->setBounds(getLocalBounds());
    guide->toFront(true);
    saveUserPreference("aroundSeen", true);
    tintHelpButton();
}
// "?" is lit until somebody was shown around once.
void PolyrhythmMIDIEditor::tintHelpButton()
{
    const auto& t = themes[themeIndex];
    const bool seen = presetPreferences == nullptr || presetPreferences->getBoolValue("aroundSeen", false);
    const auto colour = seen ? t.paper : t.amber;
    helpButton.setColour(juce::TextButton::buttonColourId, colour);
    helpButton.setColour(juce::TextButton::textColourOffId, seen ? t.ink : PnordeStyle::readableOn(colour, t.ink));
}

// ---- MESSAGES (v0.13.1) -----------------------------------------------------
// WHAT IT DOES: says what went wrong, what is safe, and what you can do now (PnordeNotice.inl).
//   showSongWarning() comes up by itself when a song could not be read. Everything smaller is a say().
// HOW TO CHANGE IT: the words are right here. One more message is one line where the thing goes wrong:
//   say("WHAT HAPPENED", "What that means. What to do now.");
// BE CAREFUL: never write that nothing is lost where that is not certain.

// Puts a message on the screen. It takes the place of an older one.
static void pnordeShowNotice(PolyrhythmMIDIEditor& window, const ThemeDefinition& theme, PnordeMessage words)
{
    auto made = std::make_unique<PnordeNotice>(theme, std::move(words));
    made->onClose = [&window] { window.repaint(); };             // the window owns the message, so it is always there
    auto& card = *made;
    window.notice = std::move(made);
    window.addAndMakeVisible(card);
    card.setBounds(window.getLocalBounds());
    card.toFront(window.hasKeyboardFocus(true));                 // takes the keys from PNORDE, never from your DAW
    window.repaint();
}
// Where a file is, in few words: from your documents on.
static juce::String pnordeWhere(const juce::File& file)
{
    const auto documents = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory);
    return file.isAChildOf(documents) ? documents.getFileName() + juce::File::getSeparatorString() + file.getRelativePathFrom(documents) : file.getFullPathName();
}
// "was saved with PNORDE 0.14.0 ..." when that is why this data cannot be read, otherwise nothing.
static juce::String pnordeTooNew(const juce::MemoryBlock& data)
{
    const auto version = PnordeSongRescue::savedBy(data);
    return PnordeSongRescue::isNewer(version) ? "was saved with PNORDE " + version + ". This is PNORDE " + PnordeProjectVersion::displayVersion + ", and it cannot read it." : juce::String();
}
// A small message with an OK. With a file there is a button that shows where it is.
void PolyrhythmMIDIEditor::say(const juce::String& title, const juce::String& text, const juce::File& file, bool good)
{
    PnordeMessage m;
    m.title = title; m.text = text; m.good = good;
    if (file != juce::File()) m.choices.push_back({ "SHOW THE FILE", [file] { file.revealToUser(); } });
    pnordeShowNotice(*this, themes[themeIndex], std::move(m));
}
// Is this an AU inside Ableton Live? Live takes no MIDI from an AU, and nothing on its screen says why there is no sound.
bool PolyrhythmMIDIEditor::dawTakesNoMidi() const
{
    return processor.wrapperType == juce::AudioProcessor::wrapperType_AudioUnit && (liveForTests || juce::PluginHostType().isAbletonLive());
}
// So PNORDE says it: once on this computer, and only while the notes go to the DAW. The same words are at MIDI OUT and in SHOW ME AROUND.
void PolyrhythmMIDIEditor::tellAboutBridge()
{
    if (!dawTakesNoMidi() || noticeOpen() || processor.getMidiOutputIdentifier().isNotEmpty()) return;
    if (presetPreferences == nullptr || presetPreferences->getBoolValue("bridgeSeen", false)) return;
    saveUserPreference("bridgeSeen", true);
    PnordeMessage m;
    m.title = "IN ABLETON LIVE, USE THE VST3";
    m.text = "This is PNORDE as an AU. Ableton Live takes no MIDI from an AU, so these notes cannot reach a synth on another track.";
    m.ways = { { "USE THE VST3", "In the browser of Live: Plug-Ins, then VST3. It can do everything. SAVE here and LOAD there (in the bottom row) take your patterns along." },
               { "OR USE A BRIDGE", "The IAC Driver is a MIDI cable inside your Mac. Switch it on in Audio MIDI Setup, choose it here at MIDI OUT, and choose it in Live as the MIDI input of your synth." } };
    pnordeShowNotice(*this, themes[themeIndex], std::move(m));
}
// Three steps. It comes by itself once on every computer.
void PolyrhythmMIDIEditor::explainCable()
{
    if (needsRawPort()) { explainRawPort(); return; }
    const bool live = liveForTests || juce::PluginHostType().isAbletonLive();
    const auto cable = processor.getCablePort();
    const auto port = cable.isEmpty() ? juce::String(PnordeCable::portName()) : cable;
    PnordeMessage m;
    m.good = true;
    m.title = "PNORDE MIDI CABLE: MOVE ANY KNOB";
    m.text = "This MACRO now moves a knob of your DAW instead of the synth.";
    m.ways = { { "ONCE: LET IT IN", live ? "In Live: Settings, Link, Tempo & MIDI. Switch on REMOTE for the input " + port + ". Leave TRACK off."
                                            : "In the MIDI settings of your DAW, switch on the input " + port + " for remote control. It should not play notes." },
               { "CLICK THE KNOB", live ? "Stop the song. In Live: " PNORDE_CTRL " + M, then click the knob." : "Stop the song, start the MIDI mapping of your DAW and click the knob." },
               { "CLICK LEARN IN THE LANE", juce::String("This MACRO wiggles once, and the knob has it. If not, click again. Then ") + (live ? PNORDE_CTRL " + M ends the mapping." : "end the mapping.") },
               { "BEFORE YOU EXPORT", "Record the knob as automation first. An export does not listen to MIDI ports." } };
    pnordeShowNotice(*this, themes[themeIndex], std::move(m));
}
void PolyrhythmMIDIEditor::explainNoPort()
{
    PnordeMessage m;
    m.title = "THE CABLE HAS NO PORT";
    m.text = cableProblem() + " Until then your notes go to the DAW as usual.";
    pnordeShowNotice(*this, themes[themeIndex], std::move(m));
}
// REAPER and Bitwig for Linux only list "raw" MIDI devices, and the port of a program is none. As long as PNORDE's own port is chosen they cannot see it.
bool PolyrhythmMIDIEditor::needsRawPort() const
{
    if (processor.getCablePort().isNotEmpty()) return false;
   #if JUCE_LINUX
    const juce::PluginHostType host;
    return rawForTests || host.isReaper() || host.isBitwigStudio();
   #else
    return rawForTests;
   #endif
}
// What to do there: the go-between of Linux, and for REAPER the way without any cable.
void PolyrhythmMIDIEditor::explainRawPort()
{
    const bool reaper = rawForTests || juce::PluginHostType().isReaper();
    PnordeMessage m;
    m.good = true;
    m.title = reaper ? "IN REAPER YOU NEED NO CABLE" : "BITWIG NEEDS ONE STEP MORE";
    m.text = juce::String(reaper ? "REAPER can do all of it by itself." : "You only need this for its MIDI mapping.") + " On Linux it does not list PNORDE MIDI CABLE: it only sees raw MIDI devices.";
    if (reaper) m.ways = { { "NOTES", "Drag from ROUTE of this track to the track of your synth." },
                           { "A KNOB", "Leave the MACRO on TO: SYNTH. Touch the knob, then click Param, Parameter modulation/MIDI link, Link from MIDI, and choose the CC of the lane." } };
    m.ways.push_back({ reaper ? "STILL WANT THE CABLE?" : "START THE GO-BETWEEN", "In a terminal: sudo modprobe snd-virmidi" });
    m.ways.push_back({ "CHOOSE IT TWICE", "Here: cog, PNORDE MIDI CABLE, Port, VirMIDI. In your DAW: the same one as a MIDI input." });
    pnordeShowNotice(*this, themes[themeIndex], std::move(m));
}
// The same for notes: how a synth in the DAW gets them.
void PolyrhythmMIDIEditor::explainCableMusic()
{
    if (needsRawPort()) { explainRawPort(); return; }
    const bool live = liveForTests || juce::PluginHostType().isAbletonLive();
    const auto other = processor.getCablePort();
    const auto port = other.isEmpty() ? juce::String(PnordeCable::portName()) : other;
    const auto channel = processor.getOutputMode() == PnordeTuningOutput::mpe ? juce::String("All Channels") : "Ch. " + juce::String(juce::jmax(1, processor.getCableChannel()));
    PnordeMessage m;
    m.good = true;
    m.title = "PNORDE MIDI CABLE: PLAY A SYNTH";
    m.text = "What you tick goes through the cable, and no longer straight to the DAW. So nothing plays twice.";
    m.ways = { { "ONCE: LET IT IN", live ? "In Live: Settings, Link, Tempo & MIDI. Switch on TRACK for the input " + port + "."
                                         : "In the MIDI settings of your DAW, switch on the input " + port + "." },
               { "ON THE TRACK OF YOUR SYNTH", live ? "MIDI From: " + port + ", " + channel + ". Monitor: In." : "Choose " + port + ", " + channel + " as its MIDI input." },
               { "NOT ON THE TRACK OF PNORDE", live ? "There, MIDI From must not be All Ins. Else PNORDE hears itself." : "PNORDE must not listen to this input itself." },
               { "BEFORE YOU EXPORT", "An export does not listen to MIDI ports. Record the notes into a clip first, or drag them out of PNORDE." } };
    pnordeShowNotice(*this, themes[themeIndex], std::move(m));
}
// The big one: this song could not be read. It stays until you decide, or until your DAW loads another song.
// fileFailed = START NEW could not write its file.
void PolyrhythmMIDIEditor::showSongWarning(bool fileFailed)
{
    juce::MemoryBlock data;
    if (!processor.getUnreadSong(data)) return;
    const juce::Component::SafePointer<PolyrhythmMIDIEditor> safe(this);
    const auto startNew = [safe](bool evenWithoutFile)
    {
        if (safe == nullptr) return;
        juce::File file;
        const bool kept = safe->processor.saveUnreadSong(file);
        if (!kept && !evenWithoutFile) { safe->showSongWarning(true); return; }
        safe->processor.startNewSong();
        if (kept) safe->say("READY FOR SOMETHING NEW", "The pattern you see is yours to use now. What PNORDE could not read is saved in this file:\n" + pnordeWhere(file)
                            + "\nIf a later PNORDE can read it, LOAD PRESET will open it.", file, true);
        else { safe->notice->setVisible(false); safe->repaint(); }
    };
    PnordeMessage m;
    m.mustChoose = true;
    if (fileFailed)
    {
        m.title = "THE FILE COULD NOT BE WRITTEN";
        m.text = "Before you start again, PNORDE tries to save the unread data to a file. That did not work. The disk may be full, or this folder may be protected:\n" + pnordeWhere(PnordeSongRescue::folder());
        m.safeName = "NOTHING HAS CHANGED";
        m.safe = "What was saved is still in your song.";
        m.ways = { { "TRY AGAIN", "as soon as there is room on the disk." },
                   { "OR START NEW WITHOUT A FILE", "Then the unread data is gone for good when you save the song." } };
        m.choices = { { "NEW WITHOUT A FILE", [startNew] { startNew(true); } },
                      { "BACK", [safe] { if (safe != nullptr) safe->showSongWarning(); } },
                      { "TRY AGAIN", [startNew] { startNew(false); }, true } };
    }
    else
    {
        const auto tooNew = pnordeTooNew(data);
        m.title = "PNORDE CANNOT READ THIS SONG";
        m.text = (tooNew.isNotEmpty() ? "This song " + tooNew : juce::String("The part of this song that belongs to PNORDE is damaged."))
            + " So PNORDE is silent for now, and the pattern behind this message is a new one, not yours.";
        m.safeName = "NOTHING IS LOST";
        m.safe = "What was saved stays in your song exactly as it is, even when you save the song now. You can close this window and decide later.";
        if (tooNew.isNotEmpty()) m.ways.push_back({ "INSTALL THE NEWER PNORDE", "Then open this song again." });
        else m.ways.push_back({ "OPEN AN OLDER COPY OF THE SONG", "Many DAWs keep some by themselves, often in a folder called \"Backup\" beside the song." });
        m.ways.push_back({ "OR START NEW HERE", "PNORDE saves the unread data to a file first. A later PNORDE may be able to read it." });
        m.choices = { { "START NEW", [startNew] { startNew(false); }, true } };
    }
    pnordeShowNotice(*this, themes[themeIndex], std::move(m));
}
// Asked by the timer: is there something you should know? One message at a time.
void PolyrhythmMIDIEditor::tellNews()
{
    if (processor.songIsUnread()) { if (!noticeOpen()) showSongWarning(); return; }
    if (noticeOpen())
    {   // The big warning goes away by itself when your DAW has loaded a song that can be read.
        auto* card = dynamic_cast<PnordeNotice*>(notice.get());
        if (card == nullptr || !card->mustChoose()) return;
        card->finish();
    }
    using News = PolyrhythmMIDIProcessor::News;
    const auto news = processor.takeNews();
    if (news == News::none) return;
    const auto file = processor.getRescuedFile();
    const bool kept = file != juce::File();
    if (news == News::hostDataUnread)
        say("PNORDE CANNOT READ WHAT YOUR DAW SENT", "It may have been a preset, or another version of this song. Your patterns are still here, unchanged.\n"
            + (kept ? "What PNORDE could not read is in this file:\n" + pnordeWhere(file) : juce::String("PNORDE could not save it to a file, either. The disk may be full.")), file);
    else if (news == News::oldSongInFile && kept)
        say("THE UNREAD DATA IS IN A FILE", "Your DAW has loaded something else into PNORDE. What could not be read before is in this file now:\n" + pnordeWhere(file)
            + "\nIf a later PNORDE can read it, LOAD PRESET will open it.", file, true);
    else if (news == News::oldSongInFile)
        say("THE UNREAD DATA IS NOT IN PNORDE ANY MORE", "Your DAW has loaded something else, and PNORDE could not save what was there before to a file. The disk may be full. It is still in the song on your disk, until you save the song.");
    else
    {
        const auto program = juce::String(static_cast<int>(news) - static_cast<int>(News::programUnread) + 1);
        say("PROGRAM " + program + " CANNOT BE READ", "Its saved data is damaged, so PNORDE stays on program " + juce::String(processor.getSelectedProgram() + 1)
            + ". The damaged data stays in your song as it is.\nTo use program " + program + " again, right-click its button at the top and choose Reset.");
    }
}

// Settings of this instance.
void PolyrhythmMIDIEditor::showPerformanceSettingsPanel()
{
    juce::Component::SafePointer<PolyrhythmMIDIEditor> safe(this);
    auto panel = std::make_unique<PnordeSettingsPanel>(processor, presetPreferences.get(),
        [safe]
        {
            if (safe == nullptr) return;
            safe->darknessSlider.setValue(safe->processor.getDarknessPercent(),
                                          juce::dontSendNotification);
            safe->applyTooltips();
            safe->lastDisplayedProgram = -1;
            safe->refreshProgramButtons();
            safe->repaint();
        },
        [safe](bool on) { if (safe != nullptr) safe->switchHppdMode(on); });
    const auto anchor = settingsButton.getBounds();
    // 70px permits the CallOutBox's border and arrow as well as the host
    // container. A short window scrolls SETTINGS; the main grid stays put.
    auto contents = std::make_unique<PnordeSettingsViewport>(
        std::move(panel), getHeight() - 90);
    openContainedPanel(std::move(contents), anchor);
}

// v0.24.0 HPPD MODE, the hidden extra. Switching it on asks first, because the pictures move and flash.
void PolyrhythmMIDIEditor::switchHppdMode(bool on)
{
    if (!on)
    {
        saveUserPreference("hppdMode", false);
        PnordeSecrets::setHppd(false);
        processor.setPsychedelicEnabled(false);
        hppdSeen = false;
        dismissContainedPanel();
        placeHppdButton();
        return;
    }
    const auto& t = themes[themeIndex];
    askBox.ask(*this, { t.paper, t.ink, t.coral }, "SWITCH ON HPPD MODE?",
               "Pictures move and flash behind your lanes while music plays. If flashing light can make you ill, leave this off.\nThe HPPD button at the bottom of the main page stops it at any time.",
               { { "SWITCH IT ON", t.coral, [this]
                   {
                       saveUserPreference("hppdMode", true);
                       PnordeSecrets::setHppd(true);
                       processor.setPsychedelicEnabled(true);
                       if (processor.getPsychedelicIntensity() == 0) processor.setPsychedelicIntensity(20);
                       dismissContainedPanel();
                       placeHppdButton();
                       repaint();
                       // the button comes on like a neon sign
                       if (motion.on) motion.run(hppdButton, PnordeMotion::neon, [this](float t) { hppdButton.setNeon(t); });
                   } },
                 { "LEAVE IT OFF", t.paper.contrasting(0.12f), [] {} } });
}
// The footer has a place for HPPD only while it is shown; the theme makes room for it.
void PolyrhythmMIDIEditor::placeHppdButton()
{
    hppdPlaced = hppdShown();
    hppdButton.setVisible(hppdPlaced);
    if (getWidth() > 0) { resized(); repaint(); }
}

// The engine changed (undo, program, preset, automation): show the new values.
void PolyrhythmMIDIEditor::syncFromProcessor(bool preserveViewport)
{
    refreshBassStrip();                 // v0.17.0: a strip that comes or goes moves the lanes below it
    const int savedView = processor.getVisibleColumns();
    if (savedView >= 4 && savedView != visibleSteps)
        setVisibleSteps(savedView);
    // A full program/preset load intentionally starts on page 1. GUI Undo/Redo
    // is different: the user wants to keep looking at the same cells. Capture
    // the *view* before synchronising it with the restored *musical* state.
    std::array<int, lanes> previousPages {};
    if (preserveViewport)
        for (int row = 0; row < lanes; ++row)
            previousPages[static_cast<std::size_t>(row)] = lane[row].page;
    const int previousProgramPage = programLanePage;
    const float previousScroll = scrollY;
    const float previousTargetScroll = targetScrollY;
    themeIndex = juce::jlimit(0, themeCount - 1, processor.getThemeIndex());
    ccPopupRow = -1; ccPopupAlpha = 0.0f;
    dragFromRow = dragTargetRow = -1; laneDragActive = false;
    themeSelect.setSelectedId(themeIndex + 1, juce::dontSendNotification);
    keySelect.setSelectedId(processor.getKey() + 1, juce::dontSendNotification);
    scaleSelect.setSelectedId(processor.getScale() + 1, juce::dontSendNotification);
    bendRangeSelect.setSelectedId(processor.getEffectiveBendRangeIndex() + 1, juce::dontSendNotification);
    bendRangeSelect.setEnabled(!processor.isMicrotonalScaleSelected());
    globalClockSelect.setSelectedId(processor.getGlobalClockIndex() + 1, juce::dontSendNotification);
    darknessSlider.setValue(processor.getDarknessPercent(), juce::dontSendNotification);
    manualTempoToggle.setToggleState(processor.getManualTempoEnabled(), juce::dontSendNotification);
    manualTempoInput.setEnabled(processor.getManualTempoEnabled());
    if (!manualTempoInput.hasKeyboardFocus(true))
    {
        const auto bpmText = juce::String(processor.getManualTempoBpm(), 1);
        if (manualTempoInput.getText() != bpmText)
            manualTempoInput.setText(bpmText, false);
    }
    octaveDial.setIndex(processor.getGlobalOctave()+3);
    keyDial.setIndex(processor.getKey());
    scaleDial.setIndex(processor.getScale());
    globalClockDial.setIndex(processor.getGlobalClockIndex());
    for (int slot = 0; slot < optionalLanes; ++slot)
    {
        laneTypeSelect[slot].setSelectedId(processor.getOptionalLaneType(slot + 7) + 1,
                                          juce::dontSendNotification);
        ccSelect[slot].setSelectedId(processor.getCustomCCNumber(slot) + 1,
                                     juce::dontSendNotification);
        committedCCLabels[slot] = processor.getCustomCCLabel(slot);
        ccLabelEditors[slot].setText(committedCCLabels[slot], false);
    }
    for (int row = 0; row < lanes; ++row)
    {
        auto& l = lane[row];
        l.length = processor.getLaneLength(row);
        l.division = processor.getLaneDivision(row);
        // If Undo shortened this lane, clamp its old page to the last valid
        // page. Never keep a page index pointing beyond the lane's new end.
        l.page = preserveViewport
            ? PnordeUIViewport::clampedPage(
                previousPages[static_cast<std::size_t>(row)], l.length, visibleSteps)
            : 0;
        l.displayX = -1.0f;
        l.markerVelocity = 0.0f;
        l.valueDrag = false;
        divisions[row].setSelectedId(l.division + 1, juce::dontSendNotification);
        timings[row].setSelectedId(processor.getLaneTiming(row) + 1,
                                   juce::dontSendNotification);
        clockDials[row].setValue(l.division);
        timingDials[row].setValue(processor.getLaneTiming(row));
        for (int i = 0; i < 128; ++i)
        {
            const int v = processor.getLaneValue(row, i);
            l.values[i] = v;
            l.visualFill[i] = cellFill(row, v);
        }
    }
    programClockDial.setValue(processor.getProgramLaneDivision());
    programTimingDial.setValue(processor.getProgramLaneTiming());
    chordClockDial.setValue(processor.getChordLaneDivision());
    chordTimingDial.setValue(processor.getChordLaneTiming());
    strumClockDial.setValue(processor.getStrumDivision());
    strumTimingDial.setValue(processor.getStrumTiming());
    // Only Undo/Redo retains a viewport; normal program/preset loading keeps
    // the historical reset-to-top behaviour. Let the layout update first so
    // the new maximum scroll range is accurate after a lane was added/removed.
    if (!preserveViewport)
    {
        targetScrollY = scrollY = 0.0f;
        scrollContent.setTopLeftPosition(0, 0);
    }
    applyTheme();
    applyTooltips();
    syncCCVisibility();
    resized();
    if (preserveViewport)
    {
        programLanePage = PnordeUIViewport::clampedPage(
            previousProgramPage, processor.getProgramLaneLength(), visibleSteps);
        scrollY = PnordeUIViewport::clampedScroll(previousScroll, maxScroll());
        targetScrollY = PnordeUIViewport::clampedScroll(previousTargetScroll, maxScroll());
        scrollContent.setTopLeftPosition(0, -juce::roundToInt(scrollY));
    }
    updateButtons();
    repaint();
}

// ---- PRESETS AND PREFERENCES ------------------------------------------------
// Presets are .pnorde files (PnordePresetFormat.h). Preferences belong to the computer.
// Where presets go when the user has not chosen a folder.
juce::File PolyrhythmMIDIEditor::defaultPresetDirectory() const
{
    return juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
        .getChildFile("Altered Wave Studios")
        .getChildFile("PNORDE")
        .getChildFile("Presets");
}

// Store one preference.
void PolyrhythmMIDIEditor::saveUserPreference(const juce::String& name, const juce::var& value)
{
    if (!presetPreferences) return;
    presetPreferences->reload();               // v0.19.0: another PNORDE may have saved something meanwhile
    presetPreferences->setValue(name, value);
    presetPreferences->saveIfNeeded(); // Changes are computer-local, never MIDI-thread I/O.
}
// Does ALT + drag paint cells?
bool PolyrhythmMIDIEditor::altPaintingEnabled() const
{
    return !presetPreferences || presetPreferences->getBoolValue("altPainting", true);
}
// The keyboard shortcuts of the user.
void PolyrhythmMIDIEditor::loadShortcutPreferences()
{
    for (int i = 0; i < PnordeUserPreferences::shortcutCount; ++i)
        shortcuts[static_cast<size_t>(i)] = presetPreferences
            ? PnordeUserPreferences::readKey(*presetPreferences, i)
            : PnordeUserPreferences::defaultKey(i);
    refreshShortcutHints();
}
// Show them in the tooltips.
void PolyrhythmMIDIEditor::refreshShortcutHints()
{
    const auto left = shortcuts[0].getTextDescription();
    const auto right = shortcuts[1].getTextDescription();
    columnsDisplay.shortcutHint = left + " / " + right;
    columnsDisplay.repaint();
    for (int i = 0; i < 4; ++i)
        quickPrograms[static_cast<size_t>(i)].setTooltip(
            "Quick Program " + juce::String(i + 1) + ". Press " +
            shortcuts[static_cast<size_t>(i + 2)].getTextDescription() +
            " while PNORDE has keyboard focus to select it.");
}
// A brand new instance starts with the size, theme and picture the user likes. Songs keep their own.
void PolyrhythmMIDIEditor::applyUserPreferencesToNewInstance()
{
    if (!presetPreferences || !processor.opensForTheFirstTime()) return;
    const int columns = PnordeLimits::columns.keep(presetPreferences->getIntValue("defaultVisibleColumns", 16));
    processor.setVisibleColumns(PnordeUIViewport::clampedColumns(columns));
    const int size = PnordeLimits::preferredWindow.keep(presetPreferences->getIntValue("defaultWindowSize", 1));
    const int width = size == 2 ? 1920 : size == 3 ? 1560 : 1720;
    const int height = size == 2 ? 1200 : size == 3 ? 980 : 1080;
    processor.setEditorSize(width, height);
    const int selectedTheme = PnordeLimits::preferredTheme.keep(presetPreferences->getIntValue("defaultTheme", 1));
    if (selectedTheme >= 2 && selectedTheme <= themeCount + 1)
        processor.setThemeIndex(selectedTheme - 2);
    processor.setVibesMode(juce::jlimit(0, PnordeHppd::modeCount - 1,
        PnordeLimits::preferredVibes.keep(presetPreferences->getIntValue("defaultHppdMode", 5)) - 1));
    processor.setHppdFps(PnordeLimits::picturesPerSecond.keep(presetPreferences->getIntValue("defaultHppdFps", 12)));
    // HPPD remains disabled until explicitly enabled, even if a default
    // *mode* was chosen. Never unexpectedly start intensive animations.
    // Where it plays. The program without a DAW remembers its own port. A port that is not there today: the DAW.
    if (const int channel = PnordeLimits::preferredCableChannel.keep(presetPreferences->getIntValue("defaultCableChannel", 0)); channel > 0 && PnordeCable::isOn()) processor.setCableChannel(channel);
    if (const auto out = presetPreferences->getValue("defaultMidiOut"); out.isNotEmpty() && !processor.runsAlone() && (out != PnordeCable::portName() || PnordeCable::isOn()))
        (void) processor.setMidiOutputIdentifier(out);
}
// ---- INTERFACE SIZE (v0.19.0, PnordeInterfaceSize.h) ----------------------------
// A plug-in window is one component, and everything is inside it. So one transform makes all of it bigger
// or smaller, and JUCE tells the DAW how much room the window needs then.
void PolyrhythmMIDIEditor::setScaleFactor(float hostsOwn)
{
    hostScale = hostsOwn;
    juce::AudioProcessorEditor::setScaleFactor(hostScale * static_cast<float>(percentNow) / 100.0f);
}
// The screen the window will be on: where your mouse is when you open it. A test has no screen, unless it names one.
juce::Rectangle<int> PolyrhythmMIDIEditor::screenForWindow() const
{
    if (!screenForTests.isEmpty() || processor.wrapperType == juce::AudioProcessor::wrapperType_Undefined) return screenForTests;
    const auto& displays = juce::Desktop::getInstance().getDisplays();
    const auto* display = isShowing() ? displays.getDisplayForRect(getScreenBounds()) : displays.getDisplayForPoint(juce::Desktop::getInstance().getMainMouseSource().getScreenPosition());
    if (display == nullptr) display = displays.getPrimaryDisplay();
    return display == nullptr ? juce::Rectangle<int>() : display->userBounds.toNearestInt();
}
// INTERFACE SIZE: how big everything is, and a window that still fits on the screen.
void PolyrhythmMIDIEditor::applyInterfaceSize()
{
    const auto screen = screenForWindow();
    const auto room = PnordeInterfaceSize::room(screen.getWidth(), screen.getHeight());
    const int percent = PnordeInterfaceSize::percentFor(presetPreferences == nullptr ? 0 : presetPreferences->getIntValue("interfaceSize", 0), room);
    const juce::Point<int> now(getWidth(), getHeight());
    if (percent == percentNow && now == sizeGiven) return;
    // Was the window made smaller for a big interface? Then the size from before is the one to start from.
    const auto wanted = now == sizeGiven ? sizeWanted : now;
    const auto size = PnordeInterfaceSize::window({ wanted.x, wanted.y }, percent, room);
    if (percent != percentNow) { percentNow = percent; setScaleFactor(hostScale); }
    sizeWanted = wanted; sizeGiven = { size.w, size.h };
    if (sizeGiven != now) setSize(size.w, size.h);
}
// Mirrors every picture of a neck, here and in every other PNORDE of this program.
void PolyrhythmMIDIEditor::setLeftHanded(bool on)
{
    PnordeHandedness::left() = on;
    saveUserPreference("leftHanded", on);
    repaint();
}

// v0.20.0: notes on a staff or diagrams, in every picture of a chord.
void PolyrhythmMIDIEditor::setSheetMusic(bool shown)
{
    PnordeSheetMusic::on() = shown;
    saveUserPreference("sheetMusic", shown);
    repaint();
}

// v0.25.0: "ii7" or "Dm7", wherever a chord has a name.
void PolyrhythmMIDIEditor::setNumerals(bool shown)
{
    PnordeNumerals::on() = shown;
    saveUserPreference("romanNumerals", shown);
    if (chordStrip != nullptr) chordStrip->leave(true);
    repaint();
}

// The preferences window.
void PolyrhythmMIDIEditor::openPreferencesPanel()
{
    if (!presetPreferences) return;
    auto safe = juce::Component::SafePointer<PolyrhythmMIDIEditor>(this);
    auto panel = std::make_unique<PnordePreferencesPanel>(*presetPreferences, processor.getAvailableMidiOutputs(), processor.runsAlone(),
        [safe]
        {
            if (safe == nullptr) return;
            safe->loadShortcutPreferences();
            safe->applyInterfaceSize();        // v0.19.0, like the next line
            PnordeHandedness::left() = safe->presetPreferences->getBoolValue("leftHanded", false);
            PnordeSheetMusic::on() = safe->presetPreferences->getBoolValue("sheetMusic", false);
            PnordeChordColour::on() = safe->presetPreferences->getBoolValue("chordColours", true);
            PnordeNumerals::on() = safe->presetPreferences->getBoolValue("romanNumerals", false);
            if (const bool on = safe->presetPreferences->getBoolValue("cableOn", false); on != PnordeCable::isOn()) safe->setCableSwitch(on);
            safe->repaint();
        },
        [safe](int index, const juce::KeyPress& key)
        {
            if (safe == nullptr) return;
            safe->saveUserPreference(PnordeUserPreferences::keyProperty(index),
                                     key.getTextDescription());
            safe->loadShortcutPreferences();
        });
    const auto anchor = settingsButton.getBounds();
    auto contents = std::make_unique<PnordeSettingsViewport>(
        std::move(panel), getHeight() - 90);
    openContainedPanel(std::move(contents), anchor);
}

// PNORDE.settings of this computer. Nothing is written here.
std::unique_ptr<juce::PropertiesFile> PolyrhythmMIDIEditor::openSettings()
{
    juce::PropertiesFile::Options options;
    options.applicationName = "PNORDE";
    options.filenameSuffix = "settings";
   #if JUCE_LINUX
    options.folderName = ".config/Altered Wave Studios/PNORDE";      // JUCE begins in the home folder there
   #else
    options.folderName = "Altered Wave Studios/PNORDE";
   #endif
    options.osxLibrarySubFolder = "Application Support";
    options.storageFormat = juce::PropertiesFile::StorageFormat::storeAsXML;
    // Test programs set their own file, so they never touch the settings on this computer.
    return settingsFileForTests == juce::File() ? std::make_unique<juce::PropertiesFile>(options)
                                                : std::make_unique<juce::PropertiesFile>(settingsFileForTests, options);
}
// For a song that opens without a window: is PNORDE MIDI CABLE on? Later every window reads it again.
void PolyrhythmMIDIEditor::readCableSwitch()
{
    if (PnordeCable::switchState().load() >= 0) return;
    PnordeCable::switchState().store(openSettings()->getBoolValue("cableOn", false) ? 1 : 0);
}

// Find the preset folder, or make it.
void PolyrhythmMIDIEditor::initialisePresetDirectory()
{
    presetPreferences = openSettings();
    const auto saved = presetPreferences->getValue("presetDirectory");
    presetDirectory = defaultPresetDirectory();
    if (saved.isNotEmpty() && juce::File::isAbsolutePath(saved))
    {
        const juce::File previous(saved);
        if (previous.isDirectory()) presetDirectory = previous;
    }
    // Only create folders when the user invokes a file/folder action.
}

// DIR: choose or open the folder.
void PolyrhythmMIDIEditor::showPresetFolderMenu()
{
    juce::PopupMenu menu;
    menu.addItem(1, "Open presets folder");
    menu.addItem(2, "Choose presets folder...");
    menu.addItem(3, "Use default Documents/Altered Wave Studios/PNORDE/Presets");
    juce::Component::SafePointer<PolyrhythmMIDIEditor> safe(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(presetFolderButton.isVisible() ? &presetFolderButton : &settingsButton),
        [safe](int command)
        {
            if (safe == nullptr || command <= 0) return;
            if (command == 2) { safe->choosePresetDirectory(); return; }
            if (command == 3)
            {
                safe->presetDirectory = safe->defaultPresetDirectory();
                safe->presetPreferences->setValue("presetDirectory",
                    safe->presetDirectory.getFullPathName());
                safe->presetPreferences->saveIfNeeded();
            }
            if (!safe->presetDirectory.isDirectory())
                safe->presetDirectory.createDirectory();
            if (command == 1 && safe->presetDirectory.isDirectory())
                safe->presetDirectory.revealToUser();
        });
}

// Ask for a folder.
void PolyrhythmMIDIEditor::choosePresetDirectory()
{
    activeFileChooser = std::make_unique<juce::FileChooser>(
        "Choose where PNORDE presets are stored", presetDirectory, "*");
    juce::Component::SafePointer<PolyrhythmMIDIEditor> safe(this);
    activeFileChooser->launchAsync(juce::FileBrowserComponent::openMode |
        juce::FileBrowserComponent::canSelectDirectories,
        [safe](const juce::FileChooser& chooser)
        {
            if (safe == nullptr) return;
            const auto folder = chooser.getResult();
            if (!folder.isDirectory()) return;
            safe->presetDirectory = folder;
            safe->presetPreferences->setValue("presetDirectory", folder.getFullPathName());
            safe->presetPreferences->saveIfNeeded();
        });
}

// SAVE: ask for a name and write the file.
void PolyrhythmMIDIEditor::savePreset()
{
    if (!presetDirectory.isDirectory() && !presetDirectory.createDirectory().wasOk())
    {
        sayNoPresetFolder();
        return;
    }
    activeFileChooser = std::make_unique<juce::FileChooser>(
        "Save PNORDE preset", presetDirectory.getChildFile("New Preset.pnorde"),
        "*.pnorde");
    juce::Component::SafePointer<PolyrhythmMIDIEditor> safe(this);
    activeFileChooser->launchAsync(juce::FileBrowserComponent::saveMode |
        juce::FileBrowserComponent::canSelectFiles |
        juce::FileBrowserComponent::warnAboutOverwriting,
        [safe](const juce::FileChooser& chooser)
        {
            if (safe == nullptr) return;
            auto file = chooser.getResult();
            if (file == juce::File()) return;
            if (!file.hasFileExtension(".pnorde"))
                file = file.withFileExtension(".pnorde");
            safe->savePresetFile(file);
        });
}
// Everything PNORDE is now, into this file.
void PolyrhythmMIDIEditor::savePresetFile(const juce::File& file)
{
    juce::MemoryBlock state, encoded;
    processor.writeSong(state);
    if (!PnordePresetFormat::encode(state, encoded) || !PnordePresetFormat::writeAtomically(file, encoded))
        say("THE PRESET WAS NOT SAVED", "PNORDE could not write this file. The disk may be full, or the folder may be protected. Try another folder:\n" + pnordeWhere(file));
}
// SAVE and LOAD need the folder of the presets.
void PolyrhythmMIDIEditor::sayNoPresetFolder()
{
    say("THE PRESET FOLDER IS MISSING", "PNORDE could not create it:\n" + pnordeWhere(presetDirectory) + "\nChoose another one with the folder button beside LOAD.");
}

// Right-click on a program button: copy, reset.
void PolyrhythmMIDIEditor::showProgramMenu(int index)
{
    if (index < 0 || index >= 4) return;
    juce::PopupMenu menu;
    menu.addItem(1, "Reset Program " + juce::String(index + 1) + " to defaults...");
    menu.addSeparator();
    for (int i = 0; i < 4; ++i)
        if (i != index) menu.addItem(10 + i, "Copy all values to Program " + juce::String(i+1));
    juce::Component::SafePointer<PolyrhythmMIDIEditor> safe(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&quickPrograms[index]),
        [safe, index](int choice)
        {
            if (safe == nullptr) return;
            if (choice == 1)
            {
                juce::AlertWindow::showOkCancelBox(juce::MessageBoxIconType::WarningIcon,
                    "Reset PNORDE Program", "Restore Program " + juce::String(index + 1) +
                    " to factory defaults? This does not change the other slots.", "Reset", "Cancel", nullptr,
                    juce::ModalCallbackFunction::create([safe, index](int accepted)
                    {
                        if (safe == nullptr || accepted == 0) return;
                        if (safe->processor.resetProgram(index))
                        { safe->syncFromProcessor(true); safe->repaint(); }
                    }));
            }
            else if (choice >= 10 && choice < 14 && choice - 10 != index)
            {
                const int dest = choice - 10;
                juce::AlertWindow::showOkCancelBox(juce::MessageBoxIconType::QuestionIcon,
                    "Copy PNORDE Program", "Replace Program " + juce::String(dest+1) +
                    " with every musical value from Program " + juce::String(index+1) + "?",
                    "Copy", "Cancel", nullptr,
                    juce::ModalCallbackFunction::create([safe, index, dest](int accepted)
                    {
                        if (safe == nullptr || accepted == 0) return;
                        if (safe->processor.copyProgram(index, dest))
                        { safe->syncFromProcessor(true); safe->repaint(); }
                        else safe->say("PROGRAM " + juce::String(index + 1) + " CANNOT BE COPIED", "Its saved data is damaged. Nothing was changed.");
                    }));
            }
        });
}

// v0.11.0: every lane menu has the same parts in the same order, and each
// drop-down shows its current setting.  200+ speed, 300+ timing, 2000+ length,
// 20/21/22 rotate right / left / back, 1000+ exact rotation.
static juce::String pnordeSpeedName(int division)
{
    const int i = juce::jlimit(0, 10, division);
    return i < 5 ? juce::String(divisionsText[i]) : juce::String(divisionsText[i]) + (i == 5 ? " bar" : " bars");
}

// ---- LANE MENUS -------------------------------------------------------------
// Small pieces that several menus share, then one function per lane menu.
// Length and speed.
static void pnordeAddLengthAndSpeed(juce::PopupMenu& menu, int length, int division, int timing)
{
    juce::PopupMenu lengths, speed, feel;
    for (int n = 1; n <= 16; ++n) lengths.addItem(2000 + n, juce::String(n) + (n == 1 ? " step" : " steps"), true, length == n);
    lengths.addSeparator();
    for (int n : { 24, 32, 48, 64, 96, 128 }) lengths.addItem(2000 + n, juce::String(n) + " steps", true, length == n);
    for (int i = 0; i < 11; ++i) speed.addItem(200 + i, pnordeSpeedName(i), true, division == i);
    const char* feels[] { "Straight", "Triplet", "Dotted" };
    for (int i = 0; i < 3; ++i) feel.addItem(300 + i, feels[i], true, timing == i);
    menu.addSubMenu("Length:  " + juce::String(length) + (length == 1 ? " step" : " steps"), lengths);
    menu.addSubMenu("Speed:  " + pnordeSpeedName(division), speed);
    menu.addSubMenu("Timing:  " + juce::String(feels[juce::jlimit(0, 2, timing)]), feel);
}
// Shift left and right.
static void pnordeAddRotation(juce::PopupMenu& menu, int rotation, int length)
{
    // Rotation moves where each value is READ; nothing stored changes.
    const int now = length > 0 ? ((rotation % length) + length) % length : 0;
    juce::PopupMenu rotate;
    rotate.addItem(20, "1 step right");
    rotate.addItem(21, "1 step left");
    rotate.addItem(22, "Back to 0", rotation != 0);
    rotate.addSeparator();
    for (int first = 0; first < length; first += 16)
    {
        juce::PopupMenu page;
        const int last = juce::jmin(first + 16, length);
        auto& into = length <= 16 ? rotate : page;
        for (int v = first; v < last; ++v) into.addItem(1000 + v, juce::String(v) + (v == 1 ? " step right" : " steps right"), true, now == v);
        if (length > 16) rotate.addSubMenu(juce::String(first) + " to " + juce::String(last - 1) + " steps right", page);
    }
    menu.addSubMenu("Rotate:  " + juce::String(now) + (now == 1 ? " step" : " steps"), rotate);
}

// Copy, paste, clear, double.
static void pnordeAddClipItems(juce::PopupMenu& menu, const PolyrhythmMIDIProcessor::LaneClip& clip, int kind)
{
    menu.addItem(40, "Copy this lane");
    menu.addItem(41, clip.kind < 0 ? juce::String("Paste") : clip.kind == kind ? "Paste  " + clip.name : "Paste  (" + clip.name + " fits only its own kind)", clip.kind >= 0 && clip.kind == kind);
    menu.addItem(42, "Clear its steps");
}

// The four directions of a lane (PnordePlayback.h), for its menu.
static constexpr const char* pnordeDirectionNames[] { "Forwards", "Backwards", "Ping Pong", "Random" };
static void pnordeAddDirections(juce::PopupMenu& menu, int firstId, int now)
{ for (int i = 0; i < 4; ++i) menu.addItem(firstId + i, pnordeDirectionNames[i], true, now == i); }

// The menu of the CHORD lane.
void PolyrhythmMIDIEditor::showChordLaneMenu()
{
    juce::PopupMenu menu;
    menu.addSectionHeader("CHORD");
    const int length = processor.getChordLaneLength();
    menu.addItem(11, "Double it  (" + juce::String(length) + " to " + juce::String(length * 2 - processor.getLaneBegin(PolyrhythmMIDIProcessor::chordRow)) + " steps)", length * 2 - processor.getLaneBegin(PolyrhythmMIDIProcessor::chordRow) <= 128);
    menu.addSeparator();
    pnordeAddLengthAndSpeed(menu, length, processor.getChordLaneDivision(), processor.getChordLaneTiming());
    menu.addItem(10, "Start from step 1 again", processor.getChordLaneStart() != 0);
    menu.addItem(17, cropWords(lanes + 1));                                                      // v0.23.0
    menu.addItem(20, "All chords follow KEY and SCALE  (MATCH KEY)", true, processor.getChordMatch());      // v0.25.1
    menu.addItem(18, "Every chord in its own colour", true, PnordeChordColour::on());
    menu.addItem(19, "Chords as Roman numerals  (ii7 for Dm7)", true, PnordeNumerals::on());       // v0.25.0
    {   // v0.14.0
        juce::PopupMenu direction;
        pnordeAddDirections(direction, 700, processor.getChordDirection());
        direction.addSeparator();
        direction.addItem(705, "Go along with REVERSE", true, processor.getChordReverse() == PolyrhythmMIDIProcessor::withReverse);
        menu.addSubMenu("Direction:  " + juce::String(pnordeDirectionNames[juce::jlimit(0, 3, processor.getChordDirection())]), direction);
    }
    menu.addSeparator();
    {
        juce::PopupMenu both, channel, velocity;
        channel.addItem(400, "Same as PNORDE", true, processor.getChordChannel() == 0);
        for (int ch = 1; ch <= 16; ++ch)
            channel.addItem(400 + ch, "Channel " + juce::String(ch), true, processor.getChordChannel() == ch);
        for (int v : {48, 64, 80, 96, 110, 127})
            velocity.addItem(500 + v, juce::String(v), true, processor.getChordVelocity() == v);
        both.addSubMenu("MIDI channel for the chords", channel);
        both.addSubMenu("Strength of the strokes  (their volume: the slider below)", velocity);
        menu.addSubMenu(processor.getChordPlayMode() == 1 ? "Chord channel and strength" : "Chord channel and strength  (for BOTH)", both, processor.getChordPlayMode() == 1);
    }
    addMuteItems(menu, lanes + 1);
    addNormalItem(menu, lanes + 1);                                                              // v0.25.2
    menu.addItem(12, "Hear the keys while recording a chord", true, processor.getChordInputMonitor());
    menu.addItem(16, bassStripVisible() ? "Change the bass line..." : "Add a bass line...");      // v0.17.0
    menu.addSeparator();
    pnordeAddClipItems(menu, copiedLane, PolyrhythmMIDIProcessor::chordClip);
    menu.addSeparator();
    menu.addItem(15, "Remove this lane  (its chords are kept)");
    juce::Component::SafePointer<PolyrhythmMIDIEditor> safe(this);
    openMenu(menu, juce::PopupMenu::Options().withTargetComponent(this).withTargetScreenArea(
        localAreaToGlobal(chordLengthBox().toNearestInt())), [safe](int selected)
    {
        if (safe == nullptr || selected == 0 || safe->muteItemChosen(selected, lanes + 1) || safe->normalItemChosen(selected, lanes + 1)) return;
        if (selected >= 40 && selected <= 42) { safe->laneClipAction(lanes + 1, selected); return; }
        if (selected == 16) { safe->showRhythmPanel(2); return; }
        if (selected == 17) { safe->askToCrop(lanes + 1); return; }
        if (selected == 20) { safe->switchChordMatch(); return; }
        if (selected == 18) { safe->setChordColours(!PnordeChordColour::on()); return; }
        if (selected == 19) { safe->setNumerals(!PnordeNumerals::on()); return; }
        if (selected == 15) { safe->hideChordLane(); return; }
        safe->beginEdit();
        if (selected > 2000 && selected <= 2128)
            safe->processor.setChordLaneLength(selected - 2000);
        else if (selected >= 200 && selected < 211)
            safe->processor.setChordLaneDivision(selected - 200);
        else if (selected >= 300 && selected < 303)
            safe->processor.setChordLaneTiming(selected - 300);
        else if (selected == 10)
        { safe->processor.setLaneBegin(lanes + 1, 0); safe->processor.setChordLaneStart(0); }
        else if (selected == 11)
            safe->processor.duplicateChordLanePattern();
        else if (selected >= 700 && selected < 704)
            safe->processor.setChordDirection(selected - 700);
        else if (selected == 705)
            safe->processor.setChordReverse(safe->processor.getChordReverse() == PolyrhythmMIDIProcessor::withReverse
                                            ? PolyrhythmMIDIProcessor::neverReverse : PolyrhythmMIDIProcessor::withReverse);
        else if (selected == 12)
            safe->processor.setChordInputMonitor(!safe->processor.getChordInputMonitor());
        else if (selected >= 400 && selected <= 416)
            safe->processor.setChordChannel(selected - 400);
        else if (selected >= 501 && selected <= 627)
            safe->processor.setChordVelocity(selected - 500);
        safe->finishEdit();
        safe->chordClockDial.setValue(safe->processor.getChordLaneDivision());
        safe->chordTimingDial.setValue(safe->processor.getChordLaneTiming());
        safe->chordPage = juce::jmin(safe->chordPage,
            (safe->processor.getChordLaneLength() - 1) / safe->visibleSteps);
        safe->repaint();
    });
}
// v0.23.0: the X in front of the lane, and "Remove this lane" in its menu.
void PolyrhythmMIDIEditor::hideChordLane()
{
    beginEdit();
    processor.setChordLaneShown(false);
    processor.setLaneMuted(lanes + 1, false);                // v0.25.0: it does not come back silent
    processor.requestMidiPanic();
    finishEdit();
    targetScrollY = juce::jmin(targetScrollY, maxScroll());
    syncCCVisibility();
    resized();
    repaint();
}
// ---- v0.23.1 ACCESSIBILITY (PnordeAccess.h, PnordeAccessPanel.inl) ----------------------------------------
// The switches of this computer. A PNORDE without preferences keeps what the others use.
void PolyrhythmMIDIEditor::readAccess()
{
    if (presetPreferences == nullptr) return;
    PnordeAccess::Wishes w;
    for (const auto& k : PnordeAccess::keys) w.*k.wish = presetPreferences->getBoolValue(k.name, false);
    PnordeAccess::set(w);
}
void PolyrhythmMIDIEditor::setAccess(const PnordeAccess::Wishes& w)
{
    for (const auto& k : PnordeAccess::keys)
        if (w.*k.wish != PnordeAccess::now().*k.wish) saveUserPreference(k.name, w.*k.wish);
    PnordeAccess::set(w);
    applyAccess();
}
// Everything gets its colours again. Every open window does this when it sees a new revision().
void PolyrhythmMIDIEditor::applyAccess()
{
    accessSeen = PnordeAccess::revision();
    applyTheme();
    lastDisplayedProgram = -1; refreshProgramButtons();
    resized();
    repaint();
}
bool PolyrhythmMIDIEditor::animationsOn() const { return processor.getAnimationsEnabled() && !PnordeAccess::now().calm && !PnordeGraphics::retro(); }
bool PolyrhythmMIDIEditor::glowOn() const { return processor.getVisualGlowEnabled() && !PnordeAccess::now().calm && PnordeGraphics::level() != PnordeGraphics::low; }      // TOASTER stamps it, that is cheap

// ---- v1.0.0 GRAPHICS QUALITY (PnordeGraphics.h) -------------------------------------------------------------
// The choice of this computer. AUTO looks at the computer once, when the first window opens. A test always gets HIGH.
void PolyrhythmMIDIEditor::readGraphics()
{
    if (presetPreferences == nullptr) return;
    const bool test = settingsFileForTests != juce::File();
    const int memory = test ? 0 : juce::SystemStats::getMemorySizeInMegabytes(), processors = test ? 0 : juce::SystemStats::getNumPhysicalCpus();
    static bool first = true;
    graphicsJudge.floor = PnordeGraphics::beginOn(0, memory);      // few but fast processor cores may rise to HIGH. With little memory it stays careful
    const int known = test ? 0 : presetPreferences->getIntValue("graphicsFound", 0);                        // what AUTO found the last time
    const int begin = known > 0 ? juce::jlimit(graphicsJudge.floor, static_cast<int>(PnordeGraphics::low), known) : PnordeGraphics::beginOn(processors, memory);
    if (const bool crt = presetPreferences->getBoolValue("crtScreen", false); crt != PnordeGraphics::crt()) { PnordeGraphics::state().crt = crt; ++PnordeAccess::revision(); }
    useGraphics(juce::jlimit(0, PnordeGraphics::modeCount - 1, presetPreferences->getIntValue("graphicsQuality", 0)), first ? begin : PnordeGraphics::state().found);
    first = false;
}
void PolyrhythmMIDIEditor::setGraphics(int mode)
{
    saveUserPreference("graphicsQuality", mode);
    useGraphics(mode, PnordeGraphics::state().found);
}
// Every open window sees the new level: a new look goes the same way as a wish of ACCESSIBILITY (applyAccess()).
void PolyrhythmMIDIEditor::useGraphics(int wish, int found)
{
    const int before = PnordeGraphics::level();
    PnordeGraphics::state().wish = wish; PnordeGraphics::state().found = found;
    if (before != PnordeGraphics::level()) ++PnordeAccess::revision();
}
// The screen of an old television over everything (PnordeCrt.h). Every open window sees it with its next picture.
void PolyrhythmMIDIEditor::setCrt(bool on)
{
    saveUserPreference("crtScreen", on);
    PnordeGraphics::state().crt = on;
    ++PnordeAccess::revision();
}
void PolyrhythmMIDIEditor::showAccessPanel()
{
    auto content = std::make_unique<PnordeAccessPanel>(themes[themeIndex]);
    auto* raw = content.get();
    juce::Component::SafePointer<PolyrhythmMIDIEditor> safe(this);
    raw->onWish = [safe](const PnordeAccess::Wishes& w) { if (safe != nullptr) safe->setAccess(w); };
    raw->onClose = [safe] { juce::MessageManager::callAsync([safe] { if (safe != nullptr) safe->dismissContainedPanel(); }); };
    const int w = raw->getWidth(), h = raw->getHeight();
    openContainedPanel(std::move(content), { (getWidth() - w) / 2, juce::jmax(12, (getHeight() - h) / 2) - 8, w, 1 });
    if (popupOverlay != nullptr) popupOverlay->setBackdropOpacity(0.075f);
}

void PolyrhythmMIDIEditor::setChordColours(bool shown)
{
    PnordeChordColour::on() = shown;
    saveUserPreference("chordColours", shown);
    repaint();
}
// What the colour of a chord tells: where its root is in the key, and which kind of chord it is.
PnordeChordColour::Look PolyrhythmMIDIEditor::chordLookOf(int step) const
{ return PnordeChordColour::lookOf(processor.getKey(), processor.getChordHarmony(step).root, processor.getChordPlayed(step)); }
juce::Colour PolyrhythmMIDIEditor::chordHue(int step)
{
    const auto plain = PnordeLaneVisual::accent(themes[themeIndex], true);
    if (!PnordeChordColour::on() || step < 0 || step >= processor.getChordLaneLength()) return plain;
    const auto look = chordLookOf(step);
    if (!look.valid) return plain;
    chordPalette.use(plain);
    return chordPalette.of(look);
}
// The whole wheel over the header of the lane. asText: changed like every lane title, so it can be read on this theme.
juce::ColourGradient PolyrhythmMIDIEditor::chordWheel(float strength, bool asText)
{
    const auto& theme = themes[themeIndex];
    chordPalette.use(PnordeLaneVisual::accent(theme, true));
    const float darkness = PnordeLaneVisual::darkness(processor);
    return chordPalette.rainbow(workLeft() + 40.0f, workLeft() + 206.0f, [&](juce::Colour c)
    { return (asText ? PnordeLaneVisual::title(c, theme.paper, darkness) : c).withAlpha(strength); });
}

// The menu of the PROGRAM lane.
void PolyrhythmMIDIEditor::showProgramLaneMenu()
{
    juce::PopupMenu menu;
    menu.addSectionHeader("PROGRAM  -  switches Quick Programs");
    pnordeAddLengthAndSpeed(menu, processor.getProgramLaneLength(), processor.getProgramLaneDivision(), processor.getProgramLaneTiming());
    pnordeAddRotation(menu, processor.getProgramLaneRotation(), processor.getProgramLaneLength());
    menu.addSeparator();
    menu.addItem(12, cropWords(lanes));                  // v0.23.0
    addMuteItems(menu, lanes);
    addNormalItem(menu, lanes);
    menu.addItem(10, "Clear every step...");
    menu.addItem(11, "Remove this lane  (its steps are kept)");
    juce::Component::SafePointer<PolyrhythmMIDIEditor> safe(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this).withTargetScreenArea(
        localAreaToGlobal(juce::Rectangle<int>(juce::roundToInt(workLeft()+45),
            juce::roundToInt(programLaneTop()), 155, 30))),
        [safe](int id)
        {
            if (safe == nullptr || safe->muteItemChosen(id, lanes) || safe->normalItemChosen(id, lanes)) return;
            if (id == 12) { safe->askToCrop(lanes); return; }
            if (id == 20 || id == 21 || id == 22)
            { safe->changeProgramRotation(id == 20 ? 1 : -1, id == 22); return; }
            if (id >= 1000 && id < 1128)
            {
                safe->changeProgramRotation(id - 1000 -
                    safe->processor.getProgramLaneRotation(), false);
                return;
            }
            // Existing PROGRAM menu operations now join PNORDE Undo history.
            // Clear has a separate confirmation dialog below.
            if (id == 0) return;
            if (id != 10) safe->beginEdit();
            if (id > 2000 && id <= 2128)
                safe->processor.setProgramLaneLength(id - 2000);
            else if (id >= 200 && id < 211)
            {
                safe->processor.setProgramLaneDivision(id - 200);
                safe->programClockDial.setValue(id - 200);
            }
            else if (id >= 300 && id < 303)
            {
                safe->processor.setProgramLaneTiming(id - 300);
                safe->programTimingDial.setValue(id - 300);
            }
            else if (id == 11)
            {
                safe->processor.setProgramLaneEnabled(false);
                safe->processor.setLaneMuted(lanes, false);
                safe->targetScrollY = juce::jmin(safe->targetScrollY, safe->maxScroll());
                safe->syncCCVisibility();
                safe->resized();
            }
            else if (id == 10)
            {
                juce::AlertWindow::showOkCancelBox(juce::MessageBoxIconType::WarningIcon,
                    "Clear PROGRAM Lane", "Remove every automatic program-change trigger?",
                    "Clear", "Cancel", nullptr,
                    juce::ModalCallbackFunction::create([safe](int accepted)
                    {
                        if (safe == nullptr || accepted == 0) return;
                        safe->beginEdit();
                        for (int i = 0; i < 128; ++i)
                            safe->processor.setProgramLaneValue(i, 0);
                        safe->finishEdit();
                        safe->repaint();
                    }));
            }
            if (id != 10) safe->finishEdit();
            safe->programLanePage = juce::jlimit(0,
                (safe->processor.getProgramLaneLength()-1)/safe->visibleSteps,
                safe->programLanePage);
            safe->repaint();
        });
}

// The direction window of one lane.
void PolyrhythmMIDIEditor::showLaneDirectionPanel(int row)
{
    if (!rowVisible(row)) return;
    const auto& theme = themes[themeIndex];
    const auto bounds = juce::Rectangle<int>(juce::roundToInt(workLeft() + 42.0f),
        juce::roundToInt(rowTop(row)), 160, juce::roundToInt(getHeight() * 0.034f));
    auto content = std::make_unique<PnordeDirectionPanel>(processor, row,
        theme.paper, theme.ink, theme.teal);
    openContainedPanel(std::move(content), bounds);
}

// A swing amount with a name.
struct PnordeSwingName { int percent; const char* name; };
static constexpr PnordeSwingName pnordeSwings[] {
    { 50, "Straight" }, { 54, "Tight disco bass" }, { 57, "Loose funk guitar" }, { 59, "Boom bap" }, { 62, "New jack swing" },
    { 64, "Walking jazz bass" }, { 67, "Jazz triplets" }, { 69, "Shuffle guitar" }, { 72, "Lazy hip hop" }, { 75, "Heavy lurch" } };
// Speed, timing and swing of one lane.
void PolyrhythmMIDIEditor::showClocksMenu(int row)
{
    if (!rowVisible(row)) return;
    juce::PopupMenu menu;
    menu.addItem(1, "Random speed");
    menu.addItem(2, "Random timing  (straight / triplet / dotted)");
    menu.addItem(3, "Both");
    menu.addSeparator();
    juce::PopupMenu groove;
    const int currentSwing = processor.getLaneSwing(row);
    for (int i = 0; i < static_cast<int>(std::size(pnordeSwings)); ++i)
        groove.addItem(100 + i, juce::String(pnordeSwings[i].percent) + "%   " + pnordeSwings[i].name, true, currentSwing == pnordeSwings[i].percent);
    groove.addSeparator();
    juce::PopupMenu exact;
    for (int percent = PnordeSwing::straight; percent <= PnordeSwing::maximum; ++percent)
        exact.addItem(200 + percent, juce::String(percent) + "%",
            true, percent == currentSwing);
    groove.addSubMenu("Exact amount", exact);
    groove.addSeparator();
    groove.addItem(350, "Random swing");
    groove.addItem(351, "Use this swing on every lane");
    menu.addSubMenu("Swing:  " + (currentSwing == PnordeSwing::straight ? juce::String("straight") : juce::String(currentSwing) + "%"), groove);
    juce::Component::SafePointer<PolyrhythmMIDIEditor> safe(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&clockDials[row]),
        [safe, row](int choice)
        {
            if (safe == nullptr || !safe->rowVisible(row) || choice == 0) return;
            safe->beginEdit();
            auto& rng = juce::Random::getSystemRandom();
            if (choice >= 1 && choice <= 3)
            {
                if (choice != 2) safe->processor.setLaneDivision(row, rng.nextInt(11));
                if (choice != 1) safe->processor.setLaneTiming(row, rng.nextInt(3));
            }
            else if (choice >= 100 && choice < 110)
            {
                constexpr int amounts[] { 50, 54, 57, 59, 62, 64, 67, 69, 72, 75 };
                safe->processor.setLaneSwing(row, amounts[choice - 100]);
            }
            else if (choice >= 250 && choice <= 275)
                safe->processor.setLaneSwing(row, choice - 200);
            else if (choice == 350)
            {
                constexpr int amounts[] { 50, 54, 57, 59, 62, 64, 67, 69, 72, 75 };
                safe->processor.setLaneSwing(row, amounts[rng.nextInt(10)]);
            }
            else if (choice == 351)
            {
                const int amount = safe->processor.getLaneSwing(row);
                for (int lane = 0; lane < PolyrhythmMIDIProcessor::laneCount; ++lane)
                    if (!safe->isMutate(lane)) safe->processor.setLaneSwing(lane, amount);
            }
            safe->finishEdit();
            safe->syncFromProcessor(true);
        });
}

// What the copy, paste and clear entries do.
void PolyrhythmMIDIEditor::laneClipAction(int row, int action)
{
    const bool chord = row == lanes + 1;
    if (action == 40)
    {
        copiedLane = chord ? processor.copyChordLane() : processor.copyLane(row);
        copiedLane.name = chord ? juce::String("CHORD") : laneDisplayName(row).toUpperCase();
        return;
    }
    beginEdit();
    if (action == 41) { if (chord) processor.pasteChordLane(copiedLane); else processor.pasteLane(row, copiedLane); }
    else if (chord)
    {
        for (int i = 0; i < PolyrhythmMIDIProcessor::maxSteps; ++i) processor.emptyChordCell(i);
    }
    else processor.clearLane(row);
    finishEdit();
    syncFromProcessor(true);
    chordClockDial.setValue(processor.getChordLaneDivision());
    chordTimingDial.setValue(processor.getChordLaneTiming());
    repaint();
}

// The menu of a normal lane.
void PolyrhythmMIDIEditor::showLaneDirectionMenu(int row)
{
    if (!rowVisible(row)) return;
    juce::PopupMenu menu, direction;
    const auto& directions = pnordeDirectionNames;
    const int length = processor.getLaneLength(row);
    menu.addSectionHeader(laneDisplayName(row).toUpperCase());
    if (isMutate(row)) addMutateItems(menu);                                          // v0.25.0
    else if (!isLaneType(row, PnordeLane::Type::midiChannel))
    {
        menu.addItem(30, "New pattern");
        menu.addItem(31, "Vary this pattern");
    }
    if (isRatchet(row))
    {
        // v0.22.0: how every roll of this lane sounds
        namespace Q = PnordeRatchet;
        const auto now = processor.getRatchet();
        menu.addSeparator();
        const auto choice = [&menu](const char* title, int first, int count, int chosen, const char* (*name)(int) noexcept)
        {
            juce::PopupMenu list;
            for (int i = 0; i < count; ++i) list.addItem(first + i, name(i), true, i == chosen);
            menu.addSubMenu(juce::String(title) + "  " + juce::String(name(chosen)).upToFirstOccurrenceOf("  (", false, false), list);
        };
        choice("Hits:", 710, Q::hitsCount, now.hits, Q::hitsName);
        choice("Loudness:", 720, Q::loudCount, now.loud, Q::loudName);
        choice("Speed of the hits:", 730, Q::speedCount, now.speed, Q::speedName);
        menu.addItem(742, "UNLOCK every cell  (up to 128 hits)", true, now.open);                // v0.23.0
        bool wishes = false; for (int i = 0; i < PolyrhythmMIDIProcessor::maxSteps; ++i) wishes = wishes || !processor.getRatchetCell(i).plain();
        menu.addItem(743, "All cells like the lane again", wishes);
        if (processor.getChordLaneShown() && processor.getChordPlayMode() == 1) menu.addItem(740, "Roll the chords, too", true, now.chords);
        menu.addSeparator();
    }
    else if (isLaneType(row, PnordeLane::Type::noteRepeat))
        menu.addItem(741, "Turn into a RATCHET  (follows its own speed and swing)");
    menu.addItem(8, cropWords(row));                      // v0.23.0
    menu.addItem(6, "Double it  (" + juce::String(length) + " to " + juce::String(length * 2 - processor.getLaneBegin(row)) + " steps)", length * 2 - processor.getLaneBegin(row) <= 128);
    menu.addSeparator();
    pnordeAddLengthAndSpeed(menu, length, processor.getLaneDivision(row), processor.getLaneTiming(row));
    for (int i = 0; i < 4; ++i)
        direction.addItem(i + 1, directions[i], true, processor.getLaneDirection(row) == i);
    menu.addSubMenu("Direction:  " + juce::String(directions[juce::jlimit(0, 3, processor.getLaneDirection(row))]), direction);
    pnordeAddRotation(menu, processor.getLaneRotation(row), length);
    if (!isMutate(row))
    {
        juce::PopupMenu swing, fine;
        const int now = processor.getLaneSwing(row);
        const bool likeSeq = isRatchet(row) && processor.ratchetClock(row).follows();      // v0.22.0: no swing of its own
        for (const auto& s : pnordeSwings) swing.addItem(600 + s.percent, juce::String(s.percent) + "%   " + s.name, true, now == s.percent);
        for (int p = PnordeSwing::straight; p <= PnordeSwing::maximum; ++p) fine.addItem(600 + p, juce::String(p) + "%", true, now == p);
        swing.addSubMenu("Exact amount", fine);
        swing.addSeparator();
        swing.addItem(690, "Use this swing on every lane");
        menu.addSubMenu("Swing:  " + (likeSeq ? "like SEQ (" + juce::String(processor.getLaneSwing(0)) + "%)" : now == PnordeSwing::straight ? juce::String("straight") : juce::String(now) + "%"), swing);
    }
    menu.addSeparator();
    pnordeAddClipItems(menu, copiedLane, processor.laneClipKind(row));
    menu.addSeparator();
    addMuteItems(menu, row);                                                          // v0.25.0
    addNormalItem(menu, row);
    menu.addItem(5, "Restart this lane now");
    if (isLaneType(row, PnordeLane::Type::ccMacro)) menu.addItem(9, "Rename...");      // v0.23.0
    else if (processor.getLaneName(row).isNotEmpty()) menu.addItem(10, "Use its usual name again");
    if (row >= 7) menu.addItem(7, "Remove this lane");
    juce::Component::SafePointer<PolyrhythmMIDIEditor> safe(this);
    const auto bounds=juce::Rectangle<int>(juce::roundToInt(workLeft()+42.0f),
         juce::roundToInt(rowTop(row)),160,
         juce::roundToInt(getHeight()*0.034f));
    openMenu(menu, juce::PopupMenu::Options().withTargetComponent(this).withTargetScreenArea(localAreaToGlobal(bounds)),
        [safe,row](int result)
        {
            if (safe == nullptr || !safe->rowVisible(row) || result == 0 || safe->muteItemChosen(result, row) || safe->normalItemChosen(result, row) || safe->mutateItemChosen(result)) return;
            if (result >= 40 && result <= 42) { safe->laneClipAction(row, result); return; }
            if (result == 743) { safe->beginEdit(); safe->processor.clearRatchetCells(); safe->finishEdit(); safe->repaint(); return; }
            if (result >= 710 && result <= 742)
            {
                auto s = safe->processor.getRatchet();
                if (result == 742) { s.open = !s.open; safe->setRatchet(s); return; }
                if (result >= 740) { if (result == 740) s.chords = !s.chords; s.on = true; }
                else (result < 720 ? s.hits : result < 730 ? s.loud : s.speed) = result % 10;
                safe->setRatchet(s); return;
            }
            if (result == 7) { if (row >= 7 && safe->deleteCC[row - 7].onClick) safe->deleteCC[row - 7].onClick(); return; }
            if (result >= 200 && result < 211) { safe->clockDials[static_cast<size_t>(row)].setValue(result - 200); safe->clockDials[static_cast<size_t>(row)].onChange(result - 200); return; }
            if (result >= 300 && result < 303) { safe->timingDials[static_cast<size_t>(row)].setValue(result - 300); safe->timingDials[static_cast<size_t>(row)].onChange(result - 300); return; }
            if (result >= 650 && result <= 690)
            {
                safe->beginEdit();
                if (result < 690) safe->processor.setLaneSwing(row, result - 600);
                else for (int other = 0; other < PolyrhythmMIDIProcessor::laneCount; ++other) if (!safe->isMutate(other)) safe->processor.setLaneSwing(other, safe->processor.getLaneSwing(row));
                safe->finishEdit(); safe->syncFromProcessor(true); return;
            }
            if (result > 2000 && result <= 2128) { safe->beginEdit(); safe->setLength(row, result - 2000, false); safe->finishEdit(); return; }
            if (result == 30 || result == 31) { safe->quickRhythm(result == 30 ? QuickRhythm::newLane : QuickRhythm::varyLane, row); return; }
            if (result == 20 || result == 21 || result == 22)
            {
                safe->changeLaneRotation(row, result == 20 ? 1 : -1, result == 22);
                return;
            }
            if (result >= 1000 && result < 1128)
            {
                const int desired = result - 1000;
                safe->changeLaneRotation(row, desired -
                    safe->processor.getLaneRotation(row), false);
                return;
            }
            if (result == 8) { safe->askToCrop(row); return; }
            if (result == 9) { safe->startRename(row); return; }
            if (result == 10) { safe->beginEdit(); safe->processor.setLaneName(row, {}); safe->finishEdit(); safe->syncLaneNames(); safe->repaint(); return; }
            if (result == 5) { safe->processor.requestLaneReset(row); return; }
            if (result == 6)
            { safe->beginEdit();
              if (safe->processor.duplicateLanePattern(row)) safe->syncFromProcessor(true);
              safe->finishEdit(); return; }
            if (result < 1 || result > 4) return;
            safe->beginEdit();
            safe->processor.setLaneDirection(row,result-1);
            safe->finishEdit();
            safe->repaint();
        });
}

// LOAD: a .pnorde file, or one of the built-in patterns.
static constexpr int firstStarterId = 5000;                  // v0.19.0: PnordeStarterSongs.inl
static void addStarterSongs(juce::PopupMenu& menu);
void PolyrhythmMIDIEditor::showLoadPresetMenu()
{
    juce::PopupMenu menu;
    menu.addItem(1,"Load user .pnorde file...");
    if (PnordeSongRescue::folder().getNumberOfChildFiles(juce::File::findFiles, "*.pnorde") > 0)
        menu.addItem(2,"Retry a song that could not be read...");      // v0.13.1
    menu.addSeparator();
    juce::PopupMenu factory;
    const char* categories[]={"Ambient","Dance","Experimental","Generative"};
    for (const auto* category:categories)
    {
        juce::PopupMenu choices;
        for (int i=0;i<static_cast<int>(PnordeFactoryPresets::presets.size());++i)
            if (juce::String(PnordeFactoryPresets::presets[static_cast<size_t>(i)].category)==category)
                choices.addItem(100+i,PnordeFactoryPresets::presets[static_cast<size_t>(i)].name);
        factory.addSubMenu(category,choices);
    }
    addStarterSongs(menu);      // v0.19.0
    menu.addSeparator();
    menu.addSubMenu("FACTORY PRESETS (always available)",factory);
    juce::Component::SafePointer<PolyrhythmMIDIEditor> safe(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&loadPresetButton),
        [safe](int id)
        { if (safe==nullptr) return;
          if (id==1) safe->loadPreset();
          else if (id==2) safe->loadPreset(PnordeSongRescue::folder());
          else if (id>=100 && id<100+static_cast<int>(PnordeFactoryPresets::presets.size()))
              { safe->beginEdit(); safe->applyFactoryPreset(id-100); safe->finishEdit(); }      // v0.19.0: UNDO brings your pattern back
          else if (id>=firstStarterId) safe->openStarterSong(id-firstStarterId);
        });
}

// v0.25.0: a cell that gets a new note always plays it, every time and on the beat. Until v0.24.1 an old chance stayed there, and
// notes of a new melody or bass line went missing now and then.
void PolyrhythmMIDIEditor::freshCell(int row, int step)
{
    processor.setCellProbability(row, step, 100); processor.setCellRounds(row, step, PnordeRounds::everyTime);
    if (row == 0) processor.setStepNudge(step, 0);
}
// Write a built-in pattern into the lanes.
void PolyrhythmMIDIEditor::applyFactoryPreset(int index)
{
    if (index<0 || index>=static_cast<int>(PnordeFactoryPresets::presets.size())) return;
    const auto& f=PnordeFactoryPresets::presets[static_cast<size_t>(index)];
    auto& rng=juce::Random::getSystemRandom();
    const auto seed=static_cast<std::uint32_t>(rng.nextInt());
    std::array<bool,128> gates{};
    std::array<int,128> velocity{},pitch{},slide{},pan{},panGlide{};
    PnordePatternLibrary::gates(gates,16,f.gateRecipe,seed);
    PnordePatternLibrary::velocities(velocity,16,f.velocityRecipe,seed+1);
    PnordeFactoryPresets::pitch(pitch,16,f.pitchSpan,seed+2);
    PnordePatternLibrary::slides(slide,16,f.slideRecipe,seed+3);
    PnordePatternLibrary::pans(pan,panGlide,16,f.panRecipe,seed+4);
    for (int row=0;row<6;++row)
        processor.setLaneLength(row,16);
    for (int row=0;row<7;++row) processor.setLaneBegin(row,0);
    for (int row : {0,1,2,5}) processor.setLaneMuted(row,false);                     // v0.25.0: what is written is heard
    processor.setLaneLength(6,16);
    processor.setLaneDivision(0,f.clockDivision);
    for (int i=0;i<16;++i)
    {
        processor.setStepEnabled(i,gates[static_cast<size_t>(i)]);
        // Save the generated RAW pitch. Playback alone applies key/scale.
        processor.setLaneValue(1,i,pitch[static_cast<size_t>(i)]);
        processor.setLaneValue(2,i,velocity[static_cast<size_t>(i)]);
        processor.setLaneValue(5,i,slide[static_cast<size_t>(i)]);
        for (int row : {0,1,2,5}) freshCell(row,i);
    }
    // A factory preset may add Pan if there is capacity; never rename/delete
    // an existing user lane and never create duplicate fixed CC10 instances.
    // This is the PAN row found/created by this factory preset. Use a
    // distinct name so it does not hide the editor's panRow UI member.
    int presetPanRow=-1;
    for (int row=7;row<lanes;++row)
        if (processor.isOptionalLaneEnabled(row) &&
            processor.getOptionalLaneType(row)==static_cast<int>(PnordeLane::Type::pan))
            presetPanRow=row;
    if (presetPanRow<0) presetPanRow=processor.addOptionalLane(static_cast<int>(PnordeLane::Type::pan));
    if (presetPanRow>=7)
    {
        processor.setLaneMuted(presetPanRow,false);
        processor.setLaneBegin(presetPanRow,0);
        processor.setLaneLength(presetPanRow,16);
        processor.setLaneDivision(presetPanRow,f.panDivision);
        for (int i=0;i<16;++i)
        {
            processor.setLaneValue(presetPanRow,i,pan[static_cast<size_t>(i)]);
            processor.setOptionalGlide(presetPanRow,i,panGlide[static_cast<size_t>(i)]);
        }
    }
    processor.requestMidiPanic();
    syncFromProcessor();
}

// Ask for a file and load it.
void PolyrhythmMIDIEditor::loadPreset(const juce::File& from)
{
    if (from == juce::File() && !presetDirectory.isDirectory() && !presetDirectory.createDirectory().wasOk())
    {
        sayNoPresetFolder();
        return;
    }
    activeFileChooser = std::make_unique<juce::FileChooser>(
        "Load PNORDE preset", from != juce::File() ? from : presetDirectory, "*.pnorde");
    juce::Component::SafePointer<PolyrhythmMIDIEditor> safe(this);
    activeFileChooser->launchAsync(juce::FileBrowserComponent::openMode |
        juce::FileBrowserComponent::canSelectFiles,
        [safe](const juce::FileChooser& chooser)
        {
            if (safe == nullptr) return;
            const auto file = chooser.getResult();
            if (file != juce::File()) safe->loadPresetFile(file);
        });
}
// Load this file. When it cannot be read, everything stays as it was.
void PolyrhythmMIDIEditor::loadPresetFile(const juce::File& file)
{
    juce::MemoryBlock stored, state;
    const bool toTheTop = processor.getResetOnStop();              // v0.15.0: how you work, not part of a preset
    const int playback = processor.savedPlayback();                // v0.25.1: the same
    if (!PnordePresetFormat::readBounded(file, stored) || !PnordePresetFormat::decode(stored, state)
        || !processor.loadValidatedState(state.getData(), static_cast<int>(state.getSize())))
    {
        const auto tooNew = pnordeTooNew(state);
        say("THIS PRESET CANNOT BE READ", "\"" + file.getFileName() + "\" " + (tooNew.isNotEmpty() ? tooNew : juce::String("is damaged, or it is not from PNORDE.")) + " Nothing was changed.");
        return;
    }
    processor.setResetOnStop(toTheTop);
    processor.setPlayback(playback);
    processor.requestMidiPanic();
    syncFromProcessor();
}

// ---- COMPOSITION, RHYTHM AND GENERATE ---------------------------------------
// How the result of a generator gets into the lanes. Each is one UNDO step.
// Write a generated melody (PnordeCompositionEngine::Phrase) into the lanes.
void PolyrhythmMIDIEditor::applyMusicalPhrase(
    const PnordeCompositionEngine::Phrase& phrase,bool preserveLaneTiming,
    bool panicAfterApply,bool pitchOnly)
{
    // Everything happens on the UI thread, after APPLY or an AUTO edit.
    // The default=false retains EXACTLY the historical factory behaviour.
    // v0.6.33 COMPOSE 2.0 defaults to true: use each lane's EXISTING length
    // and clock, mapping the generated phrase cyclically into that lane.
    // No Quick Program changes, optional CC rewrites or MIDI scheduling edits.
    if (pitchOnly)
    {
        // PITCH ONLY is deliberately NON-DESTRUCTIVE to all other lanes,
        // including gate, OCTAVE and the global musical tuning. The choice
        // of generated phrase length is a repeating SOURCE motif, not a
        // request to resize the existing PITCH lane.
        processor.setLaneMuted(1,false);
        PnordeCompositionApply::pitchOnly(phrase,processor.getLaneLength(1),
            [this](int step,int value) {processor.setLaneValue(1,step,value);});
        if (panicAfterApply) processor.requestMidiPanic();
        syncFromProcessor(true);
        return;
    }
    for(int row=0;row<7;++row)processor.setLaneMuted(row,false);                     // v0.25.0: what is written is heard
    const int previousScale=processor.getScale();
    processor.beforeScaleTurns();
    processor.setScale(phrase.scale);
    if(!preserveLaneTiming)
    {
        const int clock=processor.getLaneDivision(0);
        for(int row=0;row<7;++row)
        {
            processor.setLaneBegin(row,0);
            processor.setLaneLength(row,phrase.length);
            if(row>0)processor.setLaneDivision(row,clock);
        }
    }
    for(int row=0;row<7;++row)
    {
        const int length=juce::jlimit(1,128,processor.getLaneLength(row));
        for(int i=0;i<length;++i)
        {
            const auto index=static_cast<std::size_t>(i%phrase.length);
            switch(row)
            {
                case 0:processor.setStepEnabled(i,phrase.gates[index]);break;
                case 1:processor.setLaneValue(1,i,phrase.pitch[index]);break;
                case 2:processor.setLaneValue(2,i,phrase.velocity[index]);break;
                case 3:processor.setLaneValue(3,i,phrase.duration[index]);break;
                case 4:processor.setLaneValue(4,i,phrase.octave[index]);break;
                case 5:processor.setLaneValue(5,i,phrase.slide[index]);break;
                case 6:processor.setLaneValue(6,i,phrase.pressure[index]);break;
            }
            freshCell(row,i);
        }
    }
    // A manual full-phrase change retains the historical MIDI panic; for
    // continuous AUTO preview we don't stop/restart a playing note 12 times
    // per second. If the tuning changes, we DO panic to reset the old
    // pitch bend safely. Edits take effect naturally at the next step.
    // v0.24.1: requestFreshNotes = the chord on its own clock goes on at once instead of being silent until the next one.
    if(panicAfterApply || previousScale!=phrase.scale)
        processor.requestFreshNotes();
    // When preserving independent lanes, preserve the editor's current pages
    // too. The COMPOSE window remains open and draggable after APPLY.
    syncFromProcessor(preserveLaneTiming);
}

// The COMPOSITION window (PnordeComposerPanel.inl). `applyBand` inside turns its result into
// CHORD, STRUM and melody lanes.
void PolyrhythmMIDIEditor::showBandPanel()
{
    auto content = makeBandPanel();
    const int w = content->getWidth(), h = content->getHeight();
    openContainedPanel(std::move(content), {(getWidth() - w) / 2, juce::jmax(12, (getHeight() - h) / 2) - 8, w, 1});
    if (popupOverlay != nullptr) popupOverlay->setBackdropOpacity(0.075f);
}
// v0.21.0: the same window, on page 4 with BASS LINE chosen. Nothing is written before APPLY.
void PolyrhythmMIDIEditor::showBassLine()
{
    if (bassNow().anyNote()) { showRhythmPanel(2); return; }             // a song from before: its bass has a lane of its own
    showBandPanel();
    if (auto* panel = popupOverlay != nullptr ? dynamic_cast<PnordeComposerPanel*>(popupOverlay->getContent()) : nullptr) { panel->setPage(PnordeComposerPanel::melodyPage); panel->chooseLine(PnordeBand::bassLine); }
}
// v0.24.0 GENERATE > LEARN: the same window, on its page LEARN. Nothing is written before APPLY.
void PolyrhythmMIDIEditor::showLearnPage()
{
    showBandPanel();
    if (auto* panel = popupOverlay != nullptr ? dynamic_cast<PnordeComposerPanel*>(popupOverlay->getContent()) : nullptr) panel->setPage(PnordeComposerPanel::learnPage);
}
// v0.21.0 LEARN TO PLAY IT in RHYTHM: the notes that are in SEQ + PITCH now.
void PolyrhythmMIDIEditor::showLaneLine()
{
    dismissContainedPanel();
    showBandPanel();
    if (auto* panel = popupOverlay != nullptr ? dynamic_cast<PnordeComposerPanel*>(popupOverlay->getContent()) : nullptr) panel->learnLaneLine();
}
// The chords that are in the CHORD lane now, one for each step that plays. laneSteps: how many 16ths a step has. Nothing
// when the lane has a speed that bars cannot follow.
std::vector<PnordeBand::ChordSlot> PolyrhythmMIDIEditor::chordsInLane(int& laneSteps) const
{
    const int originalKey = processor.getKey();
    laneSteps = 16;
    std::vector<PnordeBand::ChordSlot> laneChords;
    {
        constexpr double beats[] {0.125, 0.25, 0.5, 1.0, 2.0, 4.0, 8.0, 16.0, 32.0, 64.0, 128.0};
        const int division = processor.getChordLaneDivision();
        const bool usable = processor.getChordLaneTiming() == 0 && division >= 1 && division <= 7;
        laneSteps = usable ? juce::roundToInt(beats[division] * 4.0) : 16;
        bool any = false;
        for (int s = processor.getLaneBegin(PolyrhythmMIDIProcessor::chordRow); usable && s < processor.getChordLaneLength(); ++s)      // v0.23.0: what is skipped is not there
        {
            PnordeBand::ChordSlot slot;
            const int count = juce::jmin(processor.getChordNoteCount(s), 12);
            if (count <= 0)
            {
                if (!laneChords.empty()) laneChords.push_back(laneChords.back());
                else laneChords.push_back(slot);
                continue;
            }
            any = true;
            const int recorded = processor.getChordRecordedKey(s);
            const bool follows = processor.getChordFollowScale(s);      // v0.25.1: then what you hear is what comes along
            const int shift = processor.getChordSemitones(s) + (recorded >= 0 && recorded < 12 ? originalKey - recorded : 0);
            int lowest = 128;
            for (int v = 0; v < count; ++v)
            {
                const int note = follows ? juce::roundToInt(processor.chordExact(s, processor.getChordNote(s, v))) : processor.getChordNote(s, v) + shift;
                slot.notes[static_cast<size_t>(v)] = note;
                lowest = juce::jmin(lowest, note);
            }
            slot.count = count;
            slot.root = ((lowest % 12) + 12) % 12;
            // v0.16.0: the strum of this step, so that FROM LANE brings it along (a FREE strum lane: the one that plays there first).
            if (processor.getStrumShown() && processor.strumInUse())
            {
                const double stepBeats = beats[division], strumBeats = processor.getStrumStepBeats();
                const int at = processor.getStrumLinked() || strumBeats <= 0.0 ? s : static_cast<int>(s * stepBeats / strumBeats + 1.0e-6) % juce::jmax(1, processor.getStrumLength());
                slot.strumPacked = processor.getStrumStep(at);
            }
            // v0.10.0: the chord's own name (it titles the diagram), not "lane 1".
            const auto named = PnordeChordNaming::detect(slot.notes.data(), slot.count);
            slot.symbol = named.recognised ? named.compact : "step " + std::to_string(s + 1);
            // v0.9.5: the builder recipe names the chord (moved like its notes),
            // so FROM LANE writes "G7(9,13)", not what a rootless voicing looks like.
            PnordeChordBuilderState::Recipe recipe;
            if (PnordeChordBuilderState::decode(processor.getChordBuilderRecipe(s), recipe))
            {
                recipe.root = ((recipe.root + shift) % 12 + 12) % 12;
                if (recipe.bass >= 0) recipe.bass = ((recipe.bass + shift) % 12 + 12) % 12;
                slot.root = recipe.root;
                slot.quality = recipe.quality;
                slot.tensions = recipe.extensions;
                slot.bass = recipe.bass;
                slot.recipe = PnordeChordBuilderState::encode(recipe);
                slot.symbol = PnordeBand::user::nameOf(slot.root, slot.quality, slot.tensions, slot.bass);
            }
            laneChords.push_back(slot);
        }
        // Leading empty steps take the first real chord.
        if (any)
        {
            int first = 0;
            while (laneChords[static_cast<size_t>(first)].count == 0) ++first;
            for (int s = 0; s < first; ++s) laneChords[static_cast<size_t>(s)] = laneChords[static_cast<size_t>(first)];
        }
        else laneChords.clear();
    }
    return laneChords;
}
// Makes it, with everything it needs to know and to call. (Starter songs use one that is never shown.)
std::unique_ptr<PnordeComposerPanel> PolyrhythmMIDIEditor::makeBandPanel()
{
    const int originalProgram = processor.getSelectedProgram();
    const int originalKey = processor.getKey();
    int laneSteps = 16;
    auto laneChords = chordsInLane(laneSteps);
    auto content = std::make_unique<PnordeComposerPanel>(themes[themeIndex], originalKey, std::move(laneChords), laneSteps, processor.getScale());
    auto* raw = content.get();
    raw->bpm = processor.getManualTempoEnabled() ? processor.getManualTempoBpm() : processor.getHostBpm();
    raw->setGuideSeen(presetPreferences == nullptr || presetPreferences->getBoolValue("guideSeen", false));
    raw->onGuideSeen = [this] { saveUserPreference("guideSeen", true); };
    raw->setSameShape(presetPreferences != nullptr && presetPreferences->getBoolValue("arrowsSameShape", false));
    raw->onSameShape = [this](bool same) { saveUserPreference("arrowsSameShape", same); };
    raw->setMoreTools(presetPreferences != nullptr ? PnordeLimits::openedTools.keep(presetPreferences->getIntValue("compositionMoreTools", 0)) : 0);                // v0.15.0
    raw->onMoreTools = [this](int pages) { saveUserPreference("compositionMoreTools", pages); };
    raw->setCardView(presetPreferences != nullptr ? PnordeLimits::strumCardView.keep(presetPreferences->getIntValue("strumCardView", 0)) : 0);                     // v0.18.0
    raw->onCardView = [this](int view) { saveUserPreference("strumCardView", view); };
    raw->setFavourites(presetPreferences == nullptr ? juce::String() : presetPreferences->getValue("favouriteStrums").substring(0, PnordeLimits::mostFavouritesText));      // v0.14.0
    raw->onFavourites = [this](const juce::String& list) { saveUserPreference("favouriteStrums", list); };
    // v0.13.0: PLAY - the tape machine of the processor, at the speed of the song, bending notes
    // the way the STRUM lane would (see humaniseSetup in PluginProcessor.cpp).
    raw->machine = &processor.preview();
    raw->tempo = [this] { return processor.previewBpm(); };
    raw->howToPlay = [this]
    {
        static constexpr int ranges[] { 2, 12, 24, 48 };
        const int out = processor.getOutputMode();
        PnordeMidiExport::Playing how;
        how.feel = processor.getHumanFeel();
        how.noteBends = out == PnordeTuningOutput::mpe;
        how.bendRange = out == PnordeTuningOutput::keymap || (PnordeTunings::isMicrotonal(processor.getScale()) && !how.noteBends)
                      ? 0 : ranges[juce::jlimit(0, 3, processor.getEffectiveBendRangeIndex())];
        how.notePressure = processor.getExperimentalPolyPressure() || PnordeTuningOutput::perNotePressure(out);
        how.strumSpeed = static_cast<float>(processor.getStrumFeel()) / 100.0f;   // v0.13.1, like the next two
        how.lockToStep = processor.getStrumLock() != 0;
        how.songLoudness = true;
        how.chordVolume = processor.getChordVolume();                             // v0.20.0
        return how;
    };
    // v0.9.7: open where you left it (shown only - nothing is written until you change something).
    juce::Component::SafePointer<PolyrhythmMIDIEditor> safe(this);
    raw->stringSetup = [safe](int instrument) { return safe != nullptr ? safe->processor.getStringSetup(instrument) : 0; };
    if (const auto memory = processor.getCompositionMemory(); memory.isNotEmpty()) raw->restore(memory);
    else if (processor.getStringSetup(PnordeChordDiagram::guitar) != 0) raw->refreshTuning();
    raw->onMemory = [safe](const juce::String& text) { if (safe != nullptr) safe->processor.setCompositionMemory(text); };
    // v0.12.0: chord previews (HEAR, PLAY) and whether OUT can bend every note by itself.
    raw->onHear = [safe](const int* notes, int count, double seconds) { if (safe != nullptr) safe->processor.hearNotes(notes, count, 84, seconds); };
    raw->glidesFreely = [safe] { return safe != nullptr && safe->processor.getOutputMode() == PnordeTuningOutput::mpe; };
    raw->onStringSetup = [safe](int instrument, int setup)
    { if (safe != nullptr) { safe->beginEdit(); safe->processor.setStringSetup(instrument, setup); safe->finishEdit(); } };
    raw->lineMarkNow = [safe] { return safe != nullptr ? safe->lineMark() : 0; };                                                                                  // v0.21.0
    raw->rollMarkNow = [safe] { return safe != nullptr ? safe->rollMark() : 0; };                                                                                    // v0.23.0
    raw->rollsWritten = [safe] { return safe != nullptr && safe->rollsWritten; };
    raw->laneNotes = [safe] { return safe != nullptr ? safe->readLanes() : PnordeLaneLine::Line {}; };
    raw->chordsInLane = [safe](int& steps) { return safe != nullptr ? safe->chordsInLane(steps) : std::vector<PnordeBand::ChordSlot> {}; };      // v0.23.0
    raw->laneChords = [safe](double beats) { return safe != nullptr ? safe->laneChords(beats) : PnordeHearLoop::Loop {}; };
    raw->chordsRest = [safe] { return safe != nullptr && safe->chordsRest(); };                     // v0.24.1
    raw->lanesHold = [safe](const PnordeBand::Result& r) { return safe != nullptr && safe->lanesHoldLine(r); };
    raw->onApply = [safe, originalProgram](const PnordeBand::Result& result)
    {
        if (safe == nullptr) return;
        // Never write into a different Quick Program than the preview used.
        // (The composition sets its own KEY and SCALE.)
        if (safe->processor.getSelectedProgram() != originalProgram)
            return;
        safe->beginEdit();
        safe->applyBand(result);
        safe->finishEdit();
    };
    raw->onShift = [safe, originalProgram](const PnordeBand::Result& before, const PnordeBand::Result& after)
    { return safe != nullptr && safe->processor.getSelectedProgram() == originalProgram && safe->shiftBand(before, after); };
    raw->onClose = [safe]
    {
        juce::MessageManager::callAsync([safe] { if (safe != nullptr) safe->dismissContainedPanel(); });
    };
    return content;
}

// ---- v0.21.0 LEARN > YOUR LINE -------------------------------------------------------------------
// The notes of SEQ + PITCH as they sound, once around, and where the CHORD lane changes its chord.
// PnordeLaneLine.h does the reading; here it only gets to know the lanes.
PnordeLaneLine::Line PolyrhythmMIDIEditor::readLanes()
{
    const auto& p = processor;
    const double clock = bassClock();                                    // CLOCK of the whole PNORDE
    PnordeLaneLine::Lanes l;
    const auto take = [&](PnordeLaneLine::Row& r, int row)
    {
        r.number = row; r.length = juce::jlimit(1, PnordeLaneLine::maxSteps, p.getLaneLength(row)); r.direction = p.getLaneDirection(row); r.start = p.getLaneStartStep(row);
        r.begin = p.getLaneBegin(row); r.shift = p.getLaneRotation(row); r.swing = p.getLaneSwing(row); r.step = PnordeRhythm::stepBeatsOf(p.getLaneDivision(row), p.getLaneTiming(row)) * clock;
        for (int i = 0; i < PnordeLaneLine::maxSteps; ++i) { r.values[static_cast<size_t>(i)] = row == 0 ? 0 : p.getLaneValue(row, i); r.sounds[static_cast<size_t>(i)] = p.getCellProbability(row, i) > 0; }
    };
    take(l.seq, 0); take(l.pitch, 1); take(l.velocity, 2); take(l.gate, 3); take(l.octave, 4); take(l.slide, 5);
    for (int row = PolyrhythmMIDIProcessor::baseLanes; row < PolyrhythmMIDIProcessor::laneCount && !l.repeats; ++row)
        if (p.isOptionalLaneEnabled(row) && p.getOptionalLaneType(row) == static_cast<int>(PnordeLane::Type::noteRepeat)) { l.repeats = true; take(l.repeat, row); l.repeatTiming = p.getLaneTiming(row); }
    l.ratchet = p.getRatchet(); l.shortest = PnordeRatchet::shortestMs * p.getHostBpm() / 60000.0;            // v0.22.0
    l.scale = p.getBassTonality().scale;                                                                     // v0.23.0
    for (int i = 0; i < PnordeLaneLine::maxSteps; ++i) l.own[static_cast<size_t>(i)] = p.getRatchetCell(i);
    for (int i = 0; i < PnordeLaneLine::maxSteps; ++i) { l.on[static_cast<size_t>(i)] = p.getStepEnabled(i); l.pitchOn[static_cast<size_t>(i)] = p.getPitchCellEnabled(i); }
    static constexpr int bends[] { 2, 12, 24, 48 };
    l.reverse = p.getGlobalReverse();
    l.home = (p.getLowPitchAnchor() ? 48.0 : 60.0) + p.getGlobalOctave() * 12.0;
    l.bend = p.getOutputMode() == PnordeTuningOutput::keymap ? -1 : bends[juce::jlimit(0, 3, p.getEffectiveBendRangeIndex())];
    l.semitones = [&p](int value) { return p.getEffectivePitchOffsetSemitones(value); };
    const auto song = bassSongNow(nullptr);
    PnordeLaneLine::Line line; line.meter = song.meter; line.chords = p.getChordLaneShown() && !song.chords.empty();
    if (line.chords)
    {
        l.chordRound = song.beats() * clock; l.chordFirst = p.getChordPriority();
        if (p.getChordPlayMode() == 0) l.chord = [&p](double at) { return p.getChordNoteCount(p.getChordStepForTick(PnordeChordClock::tickAt(at, 0.0, p.getChordStepBeats()))) > 0; };
    }
    PnordeLaneLine::read(l, PnordeMeter::barBeats(song.meter), line);
    if (line.chords)
        for (double round = 0.0; round < line.length - 1.0e-6; round += juce::jmax(0.25, l.chordRound))
            for (const auto& c : song.chords) if (const double at = round + c.start * clock; at > 1.0e-6 && at < line.length - 1.0e-6) line.changes.push_back(at);
    return line;
}
// The chords as the CHORD lane plays them, strum and all, for so many beats. When SEQ plays the chords, too, its single
// notes would be on this tape as well: they are taken off, the lesson plays them itself.
PnordeHearLoop::Loop PolyrhythmMIDIEditor::laneChords(double beats)
{
    auto tape = bassBand(beats, PolyrhythmMIDIProcessor::onlyTheChords);
    if (processor.getChordPlayMode() == 0)
    {
        const auto line = readLanes();
        tape.events.erase(std::remove_if(tape.events.begin(), tape.events.end(), [&line](const PnordeHearLoop::Event& e)
        { return e.on && e.code < 128 && std::any_of(line.notes.begin(), line.notes.end(), [&e](const auto& n) { return n.note == e.code && std::abs(n.start - e.beat) < 0.02; }); }), tape.events.end());
    }
    return tape;
}

// ---- v0.21.0 whose melody is in SEQ + PITCH? ------------------------------------------------------
// One number for the notes of the line in the lanes: which steps play, and how high. 0 = there is nothing that
// could get lost: no step is on, or all of them play the same note.
juce::int64 PolyrhythmMIDIEditor::lineMark() const
{
    std::uint64_t print = 1469598103934665603ull;
    const auto add = [&print](int v) { print = (print ^ static_cast<std::uint32_t>(v)) * 1099511628211ull; };
    bool any = false, moves = false;
    for (int row : { 0, 1, 4 })
    {
        const int length = juce::jlimit(1, 128, processor.getLaneLength(row));
        add(row); add(length); add(processor.getLaneDivision(row));
        for (int i = 0; i < length; ++i)
        {
            const int v = row == 0 ? (processor.getStepEnabled(i) ? 1 : 0) : processor.getLaneValue(row, i);
            add(v);
            if (row == 0) any = any || v != 0; else moves = moves || v != processor.getLaneValue(row, 0);
        }
    }
    return any && moves ? static_cast<juce::int64>(print | 1u) : 0;
}
// v0.23.0: the RATCHET lane as one number. 0 = there is none, or nothing rolls in it.
juce::int64 PolyrhythmMIDIEditor::rollMark() const
{
    for (int row = 7; row < lanes; ++row)
    {
        if (!processor.isOptionalLaneEnabled(row) || !isRatchet(row)) continue;
        std::uint64_t print = 1469598103934665603ull;
        const auto add = [&print](std::int64_t v) { print = (print ^ static_cast<std::uint64_t>(v)) * 1099511628211ull; };
        bool any = false;
        const int length = juce::jlimit(1, 128, processor.getLaneLength(row));
        add(length); add(processor.getLaneDivision(row)); add(processor.getLaneTiming(row)); add(processor.getLaneBegin(row));
        for (int i = 0; i < length; ++i) { const int v = processor.getLaneValue(row, i); add(v); add(PnordeRatchet::packOwn(processor.getRatchetCell(i))); any = any || v > 1; }
        return any ? static_cast<juce::int64>(print | 1u) : 0;
    }
    return 0;
}
// FIT TO GENRE: the rolls of a line, into the RATCHET lane you added. Only when it is empty, or still as the last APPLY
// left it: rolls you made yourself stay.
void PolyrhythmMIDIEditor::writeRolls(const PnordeBand::Result& r)
{
    rollsWritten = false;
    const auto mark = rollMark();
    const bool any = std::any_of(r.rolls.begin(), r.rolls.end(), [](int n) { return n > 1; });
    if ((mark != 0 && mark != r.rollMark) || (mark == 0 && !any)) return;
    for (int row = 7; row < lanes; ++row)
    {
        if (!processor.isOptionalLaneEnabled(row) || !isRatchet(row)) continue;
        const int length = juce::jlimit(1, 128, r.melody.length);
        if (any) processor.setLaneMuted(row, false);
        processor.setLaneBegin(row, 0); processor.setLaneTiming(row, 0); processor.setLaneDivision(row, processor.getLaneDivision(0)); processor.setLaneSwing(row, processor.getLaneSwing(0)); processor.setLaneLength(row, length);
        for (int i = 0; i < length; ++i) processor.setLaneValue(row, i, static_cast<size_t>(i) < r.rolls.size() ? r.rolls[static_cast<size_t>(i)] : 0);
        rollsWritten = true;
        return;
    }
}
// The notes of a line as the lanes need them. A melody goes in as it is. A bass line must sound as low as the window
// shows it, so its octaves make up for GLOBAL OCTAVE and for songs whose PITCH lane starts at C3 instead of C4.
PnordeCompositionEngine::Phrase PolyrhythmMIDIEditor::laneLine(const PnordeBand::Result& r) const
{
    auto phrase = r.melody;
    if (r.lineKind != PnordeBand::bassLine) return phrase;
    const int up = (processor.getLowPitchAnchor() ? 1 : 0) - processor.getGlobalOctave();
    int low = 4, high = -4;
    for (int i = 0; i < juce::jlimit(1, 128, phrase.length); ++i) { low = juce::jmin(low, phrase.octave[static_cast<size_t>(i)] + up); high = juce::jmax(high, phrase.octave[static_cast<size_t>(i)] + up); }
    const int fit = up + (low < -4 ? -4 - low : high > 4 ? 4 - high : 0);           // the whole line moves, never one note alone
    for (auto& octave : phrase.octave) octave = juce::jlimit(-4, 4, octave + fit);
    return phrase;
}
// Do SEQ, PITCH and OCTAVE hold exactly this line?
bool PolyrhythmMIDIEditor::lanesHoldLine(const PnordeBand::Result& r) const
{
    if (!r.valid || !r.hasMelody) return false;
    const auto line = laneLine(r);
    const int steps = juce::jlimit(1, 128, line.length);
    for (int row : { 0, 1, 4 }) if (processor.getLaneLength(row) != steps) return false;
    for (int i = 0; i < steps; ++i)
    {
        const auto k = static_cast<size_t>(i);
        if (processor.getStepEnabled(i) != line.gates[k] || processor.getLaneValue(1, i) != line.pitch[k] || processor.getLaneValue(4, i) != line.octave[k]) return false;
    }
    return true;
}
// v0.24.1: are these chords in the CHORD lane now, at the same times? Another inversion or voicing does not matter: the
// same root, and nearly the same notes.
bool PolyrhythmMIDIEditor::laneHoldsChordsOf(const PnordeBand::Result& r) const
{
    int laneSteps = 16;
    const auto lane = chordsInLane(laneSteps);
    constexpr double beats[] {0.125, 0.25, 0.5, 1.0, 2.0, 4.0, 8.0, 16.0, 32.0, 64.0, 128.0};
    const int slotSteps = juce::jmax(1, r.stepsPerSlot) * juce::roundToInt(beats[juce::jlimit(0, 10, r.chordDivision)] * 4.0);
    const int all = static_cast<int>(r.chords.size()) * slotSteps;
    if (all <= 0 || lane.empty() || static_cast<int>(lane.size()) * laneSteps != all) return false;
    const auto notesOf = [](const PnordeBand::ChordSlot& c)
    { int mask = 0; for (int i = 0; i < juce::jlimit(0, 12, c.count); ++i) mask |= 1 << (((c.notes[static_cast<size_t>(i)] % 12) + 12) % 12); return mask; };
    const auto howMany = [](int mask) { int n = 0; for (; mask != 0; mask &= mask - 1) ++n; return n; };
    for (int t = 0; t < all; t += juce::jmin(laneSteps, slotSteps))
    {
        const auto& wanted = r.chords[static_cast<size_t>(t / slotSteps)];
        const int mine = notesOf(wanted), there = notesOf(lane[static_cast<size_t>(t / laneSteps)]);
        if (mine == 0 && there == 0) continue;
        if (howMany(mine & there) < juce::jmin(3, juce::jmin(howMany(mine), howMany(there))) || (there >> (((wanted.root % 12) + 12) % 12) & 1) != (mine >> (((wanted.root % 12) + 12) % 12) & 1)) return false;
    }
    return true;
}
bool PolyrhythmMIDIEditor::chordsRest() const
{
    if (!processor.getChordLaneShown() || processor.getChordPlayMode() == 1 || processor.getChordPriority()) return false;
    for (int s = processor.getLaneBegin(PolyrhythmMIDIProcessor::chordRow); s < processor.getChordLaneLength(); ++s) if (processor.getChordNoteCount(s) > 0) return true;
    return false;
}
// Writes a COMPOSITION result as ordinary lane data. The caller wraps it in one Undo step.
// v0.9.3 priority rules:
//   CHORDS   -> SEQ triggers one chord per step, CHORD priority (the melody is silent)
//   MELODY   -> SEQ + PITCH play the melody, NOTE priority (stored chords are silent)
//   TOGETHER -> chords on their own clock, melody on SEQ (chosen on purpose)
void PolyrhythmMIDIEditor::applyBand(const PnordeBand::Result& r)
{
    if (!r.valid) return;
    const bool writeChords = r.mode != PnordeBand::melodyOnly;
    if (r.setSound)
    {
        pnordeApplyExpressPreset(processor, PnordeBand::expressPreset(r.genre));
        const int out = processor.getOutputMode();
        if (writeChords && PnordeTunings::isMicrotonal(r.scale)
            && out != PnordeTuningOutput::mpe && out != PnordeTuningOutput::keymap)
            processor.setOutputMode(PnordeTuningOutput::mpe);
    }
    processor.setKey(r.key);
    // v0.9.8: in 3/4, 7/8 ... each chord fills one CHORD step per beat (or eighth); the
    // same chord on the next step keeps its strum flowing, so the bar plays as one.
    const int unitsPerSlot = juce::jmax(1, r.stepsPerSlot);
    const int slots = juce::jlimit(1, 128, static_cast<int>(r.chords.size()) * unitsPerSlot);
    const auto slotOf = [unitsPerSlot](int step) { return step / unitsPerSlot; };
    if (writeChords)
    {
        processor.setChordLaneTiming(0);
        processor.setChordLaneDivision(r.chordDivision);
        processor.setLaneBegin(PolyrhythmMIDIProcessor::chordRow, 0);
        processor.setChordLaneLength(slots);
        processor.setChordLaneStart(0);
        processor.setStrumMeter(r.meter);
        processor.setChordLaneShown(true);   // v0.10.0: written chords must be seen and heard
        processor.setLaneMuted(PolyrhythmMIDIProcessor::chordRow, false);
        for (int s = 0; s < slots; ++s)
        {
            const int slot = slotOf(s);
            const auto& c = r.chords[static_cast<size_t>(slot)];
            std::array<int, PnordeChordMemory::maxNotes> pitches {};
            pitches.fill(-1);
            const int count = juce::jmin(c.count, PnordeChordMemory::maxNotes);
            for (int v = 0; v < count; ++v) pitches[static_cast<size_t>(v)] = c.notes[static_cast<size_t>(v)];
            {   // v0.25.2: a chord or a strum that stays the same keeps its chance and its rounds, a new one begins without
                bool same = processor.getChordNoteCount(s) == count && processor.getChordSemitones(s) == 0 && processor.getChordOctaves(s) == 0;
                for (int v = 0; v < count && same; ++v) same = processor.getChordNote(s, v) == pitches[static_cast<size_t>(v)];
                if (!same) processor.emptyChordCell(s);
                if (processor.getStrumStep(s) != PnordeBand::strumCell(r, c, s % unitsPerSlot)) processor.emptyStrumCell(s);
            }
            processor.markChordRecordedInCurrentKey(s);
            processor.setChordNotes(s, pitches, count);
            processor.setChordSemitones(s, 0);
            processor.setChordOctaves(s, 0);
            // Borrowed chords and tensions stay exact in 12-TET; in a maqam / makam every
            // chord note is tempered to the scale (v0.9.4: MPE / KEYMAP play the cents).
            processor.setChordOwnFollow(s, PnordeTunings::isMicrotonal(r.scale));      // with MATCH KEY on they go along anyway (v0.25.1)
            processor.chordWrittenIn(s, r.scale);
            processor.setChordFollowOctave(s, false);  // the OCTAVE lane belongs to the melody
            processor.setChordMoveOctave(s, slot >= static_cast<int>(r.moveOctave.size()) || r.moveOctave[static_cast<size_t>(slot)] != 0);
            processor.setChordBuilderRecipe(s, c.recipe);
            // v0.12.0 ROPES: only the step on which the chord starts slides.
            processor.setChordSlides(s, !c.held && s % unitsPerSlot == 0 ? PnordeChordMemory::packSlides(c.slideFrom) : 0);
            processor.setStrumStep(s, PnordeBand::strumCell(r, c, s % unitsPerSlot));      // v0.16.0: BLOCK chords strike once and ring on
        }
        processor.setStrumLinked(true);
        processor.setStrumShown(true);
        processor.setStrumSwing(r.swing);
        processor.setChordVelocity(r.chordVelocity);
        processor.setStrumHumanise(r.humanise);
        processor.setStrumNoteLength(r.noteLength);      // v0.13.1 LENGTH
        processor.setStrumGroove(r.groove);              // v0.9.5
        processor.setStrumGrooveDepth(r.grooveDepth);
        processor.setVoiceBalance(r.balance);
        if (!r.keepFeel) processor.setHumanFeel(PnordeFeel::preset(r.feelPreset).values);   // v0.9.7
        processor.setStrumSlides(r.slides);
        chordPage = 0;
    }
    const auto findLane = [this](PnordeLane::Type type)
    {
        for (int row = 7; row < lanes; ++row)
            if (processor.isOptionalLaneEnabled(row) && isLaneType(row, type)) { processor.setLaneMuted(row, false); return row; }
        return processor.addOptionalLane(static_cast<int>(type));
    };
    bool lanesAdded = false;
    if (r.mode == PnordeBand::chordsOnly)
    {
        // CHORD priority: each SEQ step triggers the chord of that moment and
        // its STRUM pattern supplies the rhythm. VELOCITY / GATE / AFTERTOUCH
        // run at the same clock, one value per chord.
        processor.setChordPlayMode(0);
        processor.setChordPriority(true);
        for (int row : {0, 2, 3, 6})
        {
            processor.setLaneMuted(row, false);
            processor.setLaneTiming(row, 0);
            processor.setLaneDivision(row, r.chordDivision);
            processor.setLaneBegin(row, 0);
            processor.setLaneLength(row, slots);
        }
        processor.setLaneSwing(0, PnordeSwing::straight);   // the strum swings, not the trigger
        for (int s = 0; s < slots; ++s)
        {
            processor.setStepEnabled(s, true);
            const int slot = slotOf(s);
            processor.setLaneValue(2, s, slot < static_cast<int>(r.slotVelocity.size()) ? r.slotVelocity[static_cast<size_t>(slot)] : 80);
            processor.setLaneValue(3, s, 100);
            processor.setLaneValue(6, s, slot < static_cast<int>(r.slotPressure.size()) ? r.slotPressure[static_cast<size_t>(slot)] : 0);
        }
        processor.beforeScaleTurns();
        processor.setScale(r.scale);
    }
    else if (r.mode == PnordeBand::melodyOnly)
    {
        // v0.23.0: made over the chords in the lane, so they play together with it (BOTH). Else only the melody plays.
        // v0.24.1: a BASS LINE for the very chords that are in the lane plays together with them, too. Before, BASS ONLY
        // made the chords silent although the bass was made for them.
        if (processor.getChordLaneShown() && (r.overLane || (r.lineKind == PnordeBand::bassLine && laneHoldsChordsOf(r)))) processor.setChordPlayMode(1);
        else
        {
            processor.setChordPlayMode(0);
            processor.setChordPriority(false);   // NOTE priority: the melody, not the chords
        }
    }
    else processor.setChordPlayMode(1);       // chords + melody together, on purpose
    if (writeChords)
    {
        // Sustain pedal (keys): lifted at each chord change, pressed again a
        // 16th later - legato pedalling, so harmonies never blur together.
        if (r.pedal)
        {
            const int row = findLane(PnordeLane::Type::sustain);
            if (row >= 7)
            {
                lanesAdded = true;
                const int stepsPerSlot = juce::jmax(1, r.barSteps / juce::jmax(1, r.perBar));   // v0.9.8: any meter
                // The lane has room for 128 steps. A longer song goes round it more than once.
                const int all = static_cast<int>(r.chords.size()), slots = juce::jmax(1, juce::jmin(all, 128 / stepsPerSlot)), length = slots * stepsPerSlot;
                // v0.13.1: up where a chord changes, not in the middle of one that is held over several steps:
                // that cut it off. In a longer song: up where a chord changes in ANY round, so two chords never blur.
                const auto changes = [&](int slot)
                {
                    if (all % slots != 0) return true;         // the rounds do not match the song: up at every step
                    for (int s = slot; s < all; s += slots) if (s == 0 || !r.chords[static_cast<size_t>(s)].held) return true;
                    return false;
                };
                processor.setLaneTiming(row, 0);
                processor.setLaneDivision(row, 1);
                processor.setLaneBegin(row, 0);
                processor.setLaneLength(row, length);
                for (int i = 0; i < length; ++i)
                    processor.setLaneValue(row, i, i % stepsPerSlot == 0 && changes(i / stepsPerSlot) ? 0 : 100);
            }
        }
        // Orchestral / cinematic build-ups: CC1 dynamics + CC11 expression, one value per beat, gliding.
        const auto writeCurve = [&](PnordeLane::Type type, const std::vector<int>& values)
        {
            if (values.empty()) return;
            const int row = findLane(type);
            if (row < 7) return;
            lanesAdded = true;
            const int length = juce::jlimit(1, 128, static_cast<int>(values.size()));
            processor.setLaneTiming(row, 0);
            processor.setLaneDivision(row, 3);
            processor.setLaneBegin(row, 0);
            processor.setLaneLength(row, length);
            for (int i = 0; i < length; ++i)
            {
                processor.setLaneValue(row, i, values[static_cast<size_t>(i)]);
                processor.setOptionalGlide(row, i, 100);
            }
        };
        writeCurve(PnordeLane::Type::modWheel, r.dynamics);
        writeCurve(PnordeLane::Type::expression, r.expression);
    }
    if (r.hasMelody)
    {
        for (int row = 0; row < 7; ++row) processor.setLaneTiming(row, 0);
        processor.setLaneDivision(0, r.melodyDivision);   // 1/16 grid, or swung 1/8
        processor.setLaneSwing(0, r.swing > 0 ? r.swing : PnordeSwing::straight);
        for (int i = 0; i < r.melody.length; ++i) processor.setPitchCellEnabled(i, true);
        writeRolls(r);
        applyMusicalPhrase(laneLine(r), false, true, false);
    }
    else
    {
        processor.requestMidiPanic();
        syncFromProcessor(true);
    }
    if (lanesAdded)
    {
        syncCCVisibility();
        resized();
    }
    repaint();
}

// v0.18.0 WHOLE SONG in the COMPOSITION window: the same song, every chord moved. The lanes go along only
// when they still hold exactly the chords from before, so nothing you changed by hand is ever written over.
// It writes KEY, the chords and the cells of the melody that are different now. Strums, feel, velocities and
// everything else stay as they are in the lanes. Returns false when it wrote nothing.
bool PolyrhythmMIDIEditor::shiftBand(const PnordeBand::Result& before, const PnordeBand::Result& after)
{
    if (!before.valid || !after.valid || before.mode != after.mode || before.chords.size() != after.chords.size()
        || before.stepsPerSlot != after.stepsPerSlot || before.chordDivision != after.chordDivision || before.hasMelody != after.hasMelody) return false;
    const bool chordsToo = before.mode != PnordeBand::melodyOnly;
    const int units = juce::jmax(1, before.stepsPerSlot), slots = juce::jlimit(1, 128, static_cast<int>(before.chords.size()) * units);
    // 1. Is it the song from before?
    if (processor.getKey() != before.key) return false;
    if (chordsToo)
    {
        if (processor.getChordLaneLength() != slots || processor.getChordLaneDivision() != before.chordDivision || processor.getChordLaneTiming() != 0) return false;
        for (int s = 0; s < slots; ++s)
        {
            const auto& c = before.chords[static_cast<size_t>(s / units)];
            const int count = juce::jmin(c.count, PnordeChordMemory::maxNotes);
            if (processor.getChordNoteCount(s) != count) return false;
            if (count > 0 && (processor.getChordSemitones(s) != 0 || processor.getChordOctaves(s) != 0 || processor.getChordRecordedKey(s) != before.key)) return false;
            for (int v = 0; v < count; ++v) if (processor.getChordNote(s, v) != c.notes[static_cast<size_t>(v)]) return false;
        }
    }
    const auto was = laneLine(before), is = laneLine(after);
    const int steps = juce::jlimit(1, 128, was.length);
    const auto everyCell = [&](auto&& cell)              // cell(row, step, value before, value after), only where they differ
    {
        for (int i = 0; i < steps; ++i)
        {
            const auto k = static_cast<std::size_t>(i);
            const int old[7] { was.gates[k] ? 1 : 0, was.pitch[k], was.velocity[k], was.duration[k], was.octave[k], was.slide[k], was.pressure[k] };
            const int now[7] { is.gates[k] ? 1 : 0, is.pitch[k], is.velocity[k], is.duration[k], is.octave[k], is.slide[k], is.pressure[k] };
            for (int row = 0; row < 7; ++row) if (old[row] != now[row] && !cell(row, i, old[row], now[row])) return false;
        }
        return true;
    };
    if (before.hasMelody)
    {
        if (was.length != is.length) return false;
        if (!everyCell([this, steps](int row, int step, int old, int)
            { return processor.getLaneLength(row) == steps && (row == 0 ? (processor.getStepEnabled(step) ? 1 : 0) : processor.getLaneValue(row, step)) == old; })) return false;
    }
    // 2. Then it goes along.
    beginEdit();
    processor.setKey(after.key);
    if (chordsToo)
        for (int s = 0; s < slots; ++s)
        {
            const auto& c = after.chords[static_cast<size_t>(s / units)];
            std::array<int, PnordeChordMemory::maxNotes> pitches {};
            pitches.fill(-1);
            const int count = juce::jmin(c.count, PnordeChordMemory::maxNotes);
            for (int v = 0; v < count; ++v) pitches[static_cast<size_t>(v)] = c.notes[static_cast<size_t>(v)];
            processor.markChordRecordedInCurrentKey(s);
            processor.setChordNotes(s, pitches, count);
            processor.chordWrittenIn(s, after.scale);
            processor.setChordBuilderRecipe(s, c.recipe);
            processor.setChordSlides(s, !c.held && s % units == 0 ? PnordeChordMemory::packSlides(c.slideFrom) : 0);
        }
    if (after.hasMelody)
        everyCell([this](int row, int step, int, int value) { if (row == 0) processor.setStepEnabled(step, value != 0); else processor.setLaneValue(row, step, value); return true; });
    if (after.scale != before.scale && (after.hasMelody || after.mode == PnordeBand::chordsOnly)) { processor.beforeScaleTurns(); processor.setScale(after.scale); }
    processor.requestFreshNotes();
    finishEdit();
    syncFromProcessor(true);
    repaint();
    return true;
}

// ============================================================================
// v0.11.0 RHYTHM: capture the lanes, let PnordeRhythm work, write the result.
// ============================================================================
// Lanes are read and written in the order you SEE them, so a rotated lane still
// lines up with the picture. SEQ is always first. The MIDI CHANNEL lane is left
// out: random channels would send notes to other instruments.
// v0.23.0: with a BEGINNING marker, place 0 is the first step that plays; the steps before it come last, so that all
// 128 cells are read and written and nothing is lost.
static int pnordeRhythmCell(int place, int begin, int length, int rotation) noexcept
{
    if (place < length) return PnordeRotation::sourceFrom(begin + place, begin, begin + length, rotation);
    return (begin + place) % PolyrhythmMIDIProcessor::maxSteps;
}
// A copy of every lane that RHYTHM may change. Only the steps that play are in it.
std::vector<PnordeRhythm::Lane> PolyrhythmMIDIEditor::captureRhythmLanes() const
{
    using namespace PnordeRhythm;
    std::vector<PnordeRhythm::Lane> list;
    for (int row = 0; row < lanes; ++row)
    {
        if (!rowVisible(row) || isLaneType(row, PnordeLane::Type::midiChannel) || isMutate(row)) continue;
        PnordeRhythm::Lane l;
        l.row = row;
        l.begin = processor.getLaneBegin(row);
        l.length = juce::jlimit(1, maxSteps, processor.getLaneLength(row) - l.begin);      // v0.23.0: RHYTHM sees only what plays
        l.division = processor.getLaneDivision(row); l.timing = processor.getLaneTiming(row); l.swing = processor.getLaneSwing(row);
        l.stepBeats = stepBeatsOf(l.division, l.timing);
        static constexpr int baseRoles[] { roleGate, rolePitch, roleVelocity, roleLength, roleOctave, roleSlide, rolePressure };
        l.role = row < 7 ? baseRoles[row] : isLaneType(row, PnordeLane::Type::pan) ? int(rolePan) : isLaneType(row, PnordeLane::Type::vibrato) ? int(roleVibrato)
               : isLaneType(row, PnordeLane::Type::sustain) ? int(roleSustain) : isLaneType(row, PnordeLane::Type::noteRepeat) ? int(roleRepeat) : int(roleControl);
        l.low = row == 1 ? -120 : row == 2 || row == 3 ? 1 : row == 4 ? -4 : 0;
        l.high = row == 1 ? 120 : row == 4 ? 4 : l.role == rolePan ? 127 : l.role == roleRepeat ? 16 : 100;
        l.ratchet = isRatchet(row);
        if (l.role == roleRepeat) l.setting = PnordeRatchet::pack(processor.getRatchet());      // v0.24.1
        l.hasSecond = l.role == rolePressure || l.role == rolePan || l.role == roleVibrato || l.role == roleControl;
        const int rotation = processor.getLaneRotation(row);
        for (int i = 0; i < maxSteps; ++i)
        {
            const int stored = pnordeRhythmCell(i, l.begin, l.length, rotation);
            const auto at = static_cast<size_t>(i);
            if (l.role == roleRepeat) l.rolls[at] = PnordeRatchet::packOwn(processor.getRatchetCell(stored));
            l.gates[at] = processor.getStepEnabled(stored);
            l.values[at] = row == 0 ? 0 : processor.getLaneValue(row, stored);
            l.chance[at] = processor.getCellProbability(row, stored);
            l.rounds[at] = processor.getCellRounds(row, stored); if (row == 0) l.nudge[at] = processor.getStepNudge(stored);      // v0.25.0
            if (l.hasSecond)
                l.second[at] = row == 6 ? processor.getAftertouchGlide(stored)
                    : isLaneType(row, PnordeLane::Type::ccMacro) ? processor.getCCTransitionMs(row - 7, stored)
                    : isLaneType(row, PnordeLane::Type::vibrato) ? processor.getVibratoDepth(stored) : processor.getOptionalGlide(row, stored);
        }
        list.push_back(std::move(l));
    }
    return list;
}
// Write a result of the RHYTHM window into the lanes.
void PolyrhythmMIDIEditor::writeRhythmLanes(const std::vector<PnordeRhythm::Lane>& list)
{
    using namespace PnordeRhythm;
    for (const auto& l : list)
    {
        const int row = l.row;
        if (!rowVisible(row)) continue;
        if (l.selected) processor.setLaneMuted(row, false);                          // v0.25.0: what is written is heard
        // Only what differs is written: these setters also tell the host.
        const int begin = l.begin + l.length > maxSteps ? 0 : l.begin;              // no room behind the marker: the lane begins with step 1 again
        if (processor.getLaneBegin(row) != begin) processor.setLaneBegin(row, begin);
        if (processor.getLaneLength(row) != begin + l.length) processor.setLaneLength(row, begin + l.length);
        if (processor.getLaneBegin(row) != begin) processor.setLaneBegin(row, begin);
        if (processor.getLaneDivision(row) != l.division) processor.setLaneDivision(row, l.division);
        if (processor.getLaneTiming(row) != l.timing) processor.setLaneTiming(row, l.timing);
        if (processor.getLaneSwing(row) != l.swing) processor.setLaneSwing(row, l.swing);
        const int rotation = processor.getLaneRotation(row);
        const bool repeats = isLaneType(row, PnordeLane::Type::noteRepeat);
        if (repeats && PnordeRatchet::pack(processor.getRatchet()) != l.setting) processor.setRatchet(PnordeRatchet::unpack(l.setting));      // v0.24.1: before its cells, they may need UNLOCK
        for (int i = 0; i < maxSteps; ++i)
        {
            const int stored = pnordeRhythmCell(i, begin, l.length, rotation);
            const auto at = static_cast<size_t>(i);
            if (repeats) processor.setRatchetCell(stored, PnordeRatchet::unpackOwn(l.rolls[at]));
            if (row == 0) { if (processor.getStepEnabled(stored) != l.gates[at]) processor.setStepEnabled(stored, l.gates[at]); }
            else if (processor.getLaneValue(row, stored) != l.values[at]) processor.setLaneValue(row, stored, l.values[at]);
            if (processor.getCellProbability(row, stored) != l.chance[at]) processor.setCellProbability(row, stored, l.chance[at]);
            if (processor.getCellRounds(row, stored) != l.rounds[at]) processor.setCellRounds(row, stored, l.rounds[at]);
            if (row == 0 && processor.getStepNudge(stored) != l.nudge[at]) processor.setStepNudge(stored, l.nudge[at]);
            if (!l.hasSecond) continue;
            if (row == 6) processor.setAftertouchGlide(stored, l.second[at]);
            else if (isLaneType(row, PnordeLane::Type::ccMacro)) processor.setCCTransitionMs(row - 7, stored, l.second[at]);
            else if (isLaneType(row, PnordeLane::Type::vibrato)) processor.setVibratoDepth(stored, l.second[at]);
            else processor.setOptionalGlide(row, stored, l.second[at]);
        }
    }
}

// The RHYTHM window (PnordeRhythmPanel.inl).
void PolyrhythmMIDIEditor::showRhythmPanel(int tab)
{
    dismissContainedPanel();                                 // settle an open window before reading the lanes
    const int originalProgram = processor.getSelectedProgram();
    const auto colours = pnordeNormalLaneColours(themes[themeIndex]);
    std::vector<PnordeRhythmPanel::LaneInfo> list;
    for (auto& l : captureRhythmLanes())
    {
        const int row = l.row;
        list.push_back({ std::move(l), laneDisplayName(row), colours[static_cast<size_t>(row)], row == 0 || row == 2 || row == 3 });
    }
    auto content = std::make_unique<PnordeRhythmPanel>(themes[themeIndex], std::move(list), processor.getScale(),
                                                       PnordeRhythm::meterForNumerator(processor.getHostNumerator()));
    auto* raw = content.get();
    if (presetPreferences != nullptr) raw->setFavourites(presetPreferences->getValue("rhythmFavourites").substring(0, PnordeLimits::mostFavouritesText));
    juce::Component::SafePointer<PolyrhythmMIDIEditor> safe(this);
    // v0.17.0 BASS: what the tab needs to know, and what it hands back
    raw->machine = &processor.preview();
    raw->onBassNow = [safe] { return safe != nullptr ? safe->bassNow() : PnordeBassLines::Setting {}; };
    raw->onBassAround = [safe] { return safe != nullptr ? safe->bassAroundNow() : PnordeBassLines::Around {}; };
    raw->onBassBand = [safe](double beats) { return safe != nullptr ? safe->bassBand(beats, PolyrhythmMIDIProcessor::allButTheBass) : PnordeHearLoop::Loop {}; };
    raw->onBassClip = [safe](PnordeHearLoop::Loop tape, double beats) { return safe != nullptr ? safe->writeBassClip(std::move(tape), beats) : juce::File(); };
    raw->bassBeat = [safe] { return safe != nullptr && safe->processor.isHostPlaying() && safe->processor.bassPlays() ? safe->processor.getBassBeat() : -1.0; };
    raw->bassOut = [safe](int note) { return safe != nullptr ? safe->bassKey(note) : note; };
    raw->onBassNote = [safe](int note) { if (safe != nullptr && note >= 0) safe->processor.hearNotes(&note, 1, 96, 0.35); };
    // Opens where you left it. Nothing is written until you change something.
    if (const auto memory = processor.getRhythmMemory(); memory.isNotEmpty()) raw->reopen(memory);
    else
    {   // v0.23.0: a song that never used RHYTHM starts with the genre of its COMPOSITION, and with the RATCHET lane ticked if it is empty
        int genre = -1;
        for (const auto& line : juce::StringArray::fromLines(processor.getCompositionMemory()))
            if (line.startsWith("genre=") && line.substring(6).getIntValue() > 0) genre = juce::jlimit(0, PnordeBand::genreCount - 1, line.substring(6).getIntValue() - 1);
        raw->startWithGenre(genre);
    }
    raw->songKey = processor.getKey();
    if (tab >= 0) raw->setTab(tab);
    raw->showTab();                                          // now it knows whether this song has a BASS lane
    raw->onMemory = [safe](const juce::String& text) { if (safe != nullptr) safe->processor.setRhythmMemory(text); };
    raw->onFavourites = [safe](const juce::String& text)
    { if (safe != nullptr && safe->presetPreferences != nullptr) { safe->presetPreferences->setValue("rhythmFavourites", text); safe->presetPreferences->saveIfNeeded(); } };
    raw->playhead = [safe] { return safe != nullptr && safe->processor.isHostPlaying() ? safe->visibleStepOf(0, safe->processor.getLaneCurrentStep(0)) - safe->processor.getLaneBegin(0) : -1; };
    raw->lanePlayhead = [safe](int row) { return safe != nullptr && safe->processor.isHostPlaying() ? safe->visibleStepOf(row, safe->processor.getLaneCurrentStep(row)) - safe->processor.getLaneBegin(row) : -1; };
    const auto leave = [safe] { juce::MessageManager::callAsync([safe] { if (safe != nullptr) safe->dismissContainedPanel(); }); };
    raw->onWrite = [safe, originalProgram, leave, raw](const std::vector<PnordeRhythm::Lane>& result)
    {
        if (safe == nullptr) return;
        // Another Quick Program is on screen now: these lanes are not its lanes.
        if (safe->processor.getSelectedProgram() != originalProgram) { leave(); return; }
        safe->beginEdit();                                   // closed by dismissContainedPanel(): the whole visit is ONE Undo
        safe->rhythmWritesLine = raw->writesLine();
        safe->writeRhythmLanes(result);
        if (safe->rhythmWritesLine)
        {   // v0.21.0: PITCH plays notes now, so every cell must count, and the chords must not cover them
            auto& proc = safe->processor;
            for (int i = 0; i < juce::jlimit(1, 128, proc.getLaneLength(1)); ++i) if (!proc.getPitchCellEnabled(i)) proc.setPitchCellEnabled(i, true);
            if (proc.getChordLaneShown() && proc.getChordPlayMode() == 0 && proc.getChordPriority()) proc.setChordPlayMode(1);
        }
        safe->syncFromProcessor(true);
    };
    raw->onBass = [safe, originalProgram, leave](const PnordeBassLines::Setting& s)
    {
        if (safe == nullptr) return;
        if (safe->processor.getSelectedProgram() != originalProgram) { leave(); return; }
        safe->beginEdit();
        safe->writeBass(s);
    };
    // v0.21.0 PITCH PLAYS A: what it needs to know, and how a note is called in your key
    raw->bassUp = [safe] { return safe != nullptr ? (safe->processor.getLowPitchAnchor() ? 1 : 0) - safe->processor.getGlobalOctave() : 0; };
    raw->noteName = [safe](int pitchClass) { return safe != nullptr ? juce::String::fromUTF8(safe->laneNames().of(pitchClass).c_str()) : juce::String(); };
    raw->onLearnLine = [safe] { juce::MessageManager::callAsync([safe] { if (safe != nullptr) safe->showLaneLine(); }); };
    raw->onMoveBass = [safe] { juce::MessageManager::callAsync([safe] { if (safe != nullptr) safe->askToMoveBass(); }); };
    raw->onWantChords = [safe] { juce::MessageManager::callAsync([safe] { if (safe != nullptr) safe->showBandPanel(); }); };
    // v0.24.1 DIGITAL HARDCORE: a new RATCHET lane while the window is open
    raw->roomForRatchet = [safe]
    {
        for (int row = 7; safe != nullptr && row < lanes; ++row) if (!safe->processor.isOptionalLaneEnabled(row)) return true;
        return false;
    };
    raw->onAddRatchet = [safe, originalProgram]() -> std::optional<PnordeRhythmPanel::LaneInfo>
    {
        if (safe == nullptr || safe->processor.getSelectedProgram() != originalProgram) return {};
        safe->beginEdit();                                   // the same UNDO step as everything else of this visit
        const int row = safe->processor.addOptionalLane(static_cast<int>(PnordeLane::Type::noteRepeat));
        if (row < 0) return {};
        safe->startRatchetLane(row);
        safe->syncCCVisibility(); safe->resized(); safe->repaint();
        for (auto& l : safe->captureRhythmLanes())
            if (l.row == row) return PnordeRhythmPanel::LaneInfo { std::move(l), safe->laneDisplayName(row), pnordeNormalLaneColours(themes[safe->themeIndex])[static_cast<size_t>(row)], true };
        return {};
    };
    raw->onTakeBack = [safe] { if (safe != nullptr) safe->takeBackEdit(); };
    raw->onClose = leave;
    const int w = raw->getWidth(), h = raw->getHeight();
    openContainedPanel(std::move(content), {(getWidth() - w) / 2, juce::jmax(12, (getHeight() - h) / 2) - 8, w, 1}, [raw] { raw->settle(); });
}

// The one-click ideas. Each is one Undo step.
void PolyrhythmMIDIEditor::quickRhythm(QuickRhythm what, int option)
{
    using namespace PnordeRhythm;
    dismissContainedPanel();
    auto from = captureRhythmLanes();
    if (from.empty()) return;
    const auto seed = static_cast<std::uint32_t>(juce::Random::getSystemRandom().nextInt()) | 1u;   // UI thread, never audio
    Options base;
    base.scale = processor.getScale(); base.meter = meterForNumerator(processor.getHostNumerator());
    std::vector<PnordeRhythm::Lane> out;
    if (what == QuickRhythm::surprise || what == QuickRhythm::newLane)
    {
        Plan plan;
        plan.options = surprise(base, seed);
        plan.swing = style(plan.options.style).swing;
        if (what == QuickRhythm::newLane)
        {
            plan.speed = speedKeep;
            for (auto& l : from) l.selected = l.row == option;
            for (const auto& l : from) if (l.selected) plan.swing = l.swing;      // one new lane keeps its own swing
        }
        out = arrange(plan, from).lanes;
    }
    else if (what == QuickRhythm::varyLane || what == QuickRhythm::varyAll)
        for (auto& l : from)
        {
            l.selected = what == QuickRhythm::varyAll || l.row == option;
            out.push_back(vary(l, what == QuickRhythm::varyAll ? option : 25, base.meter, seed));
        }
    else
    {
        const Clock seq { from.front().division, from.front().timing, from.front().length };
        for (auto& l : from)
        {
            const auto c = clockFor(option, l.row, seq, l.length, seed);
            PnordeRhythm::setLength(l, c.length);
            l.division = c.division; l.timing = c.timing;
            l.selected = false;                              // v0.25.0: only its length and speed change, so a muted lane stays muted
            out.push_back(l);
        }
    }
    beginEdit();
    writeRhythmLanes(out);
    finishEdit();
    syncFromProcessor(true);
}

// The GEN button.
void PolyrhythmMIDIEditor::showGenerateMenu()
{
    juce::PopupMenu menu;
    menu.addSectionHeader("MAKE SOMETHING");
    menu.addItem(1, "RHYTHM...   styles, sliders, hear it live");
    menu.addItem(2, "COMPOSITION...   chords and melodies by genre");
    menu.addItem(4, "BASS LINE...   under your chords");      // v0.21.0: COMPOSITION makes it, for SEQ + PITCH
    menu.addItem(5, "LEARN...   chords, progressions and how to play your song");      // v0.24.0: page LEARN of COMPOSITION
    menu.addSectionHeader("ONE CLICK");
    menu.addItem(3, "Surprise me   (new pattern in every lane)");
    juce::PopupMenu vary, fresh, clock;
    vary.addItem(10, "A little"); vary.addItem(11, "More"); vary.addItem(12, "A lot");
    menu.addSubMenu("Vary what I have", vary);
    for (const auto& l : captureRhythmLanes()) fresh.addItem(100 + l.row, laneDisplayName(l.row));
    menu.addSubMenu("New pattern for one lane", fresh);
    clock.addItem(20, "All together   (same length and speed as SEQ)");
    clock.addItem(21, "Different lengths   (patterns drift apart and meet again)");
    clock.addItem(22, "Half time and double time");
    clock.addItem(23, "Triplets and dotted against straight");
    clock.addItem(24, "Anything goes");
    menu.addSubMenu("New lane lengths and speeds", clock);
    juce::Component::SafePointer<PolyrhythmMIDIEditor> safe(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&randomiseButton), [safe](int id)
    {
        if (safe == nullptr || id == 0) return;
        if (id == 1) safe->showRhythmPanel();
        else if (id == 4) safe->showBassLine();
        else if (id == 5) safe->showLearnPage();
        else if (id == 2) safe->showBandPanel();
        else if (id == 3) safe->quickRhythm(QuickRhythm::surprise, 0);
        else if (id >= 10 && id <= 12) safe->quickRhythm(QuickRhythm::varyAll, id == 10 ? 12 : id == 11 ? 35 : 75);
        else if (id >= 20 && id <= 24) safe->quickRhythm(QuickRhythm::clocks, id - 20);
        else if (id >= 100) safe->quickRhythm(QuickRhythm::newLane, id - 100);
    });
}

// Keyboard commands belong to the focused PNORDE EDITOR, not to a specific
// button. In JUCE, keys that an ordinary child does not handle bubble up to
// its parent; the editor is the common ancestor. PnordeShortcutButton also
// forwards its keys here *before* JUCE's built-in button keys can consume them.
//
// We do not install an application/OS-global keyboard hook. When Ableton or
// another DAW owns focus, this editor never receives its shortcuts.
bool PolyrhythmMIDIEditor::routeEditorShortcut(const juce::KeyPress& key)
{
    // Menus, preference panels, popup editors and their key-recording buttons
    // take precedence over sequence navigation. In particular, pressing "1"
    // while recording a new shortcut must NEVER switch to Quick Program 1.
    if (popupOverlay != nullptr || (guide != nullptr && guide->isVisible()) || noticeOpen()) return false;

    auto* focused = juce::Component::getCurrentlyFocusedComponent();
    if (focused == nullptr) return false;

    // Explicitly verify the focused component is within this editor. This
    // avoids routing keys sent by another plugin window/DAW component.
    bool focusIsOurs = false;
    bool editingTextOrValue = false;
    for (auto* c = focused; c != nullptr; c = c->getParentComponent())
    {
        if (c == this) { focusIsOurs = true; break; }
        // Numeric/text entry, dropdown navigation and value editing must be
        // allowed to consume arrow and number keys without changing PNORDE's
        // visible-step count or active program.
        if (dynamic_cast<juce::TextEditor*>(c) != nullptr ||
            dynamic_cast<juce::ComboBox*>(c) != nullptr ||
            dynamic_cast<juce::Slider*>(c) != nullptr ||
            dynamic_cast<PnordeCaptureButton*>(c) != nullptr)
            editingTextOrValue = true;
    }

    const auto context = !focusIsOurs ? PnordeShortcutScopes::Scope::outsideEditor
                       : editingTextOrValue ? PnordeShortcutScopes::Scope::textEntryOrPopup
                                            : PnordeShortcutScopes::Scope::editor;
    const bool programKeysEnabled = !presetPreferences ||
        presetPreferences->getBoolValue("enableProgramKeys", true);

    for (int a = 0; a < 6; ++a) // 1..4 available; future programs 5..8 stay reserved.
    {
        if (!PnordeShortcutScopes::permits(context, a, programKeysEnabled) ||
            !PnordeUserPreferences::sameShortcut(key, shortcuts[static_cast<size_t>(a)]))
            continue;

        if (a < 2)
        {
            setVisibleSteps(PnordeUIViewport::changedColumns(visibleSteps, a == 0 ? -1 : 1));
        }
        else
        {
            // Use the exact existing select/Undo path as a button click.
            beginEdit(); processor.selectProgram(a - 2); finishEdit();
            syncFromProcessor();
            lastDisplayedProgram = -1;
            refreshProgramButtons();
        }
        // No focus transfer to STEPS or Quick Program buttons: whichever
        // PNORDE widget the user was interacting with remains selected.
        return true;
    }
    return false;
}

// Keyboard shortcuts.
bool PolyrhythmMIDIEditor::keyPressed(const juce::KeyPress& key)
{
    ++keyInputs;
    return routeEditorShortcut(key);
}

// The wheel: scroll the lanes. CTRL = darkness, ALT or sideways = pages.
void PolyrhythmMIDIEditor::mouseWheelMove(const juce::MouseEvent& e,
                                         const juce::MouseWheelDetails& wheel)
{
    if (e.mods.isCommandDown())
    {
        if (std::abs(wheel.deltaY) > 0.0001f)
        {
            const int old = processor.getDarknessPercent();
            const int step = juce::jlimit(1, 8,
                juce::roundToInt(std::abs(wheel.deltaY) * 30.0f));
            processor.setExperimentalLightsEnabled(true);
            processor.setDarknessPercent(juce::jlimit(0, 75,
                old + (wheel.deltaY > 0.0f ? -step : step)));
            repaint();
        }
        return;
    }
    if (e.position.y >= getHeight() * 0.11f && e.position.y < getHeight() * 0.918f)
    {
        if (chordStrip != nullptr) chordStrip->leave(true);             // v0.14.0: another page, another place: the arrows go
        if ((e.mods.isAltDown() && presetPreferences &&
             presetPreferences->getBoolValue("altWheelPages", true) &&
             std::abs(wheel.deltaY) > 0.015f) ||
            std::abs(wheel.deltaX) > 0.015f)
        {
            const float amount = std::abs(wheel.deltaX) > 0.015f
                ? wheel.deltaX : wheel.deltaY;
            if (std::abs(amount) > 0.015f)
                for (int row = 0; row < lanes; ++row)
                    if (rowVisible(row) && e.position.y >= rowTop(row) &&
                        e.position.y < rowTop(row) + getHeight() * 0.100f)
                    {
                        auto& a = lane[row];
                        a.page = juce::jlimit(0, (a.length - 1) / visibleSteps,
                                             a.page + (amount > 0.0f ? -1 : 1));
                        a.displayX = -1.0f;
                        updateButtons(); repaint();
                        return;
                    }
            if (processor.getChordLaneShown() && e.position.y >= chordLaneTop() &&
                e.position.y < chordLaneTop() + getHeight() * 0.100f)
            {
                chordPage = juce::jlimit(0,
                    (processor.getChordLaneLength() - 1) / visibleSteps,
                    chordPage + (amount > 0.0f ? -1 : 1));
                repaint(); return;
            }
            // PROGRAM is a separate row; its pages should also respond
            // to sideways scrolling no matter how many columns are shown.
            if (processor.getProgramLaneEnabled() &&
                e.position.y >= programLaneTop() &&
                e.position.y < programLaneTop() + getHeight() * 0.100f)
            {
                programLanePage = juce::jlimit(0,
                    (processor.getProgramLaneLength() - 1) / visibleSteps,
                    programLanePage + (amount > 0.0f ? -1 : 1));
                repaint();
                return;
            }
            return;
        }
        targetScrollY = juce::jlimit(0.0f, maxScroll(),
                                     targetScrollY - wheel.deltaY * getHeight() * 0.34f);
        scrollbarOpacity = 1.0f;
        return;
    }
    juce::AudioProcessorEditor::mouseWheelMove(e, wheel);
}

// The window closes. The music goes on: it lives in the processor.
PolyrhythmMIDIEditor::~PolyrhythmMIDIEditor()
{
    // Closing the window, in a safe order: stop the 60 Hz refresh first, then
    // close any menu or file dialog still open (they point back at this
    // window), then detach our look-and-feel before it is destroyed.
    PnordeShutdownTrace::note("editor: closing");
    stopTimer();
    screen.reset();            // v0.24.0: no more calls from the screen
    setCachedComponentImage(nullptr); layers = nullptr; themeLookAndFeel.motion = nullptr;
    lookForChanges(true);      // v0.19.0: a change of the last second
    juce::PopupMenu::dismissAllActiveMenus();
    activeFileChooser.reset();
    themeSelect.setLookAndFeel(nullptr);
    tooltipWindow.setLookAndFeel(nullptr);
    if (&juce::LookAndFeel::getDefaultLookAndFeel() == &themeLookAndFeel)
        juce::LookAndFeel::setDefaultLookAndFeel(nullptr);
    setLookAndFeel(nullptr);
    PnordeShutdownTrace::note("editor: closed");
}

// The fine dot pattern behind everything, once per theme.
void PolyrhythmMIDIEditor::rebuildHudTextures()
{
    const auto& t = themes[juce::jlimit(0, themeCount - 1, themeIndex)];
    const bool dark = t.paper.getPerceivedBrightness() < 0.50f;
    // Dot-matrix circuit grid in the work area and fine header scanlines.
    // Pale themes get ink-coloured texture; dark themes get accent light.
    hudDotGrid = PnordeStyle::dotGridTile(dark ? t.teal.withAlpha(0.55f)
                                               : t.ink.withAlpha(0.45f), 14);
    hudScanlines = PnordeStyle::scanlineTile(dark ? juce::Colours::black.withAlpha(0.55f)
                                                  : t.ink.withAlpha(0.35f), 3);
}

// Give every control the colours of the theme.
void PolyrhythmMIDIEditor::applyTheme()
{
    const auto& t = themes[themeIndex];
    if (auto* card = dynamic_cast<PnordeNotice*>(notice.get())) card->setTheme(t);
    refreshSequenceDrag();   // v0.9.9
    vibes.setPalette({ t.coral, t.blue, t.sage, t.lavender,
                       t.amber, t.teal, t.pink, t.cyan });
    {
        const auto normal = pnordeNormalLaneColours(t);
        std::array<juce::Colour, PnordeHppd::laneSources> lights {};
        for (int row = 0; row < 21; ++row) lights[static_cast<size_t>(row)] = normal[static_cast<size_t>(row)];
        lights[21] = PnordeLaneVisual::accent(t, true);
        vibes.setLaneColours(lights);
        hppdButton.setPalette(t.paper, t.ink, t.teal, t.coral);
    }
    themeLookAndFeel.setHudPalette(t.paper, t.ink, t.teal);
    PnordeStyle::surface() = t.paper; // contrast checks resolve translucent fills on it
    rebuildHudTextures();
    const bool dark = t.paper.getPerceivedBrightness() < 0.50f;
    const auto tooltipBackground = dark ? juce::Colour(0xff24334A) : juce::Colour(0xfffff4db);
    const auto tooltipText = dark ? juce::Colour(0xfff7f1ea) : juce::Colour(0xff20283A);
    tooltipWindow.setColour(juce::TooltipWindow::backgroundColourId, tooltipBackground);
    tooltipWindow.setColour(juce::TooltipWindow::textColourId, tooltipText);
    tooltipWindow.setColour(juce::TooltipWindow::outlineColourId, t.teal);
    // Ensures the standard tooltip is drawn as a fully opaque foreground window.
    tooltipWindow.setOpaque(true);
    // Brighter but steady controls. Unlike the lane rail, these never pulse.
    // Backlit controls are brighter than v0.5.5 but remain STATIC.
    // A moderate blend raises dark-theme background luminance without
    // sacrificing legibility of the light foreground text.
    const auto controlBg = dark ? t.cream.interpolatedWith(t.ink, 0.33f) : t.cream;
    const auto controlInk = t.ink;
    // v0.11.0: JUCE rebuilds a drop-down or text box after EVERY setColour().
    // Handing over the whole set at once makes the window open far faster.
    const auto paint = [](juce::Component& target, std::initializer_list<std::pair<int, juce::Colour>> colours)
    {
        juce::Component set;
        for (const auto& c : colours) set.setColour(c.first, c.second);
        set.copyAllExplicitColoursTo(target);
        // v0.23.1: new colours make JUCE forget the readable text colour of a menu; laying it out again brings it back.
        if (auto* menu = dynamic_cast<juce::ComboBox*>(&target)) menu->resized();
    };
    for (auto* box : std::array<juce::ComboBox*, 4>{ { &keySelect, &scaleSelect, &globalClockSelect, &bendRangeSelect } })
        paint(*box, { { juce::ComboBox::backgroundColourId, controlBg }, { juce::ComboBox::textColourId, controlInk },
                      { juce::ComboBox::arrowColourId, controlInk } });
    for (auto* dial : { &octaveDial, &keyDial, &scaleDial, &globalClockDial })
        dial->setPalette(t.paper, t.ink, t.teal);
    programClockDial.setPalette(t.paper, controlInk, t.lavender);
    programTimingDial.setPalette(t.paper, controlInk, t.lavender);
    chordClockDial.setPalette(t.paper, controlInk, PnordeLaneVisual::accent(t, true));
    chordTimingDial.setPalette(t.paper, controlInk, PnordeLaneVisual::accent(t, true));
    chordFader.setPalette(t.paper, t.ink, PnordeLaneVisual::accent(t, true));
    strumClockDial.setPalette(t.paper, controlInk, PnordeLaneVisual::strum(t, false));
    strumTimingDial.setPalette(t.paper, controlInk, PnordeLaneVisual::strum(t, false));
    const auto laneColours = pnordeNormalLaneColours(t);
    for (int row = 0; row < lanes; ++row)
    {
        laneNameEditors[row].setEditingTextColour(
            laneColours[row].brighter(dark ? 0.85f : 0.12f));
        paint(laneNameEditors[row], { { juce::TextEditor::backgroundColourId, juce::Colours::transparentBlack },
            { juce::TextEditor::highlightColourId, laneColours[row].withAlpha(0.32f) },
            { juce::TextEditor::focusedOutlineColourId, t.teal } });
        clockDials[row].setPalette(t.paper, controlInk, laneColours[row]);
        timingDials[row].setPalette(t.paper, controlInk, laneColours[row]);
        for (auto* box : std::array<juce::ComboBox*, 2>{ { &divisions[row], &timings[row] } })
            paint(*box, { { juce::ComboBox::backgroundColourId, controlBg }, { juce::ComboBox::textColourId, controlInk },
                { juce::ComboBox::arrowColourId, controlInk }, { juce::ComboBox::outlineColourId, t.ink.withAlpha(dark ? 0.60f : 0.33f) } });
        for (auto* button : {&prev[row], &next[row]})
        {
            button->setColour(juce::TextButton::buttonColourId,
                dark ? t.cream.interpolatedWith(t.ink, 0.16f) : t.paper);
            button->setColour(juce::TextButton::buttonOnColourId, laneColours[row]);
            button->setColour(juce::TextButton::textColourOffId,
                dark ? laneColours[row].brighter(0.85f) : laneColours[row].darker(0.20f));
        }
        addPage[row].setColour(juce::TextButton::buttonColourId, dark ? t.sage.interpolatedWith(t.ink, 0.30f) : t.sage.withAlpha(0.18f));
        addPage[row].setColour(juce::TextButton::buttonOnColourId, t.sage);
        addPage[row].setColour(juce::TextButton::textColourOffId, dark ? t.sage.brighter(0.95f) : t.sage.darker(0.28f));
        removePage[row].setColour(juce::TextButton::buttonColourId, dark ? t.coral.interpolatedWith(t.ink, 0.34f) : t.coral.withAlpha(0.16f));
        removePage[row].setColour(juce::TextButton::buttonOnColourId, t.coral);
        removePage[row].setColour(juce::TextButton::textColourOffId, dark ? t.coral.brighter(0.95f) : t.coral.darker(0.22f));
        removePage[row].setWarning(true);
    }
    deleteChord.setColour(juce::TextButton::buttonColourId, controlBg);
    deleteChord.setColour(juce::TextButton::textColourOffId, dark ? t.ink : t.coral);
    colourMutateControls(controlBg);                       // v0.25.0
    for (int slot = 0; slot < optionalLanes; ++slot)
    {
        for (juce::ComboBox* cb : std::array<juce::ComboBox*, 2>{ { &ccSelect[slot], &laneTypeSelect[slot] } })
            paint(*cb, { { juce::ComboBox::backgroundColourId, controlBg }, { juce::ComboBox::textColourId, t.ink },
                { juce::ComboBox::arrowColourId, t.ink }, { juce::ComboBox::outlineColourId, t.ink.withAlpha(dark ? 0.60f : 0.33f) } });
        paint(learnCC[slot], { { juce::TextButton::buttonColourId, controlBg }, { juce::TextButton::textColourOffId, t.ink },
            { juce::TextButton::buttonOnColourId, t.teal }, { juce::TextButton::textColourOnId, PnordeStyle::readableOn(t.teal, juce::Colours::white) } });
        paint(cableCC[slot], { { juce::TextButton::buttonColourId, controlBg }, { juce::TextButton::textColourOffId, t.ink },
            { juce::TextButton::buttonOnColourId, t.coral }, { juce::TextButton::textColourOnId, PnordeStyle::readableOn(t.coral, juce::Colours::white) } });
        deleteCC[slot].setColour(juce::TextButton::buttonColourId, controlBg);
        deleteCC[slot].setColour(juce::TextButton::textColourOffId, dark ? t.ink : t.coral);
        auto& editor = ccLabelEditors[slot];
        paint(editor, { { juce::TextEditor::backgroundColourId, juce::Colours::transparentBlack },
            { juce::TextEditor::textColourId, laneColours[slot+7].brighter(dark ? 0.72f : 0.12f) },
            { juce::TextEditor::highlightedTextColourId, laneColours[slot+7].brighter(dark ? 0.72f : 0.12f) },
            { juce::TextEditor::focusedOutlineColourId, t.teal },
            { juce::TextEditor::highlightColourId, t.teal.withAlpha(0.28f) } });
    }
    const bool highDarkness = processor.getExperimentalLightsEnabled() && processor.getDarknessPercent() >= 35;
    for (int row = 0; row < lanes; ++row)
    {
        if (highDarkness)
        {
            for (auto* button : { &prev[row], &next[row] })
            {
                button->setColour(juce::TextButton::buttonColourId, laneColours[row].brighter(0.30f));
                button->setColour(juce::TextButton::textColourOffId, juce::Colours::white);
            }
            addPage[row].setColour(juce::TextButton::buttonColourId, t.sage.brighter(0.35f));
            addPage[row].setColour(juce::TextButton::textColourOffId, juce::Colours::white);
            removePage[row].setColour(juce::TextButton::buttonColourId, t.coral.brighter(0.35f));
            removePage[row].setColour(juce::TextButton::textColourOffId, juce::Colours::white);
        }
    }
    globalReverseButton.setColour(juce::TextButton::buttonColourId,
        processor.getGlobalReverse() ? t.coral.brighter(0.28f) : t.paper);
    globalReverseButton.setColour(juce::TextButton::textColourOffId, t.ink);
    addCCButton.setColour(juce::TextButton::buttonColourId, t.teal);
    addCCButton.setColour(juce::TextButton::textColourOffId, t.ink);
    stepsToolbar.setPalette(t.paper, t.ink);
    for (auto* b : std::array<juce::TextButton*, 13>{ {
        &columnsPrevious, &columnsDisplay, &columnsNext,
        &savePresetButton, &loadPresetButton, &presetFolderButton,
                     &playButton, &resetButton,
        &randomiseButton, &settingsButton, &helpButton, &undoButton, &redoButton } })
    {
        b->setColour(juce::TextButton::buttonColourId, t.paper);
        b->setColour(juce::TextButton::textColourOffId, t.ink);
    }
    tintHelpButton();
    // In light palettes the turquoise text was too pale. Prefer true
    // contrasting ink; dark palettes retain the bright accent colour.
    manualTempoToggle.setColour(juce::ToggleButton::textColourId,
                                 dark ? t.teal : t.ink);
    manualTempoToggle.setColour(juce::ToggleButton::tickColourId, t.teal);
    manualTempoInput.setColour(juce::TextEditor::backgroundColourId,
                               dark ? t.cream.interpolatedWith(t.ink, 0.25f) : t.cream);
    manualTempoInput.setColour(juce::TextEditor::textColourId,
                               dark ? t.ink : t.ink);
    manualTempoInput.setColour(juce::TextEditor::highlightedTextColourId,
                               dark ? t.paper : juce::Colours::white);
    // The blinking text cursor is a JUCE CaretComponent.
    // TextEditor has no caretColourId; use CaretComponent's colour ID.
    manualTempoInput.setColour(juce::CaretComponent::caretColourId, t.ink);
    manualTempoInput.setColour(juce::TextEditor::outlineColourId, t.teal.withAlpha(0.45f));
    // v0.7.8: setColour only affects NEW text; re-colour what is already there.
    manualTempoInput.applyColourToAllText(PnordeStyle::readableOn(
        manualTempoInput.findColour(juce::TextEditor::backgroundColourId), t.ink), true);
    manualTempoInput.applyFontToAllText(PnordeFonts::mono(13.0f, true), true);
    manualTempoInput.setJustification(juce::Justification::centred);
    darknessSlider.setColour(juce::Slider::backgroundColourId, dark ? t.ink.withAlpha(0.28f) : t.teal.withAlpha(0.18f));
    darknessSlider.setColour(juce::Slider::trackColourId, t.teal);
    darknessSlider.setColour(juce::Slider::thumbColourId, t.paper);
    darknessSlider.setColour(juce::Slider::textBoxTextColourId, t.ink);
    darknessSlider.setColour(juce::Slider::textBoxOutlineColourId, t.teal.withAlpha(0.45f));
    darknessSlider.setColour(juce::Slider::textBoxBackgroundColourId, controlBg);
    darknessMeter.setPalette(t.paper, t.ink, t.teal);
    midiOutputSelect.setColour(juce::ComboBox::backgroundColourId, t.paper);
    midiOutputSelect.setColour(juce::ComboBox::textColourId, t.ink);
    midiOutputSelect.setColour(juce::ComboBox::arrowColourId, t.ink);
    midiOutputSelect.setColour(juce::ComboBox::outlineColourId, t.teal);
    for (const int id : { juce::TextButton::buttonColourId, juce::TextButton::textColourOffId }) cableChannelButton.setColour(id, savePresetButton.findColour(id));
    // v0.7.9: R matches every other footer button (it was a solid teal block).
    refreshMidiOutputs.setColour(juce::TextButton::buttonColourId,
        savePresetButton.findColour(juce::TextButton::buttonColourId));
    refreshMidiOutputs.setColour(juce::TextButton::textColourOffId,
        savePresetButton.findColour(juce::TextButton::textColourOffId));
    syncKeysButton();
    syncStopButton();
    syncPlayButtons();                                       // v0.25.1
    colourFooterButton(randomiseButton, making, false, t.coral);
    outputSelect.setColour(juce::ComboBox::backgroundColourId, savePresetButton.findColour(juce::TextButton::buttonColourId));
    outputSelect.setColour(juce::ComboBox::textColourId, savePresetButton.findColour(juce::TextButton::textColourOffId));
    outputSelect.setColour(juce::ComboBox::arrowColourId, t.ink);
    outputSelect.setColour(juce::ComboBox::outlineColourId, t.teal);
    syncOutputControls();
    themeSelect.setColour(juce::ComboBox::backgroundColourId, t.paper);
    themeSelect.setColour(juce::ComboBox::textColourId, t.ink);
    themeSelect.setColour(juce::ComboBox::arrowColourId, t.ink);
    themeSelect.setColour(juce::ComboBox::outlineColourId, t.teal);
    settingsButton.setColour(juce::TextButton::buttonColourId, t.paper);
    settingsButton.setColour(juce::TextButton::textColourOffId, t.ink);
    programClockDial.setVisible(processor.getProgramLaneEnabled());
    programTimingDial.setVisible(processor.getProgramLaneEnabled());
    chordClockDial.setVisible(processor.getChordLaneShown());
    chordTimingDial.setVisible(processor.getChordLaneShown());
    refreshChordFader();
    strumClockDial.setVisible(strumStripVisible() && !processor.getStrumLinked());
    strumTimingDial.setVisible(strumStripVisible() && !processor.getStrumLinked());
    refreshMacroPlaceholders();
    syncLaneNames();
    themeSelect.repaint();
    repaint();
}

// ============================================================================
// v0.7.7 cybernetic HUD LookAndFeel. Shapes and light only: per-control
// colours still come from applyTheme(), so every palette keeps its identity.
// ============================================================================
namespace
{
// The theme menu draws its entries in their own colours.
bool pnordeIsThemePicker(const juce::Component& c)
{
    return static_cast<bool>(c.getProperties().getWithDefault("pnordeThemePicker", false));
}
}

// A drop-down field.
void PnordeThemeLookAndFeel::drawComboBox(juce::Graphics& g, int width, int height,
                                          bool down, int, int, int, int, juce::ComboBox& box)
{
    if (pnordeIsThemePicker(box))
    {
        // Theme picker: the swatch preview IS its content, now in a HUD frame.
        const auto& t = themes[juce::jlimit(0, themeCount - 1, box.getSelectedId() - 1)];
        const auto r = juce::Rectangle<float>(0.0f, 0.0f, (float) width, (float) height).reduced(0.5f);
        const auto shape = PnordeStyle::chamfer(r, PnordeStyle::controlCut);
        g.setColour(t.paper);
        g.fillPath(shape);
        const float hot = lit(box, box.isMouseOver(true) || down);
        g.setColour(t.teal.withAlpha(0.75f + 0.25f * hot));
        g.strokePath(shape, juce::PathStrokeType(1.0f + 0.5f * hot));
        const float rr = height * 0.27f;
        juce::ColourGradient grad(t.paper, 10.0f - rr, height * 0.5f - rr,
                                  t.cream, 10.0f + rr, height * 0.5f + rr, false);
        grad.addColour(0.5, t.middle);
        g.setGradientFill(grad);
        g.fillEllipse(10.0f - rr, height * 0.5f - rr, rr * 2, rr * 2);
        g.setColour(t.ink.withAlpha(0.5f));
        g.drawEllipse(10.0f - rr, height * 0.5f - rr, rr * 2, rr * 2, 0.8f);
        juce::Path chevron;
        chevron.startNewSubPath(width - 14.0f, height * 0.42f);
        chevron.lineTo(width - 10.0f, height * 0.60f);
        chevron.lineTo(width - 6.0f, height * 0.42f);
        if (width >= 100)                      // v0.24.0: the colours of three lanes, as in the menu
        {
            const juce::Colour chips[] { t.coral, t.teal, t.lavender };
            for (int c = 0; c < 3; ++c) { g.setColour(chips[c]); g.fillRect(23.0f + static_cast<float>(c) * 5.0f, height * 0.30f, 3.0f, height * 0.40f); }
        }
        g.setColour(t.ink);
        g.strokePath(chevron, juce::PathStrokeType(1.5f));
        return;
    }
    const auto bg = box.findColour(juce::ComboBox::backgroundColourId);
    const auto fg = PnordeStyle::readableOn(bg, box.findColour(juce::ComboBox::arrowColourId));   // v0.11.0: also on light themes
    auto edge = box.findColour(juce::ComboBox::outlineColourId);
    if (edge.getAlpha() == 0) edge = fg.withAlpha(0.35f);
    const float hot = lit(box, box.isMouseOver(true) || down);              // v0.24.0: 0 ... 1, it lights up and fades
    const auto r = juce::Rectangle<float>(0.0f, 0.0f, (float) width, (float) height).reduced(0.5f);
    const float cut = juce::jmin(PnordeStyle::controlCut, height * 0.28f);
    const auto shape = PnordeStyle::chamfer(r, cut);
    juce::ColourGradient fill(bg.brighter(0.05f + 0.05f * hot), 0.0f, 0.0f,
                              bg.darker(0.07f), 0.0f, (float) height, false);
    g.setGradientFill(fill);
    g.fillPath(shape);
    g.setColour(between(edge, hudAccent.withAlpha(0.85f), hot));
    g.strokePath(shape, juce::PathStrokeType(1.0f + 0.3f * hot));
    // Thin accent rail on the left edge: the "active field" marker.
    g.setColour(hudAccent.withAlpha(box.isEnabled() ? 0.55f + 0.40f * hot : 0.20f));
    g.fillRect(r.getX() + 1.0f, r.getY() + cut, 2.0f, r.getHeight() - cut * 2.0f);
    if (box.isEnabled() && width > 24)
    {
        juce::Path chevron;
        const float cx = width - 10.0f, cy = height * 0.5f;
        chevron.startNewSubPath(cx - 4.0f, cy - 2.0f);
        chevron.lineTo(cx, cy + 2.5f);
        chevron.lineTo(cx + 4.0f, cy - 2.0f);
        g.setColour(fg.withAlpha(0.80f + 0.20f * hot));
        g.strokePath(chevron, juce::PathStrokeType(1.5f, juce::PathStrokeType::mitered,
                                                   juce::PathStrokeType::square));
    }
}

// Where its text sits.
void PnordeThemeLookAndFeel::positionComboBoxText(juce::ComboBox& box, juce::Label& label)
{
    if (pnordeIsThemePicker(box))
    {
        const int left = box.getWidth() >= 100 ? 42 : 24;
        label.setBounds(left, 1, juce::jmax(0, box.getWidth() - 17 - left), box.getHeight() - 2);
        label.setFont(font(juce::jmax(12.0f, box.getHeight() * 0.44f)));
        return;
    }
    const int arrow = box.getWidth() > 24 ? 18 : 0;
    label.setBounds(7, 1, juce::jmax(1, box.getWidth() - 7 - arrow), box.getHeight() - 2);
    label.setFont(getComboBoxFont(box));
    // v0.7.8: readable on the combo's own background in every theme.
    label.setColour(juce::Label::textColourId,
        PnordeStyle::readableOn(box.findColour(juce::ComboBox::backgroundColourId),
                                box.findColour(juce::ComboBox::textColourId)));
}

// Its font.
juce::Font PnordeThemeLookAndFeel::getComboBoxFont(juce::ComboBox& box)
{
    if (PnordeAccess::now().bigText) return font(juce::jlimit(10.0f, 17.0f, box.getHeight() * 0.60f), true);
    return font(juce::jlimit(10.0f, 15.0f, box.getHeight() * 0.48f), true);
}

// The background of a menu.
void PnordeThemeLookAndFeel::drawPopupMenuBackground(juce::Graphics& g, int width, int height)
{
    const auto base = juce::Colour(0xff0d1118);
    g.fillAll(base);
    juce::ColourGradient sheen(hudAccent.withAlpha(0.07f), 0.0f, 0.0f,
                               juce::Colours::transparentBlack, 0.0f, height * 0.35f, false);
    g.setGradientFill(sheen);
    g.fillRect(0, 0, width, height);
    const auto r = juce::Rectangle<float>(0.0f, 0.0f, (float) width, (float) height).reduced(0.5f);
    g.setColour(hudAccent.withAlpha(0.35f));
    g.drawRect(r, 1.0f);
    PnordeStyle::brackets(g, r, hudAccent.withAlpha(0.95f), 9.0f, 1.5f);
}

// All text uses the embedded fonts (PnordeFonts.cpp).
juce::Typeface::Ptr PnordeThemeLookAndFeel::getTypefaceForFont(const juce::Font& f)
{
    if (f.getTypefaceName() == juce::Font::getDefaultSansSerifFontName())
        if (auto face = PnordeFonts::uiTypeface(f.isBold() ? PnordeFonts::Weight::semiBold
                                                           : PnordeFonts::Weight::medium))
            return face;
    return juce::LookAndFeel_V4::getTypefaceForFont(f);
}

// The number beside a slider.
juce::Label* PnordeThemeLookAndFeel::createSliderTextBox(juce::Slider& slider)
{
    auto* label = juce::LookAndFeel_V4::createSliderTextBox(slider);
    label->setFont(font(13.0f, true)); label->setMinimumHorizontalScale(0.75f);
    return label;
}

// The font of menus.
juce::Font PnordeThemeLookAndFeel::getPopupMenuFont()
{
    return font(PnordeAccess::now().bigText ? 18.5f : 15.0f);
}

// One line of a menu.
void PnordeThemeLookAndFeel::drawPopupMenuItem(juce::Graphics& g, const juce::Rectangle<int>& area,
        bool isSeparator, bool isActive, bool isHighlighted, bool isTicked, bool hasSubMenu,
        const juce::String& text, const juce::String& shortcutKeyText,
        const juce::Drawable* icon, const juce::Colour* textColour)
{
    int index = -1;
    for (int i = 0; i < themeCount; ++i)
        if (text == themes[i].name) { index = i; break; }
    if (isSeparator)
    {
        const auto y = (float) area.getCentreY();
        g.setColour(hudAccent.withAlpha(0.28f));
        g.fillRect((float) area.getX() + 10.0f, y, (float) area.getWidth() - 20.0f, 1.0f);
        return;
    }
    if (isHighlighted && isActive)
    {
        g.setColour(hudAccent.withAlpha(0.16f));
        g.fillRect(area.reduced(2, 1));
        g.setColour(hudAccent);
        g.fillRect(area.getX() + 2, area.getY() + 3, 2, area.getHeight() - 6);
    }
    auto content = area.withTrimmedLeft(14).withTrimmedRight(14);
    if (index >= 0)
    {
        const auto& t = themes[index];
        const float d = juce::jmin(18.0f, area.getHeight() - 9.0f);
        const float x = area.getX() + 13.0f, y = area.getCentreY() - d * 0.5f;
        juce::ColourGradient grad(t.paper, x, y, t.cream, x + d, y + d, false);
        grad.addColour(0.5, t.middle);
        g.setGradientFill(grad);
        g.fillRect(x, y, d, d);
        // Three lane-colour chips: a preview of the palette, not just its paper.
        const juce::Colour chips[] { t.coral, t.teal, t.lavender };
        for (int c = 0; c < 3; ++c)
        {
            g.setColour(chips[c]);
            g.fillRect(x + d + 4.0f + c * 5.0f, y + 2.0f, 3.0f, d - 4.0f);
        }
        g.setColour(juce::Colours::white.withAlpha(0.35f));
        g.drawRect(x, y, d, d, 1.0f);
        content = area.withTrimmedLeft(juce::roundToInt(d + 34.0f)).withTrimmedRight(14);
    }
    else if (icon != nullptr)
    {
        icon->drawWithin(g, area.withWidth(area.getHeight()).reduced(5).toFloat(),
                         juce::RectanglePlacement::centred, 1.0f);
        content = area.withTrimmedLeft(area.getHeight() + 6).withTrimmedRight(14);
    }
    const auto baseText = textColour != nullptr ? *textColour : juce::Colour(0xffe6edf5);
    g.setColour(isActive ? (isHighlighted ? juce::Colours::white : baseText)
                         : baseText.withAlpha(0.38f));
    g.setFont(getPopupMenuFont());
    PnordeText::fitted(g, text, content, juce::Justification::centredLeft, 1);
    if (shortcutKeyText.isNotEmpty())
    {
        g.setColour(baseText.withAlpha(0.50f));
        g.setFont(PnordeStyle::numeric(12.0f, false));
        PnordeText::draw(g, shortcutKeyText, content, juce::Justification::centredRight, true);
    }
    if (hasSubMenu)
    {
        juce::Path chevron;
        const float cx = area.getRight() - 9.0f, cy = (float) area.getCentreY();
        chevron.startNewSubPath(cx - 2.5f, cy - 4.0f);
        chevron.lineTo(cx + 1.5f, cy);
        chevron.lineTo(cx - 2.5f, cy + 4.0f);
        g.setColour(baseText.withAlpha(0.8f));
        g.strokePath(chevron, juce::PathStrokeType(1.4f));
    }
    if (isTicked)
    {
        // Square LED rather than a check glyph.
        const float s = 6.0f;
        const float x = area.getRight() - (hasSubMenu ? 24.0f : 15.0f), y = area.getCentreY() - s * 0.5f;
        g.setColour(hudAccent.withAlpha(0.30f));
        g.fillRect(x - 2.0f, y - 2.0f, s + 4.0f, s + 4.0f);
        g.setColour(hudAccent.interpolatedWith(juce::Colours::white, 0.35f));
        g.fillRect(x, y, s, s);
    }
}

#include "PnordeFooter.inl"

// A button with cut corners.
void PnordeThemeLookAndFeel::drawButtonBackground(juce::Graphics& g, juce::Button& button,
        const juce::Colour& background, bool highlighted, bool down)
{
    const auto bounds = button.getLocalBounds().toFloat().reduced(0.5f);
    if (bounds.getWidth() < 3.0f || bounds.getHeight() < 3.0f) return;
    const bool enabled = button.isEnabled();
    const bool on = button.getToggleState();
    const auto base = (on ? button.findColour(juce::TextButton::buttonOnColourId) : background)
                          .withMultipliedAlpha(enabled ? 1.0f : 0.55f);
    if (PnordeGraphics::retro())
    {   // v1.0.0 TOASTER: a plain block with a light and a dark edge. Pressed or switched on, the light comes from below.
        const auto block = button.getLocalBounds();
        const bool inside = down || on;
        const auto light = base.interpolatedWith(juce::Colours::white, highlighted ? 0.75f : 0.45f), dark = base.interpolatedWith(juce::Colours::black, 0.65f);
        g.setColour(base); g.fillRect(block);
        g.setColour(inside ? dark : light); g.fillRect(block.withHeight(1)); g.fillRect(block.withWidth(1));
        g.setColour(inside ? light : dark); g.fillRect(block.withTop(block.getBottom() - 1)); g.fillRect(block.withLeft(block.getRight() - 1));
        return;
    }
    const float cut = juce::jmin(PnordeStyle::controlCut, bounds.getHeight() * 0.30f);
    // Square-off the corners that face a neighbour in a connected button group.
    const bool flatLeft = button.isConnectedOnLeft(), flatRight = button.isConnectedOnRight();
    const auto shape = PnordeStyle::chamfer(bounds, cut, !flatLeft, false, !flatRight, false);
    // v0.24.0: hot and held go from 0 to 1 and back, they do not switch
    const float hot = lit(button, highlighted), held = motion != nullptr ? motion->ease(button, PnordeMotion::pressed, down ? 1.0f : 0.0f) : down ? 1.0f : 0.0f;
    const float lift = 0.04f + 0.08f * hot - (0.10f + 0.08f * hot) * held;
    juce::ColourGradient fill(base.brighter(juce::jmax(0.0f, lift)), 0.0f, bounds.getY(),
                              base.darker(0.06f + 0.08f * held), 0.0f, bounds.getBottom(), false);
    g.setGradientFill(fill);
    g.fillPath(shape);
    // 1px top sheen: the "glass" highlight.
    if (held < 1.0f && bounds.getWidth() > cut * 2.0f + 2.0f)
    {
        g.setColour(juce::Colours::white.withAlpha((0.09f + 0.07f * hot) * (1.0f - held)));
        g.fillRect(bounds.getX() + cut, bounds.getY() + 1.0f,
                   bounds.getWidth() - cut * 2.0f, 1.0f);
    }
    const auto text = button.findColour(juce::TextButton::textColourOffId);
    const auto edge = between(text.withAlpha(0.30f), hudAccent.interpolatedWith(text, 0.25f), on ? 1.0f : hot);
    g.setColour(edge.withMultipliedAlpha(enabled ? 1.0f : 0.5f));
    g.strokePath(shape, juce::PathStrokeType(1.0f + 0.3f * hot));
    // With movement on, the brackets are not part of the button: they glide from one to the next (PnordeCursor).
    if (highlighted && enabled && bounds.getHeight() >= 16.0f && !(motion != nullptr && motion->on && PnordeMoves::of(button) != nullptr))
        PnordeStyle::brackets(g, bounds.expanded(1.5f), hudAccent.withAlpha(0.75f),
                              juce::jmin(7.0f, bounds.getHeight() * 0.35f), 1.2f);
}

// The text of a button; it gets smaller before it is cut off.
void PnordeThemeLookAndFeel::drawButtonText(juce::Graphics& g, juce::TextButton& button,
                                            bool, bool down)
{
    const bool on = button.getToggleState();
    const auto background = button.findColour(on ? juce::TextButton::buttonOnColourId
                                                 : juce::TextButton::buttonColourId);
    const auto wanted = button.findColour(on ? juce::TextButton::textColourOnId
                                             : juce::TextButton::textColourOffId);
    const auto text = PnordeStyle::readableOn(background, wanted);
    const auto words = text.withMultipliedAlpha(button.isEnabled() ? 1.0f : 0.45f);
    const auto place = pnordePaintIcon(g, button, words, background, down);      // v0.25.1: some buttons have an icon
    if (place.isEmpty()) return;
    g.setColour(words);
    auto f = getTextButtonFont(button, button.getHeight());
    if (place != button.getLocalBounds())
    {   // beside the icon: KEYS, the biggest word of the row
        if (button.getWidth() > 130) f.setHeight(17.0f);
        if (const float wide = juce::GlyphArrangement::getStringWidth(f, button.getButtonText()); wide > static_cast<float>(place.getWidth())) f.setHeight(juce::jmax(9.0f, f.getHeight() * static_cast<float>(place.getWidth()) / wide));
        g.setFont(f);
        PnordeText::fitted(g, button.getButtonText(), place.translated(0, down ? 1 : 0), juce::Justification::centred, 2, 0.85f);
        return;
    }
    const int yIndent = juce::jmin(4, button.proportionOfHeight(0.3f));
    int pad = juce::jmin(juce::roundToInt(f.getHeight() * 0.6f), button.getHeight() / 2);
    // v0.17.0: in a tall window the buttons get taller, but UNDO and the program numbers stay narrow. A word that
    // does not fit gets the room at the sides first, then smaller letters (it used to become "UN...").
    float word = 0.0f;
    for (const auto& w : juce::StringArray::fromTokens(button.getButtonText(), " ", "")) word = juce::jmax(word, juce::GlyphArrangement::getStringWidth(f, w));
    if (word > static_cast<float>(button.getWidth() - 2 * pad))
    {
        pad = juce::jmin(pad, 3);
        if (const float room = static_cast<float>(button.getWidth() - 2 * pad - 1); room > 4.0f && word > room) f.setHeight(juce::jmax(8.0f, f.getHeight() * room / word));
    }
    g.setFont(f);
    const int leftIndent = button.isConnectedOnLeft() ? 4 : pad;
    const int rightIndent = button.isConnectedOnRight() ? 4 : pad;
    const int textWidth = button.getWidth() - leftIndent - rightIndent;
    if (textWidth > 0)
        PnordeText::fitted(g, button.getButtonText(), leftIndent, yIndent + (down ? 1 : 0), textWidth,
                         button.getHeight() - yIndent * 2, juce::Justification::centred, 2, 0.85f);
}

// The font of buttons.
juce::Font PnordeThemeLookAndFeel::getTextButtonFont(juce::TextButton&, int buttonHeight)
{
    auto f = font(juce::jlimit(9.0f, 15.0f, buttonHeight * 0.50f), true);
    f.setExtraKerningFactor(0.04f);
    return f;
}

// A check box with text.
void PnordeThemeLookAndFeel::drawToggleButton(juce::Graphics& g, juce::ToggleButton& button,
                                              bool highlighted, bool down)
{
    // v0.7.8: same caption font as the rest of the UI and a label that stays
    // readable on the theme surface (light or dark).
    const float box = juce::jmin(16.0f, button.getHeight() * 0.62f);
    drawTickBox(g, button, 4.0f, (button.getHeight() - box) * 0.5f, box, box,
                button.getToggleState(), button.isEnabled(), highlighted, down);
    const bool darkPanel = button.getProperties().contains("darkPanel");
    const auto text = darkPanel ? juce::Colours::white : PnordeStyle::readableOn(hudPaper,
        button.findColour(juce::ToggleButton::textColourId), 4.0f);
    g.setColour(text.withMultipliedAlpha(button.isEnabled() ? 1.0f : 0.5f));
    g.setFont(font(juce::jlimit(10.0f, 14.0f, button.getHeight() * 0.46f), true));
    const int textX = juce::roundToInt(box + 10.0f);
    PnordeText::fitted(g, button.getButtonText(), textX, 0, juce::jmax(1, button.getWidth() - textX - 2),
                     button.getHeight(), juce::Justification::centredLeft, 2, 0.85f);
}

// The box itself.
void PnordeThemeLookAndFeel::drawTickBox(juce::Graphics& g, juce::Component& component,
        float x, float y, float w, float h, bool ticked, bool enabled,
        bool highlighted, bool)
{
    const auto tick = component.findColour(juce::ToggleButton::tickColourId);
    const float s = juce::jmin(w, h) * 0.86f;
    const auto box = juce::Rectangle<float>(x + (w - s) * 0.5f, y + (h - s) * 0.5f, s, s);
    g.setColour(tick.withAlpha(enabled ? 0.70f + 0.25f * lit(component, highlighted) : 0.30f));
    g.drawRect(box, 1.2f);
    // v0.24.0: the light grows out of the middle and shrinks back
    if (const float on = motion != nullptr ? motion->ease(component, PnordeMotion::switchedOn, ticked ? 1.0f : 0.0f, true) : ticked ? 1.0f : 0.0f; on > 0.0f)
    {
        // LED square with a soft halo instead of a check mark.
        const auto led = box.reduced(s * (0.50f - 0.26f * on));
        g.setColour(tick.withAlpha(0.28f * on));
        g.fillRect(led.expanded(2.0f));
        g.setColour(tick.interpolatedWith(juce::Colours::white, 0.30f)
                        .withAlpha(enabled ? 1.0f : 0.45f));
        g.fillRect(led);
    }
}

// A slider: a dotted track and a diamond.
void PnordeThemeLookAndFeel::drawLinearSlider(juce::Graphics& g, int x, int y, int width, int height,
        float sliderPos, float minSliderPos, float maxSliderPos,
        juce::Slider::SliderStyle style, juce::Slider& slider)
{
    if (style != juce::Slider::LinearHorizontal && style != juce::Slider::LinearBar)
    {
        juce::LookAndFeel_V4::drawLinearSlider(g, x, y, width, height, sliderPos,
            minSliderPos, maxSliderPos, style, slider);
        return;
    }
    const auto track = slider.findColour(juce::Slider::backgroundColourId);
    const auto accent = slider.findColour(juce::Slider::trackColourId);
    const float cy = y + height * 0.5f;
    const float x0 = (float) x + 4.0f, x1 = (float) (x + width) - 4.0f;
    g.setColour(track.withAlpha(juce::jmax(0.25f, track.getFloatAlpha())));
    g.fillRect(x0, cy - 1.5f, x1 - x0, 3.0f);
    // Segmented fill: reads as an instrument meter rather than a plain bar. v0.25.0: "fromCentre" = 0 is in the middle.
    const float pos = juce::jlimit(x0, x1, sliderPos), zero = slider.getProperties().contains("fromCentre") ? (x0 + x1) * 0.5f : x0;
    const float from = juce::jmin(zero, pos), to = juce::jmax(zero, pos);
    g.setColour(accent.withAlpha(0.30f));
    g.fillRect(from, cy - 3.5f, to - from, 7.0f);
    g.setColour(accent);
    for (float sx = from; sx < to - 1.0f; sx += 5.0f)
        g.fillRect(sx, cy - 1.5f, juce::jmin(3.0f, to - sx), 3.0f);
    // Diamond thumb.
    juce::Path thumb;
    const float r = juce::jmin(7.0f, height * 0.38f);
    thumb.startNewSubPath(pos, cy - r);
    thumb.lineTo(pos + r, cy);
    thumb.lineTo(pos, cy + r);
    thumb.lineTo(pos - r, cy);
    thumb.closeSubPath();
    g.setColour(slider.findColour(juce::Slider::thumbColourId));
    g.fillPath(thumb);
    g.setColour(accent.interpolatedWith(juce::Colours::white, slider.isMouseOverOrDragging() ? 0.45f : 0.15f));
    g.strokePath(thumb, juce::PathStrokeType(1.3f));
}

// A thin scroll bar.
void PnordeThemeLookAndFeel::drawScrollbar(juce::Graphics& g, juce::ScrollBar& bar, int x, int y,
        int width, int height, bool vertical, int thumbStart, int thumbSize, bool over, bool down)
{
    juce::ignoreUnused(bar);
    if (thumbSize <= 0) return;
    const auto thumb = vertical
        ? juce::Rectangle<float>((float) x + width * 0.5f - 1.5f, (float) thumbStart + 2.0f, 3.0f, (float) thumbSize - 4.0f)
        : juce::Rectangle<float>((float) thumbStart + 2.0f, (float) y + height * 0.5f - 1.5f, (float) thumbSize - 4.0f, 3.0f);
    g.setColour(hudAccent.withAlpha(down ? 0.95f : over ? 0.80f : 0.45f));
    g.fillRect(thumb);
}

// How big a tooltip is and where it opens.
juce::Rectangle<int> PnordeThemeLookAndFeel::getTooltipBounds(const juce::String& text,
        juce::Point<int> screenPos, juce::Rectangle<int> parentArea)
{
    // Same placement as JUCE V4, but with room for the corner brackets.
    juce::TextLayout tl;
    juce::AttributedString s;
    s.setJustification(juce::Justification::centredLeft);
    const bool big = PnordeAccess::now().bigText;                        // v0.23.1
    s.append(text, font(big ? 16.5f : 13.0f), juce::Colours::white);
    tl.createLayoutWithBalancedLineLengths(s, big ? 540.0f : 420.0f);
    const int w = (int) (tl.getWidth() + 22.0f), h = (int) (tl.getHeight() + 14.0f);
    return juce::Rectangle<int>(screenPos.x > parentArea.getCentreX() ? screenPos.x - (w + 12) : screenPos.x + 24,
                                screenPos.y > parentArea.getCentreY() ? screenPos.y - (h + 6) : screenPos.y + 6,
                                w, h).constrainedWithin(parentArea);
}

// Its look.
void PnordeThemeLookAndFeel::drawTooltip(juce::Graphics& g, const juce::String& text,
                                         int width, int height)
{
    // Tooltip windows are opaque: fill every pixel, then draw the HUD frame.
    const bool darkPaper = hudPaper.getPerceivedBrightness() < 0.5f;
    const auto base = darkPaper ? hudPaper.brighter(0.18f) : juce::Colour(0xff121822);
    g.fillAll(base);
    const auto r = juce::Rectangle<float>(0.0f, 0.0f, (float) width, (float) height).reduced(0.5f);
    g.setColour(hudAccent.withAlpha(0.30f));
    g.drawRect(r, 1.0f);
    PnordeStyle::brackets(g, r, hudAccent, 7.0f, 1.5f);
    g.setColour(hudAccent.withAlpha(0.85f));
    g.fillRect(4.0f, 6.0f, 2.0f, (float) height - 12.0f);
    juce::AttributedString s;
    s.setJustification(juce::Justification::centredLeft);
    const bool big = PnordeAccess::now().bigText;
    s.append(text, font(big ? 16.5f : 13.0f), juce::Colour(0xffeef3f8));
    juce::TextLayout tl;
    tl.createLayoutWithBalancedLineLengths(s, big ? 540.0f : 420.0f);
    tl.draw(g, juce::Rectangle<float>(12.0f, 0.0f, (float) width - 20.0f, (float) height));
}

// ============================================================================
// v0.9.0 STRUM strip - attached under the CHORD lane
// ============================================================================
// Plain English: CHORD says WHICH notes, STRUM says HOW they are played
// (block, strummed, picked, arpeggiated - the pattern library lives in
// PnordeStrum.h). The strip hangs under CHORD like a drop-down. LINKED, its
// steps line up with CHORD's steps; FREE, it has its own length and clock
// so strum styles can cycle polyrhythmically against the chords.
// Its cells light up with the playhead exactly like every other lane.
float PolyrhythmMIDIEditor::strumExtra() const noexcept
{
    return strumStripVisible() ? getHeight() * 0.064f : 0.0f;
}
// The upper edge of the STRUM strip below CHORD.
float PolyrhythmMIDIEditor::strumTop() const noexcept
{
    const int row = stripLane(0);                         // v0.25.2: below any lane
    return visualLaneTop(row) + getHeight() * 0.093f + (processor.getBassFirst() && stripLane(1) == row ? bassExtra() : 0.0f);
}
// One cell of it.
juce::Rectangle<float> PolyrhythmMIDIEditor::strumCell(int localStep) const noexcept
{
    const auto c = chordCell(localStep);
    return { c.getX(), strumTop() + getHeight() * 0.011f, c.getWidth(), getHeight() * 0.034f };
}
// The STRUM switch.
juce::Rectangle<float> PolyrhythmMIDIEditor::strumToggleChip() const noexcept
{
    // Closed: a small drawer tab hanging under CHORD's length box.
    // Open: the strip's own "STRUM" title closes it again.
    if (!processor.getStrumShown())
        return { workLeft() + 70.0f, chordLaneTop() + getHeight() * 0.0885f, 96.0f, getHeight() * 0.0175f };
    return { workLeft() + 39.0f, strumTop() + getHeight() * 0.006f, 70.0f, getHeight() * 0.020f };
}
// LINK: one strum cell per chord cell, or a clock of its own.
juce::Rectangle<float> PolyrhythmMIDIEditor::strumLinkChip() const noexcept
{
    return { workLeft() + 112.0f, strumTop() + getHeight() * 0.006f, 70.0f, getHeight() * 0.020f };
}
// KEYS: strum the chords you play on your keyboard.
juce::Rectangle<float> PolyrhythmMIDIEditor::strumKeysChip() const noexcept
{
    return { workLeft() + 186.0f, strumTop() + getHeight() * 0.006f, 58.0f, getHeight() * 0.020f };
}
// The length, when LINK is off.
juce::Rectangle<float> PolyrhythmMIDIEditor::strumLengthBox() const noexcept
{
    return { workLeft() + 47.0f, strumTop() + getHeight() * 0.031f, 137.0f, getHeight() * 0.022f };
}

// nullptr = this pattern suits the chord(s) the STRUM step plays.
const char* PolyrhythmMIDIEditor::strumUnavailableReason(int step, int patternIndex) const
{
    if (patternIndex <= 0) return nullptr;
    if (processor.getStrumLinked())
    {
        const auto shape = processor.getChordShape(step);
        if (shape.count == 0) return nullptr;   // empty chord step: nothing to judge
        return PnordeStrum::unavailableReason(patternIndex, shape);
    }
    // FREE: the step meets every chord in turn - fine if it suits any of them.
    const char* reason = nullptr;
    bool anyChord = false;
    for (int c = 0; c < processor.getChordLaneLength(); ++c)
    {
        const auto shape = processor.getChordShape(c);
        if (shape.count == 0) continue;
        anyChord = true;
        const char* r = PnordeStrum::unavailableReason(patternIndex, shape);
        if (r == nullptr) return nullptr;
        reason = r;
    }
    return anyChord ? reason : nullptr;
}

// The cells and their small pictures.
void PolyrhythmMIDIEditor::paintStrumStrip(juce::Graphics& g)
{
    if (!processor.getStrumShown()) return;
    const float h = static_cast<float>(getHeight());
    const float top = strumTop();
    if (top > h * 0.918f || top + strumExtra() < h * 0.110f) return;
    const auto& theme = themes[themeIndex];
    const bool linked = processor.getStrumLinked();
    const auto accent = PnordeLaneVisual::strum(theme, linked);
    const auto body = juce::Rectangle<float>(workLeft() + 15.0f, top, workWidth() - 20.0f, h * 0.054f);
    PnordeLaneVisual::laneBackdrop(g, body, theme.paper, accent, chordHoverFade);
    // The CHORD lane's colour rail runs straight down into the strip when
    // LINKED (one instrument); FREE shows a break in the rail.
    g.setColour(accent);
    if (linked && stripLane(0) == lanes + 1 && top < chordLaneTop() + h * 0.095f)
        g.fillRoundedRectangle(workLeft() + 25.0f, chordLaneTop() + h * 0.078f, 4.0f, top + h * 0.050f - (chordLaneTop() + h * 0.078f), 2.0f);
    else
        g.fillRoundedRectangle(workLeft() + 25.0f, top + h * 0.006f, 4.0f, h * 0.042f, 2.0f);
    const int len = processor.getStrumLength();
    const int current = processor.getStrumCurrentStep();
    const bool playing = processor.isHostPlaying();
    const float progress = processor.getStrumProgress();
    const auto mouse = mousePoint;
    for (int local = 0; local < visibleSteps; ++local)
    {
        const int step = chordPage * visibleSteps + local;
        if (step >= PolyrhythmMIDIProcessor::maxSteps) break;
        const auto bounds = strumCell(local);
        if (!pnordeTouches(g, bounds.expanded(16.0f))) continue;
        g.setColour(pnordeStepColumnBackground(theme.paper, accent, step));
        g.fillRoundedRectangle(juce::Rectangle<float>(bounds.getX() - 3.0f, top + h * 0.006f,
            stepStride() - 2.0f, h * 0.044f), PnordeStyle::stripRadius);
        const bool inRange = step < len;
        const int packed = inRange ? processor.getStrumStep(step) : 0;
        const bool styled = PnordeStrum::patternOf(packed) != 0 || PnordeStrum::hasOwnGrid(packed);
        PnordeLaneVisual::auxCell(g, bounds, theme.paper, accent, inRange, styled,
            inRange && step == current && playing, bounds.contains(mouse), progress,
            animationsOn());
    }
}

// The playhead and the lights on top.
void PolyrhythmMIDIEditor::paintStrumStripForeground(juce::Graphics& g)
{
    const float h = static_cast<float>(getHeight());
    const auto& theme = themes[themeIndex];
    const auto accent = PnordeLaneVisual::strum(theme, processor.getStrumLinked());
    const float darkness = PnordeLaneVisual::darkness(processor);
    juce::Graphics::ScopedSaveState guard(g);
    g.reduceClipRegion(0, juce::roundToInt(h * 0.110f), getWidth(), juce::roundToInt(h * 0.808f));
    // The STRUM drawer tab: opens / closes the strip.
    {
        const auto chip = strumToggleChip();
        if (chip.getBottom() > h * 0.110f && chip.getY() < h * 0.918f)
        {
            const bool shown = processor.getStrumShown();
            const bool used = processor.strumInUse();
            const auto mouse = mousePoint;
            const auto face = shown ? accent.withAlpha(0.92f)
                                    : accent.withAlpha(used ? 0.70f : (chip.contains(mouse) ? 0.45f : 0.28f));
            juce::Path tab;   // square top joins the lane above; rounded bottom like a drawer pull
            tab.addRoundedRectangle(chip.getX(), chip.getY(), chip.getWidth(), chip.getHeight(),
                                    5.0f, 5.0f, shown, shown, true, true);
            g.setColour(face);
            g.fillPath(tab);
            g.setColour(accent.brighter(0.3f));
            g.strokePath(tab, juce::PathStrokeType(1.0f));
            g.setColour(PnordeStyle::readableOn(face, juce::Colours::white));
            g.setFont(font(h * 0.0118f, true));
            PnordeText::draw(g, juce::String::fromUTF8(used && !shown ? "STRUM \xe2\x80\xa2" : "STRUM"),
                       chip.withTrimmedLeft(12.0f).toNearestInt(), juce::Justification::centred);
            // Drawer arrow (drawn, not a font glyph): down = open, up = close.
            const float ax = chip.getX() + 11.0f, ay = chip.getCentreY(), r = juce::jmin(3.6f, chip.getHeight() * 0.22f);
            juce::Path arrow;
            if (shown) arrow.addTriangle(ax - r, ay + r * 0.6f, ax + r, ay + r * 0.6f, ax, ay - r * 0.7f);
            else       arrow.addTriangle(ax - r, ay - r * 0.6f, ax + r, ay - r * 0.6f, ax, ay + r * 0.7f);
            g.fillPath(arrow);
        }
    }
    if (!processor.getStrumShown()) return;
    const float top = strumTop();
    if (top > h * 0.918f || top + strumExtra() < h * 0.110f) return;
    const bool linked = processor.getStrumLinked();
    // LINKED / FREE chip.
    {
        const auto chip = strumLinkChip();
        g.setColour(linked ? accent.withAlpha(0.85f) : theme.paper.withAlpha(0.9f));
        g.fillRoundedRectangle(chip, 5.0f);
        g.setColour(accent.brighter(0.25f));
        g.drawRoundedRectangle(chip, 5.0f, 1.1f);
        g.setColour(PnordeStyle::readableOn(linked ? accent : theme.paper, juce::Colours::white));
        g.setFont(font(h * 0.0120f, true));
        PnordeText::draw(g, linked ? "LINKED" : "FREE", chip.toNearestInt(), juce::Justification::centred);
    }
    // v0.9.3 KEYS chip (KEYS THRU only): are the held keys strummed?
    if (processor.getKeysThru())
    {
        const auto chip = strumKeysChip();
        const bool strummed = processor.getKeysFollowStrum();
        g.setColour(strummed ? accent.withAlpha(0.85f) : theme.paper.withAlpha(0.9f));
        g.fillRoundedRectangle(chip, 5.0f);
        g.setColour(accent.brighter(0.25f));
        g.drawRoundedRectangle(chip, 5.0f, strummed ? 1.1f : 0.8f);
        g.setColour(PnordeStyle::readableOn(strummed ? accent : theme.paper, juce::Colours::white).withAlpha(strummed ? 1.0f : 0.7f));
        g.setFont(font(h * 0.0120f, true));
        PnordeText::draw(g, strummed ? "KEYS" : "keys", chip.toNearestInt(), juce::Justification::centred);
    }
    if (linked)
    {
        g.setColour(PnordeLaneVisual::title(accent, theme.paper, darkness).withAlpha(0.75f));
        const auto say = "follows CHORD  -  FEEL " + juce::String(processor.getStrumFeel()) + "%";
        auto small = font(h * 0.0115f, false);
        if (const float wide = juce::GlyphArrangement::getStringWidth(small, say) + 1.0f; wide > strumLengthBox().getWidth())
            small.setHeight(small.getHeight() * strumLengthBox().getWidth() / wide);      // v0.17.0: tall windows cut it off
        g.setFont(small);
        PnordeText::draw(g, say, strumLengthBox().toNearestInt(), juce::Justification::centredLeft);
    }
    else
    {
        const auto box = strumLengthBox();
        g.setColour(accent.withAlpha(0.93f));
        g.fillRoundedRectangle(box, 6.0f);
        g.setColour(PnordeStyle::readableOn(accent.withAlpha(0.93f), juce::Colours::white));
        g.setFont(font(h * 0.0150f, true));
        PnordeText::draw(g, juce::String(processor.getStrumLength()) + " STEPS  -  FEEL " + juce::String(processor.getStrumFeel()) + "%",
                   box.toNearestInt(), juce::Justification::centred);
    }
    const int len = processor.getStrumLength();
    const int start = processor.getStrumStart();
    const int current = processor.getStrumCurrentStep();
    const bool playing = processor.isHostPlaying();
    for (int i = 0; i < visibleSteps; ++i)
    {
        const int step = chordPage * visibleSteps + i;
        if (step >= PolyrhythmMIDIProcessor::maxSteps) break;
        const auto bounds = strumCell(i);
        const float glow = glowReach(bounds.getWidth(), true) * 2.0f;
        if (!pnordeTouches(g, bounds.expanded(16.0f).getUnion(juce::Rectangle<float>(glow, glow).withCentre(bounds.getCentre())))) continue;
        const bool inRange = step < len;
        const bool active = inRange && step == current && playing;
        const int packed = inRange ? processor.getStrumStep(step) : 0;
        const int patternIndex = PnordeStrum::patternOf(packed);
        const bool styled = patternIndex != 0 || PnordeStrum::hasOwnGrid(packed);
        PnordeLaneVisual::reilluminate(g, bounds, theme.paper, accent, darkness,
            inRange, styled, active, processor.getStrumProgress(),
            animationsOn(), glowOn(),
            processor.getHypnosis() / 100.0f);
        const bool fits = strumUnavailableReason(step, patternIndex) == nullptr;
        const auto text = PnordeLaneVisual::valueText(theme.paper, theme.ink, darkness, styled);
        g.setColour(!inRange ? text.withAlpha(0.35f) : fits ? text : text.withAlpha(0.45f));
        const float nameSize = juce::jmin(h * 0.0118f, (bounds.getWidth() - 2.0f) / (0.62f * 7.0f));
        g.setFont(PnordeFonts::mono(nameSize, active));
        // v0.25.2: a BLOCK cell says what it does. HIT: the chord is played here. HOLD: nothing new happens, the chord before it
        // rings on (a line comes over from there). When a new chord begins on a HOLD step, it is played once and held.
        const bool block = patternIndex == 0, hit = block && styled, nothing = linked && !styled && inRange && processor.getChordNoteCount(step) == 0;
        const bool goesOn = inRange && !styled && !nothing && (linked ? processor.chordRun(step).first < step : step > 0);
        if (inRange && !styled) g.setColour(text.withMultipliedAlpha(nothing ? 0.45f : 0.85f));
        const juce::String name = !inRange ? "--" : nothing ? "-" : hit ? "HIT" : block ? "HOLD" : PnordeStrum::pattern(patternIndex).shortName;
        if (block && !goesOn) PnordeText::fitted(g, name, bounds.toNearestInt(), juce::Justification::centred, 1, 0.6f);
        else PnordeText::fitted(g, name, bounds.withTrimmedBottom(bounds.getHeight() * 0.42f).toNearestInt(),
                         juce::Justification::centredBottom, 1, 0.6f);
        if (goesOn)
        {
            const float y = std::round(bounds.getY() + bounds.getHeight() * 0.74f), from = bounds.getX() - (stepStride() - bounds.getWidth()) - 3.0f;
            g.setColour(PnordeLaneVisual::title(accent, theme.paper, darkness).withAlpha(0.80f));
            g.fillRect(i == 0 ? bounds.getX() : from, y, (i == 0 ? bounds.getWidth() : bounds.getRight() - from) - 5.0f, 2.0f);
        }
        if (inRange && styled && !block)
        {
            // The pattern's note value at the song's tempo, e.g. "1/8" or "1/16T"
            // ("ONCE" = a single stroke when the chord starts, "sw" = swung).
            const auto& shown = PnordeStrum::pattern(patternIndex);
            char value[24] {};
            if (shown.oneShot && !PnordeStrum::hasOwnGrid(packed)) std::snprintf(value, sizeof(value), "ONCE");
            else std::snprintf(value, sizeof(value), "%s%s", PnordeStrum::gridName(PnordeStrum::gridOf(packed)),
                               (processor.getStrumSwing() > 0 ? processor.getStrumSwing() > 52 : shown.swing > 0.52f) ? " sw" : "");
            g.setFont(PnordeFonts::mono(nameSize * 0.85f, false));
            g.setColour((!inRange ? text.withAlpha(0.35f) : fits ? text : text.withAlpha(0.45f)).withMultipliedAlpha(0.8f));
            PnordeText::fitted(g, juce::String(value) + (fits ? "" : " !"),
                             bounds.withTrimmedTop(bounds.getHeight() * 0.56f).toNearestInt(),
                             juce::Justification::centredTop, 1, 0.6f);
        }
        if (!linked && inRange && step == start)
        {
            const float x = bounds.getX() - 2.0f;
            g.setColour(PnordeLaneVisual::title(accent, theme.paper, darkness));
            g.fillRoundedRectangle(x, bounds.getY(), 2.4f, bounds.getHeight(), 1.0f);
        }
    }
}

// What is under the mouse, in words.
juce::String PolyrhythmMIDIEditor::strumTooltipAt(juce::Point<float> point) const
{
    if (strumToggleChip().contains(point))
        return strumStripVisible()
            ? "Hide the STRUM strip (its steps keep playing)."
            : "Show the STRUM strip: choose HOW each chord is played - strummed, picked, rolled or arpeggiated.";
    if (!processor.getStrumShown()) return {};
    const float h = static_cast<float>(getHeight());
    const float top = strumTop();
    if (point.y < top || point.y >= top + h * 0.054f) return {};
    if (processor.getKeysThru() && strumKeysChip().contains(point))
        return processor.getKeysFollowStrum()
            ? "KEYS: the chords you hold (KEYS THRU) are played with the STRUM patterns. Click to play them plain."
            : "keys: the chords you hold (KEYS THRU) play plain, without a strum. Click to strum them too.";
    if (strumLinkChip().contains(point))
        return processor.getStrumLinked()
            ? "LINKED: each STRUM step says how the chord above it is played (same length and speed). Click for FREE: its own length and speed, for polyrhythmic strumming."
            : "FREE: STRUM has its own length and speed (dials on the right), so the strums drift against the chords. Click to LINK it to CHORD again.";
    for (int i = 0; i < visibleSteps; ++i)
    {
        const int step = chordPage * visibleSteps + i;
        if (step >= processor.getStrumLength() || !strumCell(i).contains(point)) continue;
        const int patternIndex = PnordeStrum::patternOf(processor.getStrumStep(step));
        const auto& p = PnordeStrum::pattern(patternIndex);
        if (patternIndex == 0)      // v0.25.2
            return "STRUM step " + juce::String(step + 1) + (PnordeStrum::hasOwnGrid(processor.getStrumStep(step)) ? ":  HIT. All notes of the chord are played together here." + cellHint(lanes + 2, step)
                 : juce::String(":  HOLD. The chord rings on. A new chord is played once, then held. Click to choose a strum."));
        PnordeDiagramView::Picture mini;
        const int sample[6] { 40, 47, 52, 56, 59, 64 };
        mini.set(sample, 6, PnordeChordDiagram::forFamily(p.family), processor.getStrumStep(step));
        juce::String tip = "STRUM step " + juce::String(step + 1) + ":  " + p.name;
        if (!p.oneShot) tip << "    " << juce::String(PnordeChordDiagram::strokeLine(mini.strip)).replace("v", juce::String::fromUTF8("\xe2\x86\x93")).replace("^", juce::String::fromUTF8("\xe2\x86\x91"));
        if (const char* reason = strumUnavailableReason(step, patternIndex))
            tip << "    (" << reason << ")";
        return tip + "." + cellHint(lanes + 2, step);
    }
    return "STRUM: click a step to choose how its chord is played. Right-click for LINKED / FREE, FEEL and whole-lane options.";
}

// A click in the strip. Returns true when it was used.
bool PolyrhythmMIDIEditor::strumMouseDown(const juce::MouseEvent& e, juce::Point<float> point)
{
    const float h = static_cast<float>(getHeight());
    if (point.y < h * 0.110f || point.y >= h * 0.918f) return false;
    if (strumToggleChip().contains(point) && !e.mods.isPopupMenu())
    {
        beginEdit(); processor.setStrumShown(!processor.getStrumShown()); finishEdit();
        syncCCVisibility(); resized(); repaint();
        return true;
    }
    if (!processor.getStrumShown()) return false;
    const float top = strumTop();
    if (point.y < top || point.y >= top + h * 0.054f) return false;
    if (e.mods.isPopupMenu())
    {   // v0.25.2: on a strum its own window (chance, every Nth time), everywhere else the menu of the strip
        if (const auto hit = cellUnder(point); hit.row >= 0) showCellWindow(hit.row, hit.step, hit.area.toNearestInt()); else showStrumLaneMenu();
        return true;
    }
    if (processor.getKeysThru() && strumKeysChip().contains(point))
    {
        processor.setKeysFollowStrum(!processor.getKeysFollowStrum());   // global, like KEYS THRU
        repaint();
        return true;
    }
    if (strumLinkChip().contains(point))
    {
        beginEdit();
        const bool goFree = processor.getStrumLinked();
        if (goFree)
        {   // Start FREE exactly where LINKED was, so nothing jumps.
            processor.setStrumLength(processor.getChordLaneLength());
            processor.setStrumDivision(processor.getChordLaneDivision());
            processor.setStrumTiming(processor.getChordLaneTiming());
            processor.setStrumStart(processor.getChordLaneStart());
        }
        processor.setStrumLinked(!goFree);
        finishEdit();
        strumClockDial.setValue(processor.getStrumDivision());
        strumTimingDial.setValue(processor.getStrumTiming());
        syncCCVisibility(); repaint();
        return true;
    }
    if (point.x < gridStartX() - 6.0f) { showStrumLaneMenu(); return true; }
    for (int i = 0; i < visibleSteps; ++i)
    {
        const int step = chordPage * visibleSteps + i;
        if (step >= PolyrhythmMIDIProcessor::maxSteps) break;
        if (!strumCell(i).expanded(2.0f).contains(point)) continue;
        if (step >= processor.getStrumLength()) return true;
        if (e.mods.isCommandDown() && !processor.getStrumLinked())
        { beginEdit(); processor.setStrumStart(step); finishEdit(); repaint(); return true; }
        showStrumCellMenu(step);
        return true;
    }
    return true;   // the strip swallows clicks between its cells
}

// Choose the rhythm of one cell.
void PolyrhythmMIDIEditor::showStrumCellMenu(int step)
{
    const int packed = processor.getStrumStep(step);
    const int current = PnordeStrum::patternOf(packed);
    juce::PopupMenu menu;
    juce::String header = "STRUM step " + juce::String(step + 1);
    if (processor.getStrumLinked() && processor.getChordNoteCount(step) > 0)
        header << "  -  chord " << juce::String::fromUTF8(chordLabelForStep(step).c_str());
    menu.addSectionHeader(header);
    // v0.10.0: pictures instead of explanations - each row shows what the hands do.
    const int noteCount = juce::jlimit(0, 12, processor.getChordNoteCount(step));
    std::array<int, 12> chordNotes {};
    for (int i = 0; i < noteCount; ++i) chordNotes[static_cast<size_t>(i)] = processor.getChordNote(step, i);
    std::sort(chordNotes.begin(), chordNotes.begin() + noteCount);
    const int* shownChord = processor.getStrumLinked() && noteCount >= 3 ? chordNotes.data() : nullptr;
    const auto row = [&](juce::PopupMenu& to, int i)
    { PnordeDiagramView::addPattern(to, i == 0 ? 1 : 100 + i, i, shownChord, noteCount, current == i, strumUnavailableReason(step, i) == nullptr); };
    menu.addItem(2, "HIT    play the whole chord here", true, current == 0 && PnordeStrum::hasOwnGrid(packed));      // v0.25.2: the two kinds of BLOCK
    menu.addItem(1, "HOLD   let the chord ring on", true, packed == 0);
    // The instrument this chord is voiced for comes first, open; every other one is a submenu.
    const int voiced = PnordeStrum::pattern(current).family != PnordeStrum::block ? PnordeStrum::pattern(current).family
        : shownChord == nullptr ? int(PnordeStrum::guitar)
        : [this, step]
          {   // v0.20.0: laneInstrument() knows the player, not only the voicing
              static const int families[PnordeChordDiagram::instrumentCount] { PnordeStrum::guitar, PnordeStrum::piano, PnordeStrum::ukulele, PnordeStrum::banjo, PnordeStrum::mandolin, PnordeStrum::oud };
              const int on = laneInstrument(step);
              return on >= 0 ? families[on] : int(PnordeStrum::piano);
          }();
    menu.addSectionHeader(PnordeStrum::familyName(voiced));
    int shownRows = 0;
    if (PnordeStrum::isLibrary(current) && current != 0) { row(menu, current); ++shownRows; }
    for (int k = 1; k < PnordeStrum::libraryCount() && shownRows < 7; ++k)
    {
        const int i = PnordeStrum::libraryIndex(k);
        const auto& p = PnordeStrum::pattern(i);
        if (p.family != voiced || p.oneShot || i == current || strumUnavailableReason(step, i) != nullptr) continue;
        row(menu, i);
        ++shownRows;
    }
    menu.addSeparator();
    for (int family : { int(PnordeStrum::guitar), int(PnordeStrum::piano), int(PnordeStrum::keys), int(PnordeStrum::ukulele), int(PnordeStrum::banjo),
                        int(PnordeStrum::mandolin), int(PnordeStrum::oud), int(PnordeStrum::harp), int(PnordeStrum::bowed), int(PnordeStrum::arp) })
    {
        juce::PopupMenu sub;
        bool any = false;
        const char* firstReason = nullptr;
        for (int k = 1; k < PnordeStrum::libraryCount(); ++k)
        {
            const int i = PnordeStrum::libraryIndex(k);
            if (PnordeStrum::pattern(i).family != family) continue;
            const char* reason = strumUnavailableReason(step, i);
            if (reason == nullptr) any = true; else if (firstReason == nullptr) firstReason = reason;
            row(sub, i);
        }
        if (!any && firstReason != nullptr) sub.addSectionHeader(juce::String("Not for this chord: ") + firstReason);
        menu.addSubMenu(juce::String(PnordeStrum::familyName(family)) + (any ? "" : "  (needs a different voicing)"),
                        sub, true, juce::Image(), PnordeStrum::pattern(current).family == family);
    }
    // v0.25.0: the same strums by their time signature, only those this chord can play
    pnordeStrumsByTime(menu, voiced, [&](juce::PopupMenu& to, int i) { if (strumUnavailableReason(step, i) != nullptr) return false; row(to, i); return true; });
    {
        juce::PopupMenu mine;
        for (int i = 0; i < PnordeStrum::userCount; ++i)
            if (PnordeStrum::userBank().get(i).used)
                PnordeDiagramView::addPattern(mine, 7000 + i, PnordeStrum::userFirst + i, shownChord, noteCount, current == PnordeStrum::userFirst + i, true);
        if (mine.getNumItems() > 0) menu.addSubMenu("MY PATTERNS", mine, true, juce::Image(), PnordeStrum::isUser(current));
    }
    juce::PopupMenu extra;   // ADVANCED
    // NOTE VALUE: how long one slot of the pattern lasts, at the song's tempo.
    // Half of the pattern's own value = double-time; twice = half-time.
    juce::PopupMenu rates;
    const auto& currentPattern = PnordeStrum::pattern(current);
    const double ownBeats = PnordeStrum::gridBeats(currentPattern.grid);
    rates.addItem(2000, juce::String("Pattern's own  (") + PnordeStrum::gridName(currentPattern.grid) + ")", true,
                  !PnordeStrum::hasOwnGrid(packed));
    for (int g = 1; g < PnordeStrum::gridCount; ++g)
    {
        const double beats = PnordeStrum::gridBeats(g);
        juce::String label = PnordeStrum::gridName(g);
        if (!currentPattern.oneShot)
        {
            if (std::abs(beats - ownBeats * 2.0) < 1.0e-6) label << "   (half-time)";
            else if (std::abs(beats - ownBeats * 0.5) < 1.0e-6) label << "   (double-time)";
        }
        rates.addItem(2000 + g, label, !currentPattern.oneShot,
                      PnordeStrum::hasOwnGrid(packed) && PnordeStrum::gridOf(packed) == g);
    }
    extra.addSubMenu(currentPattern.oneShot ? juce::String("NOTE VALUE  (single stroke - plays once)")
                     : "NOTE VALUE  (now " + juce::String(PnordeStrum::gridName(PnordeStrum::gridOf(packed))) + ")", rates);
    extra.addItem(3011, "HUMAN FEEL...  (timing, velocity, roll, stroke shape)");
    extra.addSeparator();
    const bool have = strumClipboard >= 0;
    const juce::String what = have ? juce::String(PnordeStrum::pattern(PnordeStrum::patternOf(strumClipboard)).shortName) : juce::String();
    extra.addItem(3022, have ? "PASTE INTO EVERY EMPTY CELL  (" + what + " where HOLD)" : juce::String("PASTE INTO EVERY EMPTY CELL"), have);
    extra.addItem(3002, "Same as the previous step", step > 0);
    menu.addSeparator();
    menu.addItem(3010, "STRUM EDITOR...");
    menu.addItem(3020, "COPY this cell");
    menu.addItem(3021, have ? "PASTE HERE  (" + what + ")" : juce::String("PASTE HERE"), have);
    menu.addItem(3001, "Copy this step to every step");
    menu.addItem(3003, "Empty this step  (HOLD)", packed != 0);
    menu.addSubMenu("ADVANCED", extra);
    juce::Component::SafePointer<PolyrhythmMIDIEditor> safe(this);
    int visibleIndex = step - chordPage * visibleSteps;
    const auto area = localAreaToGlobal(strumCell(juce::jlimit(0, visibleSteps - 1, visibleIndex)).toNearestInt());
    openMenu(menu, juce::PopupMenu::Options().withTargetComponent(this).withTargetScreenArea(area), [safe, step, packed](int id)
    {
        if (safe == nullptr || id == 0) return;
        if (id == 3010) { safe->showStrumEditor(PnordeStrum::patternOf(packed), step); return; }
        if (id == 3011) { safe->showFeelPanel(); return; }
        if (id == 3020) { safe->strumClipboard = packed; return; }
        auto& proc = safe->processor;
        safe->beginEdit();
        if (id == 3021 && safe->strumClipboard >= 0) proc.setStrumStep(step, safe->strumClipboard);
        else if (id == 3022 && safe->strumClipboard >= 0)
        {
            const int count = proc.getStrumLinked() ? proc.getChordLaneLength() : proc.getStrumLength();
            for (int s = 0; s < juce::jlimit(1, PolyrhythmMIDIProcessor::maxSteps, count); ++s)
                if (proc.getStrumStep(s) == 0) proc.setStrumStep(s, safe->strumClipboard);
        }
        else if (id >= 7000 && id < 7000 + PnordeStrum::userCount)
            proc.setStrumStep(step, PnordeStrum::pack(PnordeStrum::userFirst + id - 7000, -1));
        else if (id == 1) proc.emptyStrumCell(step);
        else if (id == 2) proc.setStrumStep(step, PnordeBand::blockStrike);
        else if (id >= 100 && id < 100 + PnordeStrum::patternIndexLimit && PnordeStrum::isLibrary(id - 100))
            proc.setStrumStep(step, PnordeStrum::pack(id - 100, -1));
        else if (id == 2000) proc.setStrumStep(step, PnordeStrum::pack(PnordeStrum::patternOf(packed), -1));
        else if (id > 2000 && id < 2000 + PnordeStrum::gridCount)
            proc.setStrumStep(step, PnordeStrum::pack(PnordeStrum::patternOf(packed), id - 2000));
        else if (id == 3001)
            for (int s = 0; s < PolyrhythmMIDIProcessor::maxSteps; ++s) proc.setStrumStep(s, packed);
        else if (id == 3002) proc.setStrumStep(step, proc.getStrumStep(step - 1));
        else if (id == 3003) proc.emptyStrumCell(step);
        safe->finishEdit();
        safe->repaint();
    });
}

// Settings for the whole strip.
void PolyrhythmMIDIEditor::showStrumLaneMenu()
{
    juce::PopupMenu menu;
    juce::PopupMenu extra;   // ADVANCED
    const bool linked = processor.getStrumLinked();
    menu.addSectionHeader("STRUM  -  how CHORD's notes are played");
    menu.addItem(1, "LINKED  (each step strums the chord above it)", true, linked);
    menu.addItem(2, "FREE  (its own length and speed)", true, !linked);
    {   // v0.14.0
        if (!linked)
        {
            juce::PopupMenu direction;
            pnordeAddDirections(direction, 8400, processor.getStrumDirection());
            menu.addSubMenu("Direction:  " + juce::String(pnordeDirectionNames[juce::jlimit(0, 3, processor.getStrumDirection())]), direction);
        }
        static constexpr const char* wayBack[] { "No  (every strum plays as it is written)", "When the chords go backwards", "Always" };
        static constexpr const char* shortNames[] { "No", "With the chords", "Always" };
        juce::PopupMenu back;
        for (int i = 0; i < 3; ++i) back.addItem(8410 + i, wayBack[i], true, processor.getStrumBackwards() == i);
        menu.addSubMenu("Play patterns backwards:  " + juce::String(shortNames[processor.getStrumBackwards()]), back);
    }
    juce::PopupMenu feel;
    for (int percent : { 25, 50, 75, 100, 150, 200, 300 })
        feel.addItem(100 + percent, juce::String(percent) + "%" + (percent < 100 ? "  (tighter)" : percent > 100 ? "  (lazier)" : "  (natural)"),
                     true, processor.getStrumFeel() == percent);
    extra.addSubMenu("FEEL  (how spread each strum is)", feel);
    juce::PopupMenu lock;
    lock.addItem(6000, "Locked to the bar  (the strumming hand never stops - chords change under it)", true, processor.getStrumLock() == 0);
    lock.addItem(6001, "Restart at every STRUM step", true, processor.getStrumLock() == 1);
    extra.addSubMenu("TIMING LOCK", lock);
    juce::PopupMenu swing;
    swing.addItem(6100, "Each pattern's own feel", true, processor.getStrumSwing() == 0);
    for (int percent : { 50, 54, 55, 58, 60, 62, 66, 67, 70, 72, 75 })
        swing.addItem(6100 + percent, juce::String(percent) + "%" + (percent == 50 ? "  (straight)" : percent == 54 ? "  (funk / house)"
                      : percent == 58 ? "  (lazy hip hop / R&B)" : percent == 66 ? "  (jazz / blues triplet)" : ""),
                      true, processor.getStrumSwing() == percent);
    menu.addSubMenu("SWING", swing);
    juce::PopupMenu human;
    for (int amount : { 0, 15, 30, 45, 60, 80, 100 })
        human.addItem(6200 + amount, amount == 0 ? juce::String("0  (machine-exact)") : juce::String(amount) + (amount == 45 ? "  (a real player)" : amount >= 80 ? "  (loose)" : ""),
                      true, processor.getStrumHumanise() == amount);
    menu.addSubMenu("HUMAN  (per-note velocity, timing, staccato, accents)", human);
    // v0.13.1 NOTE LENGTH (PnordeStrum.h): songs from before this version show "as written".
    juce::PopupMenu noteLength;
    const int lengthNow = processor.getStrumNoteLength();
    const std::pair<int, const char*> choices[] { { 0, "As written  (short strokes stay short, as in older versions)" }, { 25, "A little longer" }, { 50, "Natural" },
                                                  { 75, "Long" }, { 100, "Joined  (every stroke sounds until the next one)" } };
    for (const auto& [value, name] : choices) noteLength.addItem(6860 + value, name, true, lengthNow == value);
    if (std::none_of(std::begin(choices), std::end(choices), [&](const auto& c) { return c.first == lengthNow; }))
        noteLength.addItem(6860 + lengthNow, juce::String(lengthNow) + "  (set in COMPOSITION)", true, true);
    menu.addSubMenu("NOTE LENGTH  (does it sound too chopped?)", noteLength);
    // v0.9.5 GROOVE (micro-timing + accents per 16th) and VOICE BALANCE.
    juce::PopupMenu groove;
    for (int g = 0; g < PnordeGroove::templateCount; ++g)
        groove.addItem(6500 + g, PnordeGroove::get(g).name, true, processor.getStrumGroove() == g);
    groove.addSeparator();
    groove.addSectionHeader("DEPTH");
    for (int depth : { 25, 50, 70, 100 })
        groove.addItem(6600 + depth, juce::String(depth) + "%", true, processor.getStrumGrooveDepth() == depth);
    extra.addSubMenu("GROOVE  (" + juce::String(PnordeGroove::get(processor.getStrumGroove()).shortName) + ")", groove);
    juce::PopupMenu balance;
    for (int amount : { 0, 25, 40, 55, 75, 100 })
        balance.addItem(6750 + amount, amount == 0 ? juce::String("0  (every note equal)") : juce::String(amount)
                        + (amount == 55 ? "  (pianist)" : amount == 40 ? "  (strings)" : ""), true, processor.getVoiceBalance() == amount);
    extra.addSubMenu("VOICE BALANCE  (top note sings, inner voices under)", balance);
    extra.addItem(6400, "GUITAR SLIDES between the same shape 1-2 frets apart (pitch bend)", true, processor.getStrumSlides());
    if (processor.getKeysThru())
        extra.addItem(6401, "KEYS THRU: strum the keys I hold too", true, processor.getKeysFollowStrum());
    if (!linked)
    {
        juce::PopupMenu lengths;
        for (int n : { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 24, 32, 48, 64, 128 })
            lengths.addItem(1000 + n, juce::String(n) + (n == 1 ? " step" : " steps"), true, processor.getStrumLength() == n);
        extra.addSubMenu("Length", lengths);
        extra.addItem(3, "Set start to step 1", processor.getStrumStart() != 0);
    }
    menu.addSeparator();
    juce::PopupMenu everyStep;
    pnordeStrumsByTime(everyStep, PnordeStrum::guitar, [](juce::PopupMenu& to, int i) { PnordeDiagramView::addPattern(to, 5000 + i, i, nullptr, 0, false, true); return true; });      // v0.25.0
    for (int family = PnordeStrum::block; family < PnordeStrum::familyCount; ++family)
    {
        juce::PopupMenu sub;
        for (int k = 0; k < PnordeStrum::libraryCount(); ++k)
        {
            const int i = PnordeStrum::libraryIndex(k);
            if (PnordeStrum::pattern(i).family == family) PnordeDiagramView::addPattern(sub, 5000 + i, i, nullptr, 0, false, true);
        }
        everyStep.addSubMenu(PnordeStrum::familyName(family), sub);
    }
    {
        juce::PopupMenu mine;
        for (int i = 0; i < PnordeStrum::userCount; ++i)
            if (PnordeStrum::userBank().get(i).used)
                mine.addItem(7100 + i, juce::String(i + 1) + ":  " + juce::String::fromUTF8(PnordeStrum::userBank().get(i).name));
        if (mine.getNumItems() > 0) everyStep.addSubMenu("MY PATTERNS", mine);
    }
    menu.addSubMenu("Set every step to", everyStep);
    {   // v0.9.8: where the strong strokes fall
        juce::PopupMenu meters;
        for (int m = 0; m < PnordeMeter::count; ++m)
            meters.addItem(8300 + m, juce::String(PnordeMeter::get(m).name) + "   " + PnordeMeter::get(m).feel, true, processor.getStrumMeter() == m);
        extra.addSubMenu("METER  (accents: now " + juce::String(PnordeMeter::get(processor.getStrumMeter()).name) + ")", meters);
    }
    menu.addItem(7200, "STRUM EDITOR...");
    extra.addItem(7201, "HUMAN FEEL...  (timing, velocity, roll, stroke shape, lay back)");
    menu.addSubMenu("ADVANCED", extra);
    menu.addSeparator();
    addNormalItem(menu, lanes + 2);                                                              // v0.25.2
    menu.addItem(4, "Clear every step  (plain chords)", processor.strumInUse());
    menu.addItem(5, "Hide the STRUM strip  (it keeps playing)");
    juce::Component::SafePointer<PolyrhythmMIDIEditor> safe(this);
    openMenu(menu, juce::PopupMenu::Options().withTargetComponent(this).withTargetScreenArea(
        localAreaToGlobal(strumLinkChip().toNearestInt())), [safe](int id)
    {
        if (safe == nullptr || id == 0 || safe->normalItemChosen(id, lanes + 2)) return;
        if (id == 7200) { safe->showStrumEditor(PnordeStrum::patternOf(safe->processor.getStrumStep(0))); return; }
        if (id == 7201) { safe->showFeelPanel(); return; }
        auto& proc = safe->processor;
        safe->beginEdit();
        if (id == 1 || id == 2)
        {
            if (id == 2 && proc.getStrumLinked())
            {
                proc.setStrumLength(proc.getChordLaneLength());
                proc.setStrumDivision(proc.getChordLaneDivision());
                proc.setStrumTiming(proc.getChordLaneTiming());
                proc.setStrumStart(proc.getChordLaneStart());
                proc.setStrumDirection(proc.getChordDirection());
            }
            proc.setStrumLinked(id == 1);
        }
        else if (id == 3) proc.setStrumStart(0);
        else if (id == 4) for (int s = 0; s < PolyrhythmMIDIProcessor::maxSteps; ++s) proc.emptyStrumCell(s);
        else if (id == 5) proc.setStrumShown(false);
        else if (id > 100 && id <= 400) proc.setStrumFeel(id - 100);
        else if (id > 1000 && id <= 1128) proc.setStrumLength(id - 1000);
        else if (id >= 8300 && id < 8300 + PnordeMeter::count) proc.setStrumMeter(id - 8300);
        else if (id >= 8400 && id < 8404) proc.setStrumDirection(id - 8400);
        else if (id >= 8410 && id < 8413) proc.setStrumBackwards(id - 8410);
        else if (id >= 5000 && id < 5000 + PnordeStrum::patternIndexLimit && PnordeStrum::isLibrary(id - 5000))
            for (int s = 0; s < PolyrhythmMIDIProcessor::maxSteps; ++s) proc.setStrumStep(s, PnordeStrum::pack(id - 5000, -1));
        else if (id >= 7100 && id < 7100 + PnordeStrum::userCount)
            for (int s = 0; s < PolyrhythmMIDIProcessor::maxSteps; ++s)
                proc.setStrumStep(s, PnordeStrum::pack(PnordeStrum::userFirst + id - 7100, -1));
        else if (id == 6000 || id == 6001) proc.setStrumLock(id - 6000);
        else if (id >= 6100 && id <= 6175) proc.setStrumSwing(id - 6100);
        else if (id >= 6200 && id <= 6300) proc.setStrumHumanise(id - 6200);
        else if (id >= 6500 && id < 6500 + PnordeGroove::templateCount)
        {
            proc.setStrumGroove(id - 6500);
            if (proc.getStrumGrooveDepth() == 0) proc.setStrumGrooveDepth(70);
        }
        else if (id >= 6600 && id <= 6700) proc.setStrumGrooveDepth(id - 6600);
        else if (id >= 6750 && id <= 6850) proc.setVoiceBalance(id - 6750);
        else if (id >= 6860 && id <= 6960) proc.setStrumNoteLength(id - 6860);
        else if (id == 6400) proc.setStrumSlides(!proc.getStrumSlides());
        else if (id == 6401) proc.setKeysFollowStrum(!proc.getKeysFollowStrum());
        safe->finishEdit();
        safe->strumClockDial.setValue(proc.getStrumDivision());
        safe->strumTimingDial.setValue(proc.getStrumTiming());
        safe->syncCCVisibility();
        safe->resized();
        safe->repaint();
    });
}

// ============================================================================
// THE FOOTER: OUT, EXPRESS and KEYS, and the windows they open
// ============================================================================
// v0.13.0: EXPRESS only makes sense when there are chords: a CHORD lane, or your own keys (KEYS).
bool PolyrhythmMIDIEditor::expressWanted() const { return processor.getChordLaneShown() || processor.getKeysThru(); }

// The OUT menu and the EXPRESS button show what is set now.
void PolyrhythmMIDIEditor::syncOutputControls()
{
    if (expressButton.isVisible() != expressWanted()) placeKeys();
    const int mode = processor.getOutputMode();
    if (outputSelect.getSelectedId() != mode + 1) outputSelect.setSelectedId(mode + 1, juce::dontSendNotification);
    const auto e = processor.getExpress();
    juce::String text = "EXPRESS";
    if (e.active())
        text << ": " << PnordeTuningOutput::motionName(e.motion) << (expressButton.getWidth() > 160
            ? juce::String("  ") + juce::String(e.depth) + "% / spread " + juce::String(e.spread) : juce::String());
    else if (expressButton.getWidth() > 160) text << ": OFF";
    if (expressButton.getButtonText() != text) expressButton.setButtonText(text);
    const auto& t = themes[themeIndex];
    const auto accent = PnordeLaneVisual::accent(t, true);
    colourFooterButton(expressButton, yourKeys, e.active(), accent);
}

// Draw your own rhythm.
void PolyrhythmMIDIEditor::showStrumEditor(int patternIndex, int step)
{
    auto content = std::make_unique<PnordeStrumEditorPanel>(themes[themeIndex], patternIndex, step);
    auto* raw = content.get();
    juce::Component::SafePointer<PolyrhythmMIDIEditor> safe(this);
    if (step >= 0 && processor.getChordNoteCount(step) >= 2)
    {
        const auto sounding = pnordeChordSoundingNotes(processor, step);
        raw->stepChord.assign(sounding.notes.begin(), sounding.notes.begin() + sounding.count);
        std::sort(raw->stepChord.begin(), raw->stepChord.end());
        raw->stepChordName = juce::String::fromUTF8(chordLabelForStep(step).c_str());
        raw->playedOn = laneInstrument(step);
    }
    raw->stringSetup = [safe](int instrument) { return safe != nullptr ? safe->processor.getStringSetup(instrument) : 0; };
    raw->onStringSetup = [safe](int instrument, int setup)
    { if (safe != nullptr) { safe->beginEdit(); safe->processor.setStringSetup(instrument, setup); safe->finishEdit(); } };
    raw->setAdvanced(presetPreferences != nullptr && presetPreferences->getBoolValue("strumEditorAdvanced", false));
    raw->onAdvanced = [safe](bool on)
    {
        if (safe == nullptr || safe->presetPreferences == nullptr) return;
        safe->presetPreferences->setValue("strumEditorAdvanced", on);
        safe->presetPreferences->saveIfNeeded();
    };
    raw->bpm = processor.getManualTempoEnabled() ? processor.getManualTempoBpm() : processor.getHostBpm();
    {
        const auto feel = processor.getHumanFeel();
        const double human = processor.getStrumHumanise() / 100.0;
        const double timing = feel[PnordeFeel::timing] >= 0 ? feel[PnordeFeel::timing] / 100.0 : human;
        raw->humanMs = timing * 9.5;   // hand delay: up to ~7 ms drift + 2.5 ms jitter (lay back is a steady shift)
    }
    raw->noteLength = processor.getStrumNoteLength();
    raw->onMakeSongCopy = [safe](const PnordeStrum::UserSlot& slot)
    {
        return safe != nullptr ? safe->processor.makeSongPattern(slot) : -1;
    };
    raw->ownsSong = [safe](int index)
    {
        return safe != nullptr && PnordeStrum::isSong(index)
            && PnordeStrum::songOwners().owns(index - PnordeStrum::songFirst, safe->processor.songOwnerId());
    };
    raw->onAssignStep = [safe](int cell, int pattern)
    {
        if (safe == nullptr) return;
        const int packed = safe->processor.getStrumStep(cell);
        safe->beginEdit();
        safe->processor.setStrumStep(cell, PnordeStrum::pack(pattern, PnordeStrum::hasOwnGrid(packed) ? PnordeStrum::gridOf(packed) : -1));
        safe->finishEdit();
        safe->repaint();
    };
    raw->onDeleteSong = [safe](int pattern)
    {
        if (safe == nullptr) return;
        safe->beginEdit();
        safe->processor.deleteSongPattern(pattern);
        safe->finishEdit();
        safe->repaint();
    };
    raw->attach();
    raw->onUseEverywhere = [safe](int pattern)
    {
        if (safe == nullptr) return;
        safe->beginEdit();
        for (int s = 0; s < PolyrhythmMIDIProcessor::maxSteps; ++s) safe->processor.setStrumStep(s, PnordeStrum::pack(pattern, -1));
        safe->processor.setStrumShown(true);
        safe->finishEdit();
        safe->repaint();
    };
    raw->onClose = [safe]
    {
        juce::MessageManager::callAsync([safe] { if (safe != nullptr) { safe->dismissContainedPanel(); safe->repaint(); } });
    };
    const int w = raw->getWidth(), h = raw->getHeight();
    openContainedPanel(std::move(content), {(getWidth() - w) / 2, juce::jmax(12, (getHeight() - h) / 2) - 8, w, 1});
    if (popupOverlay != nullptr) popupOverlay->setBackdropOpacity(0.075f);
}

// The FEEL window: how human it sounds.
void PolyrhythmMIDIEditor::showFeelPanel()
{
    auto content = std::make_unique<PnordeFeelPanel>(themes[themeIndex], processor);
    auto* raw = content.get();
    juce::Component::SafePointer<PolyrhythmMIDIEditor> safe(this);
    raw->onClose = [safe]
    {
        juce::MessageManager::callAsync([safe] { if (safe != nullptr) { safe->dismissContainedPanel(); safe->repaint(); } });
    };
    const int w = raw->getWidth(), h = raw->getHeight();
    openContainedPanel(std::move(content), {(getWidth() - w) / 2, juce::jmax(12, (getHeight() - h) / 2) - 8, w, 1});
    if (popupOverlay != nullptr) popupOverlay->setBackdropOpacity(0.075f);
}

// The two chords the EXPRESS window shows and plays: the first two different ones of your CHORD
// lane, or two chords of your key when there are none.
std::array<PnordeExpressPanel::Shown, 2> pnordeTwoChords(const PolyrhythmMIDIProcessor& p, const std::function<juce::String(int)>& nameOf)
{
    std::array<PnordeExpressPanel::Shown, 2> two;
    int found = 0;
    for (int s = 0; s < p.getChordLaneLength() && found < 2; ++s)
    {
        const auto sounding = pnordeChordSoundingNotes(p, s);
        if (sounding.count < 2) continue;
        PnordeExpressPanel::Shown c;
        c.count = juce::jmin(12, sounding.count);
        std::copy_n(sounding.notes.begin(), c.count, c.notes.begin());
        std::sort(c.notes.begin(), c.notes.begin() + c.count);
        c.name = nameOf(s);
        if (found == 1 && c.count == two[0].count && c.notes == two[0].notes) continue;
        two[static_cast<size_t>(found++)] = c;
    }
    if (found == 1) two[1] = two[0];
    if (found > 0) return two;
    const int key = p.getKey(), low = (key > 7 ? 36 : 48) + key;
    const int mask = PnordeBand::scaleMask(p.getScale());                     // bit 3 = the minor third, bit 4 = the major one
    const bool minor = (mask & 8) != 0 && (mask & 16) == 0;
    const int shapes[2][2][4] { { { 0, 7, 11, 16 }, { 5, 9, 12, 16 } }, { { 0, 7, 10, 15 }, { -4, 7, 12, 15 } } };
    for (int i = 0; i < 2; ++i)
    {
        auto& c = two[static_cast<size_t>(i)];
        c.count = 4;
        for (int v = 0; v < 4; ++v) c.notes[static_cast<size_t>(v)] = low + shapes[minor ? 1 : 0][i][v];
        c.name = juce::String::fromUTF8(PnordeNumerals::shown(PnordeChordNaming::detect(c.notes.data(), 4).compact, key).c_str());
    }
    return two;
}

// The EXPRESS window: chords that move.
void PolyrhythmMIDIEditor::showExpressPanel()
{
    auto content = std::make_unique<PnordeExpressPanel>(themes[themeIndex], processor,
        pnordeTwoChords(processor, [this](int step) { return juce::String::fromUTF8(chordLabelForStep(step).c_str()); }));
    auto* raw = content.get();
    juce::Component::SafePointer<PolyrhythmMIDIEditor> safe(this);
    raw->onChanged = [safe] { if (safe != nullptr) safe->syncOutputControls(); };
    raw->onOutput = [safe] { juce::MessageManager::callAsync([safe] { if (safe != nullptr) safe->showOutputPanel(true); }); };
    raw->onClose = [safe] { juce::MessageManager::callAsync([safe] { if (safe != nullptr) safe->dismissContainedPanel(); }); };
    const int w = raw->getWidth(), h = raw->getHeight();
    openContainedPanel(std::move(content), {(getWidth() - w) / 2, juce::jmax(12, (getHeight() - h) / 2) - 8, w, 1});
    if (popupOverlay != nullptr) popupOverlay->setBackdropOpacity(0.075f);
}

// The OUTPUT window: how the notes reach your synth. fromExpress = CLOSE goes back to EXPRESS.
void PolyrhythmMIDIEditor::showOutputPanel(bool fromExpress)
{
    auto content = std::make_unique<PnordeOutputPanel>(themes[themeIndex], processor);
    auto* raw = content.get();
    juce::Component::SafePointer<PolyrhythmMIDIEditor> safe(this);
    raw->onChanged = [safe] { if (safe != nullptr) safe->syncOutputControls(); };
    raw->onClose = [safe, fromExpress]
    {
        juce::MessageManager::callAsync([safe, fromExpress]
        { if (safe != nullptr) { if (fromExpress) safe->showExpressPanel(); else safe->dismissContainedPanel(); } });
    };
    const int w = raw->getWidth(), h = raw->getHeight();
    openContainedPanel(std::move(content), {(getWidth() - w) / 2, juce::jmax(12, (getHeight() - h) / 2) - 8, w, 1});
    if (popupOverlay != nullptr) popupOverlay->setBackdropOpacity(0.075f);
}

// v0.15.0 STOP: what happens to the playheads when the DAW stops. One UNDO step.
void PolyrhythmMIDIEditor::switchStop()
{
    beginEdit();
    processor.setResetOnStop(!processor.getResetOnStop());
    finishEdit();
    syncStopButton();
}
// Its words and colours. RESET is the normal case and stays quiet; STAY lights up.
void PolyrhythmMIDIEditor::syncStopButton()
{
    const bool stay = !processor.getResetOnStop();
    colourFooterButton(stopButton, playing, stay, themes[themeIndex].sage);
    stopButton.setButtonText(stay ? "STOP: STAY" : "STOP: RESET");
    stopButton.setTooltip(stay
        ? "When your DAW stops, every lane stays where it is and goes on from there. Click: jump back to the first steps instead."
        : "When your DAW stops, every lane jumps back to its first step, so the next play starts at the top. (The PROGRAM lane starts its current part again.) Click: stay in place instead.");
    stopButton.repaint();
}

// ---- v0.9.9 DRAG SEQUENCE ----------------------------------------------------
void PolyrhythmMIDIEditor::refreshSequenceDrag()
{
    const auto& t = themes[themeIndex];
    const int bars = processor.getRenderBars(), beats = processor.getRenderBeats();
    juce::String text = "DRAG ";
    if (bars > 0) text << bars << (beats > 0 ? "" : bars == 1 ? " BAR" : " BARS");
    if (beats > 0) text << (bars > 0 ? "+" : "") << beats << (bars > 0 ? "" : beats == 1 ? " BEAT" : " BEATS");
    sequenceDrag.text = text;
    sequenceDrag.fill = t.amber;
    sequenceDrag.ink = t.amber.getPerceivedBrightness() > 0.55f ? juce::Colour(0xff20283a) : juce::Colours::white;
    sequenceDrag.setTooltip("DRAG SEQUENCE: drag this into your DAW. PNORDE plays EVERY lane ahead, from the start, for "
        + juce::String(PnordeSequenceRender::describe(bars, beats)) + " (in the host's time signature), so you get the whole "
        "evolving polyrhythm as one MIDI clip. Program changes and the CHANNEL lane are left out."
        + (clipMutation() == 1 ? " MUTATE is included: the clip changes just as PNORDE does when it plays from the start." : clipMutation() == 2 ? " MUTATE is locked, so the clip repeats the version you hear now." : "")
        + " Click for the length.");
    sequenceDrag.repaint();
}
int PolyrhythmMIDIEditor::clipMutation() const noexcept
{
    const int row = processor.getMutateRow();
    return row < 0 || processor.isLaneMuted(row) || processor.getMutateTargets() == 0 ? 0 : processor.isMutateLocked() ? 2 : 1;
}

// DRAG: play the song into a MIDI file.
juce::File PolyrhythmMIDIEditor::writeSequenceMidi()
{
    const int bars = processor.getRenderBars(), beats = processor.getRenderBeats();
    const auto clip = processor.renderSequence(bars, beats);
    const auto folder = midiClipFolder();
    if (clip.lengthBeats <= 0.0)
    {
        say("NO CLIP WAS MADE", "PNORDE could not make the clip this time. Nothing was changed.");
        return {};
    }
    // v0.25.0: every step of SEQ sits out the first rounds, and the clip is over before one of them plays. Better a word than an empty clip.
    if (const int rest = processor.seqTogether().wait(0); rest > 0 && std::none_of(clip.events.begin(), clip.events.end(), [](const auto& e) { return (e.data[0] & 0xf0) == 0x90 && e.data[2] > 0; }))
    {
        const double round = processor.getLaneStepBeats(0) * PnordeRounds::stepsInRound(processor.getLaneBegin(0), processor.getLaneLength(0), processor.getLaneDirection(0));
        const int enough = static_cast<int>(std::ceil((rest + 1) * round / PnordeSequenceRender::lengthInQuarters(1, 0, clip.numerator, clip.denominator) - 1.0e-6));
        say("THIS CLIP WOULD BE EMPTY", "Every step of SEQ sits out " + juce::String(rest == 1 ? "the first round" : "the first " + juce::String(rest) + " rounds") + ", and the clip is over before that. Click DRAG and choose at least " + juce::String(enough) + (enough == 1 ? " bar." : " bars."));
        return {};
    }
    const juce::String stem = "PNORDE sequence " + juce::String(PnordeSequenceRender::describe(bars, beats))
        + " " + juce::String(juce::roundToInt(clip.bpm)) + "bpm";
    const auto bytes = PnordeSequenceRender::writeFile(clip.events, clip.bpm, clip.lengthBeats,
                                                       clip.numerator, clip.denominator, stem.toStdString());
    const auto file = folder.getChildFile(juce::File::createLegalFileName(stem) + ".mid");
    if (folder.createDirectory().wasOk() && file.replaceWithData(bytes.data(), bytes.size())) return file;
    say("NO CLIP WAS MADE", "PNORDE could not write it. The disk may be full, or this folder may be protected:\n" + pnordeWhere(folder));
    return {};
}

// DRAG: how many bars and beats to play ahead.
void PolyrhythmMIDIEditor::showSequenceDragMenu()
{
    const int bars = processor.getRenderBars(), beats = processor.getRenderBeats();
    const int perBar = juce::jlimit(1, 32, processor.getHostNumerator());
    juce::PopupMenu menu;
    menu.addSectionHeader("DRAG SEQUENCE  -  every lane, played ahead");
    juce::PopupMenu barMenu, beatMenu;
    for (int b : { 0, 1, 2, 3, 4, 6, 8, 12, 16, 24, 32, 48, 64, 96, 128 })
        barMenu.addItem(100 + b, b == 0 ? juce::String("No whole bars") : juce::String(b) + (b == 1 ? " bar" : " bars"), true, b == bars);
    for (int b = 0; b < juce::jmin(perBar, PnordeSequenceRender::maxBeats + 1); ++b)
        beatMenu.addItem(400 + b, b == 0 ? juce::String("+ 0 beats") : "+ " + juce::String(b) + (b == 1 ? " beat" : " beats"), true, b == beats);
    menu.addSubMenu("Bars: " + juce::String(bars), barMenu);
    menu.addSubMenu("Beats: " + juce::String(beats) + "  (of " + juce::String(perBar) + " in a bar)", beatMenu);
    menu.addSeparator();
    menu.addItem(1, "Save the clip as a .mid (Documents/PNORDE/MIDI)");
    menu.addItem(2, "Show the MIDI folder");
    menu.addSeparator();
    menu.addItem(3, "Plays from the start of every lane at " + juce::String(processor.getManualTempoEnabled()
        ? processor.getManualTempoBpm() : processor.getHostBpm(), 1) + " BPM, "
        + juce::String(perBar) + "/" + juce::String(processor.getHostDenominator()) + ". No program changes, no CHANNEL lane.", false);
    if (const int mutates = clipMutation(); mutates > 0)
        menu.addItem(4, mutates == 1 ? "MUTATE is included: the longer the clip, the more it changes." : "MUTATE is locked: the version you hear now, all the way through.", false);
    juce::Component::SafePointer<PolyrhythmMIDIEditor> safe(this);
    openMenu(menu, juce::PopupMenu::Options().withTargetComponent(&sequenceDrag),
        [safe, bars, beats](int id)
        {
            if (safe == nullptr || id == 0) return;
            if (id >= 100 && id < 400) { safe->processor.setRenderLength(id - 100, beats); safe->refreshSequenceDrag(); return; }
            if (id >= 400 && id < 500) { safe->processor.setRenderLength(bars, id - 400); safe->refreshSequenceDrag(); return; }
            if (id == 1)
            {
                const auto file = safe->writeSequenceMidi();
                if (file.existsAsFile()) file.revealToUser();
                return;
            }
            if (id == 2)
            {
                auto folder = midiClipFolder();
                if (folder.createDirectory()) folder.startAsProcess();
            }
        });
}

// v0.9.9 DRAG SEQUENCE handle: an amber clip with a MIDI glyph, like the COMPOSITION handles.
void PnordeSequenceDragHandle::paint(juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced(0.6f);
    g.setColour(fill.withAlpha(busy ? 0.55f : hover ? 0.98f : 0.86f));
    g.fillRoundedRectangle(r, 5.0f);
    g.setColour(ink.withAlpha(0.75f));
    g.drawRoundedRectangle(r, 5.0f, 1.0f);
    const float gy = r.getCentreY() - 4.0f;
    for (int k = 0; k < 4; ++k)   // a little piano-roll glyph
        g.fillRect(r.getX() + 6.0f + static_cast<float>(k) * 3.5f, gy + static_cast<float>((k * 5) % 7), 3.0f, 2.0f);
    g.setColour(ink);
    g.setFont(PnordeFonts::ui(juce::jlimit(8.5f, 11.0f, r.getHeight() * 0.45f), true));
    PnordeText::fitted(g, busy ? juce::String("PLAYING...") : text, getLocalBounds().withTrimmedLeft(22).withTrimmedRight(3),
                     juce::Justification::centredLeft, 1, 0.8f);
}

#include "PnordeStarterSongs.inl"   // v0.19.0: small songs to begin with
#include "PnordeBassStrip.inl"       // v0.17.0: the bass under the CHORD lane, and the bridge to the BASS tab
#include "PnordeCellWindow.inl"      // v0.25.0: the window of one cell (chance, every Nth time, early / late) and its signs
#include "PnordeKeysPanel.inl"       // v0.25.0: KEYS, what your MIDI keyboard does
#include "PnordeMuteButtons.inl"     // v0.25.0: the "M" of every lane
#include "PnordeMutateLane.inl"      // v0.25.0: the MUTATE lane, and the notes in the lanes it has changed
#include "PnordeRatchetCell.inl"     // v0.23.0: the window of one ratchet cell
#include "PnordeLaneMarkers.inl"     // v0.23.0: the beginning of a lane, CROP
#include "PnordeLaneArrows.inl"      // v0.14.0: the arrows on the chords of the CHORD lane
#include "PnordeMovement.inl"        // v0.24.0: everything that glides, and when the page is kept in layers
