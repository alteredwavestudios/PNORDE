// ============================================================================
// PnordeDiagramView.h - draws PnordeChordDiagram (v0.10.0, GUI only)
// ============================================================================
// WHAT IT DOES
// One look for every window: a fretboard with finger numbers, a keyboard
// coloured by hand, and the strum pattern as tab (strings) or as a small piano
// roll (keys), with stroke arrows above and the count below.
//
// WHO USES IT
//   The chord window, COMPOSITION (cards, VOICES, LEARN) and the big picture under the mouse.
// HOW TO CHANGE IT
//   What is on which string or key comes from PnordeChordDiagram.h. Here is only how it looks.
// BE CAREFUL
//   Left-handed pictures and sheet music are handled in here, so every window gets them without asking.
//   Window only, never the audio thread.
// ============================================================================
#pragma once
#include "PluginProcessor.h"
#include "PnordeChordDiagram.h"
#include "PnordeFonts.h"
#include "PnordeHandedness.h"
#include "PnordeSheetMusic.h"
#include <functional>

namespace PnordeDiagramView
{
// The colours to draw with.
struct Look { juce::Colour paper, ink, right, left, accent; };   // right / left = the two hands
constexpr float widestColumn = 74.0f;
// v0.19.0: where string s stands in a chord chart. Left-handed: the thick string is on the right.
inline float stringX(juce::Rectangle<float> box, float gap, int s) noexcept
{ return PnordeHandedness::left() ? box.getRight() - gap * static_cast<float>(s) : box.getX() + gap * static_cast<float>(s); }
inline juce::Font text(float size, bool bold = false) { return PnordeFonts::ui(size, bold); }
inline juce::String noteText(int midi, bool octave, const PnordeChordDiagram::Spelling& spell) { return juce::String(spell.name(midi, octave)); }

// What to draw: a chord, an instrument, a pattern (shape + strip are worked out once).
struct Picture
{
    std::array<int, 12> notes {};
    int count = 0, instrument = PnordeChordDiagram::guitar, packed = -1, setup = 0;   // setup = tuning + capo
    int noteLength = 0;                              // v0.13.1 NOTE LENGTH of the song
    PnordeChordDiagram::Fretboard board;
    PnordeChordDiagram::Strip strip;
    bool stringed() const noexcept { return PnordeChordDiagram::isStringed(instrument); }
    // Returns true when something changed.
    bool set(const int* chord, int n, int on, int packedPattern, int stringSetup = 0, int songNoteLength = 0)
    {
        std::array<int, 12> sorted {};
        n = juce::jlimit(0, 12, n);
        for (int i = 0; i < n; ++i) sorted[static_cast<size_t>(i)] = juce::jlimit(0, 127, chord[i]);
        std::sort(sorted.begin(), sorted.begin() + n);
        const bool editable = packedPattern >= 0 && PnordeStrum::isEditable(PnordeStrum::patternOf(packedPattern));
        stringSetup = PnordeStringTunings::clean(on, stringSetup);
        if (editable) songNoteLength = 0;            // your own strums sound as you drew them
        if (sorted == notes && n == count && on == instrument && stringSetup == setup && packedPattern == packed && songNoteLength == noteLength && !editable) return false;
        const bool newShape = sorted != notes || n != count || on != instrument || stringSetup != setup;
        notes = sorted; count = n; instrument = on; packed = packedPattern; setup = stringSetup; noteLength = songNoteLength;
        if (newShape) board = stringed() ? PnordeChordDiagram::fretboard(notes.data(), count, instrument, setup) : PnordeChordDiagram::Fretboard();
        strip = packed >= 0 ? PnordeChordDiagram::strip(PnordeStrum::pattern(PnordeStrum::patternOf(packed)), PnordeStrum::gridOf(packed),
                                                        notes.data(), count, stringed() ? &board : nullptr, instrument, 32, noteLength, PnordeFlow::barOf(PnordeStrum::patternOf(packed)))
                            : PnordeChordDiagram::Strip();
        return true;
    }
    juce::String noteText(int i) const { return juce::String(PnordeChordDiagram::Spelling::of(notes.data(), count).name(notes[static_cast<size_t>(i)], true)); }
    juce::String tab(const juce::String& title) const
    { return juce::String(PnordeChordDiagram::text(title.toStdString(), notes.data(), count, stringed() ? &board : nullptr, strip)); }
};

// An arrow for a down or up stroke.
inline void arrow(juce::Graphics& g, juce::Rectangle<float> r, bool down, float thickness)
{
    const float x = r.getCentreX();
    const juce::Line<float> line = down ? juce::Line<float>(x, r.getY(), x, r.getBottom()) : juce::Line<float>(x, r.getBottom(), x, r.getY());
    g.drawArrow(line, thickness, juce::jmin(r.getWidth(), thickness * 4.0f), juce::jmin(r.getHeight() * 0.5f, thickness * 3.4f));
}

// A chord chart with finger numbers. For big pictures (v0.13.0): scale makes the letters bigger,
// colourOf gives every note its own colour (root, third ...), names says how its notes are written
// (nullptr = guessed from the notes; a window that knows the chord knows it better).
using ColourOf = std::function<juce::Colour(int)>;
inline void fretboard(juce::Graphics& g, juce::Rectangle<float> area, const PnordeChordDiagram::Fretboard& b, const Look& look,
                      float scale = 1.0f, const ColourOf& colourOf = nullptr, const PnordeChordDiagram::Spelling* names = nullptr, int firstFret = 0, int rows = 5)
{   // firstFret, rows (v0.25.2): this piece of the neck instead of the five frets around the chord (LEARN keeps it still)
    using namespace PnordeChordDiagram;
    const auto& k = b.neck;
    const int base = firstFret > 0 ? firstFret : b.base;
    rows = juce::jmax(5, rows);
    if (!b.valid || k.strings == 0) return;
    std::vector<int> sounding;
    for (int s = 0; s < k.strings; ++s) sounding.push_back(b.note(s));
    if (PnordeSheetMusic::on())
    {   // v0.20.0: the same chord as notes. A shape that is only near the chord is not needed here: the real notes
        std::vector<int> notes;
        if (b.exact || b.wantedCount == 0) { for (int n : sounding) if (n >= 0) notes.push_back(n); } else notes.assign(b.wanted.begin(), b.wanted.begin() + b.wantedCount);
        PnordeSheetMusic::chord(g, area, notes.data(), static_cast<int>(notes.size()), b.instrument, look.ink, scale, colourOf, names);
        return;
    }
    const auto spell = names != nullptr ? *names : Spelling::of(sounding);
    const float letters = 14.0f * scale, tuned = 13.0f * scale, marks = 13.0f * scale + tuned, side = 22.0f * scale;
    const bool lefty = PnordeHandedness::left();             // v0.19.0: the number of the first fret stands beside the thick string
    auto box = area.withTrimmedTop(marks).withTrimmedBottom(letters).withTrimmedLeft(lefty ? 8.0f * scale : side).withTrimmedRight(lefty ? side : 8.0f * scale);
    const float gap = juce::jmin(box.getWidth() / static_cast<float>(k.strings - 1), box.getHeight() / 5.0f * 1.05f);
    box = box.withSizeKeepingCentre(gap * static_cast<float>(k.strings - 1), box.getHeight());
    const float row = box.getHeight() / static_cast<float>(rows);
    const float dot = rows == 5 ? juce::jmin(gap, row) * 0.40f : juce::jmin(gap * 0.42f, row * 0.49f);
    // Position dots, as on the neck: 3 5 7 9 (banjo and uke too: 10), 12 = two.
    if (k.frets)
        for (int i = 0; i < rows; ++i)
        {
            const int at = base + i + k.capo, inOctave = (at - 1) % 12 + 1;
            const bool single = inOctave == 3 || inOctave == 5 || inOctave == 7 || (b.instrument == guitar ? inOctave == 9 : inOctave == 10);
            if (!single && inOctave != 12) continue;
            const float y = box.getY() + row * (static_cast<float>(i) + 0.5f), r = juce::jmin(5.0f * scale, gap * 0.16f);
            g.setColour(look.ink.withAlpha(0.13f));
            if (single) g.fillEllipse(box.getCentreX() - r, y - r, r * 2.0f, r * 2.0f);
            else for (float side2 : { 0.25f, 0.75f }) g.fillEllipse(box.getX() + box.getWidth() * side2 - r, y - r, r * 2.0f, r * 2.0f);
        }
    for (int f = 0; f <= rows; ++f)
    {
        const bool nut = f == 0 && base == 1;
        g.setColour(look.ink.withAlpha(nut ? 0.95f : k.frets ? 0.42f : 0.16f));   // fretless: only a guide
        g.fillRect(box.getX(), box.getY() + row * static_cast<float>(f) - (nut ? 3.0f * scale : 0.5f), box.getWidth(), nut ? 3.5f * scale : scale);
    }
    if (k.capo > 0 && base == 1)
    {   // the capo replaces the nut
        g.setColour(look.accent);
        g.fillRoundedRectangle(box.getX() - dot * 0.8f, box.getY() - 5.0f * scale, box.getWidth() + dot * 1.6f, 7.0f * scale, 3.0f * scale);
    }
    if (base > 1)
    {
        g.setColour(look.ink.withAlpha(0.85f)); g.setFont(text(11.0f * scale, true));
        PnordeText::draw(g, juce::String(base), juce::Rectangle<float>(lefty ? box.getRight() + dot + 2.0f : box.getX() - side - dot + 2.0f, box.getY(), side - 4.0f, row), lefty ? juce::Justification::centredLeft : juce::Justification::centredRight);
    }
    if (b.barreFret > 0)
    {
        const float y = box.getY() + row * (static_cast<float>(b.barreFret - base) + 0.5f);
        g.setColour(look.right.withAlpha(0.55f));
        g.fillRoundedRectangle(stringX(box, gap, lefty ? b.barreTo : b.barreFrom) - dot, y - dot * 0.7f, gap * static_cast<float>(b.barreTo - b.barreFrom) + dot * 2.0f, dot * 1.4f, dot * 0.7f);
    }
    for (int s = 0; s < k.strings; ++s)
    {
        const float x = stringX(box, gap, s);
        const int f = b.fret[static_cast<size_t>(s)];
        g.setColour(look.ink.withAlpha(f < 0 ? 0.25f : 0.7f));
        g.fillRect(x - 0.6f * scale, box.getY(), 1.2f * scale, box.getHeight());
        const juce::Rectangle<float> top(x - 5.0f * scale, box.getY() - marks + tuned - 1.0f, 10.0f * scale, 10.0f * scale);
        g.setColour(look.accent); g.setFont(text(11.0f * scale, true));      // how the string is tuned
        PnordeText::draw(g, k.name[static_cast<size_t>(s)], juce::Rectangle<float>(x - 13.0f * scale, box.getY() - marks - 2.0f, 26.0f * scale, 12.0f * scale), juce::Justification::centred);
        if (f <= 0)
        {
            g.setColour(look.ink.withAlpha(f < 0 ? 0.6f : 0.95f));
            const auto mark = top.reduced(1.2f * scale);
            if (f == 0) { if (colourOf) g.setColour(colourOf(b.note(s))); g.drawEllipse(mark, (colourOf ? 2.0f : 1.4f) * scale); }
            else { g.drawLine({ mark.getTopLeft(), mark.getBottomRight() }, 1.4f * scale); g.drawLine({ mark.getTopRight(), mark.getBottomLeft() }, 1.4f * scale); }
        }
        else
        {
            const float y = box.getY() + row * (static_cast<float>(f - base) + 0.5f);
            const auto colour = colourOf ? colourOf(b.note(s)) : look.right;
            g.setColour(colour);
            g.fillEllipse(x - dot, y - dot, dot * 2.0f, dot * 2.0f);
            g.setColour(colour.contrasting(1.0f)); g.setFont(text(juce::jmax(9.0f, dot * 1.45f), true));
            PnordeText::draw(g, juce::String(b.finger[static_cast<size_t>(s)]), juce::Rectangle<float>(x - dot, y - dot, dot * 2.0f, dot * 2.0f), juce::Justification::centred);
        }
        if (f >= 0)
        {
            g.setColour(look.ink.withAlpha(0.85f)); g.setFont(text(10.0f * scale, true));
            PnordeText::draw(g, noteText(b.note(s), false, spell), juce::Rectangle<float>(x - 12.0f * scale, box.getBottom() + 2.0f, 24.0f * scale, 12.0f * scale), juce::Justification::centred);
        }
    }
}

// A keyboard with the notes of each hand. For big pictures (v0.13.0): scale makes the letters bigger;
// with colourOf every note has its own colour, and brackets above the keys show the hands.
inline void keyboard(juce::Graphics& g, juce::Rectangle<float> area, const int* notes, int count, const Look& look, bool twoHands = true,
                     float scale = 1.0f, const ColourOf& colourOf = nullptr, const PnordeChordDiagram::Spelling* names = nullptr, bool alwaysKeys = false, int roomLow = -1, int roomHigh = -1)
{   // roomLow, roomHigh (v0.25.3): these keys are always in the picture (LEARN keeps it still)
    if (PnordeSheetMusic::on() && !alwaysKeys && count > 0) { PnordeSheetMusic::chord(g, area, notes, count, PnordeChordDiagram::piano, look.ink, scale, colourOf, names); return; }      // v0.20.0
    static const bool black[12] { false, true, false, true, false, false, true, false, true, false, true, false };
    static const int whiteIndex[12] { 0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6 };
    int low = 60, high = 71;
    const auto spell = names != nullptr ? *names : PnordeChordDiagram::Spelling::of(notes, count);
    if (count > 0) { low = notes[0]; high = notes[count - 1]; }
    if (roomLow >= 0) low = juce::jmin(low, roomLow);
    if (roomHigh >= 0) high = juce::jmax(high, roomHigh);
    int from = low / 12, to = high / 12;
    while (to - from < 1) ++to;
    if (to - from < 2 && area.getWidth() > area.getHeight() * 6.0f) from > 0 ? --from : ++to;
    const int octaves = to - from + 1;
    const int left = twoHands && count > 0 ? PnordeHands::splitHands(notes, count) : 0;
    const float w = area.getWidth() / static_cast<float>(octaves * 7);
    const auto brackets = colourOf && twoHands ? area.removeFromTop(17.0f * scale) : juce::Rectangle<float>();
    if (!brackets.isEmpty())
        for (int h = 0; h < 2; ++h)
        {
            const int first = h == 0 ? 0 : left, last = h == 0 ? left - 1 : count - 1;
            if (last < first) continue;
            const auto at = [&](int note) { return brackets.getX() + w * static_cast<float>((note / 12 - from) * 7 + whiteIndex[note % 12]) + (black[note % 12] ? w * 0.68f : 0.0f); };
            const auto line = juce::Rectangle<float>(at(notes[first]) + 1.0f, brackets.getBottom() - 4.0f, at(notes[last]) + (black[notes[last] % 12] ? w * 0.64f : w) - at(notes[first]) - 2.0f, 2.0f);
            g.setColour(look.ink.withAlpha(0.9f)); g.fillRect(line);
            for (float x : { line.getX(), line.getRight() - 2.0f }) g.fillRect(x, line.getY(), 2.0f, 4.0f);
            g.setFont(text(9.5f * scale, true));
            const auto words = line.withY(brackets.getY()).withHeight(brackets.getHeight() - 4.0f).withSizeKeepingCentre(juce::jmax(90.0f * scale, line.getWidth()), brackets.getHeight() - 4.0f);
            PnordeText::draw(g, h == 0 ? "LEFT HAND" : "RIGHT HAND", words.withX(juce::jlimit(area.getX(), juce::jmax(area.getX(), area.getRight() - words.getWidth()), words.getX())), juce::Justification::centred);
        }
    std::array<int, 24> finger {};
    if (twoHands && count > 0 && count <= 24)
        for (int hand = 0; hand < 2; ++hand)
        {
            const int first = hand == 0 ? 0 : left, size = hand == 0 ? left : count - left;
            if (size < 1 || size > 5) continue;
            const auto f = PnordeHands::handFingers(notes + first, size, hand == 0);
            for (int i = 0; i < size; ++i) finger[static_cast<size_t>(first + i)] = f[static_cast<size_t>(i)];
        }
    const auto indexOf = [&](int midi) { for (int i = 0; i < count; ++i) if (notes[i] == midi) return i; return -1; };
    for (int pass = 0; pass < 2; ++pass)
        for (int midi = from * 12; midi < (to + 1) * 12; ++midi)
        {
            const bool isBlack = black[midi % 12];
            if (isBlack != (pass == 1)) continue;
            const float x = area.getX() + w * static_cast<float>((midi / 12 - from) * 7 + whiteIndex[midi % 12]) + (isBlack ? w * 0.68f : 0.0f);
            const juce::Rectangle<float> key(x, area.getY(), isBlack ? w * 0.64f : w, isBlack ? area.getHeight() * 0.60f : area.getHeight());
            const int i = indexOf(midi);
            const auto hand = colourOf && i >= 0 ? colourOf(midi) : i >= 0 && i < left ? look.left : look.right;
            g.setColour(isBlack ? juce::Colour(0xff15181f) : juce::Colour(0xfff1efe8));
            g.fillRect(key.reduced(isBlack ? 0.0f : 0.5f, 0.0f));
            g.setColour(juce::Colours::black.withAlpha(0.45f));
            g.drawRect(key, 0.7f);
            if (i < 0)
            {
                if (midi % 12 == 0 && w > 9.0f)      // C3, C4 ...: where on the keyboard this is
                {
                    g.setColour(juce::Colours::black.withAlpha(0.42f)); g.setFont(text(juce::jlimit(7.0f, 10.0f * scale, w * 0.5f)));
                    PnordeText::draw(g, juce::String("C" + std::to_string(midi / 12 - 1)), key.withTop(key.getBottom() - 13.0f * scale).expanded(4.0f, 0.0f), juce::Justification::centred);
                }
                continue;
            }
            g.setColour(hand);
            g.fillRect(key.reduced(1.2f, 1.0f).withTrimmedTop(key.getHeight() * 0.32f));
            const float size = juce::jlimit(7.5f, 12.0f * scale, w * 0.62f);
            if (const int f = i < 24 ? finger[static_cast<size_t>(i)] : 0; f > 0 && area.getHeight() >= 60.0f)
            {
                const float r = juce::jmin(8.0f * scale, w * 0.40f), above = key.getBottom() - size - 5.0f - r;      // always clear of the note name
                const float y = isBlack ? above : juce::jmin(above, area.getY() + area.getHeight() * 0.72f);
                g.setColour(juce::Colour(0xff10141d)); g.fillEllipse(key.getCentreX() - r, y - r, r * 2.0f, r * 2.0f);
                g.setColour(juce::Colours::white); g.setFont(text(r * 1.55f, true));
                PnordeText::draw(g, juce::String(f), juce::Rectangle<float>(key.getCentreX() - r, y - r, r * 2.0f, r * 2.0f), juce::Justification::centred);
            }
            g.setColour(hand.contrasting(1.0f)); g.setFont(text(size, true));
            PnordeText::draw(g, noteText(midi, false, spell), key.withTop(key.getBottom() - size - 3.0f).expanded(3.0f, 0.0f), juce::Justification::centred);
        }
}

// v0.13.0: a shape so small that only the dots fit: many of them side by side can be compared.
inline void tinyNeck(juce::Graphics& g, juce::Rectangle<float> area, const PnordeChordDiagram::Fretboard& b, const Look& look, const ColourOf& colourOf)
{
    const int strings = b.neck.strings;
    if (!b.valid || strings < 2) return;
    int low = 99, high = 0;
    for (int s = 0; s < strings; ++s) if (const int f = b.fret[static_cast<size_t>(s)]; f > 0) { low = std::min(low, f); high = std::max(high, f); }
    const int first = high <= 4 ? 1 : low, rows = 4;
    const auto box = area.withTrimmedTop(6.0f).withSizeKeepingCentre(juce::jmin(area.getWidth(), 8.0f * static_cast<float>(strings - 1)), area.getHeight() - 8.0f).withY(area.getY() + 7.0f);
    const float gap = box.getWidth() / static_cast<float>(strings - 1), row = box.getHeight() / rows, r = juce::jmin(gap, row) * 0.40f;
    for (int f = 0; f <= rows; ++f) { const bool nut = f == 0 && first == 1; g.setColour(look.ink.withAlpha(nut ? 0.9f : 0.30f)); g.fillRect(box.getX(), box.getY() + row * static_cast<float>(f) - (nut ? 1.0f : 0.4f), box.getWidth(), nut ? 2.0f : 0.8f); }
    for (int s = 0; s < strings; ++s)
    {
        const float x = stringX(box, gap, s);
        const int f = b.fret[static_cast<size_t>(s)];
        g.setColour(look.ink.withAlpha(f < 0 ? 0.18f : 0.45f)); g.fillRect(x - 0.4f, box.getY(), 0.8f, box.getHeight());
        if (f < 0) { g.setColour(look.ink.withAlpha(0.6f)); g.drawLine(x - 1.8f, box.getY() - 5.4f, x + 1.8f, box.getY() - 1.8f, 0.9f); g.drawLine(x + 1.8f, box.getY() - 5.4f, x - 1.8f, box.getY() - 1.8f, 0.9f); continue; }
        g.setColour(colourOf(b.note(s)));
        const float y = f == 0 ? box.getY() - 3.6f : box.getY() + row * (static_cast<float>(f - first) + 0.5f);
        if (f == 0) g.drawEllipse(x - 2.0f, y - 2.0f, 4.0f, 4.0f, 1.1f); else g.fillEllipse(x - r, y - r, r * 2.0f, r * 2.0f);
    }
}
// The same for keys. All pictures of a list use the same range, so higher really looks higher.
inline void tinyKeys(juce::Graphics& g, juce::Rectangle<float> area, const int* notes, int count, int fromOctave, int octaves, const ColourOf& colourOf)
{
    static const bool black[12] { false, true, false, true, false, false, true, false, true, false, true, false };
    static const int whiteIndex[12] { 0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6 };
    const float w = area.getWidth() / static_cast<float>(octaves * 7);
    g.setColour(juce::Colour(0xfff1efe8)); g.fillRect(area);
    for (int pass = 0; pass < 2; ++pass)
        for (int midi = fromOctave * 12; midi < (fromOctave + octaves) * 12; ++midi)
        {
            const bool isBlack = black[midi % 12];
            if (isBlack != (pass == 1)) continue;
            const float x = area.getX() + w * static_cast<float>((midi / 12 - fromOctave) * 7 + whiteIndex[midi % 12]) + (isBlack ? w * 0.68f : 0.0f);
            const juce::Rectangle<float> key(x, area.getY(), isBlack ? w * 0.64f : w, isBlack ? area.getHeight() * 0.60f : area.getHeight());
            const bool on = std::find(notes, notes + count, midi) != notes + count;
            if (isBlack || on) { g.setColour(on ? colourOf(midi) : juce::Colour(0xff15181f)); g.fillRect(on ? key.expanded(0.4f, 0.0f) : key); }
            if (!isBlack) { g.setColour(juce::Colours::black.withAlpha(midi % 12 == 0 ? 0.42f : 0.16f)); g.fillRect(key.getX() - 0.3f, key.getY(), 0.6f, key.getHeight()); }
        }
}

// The strokes only (menus, STRUM cells): arrows for strums, dots for picked notes.
inline void strokes(juce::Graphics& g, juce::Rectangle<float> area, const PnordeChordDiagram::Strip& s, const Look& look)
{
    using namespace PnordeChordDiagram;
    const int n = static_cast<int>(s.columns.size());
    if (n == 0) return;
    const float w = juce::jmin(18.0f, area.getWidth() / static_cast<float>(n));
    for (int i = 0; i < n; ++i)
    {
        const auto& c = s.columns[static_cast<size_t>(i)];
        const auto cell = juce::Rectangle<float>(area.getX() + w * static_cast<float>(i), area.getY(), w, area.getHeight());
        if (c.onBeat) { g.setColour(look.ink.withAlpha(0.16f)); g.fillRect(cell.getX(), cell.getY(), 1.0f, cell.getHeight()); }
        const float strong = juce::jlimit(0.45f, 1.0f, c.power);
        g.setColour((c.stroke == stop ? look.left : look.ink).withAlpha(strong));
        if (c.stroke == down || c.stroke == up) arrow(g, cell.reduced(w * 0.18f, cell.getHeight() * 0.12f), c.stroke == down, juce::jlimit(1.0f, 2.2f, w * 0.13f));
        else if (c.stroke == stop) { g.setFont(text(10.0f, true)); PnordeText::draw(g, "x", cell, juce::Justification::centred); }
        else if (c.stroke == together)
        {   // each note a dot, at its height in the chord
            const float r = juce::jlimit(1.3f, 2.4f, w * 0.17f);
            if (!c.left.empty() || !c.right.empty())
            {
                g.setColour(look.right.withAlpha(strong));
                if (!c.right.empty()) g.fillRoundedRectangle(cell.getCentreX() - r, cell.getY() + cell.getHeight() * 0.12f, r * 2.0f, cell.getHeight() * (c.right.size() > 1 ? 0.38f : 0.16f), r);
                g.setColour(look.left.withAlpha(strong));
                if (!c.left.empty()) g.fillRoundedRectangle(cell.getCentreX() - r, cell.getY() + cell.getHeight() * 0.62f, r * 2.0f, cell.getHeight() * (c.left.size() > 1 ? 0.28f : 0.16f), r);
            }
            else
                for (int k = 0; k < s.neck.strings; ++k)
                    if (c.fret[static_cast<size_t>(k)] >= 0)
                        g.fillEllipse(cell.getCentreX() - r, cell.getBottom() - cell.getHeight() * (0.12f + 0.76f * static_cast<float>(k) / static_cast<float>(s.neck.strings - 1)) - r, r * 2.0f, r * 2.0f);
        }
    }
}

// v0.13.0: the strokes, big enough to read at a glance, with the count below. It fills the width.
inline void hand(juce::Graphics& g, juce::Rectangle<float> area, const PnordeChordDiagram::Strip& s, const Look& look)
{
    using namespace PnordeChordDiagram;
    const int n = static_cast<int>(s.columns.size());
    if (n == 0) return;
    const float w = juce::jmin(46.0f, area.getWidth() / static_cast<float>(n)), counts = 13.0f;
    for (int i = 0; i < n; ++i)
    {
        const auto& c = s.columns[static_cast<size_t>(i)];
        const auto cell = juce::Rectangle<float>(area.getX() + w * static_cast<float>(i), area.getY(), w, area.getHeight() - counts);
        g.setColour(look.ink.withAlpha(c.onBeat ? 0.26f : 0.07f)); g.fillRect(cell.getX(), cell.getY(), 1.0f, cell.getHeight());
        const float strong = juce::jlimit(0.5f, 1.0f, c.power);
        g.setColour((c.stroke == stop ? look.left : look.right).withAlpha(strong));
        const float tall = cell.getHeight() * juce::jmap(strong, 0.5f, 1.0f, 0.62f, 0.92f);
        if (c.stroke == down || c.stroke == up) arrow(g, cell.withSizeKeepingCentre(juce::jmin(w - 1.0f, 18.0f), tall), c.stroke == down, juce::jlimit(1.3f, 3.2f, w * 0.13f));
        else if (c.stroke == stop) { g.setFont(text(13.0f, true)); PnordeText::draw(g, "X", cell, juce::Justification::centred); }
        else if (c.stroke == together)
            for (int k = 0; k < s.neck.strings; ++k)
                if (c.fret[static_cast<size_t>(k)] >= 0)
                {
                    const float r = juce::jlimit(1.6f, 3.4f, w * 0.17f);
                    g.fillEllipse(cell.getCentreX() - r, cell.getBottom() - cell.getHeight() * (0.10f + 0.80f * static_cast<float>(k) / static_cast<float>(juce::jmax(1, s.neck.strings - 1))) - r, r * 2.0f, r * 2.0f);
                }
        if (w >= 9.0f || c.onBeat)
        {
            g.setColour(look.ink.withAlpha(c.onBeat ? 0.95f : 0.6f)); g.setFont(PnordeFonts::mono(c.onBeat ? 11.0f : 10.0f, c.onBeat));
            PnordeText::draw(g, juce::String(c.count), juce::Rectangle<float>(cell.getX() - 4.0f, area.getBottom() - counts, w + 8.0f, counts), juce::Justification::centred);
        }
    }
}
// The best small picture of a rhythm: strokes for strings, a small piano roll for keys.
inline void thumbnail(juce::Graphics& g, juce::Rectangle<float> area, const PnordeChordDiagram::Strip& s, const Look& look);

// v0.20.0: is this picture of a rhythm sheet music? The switch decides, unless a window wants one of the two.
enum Notation { asChosen = 0, asTab, asSheet };
inline bool isSheet(Notation n) noexcept { return n == asSheet || (n == asChosen && PnordeSheetMusic::on()); }
// Where the first column begins: room for the names of the strings, or for a clef.
inline float patternLeft(float scale = 1.0f, Notation n = asChosen) noexcept { return (isSheet(n) ? 30.0f : 16.0f) * scale; }
// A shape that has the same note names but not exactly the notes? (Sheet music shows the notes themselves.)
inline bool onlyNear(const PnordeChordDiagram::Fretboard& b) noexcept { return b.valid && !b.exact && !PnordeSheetMusic::on(); }
// A keyboard looks best low and wide; a staff takes all the height it can get.
inline juce::Rectangle<float> keysBox(juce::Rectangle<float> area, float high) noexcept
{ return PnordeSheetMusic::on() ? area : area.withSizeKeepingCentre(area.getWidth(), juce::jmin(area.getHeight(), high)); }
// The button that changes the switch, for windows that paint their own buttons.
inline void paintSheetChip(juce::Graphics& g, juce::Rectangle<float> r, const Look& look)
{
    const bool on = PnordeSheetMusic::on(); const auto face = look.paper.interpolatedWith(look.accent, on ? 0.85f : 0.14f);
    g.setColour(face); g.fillRect(r); g.setColour(look.accent.withAlpha(on ? 1.0f : 0.6f)); g.drawRect(r, 1.0f);
    g.setColour(PnordeStyle::readableOn(face, look.ink)); g.setFont(text(juce::jmin(10.5f, r.getHeight() * 0.56f), true));
    PnordeText::fitted(g, "SHEET MUSIC", r.toNearestInt().reduced(3, 0), juce::Justification::centred, 1, 0.7f);
}
inline void switchSheet(juce::Component& from)
{ if (auto* window = from.findParentComponentOfClass<PnordeSheetMusic::Switch>()) window->setSheetMusic(!PnordeSheetMusic::on()); else PnordeSheetMusic::on() = !PnordeSheetMusic::on(); from.repaint(); }

// The whole pattern: arrows, tab / piano roll (or sheet music), counts. scale: bigger letters for big pictures.
inline void pattern(juce::Graphics& g, juce::Rectangle<float> area, const PnordeChordDiagram::Strip& s, const Look& look, float scale = 1.0f, Notation how = asChosen)
{
    using namespace PnordeChordDiagram;
    const int n = static_cast<int>(s.columns.size());
    if (n == 0) return;
    const float arrows = juce::jmin(18.0f * scale, area.getHeight() * 0.18f), counts = 13.0f * scale;
    const auto body = area.withTrimmedTop(arrows + 2.0f).withTrimmedBottom(counts).withTrimmedLeft(patternLeft(scale, how));
    const bool sheet = isSheet(how);
    const float w = juce::jmin(widestColumn, body.getWidth() / static_cast<float>(n));
    const float right = body.getX() + w * static_cast<float>(n);
    const int strings = sheet ? -1 : s.neck.strings;                 // -1: neither a neck nor keys
    int low = 127, high = 0;
    if (sheet) PnordeSheetMusic::rhythm(g, body, w, s, look.ink, patternLeft(scale, how), scale);
    if (strings == 0)
    {
        for (const auto& c : s.columns) { for (int m : c.left) { low = std::min(low, m); high = std::max(high, m); } for (int m : c.right) { low = std::min(low, m); high = std::max(high, m); } }
        if (high < low) return;
        while (high - low < 11) { ++high; if (high - low < 11) --low; }
    }
    // ground: beat lines, strings
    for (int i = 0; i <= n && !sheet; ++i)
    {
        const bool beat = i == n || s.columns[static_cast<size_t>(i)].onBeat;
        g.setColour(look.ink.withAlpha(beat ? 0.34f : 0.08f));
        g.fillRect(body.getX() + w * static_cast<float>(i), body.getY(), 1.0f, body.getHeight());
    }
    const float line = strings > 1 ? (body.getHeight() - 10.0f) / static_cast<float>(strings - 1) : 0.0f;
    const auto stringY = [&](int k) { return body.getBottom() - 5.0f - line * static_cast<float>(k); };
    for (int k = 0; k < strings; ++k)
    {
        g.setColour(look.ink.withAlpha(0.35f));
        g.fillRect(body.getX(), stringY(k) - 0.4f, right - body.getX(), 0.9f);
        g.setColour(look.accent); g.setFont(text(11.0f * scale, true));
        PnordeText::draw(g, s.neck.name[static_cast<size_t>(k)], juce::Rectangle<float>(area.getX() - 3.0f, stringY(k) - 6.5f * scale, 18.0f * scale, 13.0f * scale), juce::Justification::centred);
    }
    if (strings == 0)
    {
        g.setFont(text(9.5f * scale, true));
        g.setColour(look.right); PnordeText::draw(g, "R", juce::Rectangle<float>(area.getX(), body.getY(), 12.0f * scale, 14.0f * scale), juce::Justification::centred);
        g.setColour(look.left); PnordeText::draw(g, "L", juce::Rectangle<float>(area.getX(), body.getBottom() - 14.0f * scale, 12.0f * scale, 14.0f * scale), juce::Justification::centred);
    }
    // Piano: name the notes when no two of them would cover each other.
    bool named = strings == 0;
    std::vector<int> every;
    if (named) for (const auto& c : s.columns) { every.insert(every.end(), c.left.begin(), c.left.end()); every.insert(every.end(), c.right.begin(), c.right.end()); }
    const auto spell = Spelling::of(every);
    if (named)
    {
        const float unit = (body.getHeight() - 5.0f) / static_cast<float>(high - low + 1);
        for (const auto& c : s.columns)
        {
            std::vector<int> all(c.left); all.insert(all.end(), c.right.begin(), c.right.end());
            std::sort(all.begin(), all.end());
            for (size_t i = 1; i < all.size(); ++i) named = named && (all[i] == all[i - 1] || static_cast<float>(all[i] - all[i - 1]) * unit >= 11.0f);
        }
    }
    const float digit = juce::jlimit(8.0f, 12.0f * scale, juce::jmin(w * 0.62f, strings > 1 ? line * 0.95f : 12.0f));
    for (int i = 0; i < n; ++i)
    {
        const auto& c = s.columns[static_cast<size_t>(i)];
        const float x = body.getX() + w * static_cast<float>(i), middle = x + w * 0.5f;
        const float strong = juce::jlimit(0.5f, 1.0f, c.power);
        const juce::Rectangle<float> top(x, area.getY(), w, arrows);
        g.setColour((c.stroke == stop ? look.left : look.accent).withAlpha(strong));
        if (c.stroke == down || c.stroke == up) arrow(g, top.withSizeKeepingCentre(juce::jmin(w - 1.0f, 12.0f * scale), arrows - 2.0f), c.stroke == down, juce::jlimit(1.2f, 2.4f * scale, w * 0.12f));
        else if (c.stroke == stop) { g.setFont(text(12.0f * scale, true)); PnordeText::draw(g, "X", top, juce::Justification::centred); }
        for (int k = 0; k < strings; ++k)
        {
            const int f = c.fret[static_cast<size_t>(k)];
            if (f < 0) continue;
            const juce::Rectangle<float> at(middle - digit * 0.75f, stringY(k) - digit * 0.6f, digit * 1.5f, digit * 1.2f);
            g.setColour(look.paper); g.fillRect(at.reduced(f > 9 ? 0.0f : digit * 0.22f, 0.0f));
            g.setColour(look.ink.withAlpha(strong)); g.setFont(text(digit, true));
            PnordeText::draw(g, juce::String(f), at.expanded(3.0f, 2.0f), juce::Justification::centred);
        }
        if (strings == 0)
        {
            const float unit = (body.getHeight() - 5.0f) / static_cast<float>(high - low + 1);
            const float h = named ? 11.0f : juce::jlimit(3.0f, 9.0f, unit * 1.3f);
            const float len = juce::jmax(4.0f, juce::jmin(right - x - 1.0f, w * juce::jmin(s.once ? 1.0f : c.length, static_cast<float>(n - i)) - 2.0f));
            for (int hand = 0; hand < 2; ++hand)
                for (int m : hand == 0 ? c.left : c.right)
                {
                    g.setColour((hand == 0 ? look.left : look.right).withAlpha(strong));
                    const juce::Rectangle<float> bar(x + 1.5f, body.getBottom() - 2.5f - unit * (static_cast<float>(m - low) + 0.5f) - h * 0.5f, len, h);
                    g.fillRoundedRectangle(bar, 2.0f);
                    if (named && len >= 16.0f)
                    {
                        g.setColour(juce::Colour(0xff10141d)); g.setFont(text(juce::jmin(10.5f, h * 0.95f), true));
                        PnordeText::draw(g, noteText(m, false, spell), bar.withTrimmedLeft(4.0f), juce::Justification::centredLeft);
                    }
                }
        }
        if (w >= 9.0f || c.onBeat)
        {
            g.setColour(look.ink.withAlpha(c.onBeat ? 0.95f : 0.7f)); g.setFont(PnordeFonts::mono((c.onBeat ? 11.0f : 10.0f) * scale, c.onBeat));   // a clear "&"
            PnordeText::draw(g, juce::String(c.count), juce::Rectangle<float>(x - 4.0f, area.getBottom() - counts, w + 8.0f, counts), juce::Justification::centred);
        }
    }
}

inline void thumbnail(juce::Graphics& g, juce::Rectangle<float> area, const PnordeChordDiagram::Strip& s, const Look& look)
{ if (s.neck.strings > 0) hand(g, area, s, look); else pattern(g, area, s, look, 1.0f, asTab); }      // too small for notes on a staff

// Where the chord and the pattern go. Wide areas: side by side; tall ones: one above the other.
struct Split { juce::Rectangle<float> chord, pattern; bool wide = false; };
// Divides the space between chord and rhythm.
inline Split split(juce::Rectangle<float> area, const Picture& p, bool withPattern)
{
    Split s;
    s.wide = area.getWidth() > area.getHeight() * (p.stringed() ? 1.5f : 3.2f);
    if (!withPattern || p.strip.columns.empty()) { s.chord = area; return s; }
    s.chord = s.wide ? area.removeFromLeft(p.stringed() ? juce::jmin(area.getHeight() * 0.95f, area.getWidth() * 0.36f) : area.getWidth() * 0.40f)
                     : area.removeFromTop(area.getHeight() * (p.stringed() ? 0.58f : 0.44f));
    s.wide ? area.removeFromLeft(12.0f) : area.removeFromTop(8.0f);
    s.pattern = area;
    return s;
}
// Which column of pattern() a point is on (-1 = none).
inline int columnAt(juce::Rectangle<float> area, const PnordeChordDiagram::Strip& s, juce::Point<float> at)
{
    const int n = static_cast<int>(s.columns.size());
    if (n == 0 || !area.contains(at)) return -1;
    const float left = patternLeft(), w = juce::jmin(widestColumn, (area.getWidth() - left) / static_cast<float>(n));
    const int c = static_cast<int>(std::floor((at.x - area.getX() - left) / w));
    return c >= 0 && c < n ? c : -1;
}
// Chord and rhythm in one picture.
inline void draw(juce::Graphics& g, juce::Rectangle<float> area, const Picture& p, const Look& look, bool withPattern = true)
{
    if (p.count <= 0) return;
    const auto parts = split(area, p, withPattern);
    const bool strip = !parts.pattern.isEmpty(), wide = parts.wide;
    auto chord = parts.chord;
    if (p.stringed())
    {
        const bool nearest = onlyNear(p.board);
        fretboard(g, nearest ? chord.withTrimmedBottom(12.0f) : chord, p.board, look);
        if (nearest)
        {
            g.setColour(look.ink.withAlpha(0.65f)); g.setFont(text(9.5f));
            PnordeText::fitted(g, "nearest shape, same note names", chord.removeFromBottom(12.0f).toNearestInt(), juce::Justification::centred, 1);
        }
    }
    else keyboard(g, (wide || !strip) && !PnordeSheetMusic::on() ? chord.withSizeKeepingCentre(chord.getWidth(), juce::jmin(chord.getHeight(), chord.getWidth() * 0.34f)) : chord, p.notes.data(), p.count, look);
    if (strip) pattern(g, parts.pattern, p.strip, look);
}

// ---- v0.11.0: which tuning, which capo ---------------------------------------------
// Two small drop-downs above a string instrument: [ TUNING  DROP D  v ] [ CAPO 2  v ]
struct TuningBar
{
    juce::Rectangle<float> tuning, capo;
    static TuningBar in(juce::Rectangle<float> area, int instrument)
    {
        TuningBar b;
        if (!PnordeChordDiagram::isStringed(instrument)) return b;
        if (PnordeStringTunings::hasCapo(instrument)) { b.capo = area.removeFromRight(juce::jmin(92.0f, area.getWidth() * 0.42f)); area.removeFromRight(4.0f); }
        b.tuning = area;
        return b;
    }
    int at(juce::Point<float> p) const { return tuning.contains(p) ? 1 : capo.contains(p) ? 2 : 0; }
};
// The tuning and capo menus above a chart.
inline void paintTuningBar(juce::Graphics& g, const TuningBar& bar, int instrument, int setup, const Look& look)
{
    const auto* t = PnordeStringTunings::tuning(instrument, setup);
    if (t == nullptr) return;
    const int capo = PnordeStringTunings::capoOf(PnordeStringTunings::clean(instrument, setup));
    const auto box = [&](juce::Rectangle<float> r, const juce::String& words, bool special)
    {
        if (r.isEmpty()) return;
        g.setColour(look.paper.interpolatedWith(look.accent, special ? 0.42f : 0.14f)); g.fillRect(r);
        g.setColour(look.accent.withAlpha(special ? 1.0f : 0.6f)); g.drawRect(r, 1.0f);
        g.setColour(look.ink); g.setFont(text(juce::jmin(11.5f, r.getHeight() * 0.58f), true));
        PnordeText::fitted(g, words, r.toNearestInt().withTrimmedLeft(7).withTrimmedRight(16), juce::Justification::centredLeft, 1, 0.7f);
        juce::Path v; const juce::Point<float> c(r.getRight() - 10.0f, r.getCentreY());
        v.startNewSubPath(c.x - 3.5f, c.y - 1.8f); v.lineTo(c.x, c.y + 2.2f); v.lineTo(c.x + 3.5f, c.y - 1.8f);
        g.strokePath(v, juce::PathStrokeType(1.5f));
    };
    const bool roomy = bar.tuning.getWidth() > 190.0f;
    box(bar.tuning, (roomy ? "TUNING   " : "") + juce::String(t->name) + (roomy ? "   " + juce::String(PnordeStringTunings::strings(*t)) : juce::String()), PnordeStringTunings::tuningOf(setup) != 0);
    box(bar.capo, capo == 0 ? juce::String("NO CAPO") : "CAPO " + juce::String(capo), capo != 0);
}
// Opens the list for part 1 (tuning) or 2 (capo) and hands back the new setup.
inline void showTuningMenu(juce::Component& owner, const TuningBar& bar, int part, int instrument, int setup, std::function<void(int)> chosen)
{
    using namespace PnordeStringTunings;
    setup = clean(instrument, setup);
    juce::PopupMenu menu;
    if (part == 1)
    {
        const auto& all = tunings(instrument);
        const char* group = "";
        for (size_t i = 0; i < all.size(); ++i)
        {
            if (juce::String(group) != all[i].group) { group = all[i].group; menu.addSectionHeader(group); }
            menu.addItem(static_cast<int>(i) + 1, juce::String(all[i].name) + "    " + juce::String(strings(all[i])), true, static_cast<int>(i) == tuningOf(setup));
        }
        menu.addSeparator();
        menu.addItem(9000, "Left-handed pictures", true, PnordeHandedness::left());      // v0.19.0
        menu.addItem(9001, "Sheet music instead of diagrams", true, PnordeSheetMusic::on());      // v0.20.0
    }
    else
        for (int c = 0; c <= highestCapo; ++c) menu.addItem(c + 1, c == 0 ? juce::String("No capo") : "Capo on fret " + juce::String(c), true, c == capoOf(setup));
    juce::Component::SafePointer<juce::Component> safe(&owner);
    const auto area = owner.localAreaToGlobal((part == 1 ? bar.tuning : bar.capo).toNearestInt());
    menu.setLookAndFeel(&owner.getLookAndFeel());
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&owner).withTargetScreenArea(area), [safe, part, setup, chosen = std::move(chosen)](int id)
    {
        if (safe == nullptr || id == 0) return;
        if (id == 9001) { switchSheet(*safe); return; }
        if (id == 9000) { if (auto* window = safe->findParentComponentOfClass<PnordeHandedness>()) window->setLeftHanded(!PnordeHandedness::left()); return; }
        chosen(part == 1 ? pack(id - 1, capoOf(setup)) : pack(tuningOf(setup), id - 1));
    });
}

// A strum pattern in a menu: its name and what the hands do.
class PatternItem final : public juce::PopupMenu::CustomComponent
{
public:
    PatternItem(int patternIndex, const int* notes, int count, bool isTicked, bool isAvailable)
        : juce::PopupMenu::CustomComponent(true), index(patternIndex), ticked(isTicked), usable(isAvailable)
    {
        static const int sample[6] { 40, 47, 52, 56, 59, 64 };
        const bool own = notes != nullptr && count >= 3;
        const auto& p = PnordeStrum::pattern(index);
        const int on = PnordeChordDiagram::forFamily(p.family);
        picture.set(own ? notes : sample, own ? count : on == PnordeChordDiagram::piano ? 6 : on == PnordeChordDiagram::ukulele ? 4 : 6, on, PnordeStrum::pack(index, -1));
    }
    void getIdealSize(int& w, int& h) override { w = 460; h = 28; }
    void paint(juce::Graphics& g) override
    {
        auto& lf = getLookAndFeel();
        const bool on = isItemHighlighted();
        const auto back = lf.findColour(on ? juce::PopupMenu::highlightedBackgroundColourId : juce::PopupMenu::backgroundColourId);
        const auto ink = lf.findColour(on ? juce::PopupMenu::highlightedTextColourId : juce::PopupMenu::textColourId).withMultipliedAlpha(usable ? 1.0f : 0.45f);
        if (on) g.fillAll(back);
        g.setColour(ink);
        if (ticked) g.fillEllipse(7.0f, getHeight() * 0.5f - 3.0f, 6.0f, 6.0f);
        g.setFont(text(13.0f, ticked));
        PnordeText::fitted(g, PnordeStrum::pattern(index).name, 20, 0, 182, getHeight(), juce::Justification::centredLeft, 1);
        const Look look { back, ink, juce::Colour(0xff35b7a4).withMultipliedAlpha(usable ? 1.0f : 0.45f), juce::Colour(0xffe08a3c).withMultipliedAlpha(usable ? 1.0f : 0.45f), ink };
        strokes(g, juce::Rectangle<float>(208.0f, 3.0f, 244.0f, static_cast<float>(getHeight()) - 6.0f), picture.strip, look);
    }
private:
    int index;
    bool ticked, usable;
    Picture picture;
};
// One rhythm in a menu, with its picture.
inline void addPattern(juce::PopupMenu& menu, int id, int patternIndex, const int* notes, int count, bool ticked, bool available)
{
    menu.addCustomItem(id, std::make_unique<PatternItem>(patternIndex, notes, count, ticked, available), nullptr, PnordeStrum::pattern(patternIndex).name);
}
}
