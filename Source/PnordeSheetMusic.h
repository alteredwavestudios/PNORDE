// ============================================================================
// PnordeSheetMusic.h - chords and strums as sheet music (v0.20.0, GUI only)
// ============================================================================
// WHAT IT DOES
//   Draws the same things as the diagrams, but as notes on a staff:
//     chord()    one chord: round notes, one above the other, with their letters beside them
//     rhythm()   a whole strum: notes, rests, beams and ties, with the strokes above and the count below
//   One switch decides which of the two you see: on(). Off = diagrams, as it always was.
//
// WHO USES IT
//   PnordeDiagramView.h asks on() in fretboard(), keyboard() and pattern(). So every picture in PNORDE follows
//   the switch by itself. The STRUM page can also show rhythm() for its SHEET cards, whatever the switch says.
//   The switch is changed in COMPOSITION (NOTES), in the gear menu and in the Preferences; it belongs to you
//   and not to a song ("sheetMusic" in the preferences).
//
// HOW IT WORKS
//   Height: a staff has a line or a space for every letter, not for every key. place() turns a note into such
//   a step (C4 = 35) and a sign (sharp or flat), with the same letters as everywhere else (Spelling).
//   Staves: guitar, banjo and oud are written an octave higher than they sound, as in every songbook; the
//   small 8 below the clef says so. Ukulele and mandolin are written as they sound. Keys, strings and the
//   rest get the treble staff, the bass staff or both, whatever their notes need.
//   Signs: there is no key signature. A sharp or flat stands right beside its note, so you do not have to
//   remember anything. In a rhythm it counts until the end of the bar, as usual.
//   Time: inside, a beat has 24 ticks. A stroke lasts until the next one when its strum rings, else as long
//   as it sounds. split() cuts that into note values and never hides a beat: what goes on is tied.
//   Groups: Beats says how a bar is counted. In 4/4 every quarter is a group, in 6/8 three eighths are (v0.21.0). A beam
//   never crosses the end of a group.
//
// HOW TO CHANGE IT
//   the look of a sign    treble(), bass(), sharp() ... are drawn from a few points, in units of one staff space
//   other staves          written(), stavesFor()
//   note values           split()
//   how notes are joined  Beats
//
// BE CAREFUL
//   Our own drawings on purpose: a music font would be a download and another licence.
//   The columns of rhythm() stand exactly where those of PnordeDiagramView::pattern() stand, because the
//   line of PLAY and the mouse use one calculation for both (PnordeDiagramView::patternLeft(), columnAt()).
// ============================================================================
#pragma once
#include <JuceHeader.h>
#include "PnordeAccess.h"
#include "PnordeChordDiagram.h"
#include "PnordeFonts.h"
#include "PnordeMeter.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <map>
#include <vector>

namespace PnordeSheetMusic
{
using ColourOf = std::function<juce::Colour(int)>;
using Spelling = PnordeChordDiagram::Spelling;
using Point = juce::Point<float>;

// The switch. All windows of this program share it (message thread only).
inline bool& on() noexcept { static bool sheet = false; return sheet; }
// The main window: changes the switch, remembers it and draws everything again.
struct Switch
{
    virtual void setSheetMusic(bool shown) = 0;
    virtual ~Switch() = default;
};

// ---- where a note stands ---------------------------------------------------------------------------
struct Placed { int midi = 60, step = 35, sign = 0; };                // step: C4 = 35, D4 = 36 ... sign: -1 flat, 1 sharp
inline constexpr int trebleBottom = 37, bassBottom = 25, middleC = 35; // the lowest line: E4 and G2
// Written where? Guitar, banjo and oud: one octave higher than they sound.
inline int written(int midi, int instrument) noexcept
{ return instrument == PnordeChordDiagram::guitar || instrument == PnordeChordDiagram::banjo || instrument == PnordeChordDiagram::oud ? midi + 12 : midi; }
inline Placed place(int midi, int instrument, const Spelling& names)
{
    static const int letters[7] { 5, 6, 0, 1, 2, 3, 4 };                  // A B C D E F G
    Placed p; p.midi = midi;
    const auto word = names.name(midi, false);
    if (word.empty() || word[0] < 'A' || word[0] > 'G') return p;
    p.sign = word.size() > 1 ? (word[1] == '#' ? 1 : -1) : 0;
    p.step = written(midi, instrument) / 12 * 7 + letters[word[0] - 'A'];
    return p;
}
// Which staves these notes need.
struct Staves { bool treble = true, bass = false; };
inline Staves stavesFor(const std::vector<Placed>& notes, int instrument) noexcept
{
    if (instrument != PnordeChordDiagram::piano || notes.empty()) return {};
    int low = 999, high = 0;
    for (const auto& n : notes) { low = std::min(low, n.step); high = std::max(high, n.step); }
    if (low >= middleC - 2) return { true, false };                       // A3 and higher
    if (high <= middleC + 1) return { false, true };                      // D4 and lower
    return { true, true };
}

// ---- the signs: a line that gets thicker and thinner, like a pen ------------------------------------
struct Ink { float x, y, width; };
inline juce::Path pen(const std::vector<Ink>& points)
{   // through all points, smoothly (Catmull-Rom); then once around it
    std::vector<Ink> line;
    const int n = static_cast<int>(points.size());
    const auto at = [&](int i) { return points[static_cast<size_t>(std::clamp(i, 0, n - 1))]; };
    const auto mix = [](float a, float b, float c, float d, float t)
    { return 0.5f * (2.0f * b + (c - a) * t + (2.0f * a - 5.0f * b + 4.0f * c - d) * t * t + (3.0f * b - a - 3.0f * c + d) * t * t * t); };
    for (int i = 0; i + 1 < n; ++i)
        for (int k = 0; k < 8; ++k)
        {
            const float t = static_cast<float>(k) / 8.0f; const auto a = at(i - 1), b = at(i), c = at(i + 1), d = at(i + 2);
            line.push_back({ mix(a.x, b.x, c.x, d.x, t), mix(a.y, b.y, c.y, d.y, t), b.width + (c.width - b.width) * t });
        }
    line.push_back(points.back());
    juce::Path p; std::vector<Point> back;
    for (size_t i = 0; i < line.size(); ++i)
    {
        const auto& a = line[i > 0 ? i - 1 : 0]; const auto& b = line[std::min(i + 1, line.size() - 1)];
        const float dx = b.x - a.x, dy = b.y - a.y, length = std::max(1.0e-5f, std::sqrt(dx * dx + dy * dy)), half = line[i].width * 0.5f;
        const Point side(-dy / length * half, dx / length * half);
        const Point out(line[i].x + side.x, line[i].y + side.y);
        if (i == 0) p.startNewSubPath(out); else p.lineTo(out);
        back.push_back({ line[i].x - side.x, line[i].y - side.y });
    }
    for (size_t i = back.size(); i-- > 0;) p.lineTo(back[i]);
    p.closeSubPath();
    return p;
}
// All signs are kept in units of one staff space, around (0, 0) = the line or space they belong to.
inline const juce::Path& treble()
{   // around the G line
    static const juce::Path path = []
    {
        auto p = pen({ { -0.05f, 0.42f, 0.10f }, { -0.52f, 0.12f, 0.12f }, { -0.34f, -0.48f, 0.17f }, { 0.22f, -0.66f, 0.26f }, { 0.86f, -0.08f, 0.33f }, { 0.68f, 0.72f, 0.24f }, { 0.02f, 1.02f, 0.15f },
                       { -0.82f, 0.74f, 0.24f }, { -1.20f, -0.12f, 0.36f }, { -0.90f, -1.12f, 0.35f }, { -0.14f, -2.04f, 0.27f }, { 0.46f, -2.95f, 0.24f }, { 0.56f, -3.85f, 0.18f }, { 0.28f, -4.42f, 0.11f },
                       { -0.10f, -3.98f, 0.17f }, { -0.20f, -3.05f, 0.16f }, { -0.02f, -1.20f, 0.14f }, { 0.26f, 1.15f, 0.14f }, { 0.34f, 1.95f, 0.14f }, { 0.04f, 2.48f, 0.13f }, { -0.40f, 2.38f, 0.12f } });
        p.addEllipse(-0.80f, 1.72f, 0.60f, 0.60f);
        return p;
    }();
    return path;
}
inline const juce::Path& bass()
{   // around the F line
    static const juce::Path path = []
    {
        auto p = pen({ { -0.92f, 0.02f, 0.08f }, { -0.72f, -0.62f, 0.14f }, { 0.02f, -0.98f, 0.18f }, { 0.68f, -0.52f, 0.36f }, { 0.74f, 0.38f, 0.38f }, { 0.30f, 1.36f, 0.26f }, { -0.40f, 2.06f, 0.14f }, { -1.06f, 2.46f, 0.06f } });
        p.addEllipse(-0.98f, -0.32f, 0.66f, 0.66f);
        p.addEllipse(1.20f, -0.67f, 0.34f, 0.34f); p.addEllipse(1.20f, 0.33f, 0.34f, 0.34f);
        return p;
    }();
    return path;
}
inline const juce::Path& sharp()
{
    static const juce::Path path = []
    {
        juce::Path p;
        p.addRectangle(-0.27f, -1.22f, 0.12f, 2.56f); p.addRectangle(0.15f, -1.34f, 0.12f, 2.56f);
        for (float y : { -0.42f, 0.42f }) p.addQuadrilateral(-0.52f, y + 0.02f, 0.52f, y - 0.26f, 0.52f, y + 0.02f, -0.52f, y + 0.30f);
        return p;
    }();
    return path;
}
inline const juce::Path& flat()
{
    static const juce::Path path = []
    {
        auto p = pen({ { -0.30f, -0.12f, 0.12f }, { 0.08f, -0.46f, 0.26f }, { 0.36f, -0.16f, 0.30f }, { 0.12f, 0.30f, 0.20f }, { -0.32f, 0.62f, 0.08f } });
        p.addRectangle(-0.40f, -1.72f, 0.13f, 2.38f);
        return p;
    }();
    return path;
}
inline const juce::Path& natural()
{
    static const juce::Path path = []
    {
        juce::Path p;
        p.addRectangle(-0.34f, -1.40f, 0.12f, 2.05f); p.addRectangle(0.22f, -0.65f, 0.12f, 2.05f);
        for (float y : { -0.50f, 0.42f }) p.addQuadrilateral(-0.34f, y + 0.06f, 0.34f, y - 0.14f, 0.34f, y + 0.14f, -0.34f, y + 0.34f);
        return p;
    }();
    return path;
}
inline const juce::Path& quarterRest()
{
    static const juce::Path path = []
    {
        auto p = pen({ { -0.26f, -1.42f, 0.08f }, { 0.12f, -0.92f, 0.30f }, { 0.24f, -0.58f, 0.40f }, { -0.14f, -0.06f, 0.40f }, { 0.16f, 0.40f, 0.24f }, { 0.40f, 0.72f, 0.08f } });
        p.addPath(pen({ { 0.36f, 0.68f, 0.10f }, { -0.12f, 0.50f, 0.30f }, { -0.26f, 0.90f, 0.22f }, { 0.04f, 1.34f, 0.06f } }));
        return p;
    }();
    return path;
}
// One hook = an eighth, two = a sixteenth, three = a thirty-second.
inline juce::Path hookedRest(int hooks)
{
    juce::Path p;
    for (int i = 0; i < hooks; ++i)
    {
        const float y = -0.5f + static_cast<float>(i), x = -0.16f * static_cast<float>(i);
        p.addEllipse(x - 0.48f, y - 0.24f, 0.44f, 0.44f);
        p.addPath(pen({ { x - 0.34f, y + 0.10f, 0.10f }, { x + 0.02f, y + 0.12f, 0.12f }, { x + 0.36f, y - 0.24f, 0.10f } }));
    }
    const float bottom = 0.45f + static_cast<float>(hooks) * 0.95f - 0.5f;
    p.addPath(pen({ { 0.36f, -0.74f, 0.12f }, { 0.36f - 0.16f * (bottom + 0.74f), bottom, 0.12f } }));
    return p;
}
inline void stamp(juce::Graphics& g, const juce::Path& sign, float x, float y, float space)
{ g.fillPath(sign, juce::AffineTransform::scale(space).translated(x, y)); }

enum Head { full = 0, open, whole, cross };
inline constexpr float headWidth = 0.62f;                                 // half of it, in staff spaces
// The head of a note.
inline void head(juce::Graphics& g, Head kind, float x, float y, float space)
{
    juce::Path p;
    if (kind == cross)
    {
        const float r = space * 0.46f;
        g.drawLine(x - r, y - r, x + r, y + r, juce::jmax(1.0f, space * 0.20f)); g.drawLine(x - r, y + r, x + r, y - r, juce::jmax(1.0f, space * 0.20f));
        return;
    }
    const bool wide = kind == whole;
    const float w = wide ? 0.76f : headWidth, h = wide ? 0.48f : 0.45f;
    p.addEllipse(-w, -h, w * 2.0f, h * 2.0f);
    if (!wide) p.applyTransform(juce::AffineTransform::rotation(-0.36f));
    if (kind != full)
    {   // the hole
        juce::Path hole;
        if (wide) { hole.addEllipse(-0.30f, -0.40f, 0.60f, 0.80f); hole.applyTransform(juce::AffineTransform::rotation(-0.42f)); }
        else { hole.addEllipse(-0.50f, -0.21f, 1.0f, 0.42f); hole.applyTransform(juce::AffineTransform::rotation(-0.50f)); }
        p.addPath(hole); p.setUsingNonZeroWinding(false);
    }
    stamp(g, p, x, y, space);
}

// ---- the staves of one picture ----------------------------------------------------------------------
struct Page
{
    Staves staves;
    float space = 8.0f, trebleY = 0.0f, bassY = 0.0f;                     // y of the lowest line of each staff
    bool upper(int step) const noexcept { return staves.treble && (!staves.bass || step >= middleC); }
    float y(int step) const noexcept
    { return upper(step) ? trebleY - static_cast<float>(step - trebleBottom) * space * 0.5f : bassY - static_cast<float>(step - bassBottom) * space * 0.5f; }
};
// Makes the staves as big as the place allows. above / below: free staff spaces for beams and strokes.
inline Page fit(juce::Rectangle<float> area, const std::vector<Placed>& notes, int instrument, float above, float below, float biggest,
                const Staves* wanted = nullptr)                             // v0.21.0: these staves, whatever the notes are
{
    Page p; p.staves = wanted != nullptr ? *wanted : stavesFor(notes, instrument);
    const auto& s = p.staves;
    int low = s.bass ? bassBottom - 1 : trebleBottom - 4, high = s.treble ? trebleBottom + 11 : bassBottom + 9;      // the clefs stick out
    for (const auto& n : notes) { low = std::min(low, n.step); high = std::max(high, n.step); }
    const float between = 3.3f;                                           // staff spaces between the two staves
    // both staves: their real distance is one ledger line, but a hand needs room
    const float extra = s.treble && s.bass ? between - 2.0f : 0.0f;
    const float tall = static_cast<float>(high - low) * 0.5f + extra + above + below + 1.0f;
    p.space = juce::jmin(biggest, area.getHeight() / tall);
    const float used = p.space * tall, top = area.getY() + (area.getHeight() - used) * 0.5f + p.space * (above + 0.5f);
    const int topStep = high;
    if (s.treble)
    {
        p.trebleY = top + static_cast<float>(topStep - trebleBottom) * p.space * 0.5f;
        p.bassY = p.trebleY + static_cast<float>(trebleBottom - bassBottom) * p.space * 0.5f + extra * p.space;
    }
    else p.bassY = top + static_cast<float>(topStep - bassBottom) * p.space * 0.5f;
    return p;
}
// v0.23.1: coloured lines (PnordeAccess::letters). The ink tells whether the paper is dark.
inline bool onDark(juce::Colour ink) noexcept { return ink.getPerceivedBrightness() > 0.5f; }
inline juce::Colour stepColour(int step, juce::Colour ink) noexcept { return PnordeAccess::letterColour(step, onDark(ink)); }
// The room for the letters in front of a coloured staff, in staff spaces: E G B D F, and beside them F A C E.
inline float letterRoom() noexcept { return PnordeAccess::now().letters ? 2.1f : 0.0f; }
// A staff with coloured lines and spaces and their letters, for easier reading.
inline void letterLines(juce::Graphics& g, float bottom, int bottomStep, float space, float left, float right, float thin, juce::Colour ink)
{
    const float from = left + letterRoom() * space, size = juce::jlimit(6.5f, 14.0f, space * 1.08f);
    const auto y = [&](int i) { return bottom - space * 0.5f * static_cast<float>(i); };
    for (int i = 1; i < 8; i += 2) { g.setColour(stepColour(bottomStep + i, ink).withAlpha(0.17f)); g.fillRect(from, y(i + 1), right - from, space); }
    for (int i = 0; i < 9; i += 2) { g.setColour(stepColour(bottomStep + i, ink)); g.fillRect(from, y(i) - thin * 0.8f, right - from, thin * 1.6f); }
    if (space < 5.0f) return;                                             // nobody could read them
    g.setFont(PnordeFonts::ui(size, true));
    for (int i = 0; i < 9; ++i)
    {
        g.setColour(stepColour(bottomStep + i, ink));
        PnordeText::draw(g, juce::String::charToString(static_cast<juce::juce_wchar>("CDEFGAB"[(bottomStep + i) % 7])),
                         juce::Rectangle<float>(left + (i % 2 == 0 ? 1.02f : 0.0f) * space, y(i) - size * 0.6f, space * 1.0f, size * 1.2f), juce::Justification::centred, false);
    }
}
// The lines and the clefs. x: where the clef stands.
inline void lines(juce::Graphics& g, const Page& p, float left, float right, float clefX, int instrument, juce::Colour ink)
{
    const float thin = juce::jlimit(0.7f, 1.4f, p.space * 0.11f);
    for (int staff = 0; staff < 2; ++staff)
    {
        if (!(staff == 0 ? p.staves.treble : p.staves.bass)) continue;
        const float bottom = staff == 0 ? p.trebleY : p.bassY;
        g.setColour(ink.withMultipliedAlpha(0.50f));
        if (PnordeAccess::now().letters) letterLines(g, bottom, staff == 0 ? trebleBottom : bassBottom, p.space, left, right, thin, ink);
        else for (int i = 0; i < 5; ++i) g.fillRect(left, bottom - p.space * static_cast<float>(i) - thin * 0.5f, right - left, thin);
        g.setColour(ink.withMultipliedAlpha(0.90f));
        if (staff == 0) stamp(g, treble(), clefX, bottom - p.space, p.space); else stamp(g, bass(), clefX, bottom - p.space * 3.0f, p.space);
        if (staff == 0 && written(60, instrument) != 60)
        { g.setFont(PnordeFonts::ui(juce::jmax(7.0f, p.space * 1.5f), true)); PnordeText::draw(g, "8", juce::Rectangle<float>(clefX - p.space * 1.0f, bottom + p.space * 1.55f, p.space * 2.6f, p.space * 1.6f), juce::Justification::centred); }
    }
    if (p.staves.treble && p.staves.bass)
    {   // one instrument
        g.setColour(ink.withMultipliedAlpha(0.65f)); g.fillRect(left + letterRoom() * p.space - thin, p.trebleY - p.space * 4.0f, thin * 1.6f, p.bassY - p.trebleY + p.space * 4.0f);
    }
}
// The short lines for notes above and below a staff.
inline void ledgers(juce::Graphics& g, const Page& p, int step, float x, juce::Colour ink, float half)
{
    const float thin = juce::jlimit(0.7f, 1.4f, p.space * 0.12f);
    const int bottom = p.upper(step) ? trebleBottom : bassBottom;
    const auto pick = [&](int s) { g.setColour(PnordeAccess::now().letters ? stepColour(s, ink) : ink.withMultipliedAlpha(0.70f)); };
    for (int s = bottom - 2; s >= step; s -= 2) { pick(s); g.fillRect(x - half * p.space, p.y(bottom) + static_cast<float>(bottom - s) * p.space * 0.5f - thin * 0.5f, half * 2.0f * p.space, thin); }
    for (int s = bottom + 10; s <= step; s += 2) { pick(s); g.fillRect(x - half * p.space, p.y(bottom) - static_cast<float>(s - bottom) * p.space * 0.5f - thin * 0.5f, half * 2.0f * p.space, thin); }
}
inline const juce::Path& signOf(int sign) { return sign > 0 ? sharp() : sign < 0 ? flat() : natural(); }

// ---- one chord --------------------------------------------------------------------------------------
// ink: lines and notes. colourOf: every note in its own colour (big pictures), else all in `ink`.
inline void chord(juce::Graphics& g, juce::Rectangle<float> area, const int* midi, int count, int instrument, juce::Colour ink, float scale = 1.0f,
                  const ColourOf& colourOf = nullptr, const Spelling* names = nullptr)
{
    std::vector<int> sorted(midi, midi + std::max(0, count));
    std::sort(sorted.begin(), sorted.end()); sorted.erase(std::unique(sorted.begin(), sorted.end()), sorted.end());
    if (sorted.empty() || area.getWidth() < 12.0f || area.getHeight() < 12.0f) return;
    const auto spell = names != nullptr ? *names : Spelling::of(sorted);
    std::vector<Placed> notes;
    for (int m : sorted) notes.push_back(place(m, instrument, spell));
    // how wide it gets, in staff spaces: clef, signs, notes, letters
    auto page = fit(area, notes, instrument, 0.4f, 0.4f, 12.0f * scale);
    std::vector<int> column(notes.size(), 0); int columns = 0;             // the signs: not on top of each other
    for (size_t i = notes.size(); i-- > 0;)
    {
        if (notes[i].sign == 0) continue;
        for (bool again = true; again;)
        { again = false; for (size_t k = i + 1; k < notes.size(); ++k) if (notes[k].sign != 0 && column[k] == column[i] && notes[k].step - notes[i].step < 6) { ++column[i]; again = true; break; } }
        columns = std::max(columns, column[i] + 1);
    }
    const float letters = 2.6f, front = letterRoom(), wide = front + 3.4f + static_cast<float>(columns) * 1.15f + 4.4f + letters;
    if (page.space * wide > area.getWidth()) page = fit(area, notes, instrument, 0.4f, 0.4f, area.getWidth() / wide);
    const float space = page.space, middle = area.getCentreX(), half = juce::jmin(area.getWidth() * 0.5f, space * juce::jmax(wide * 0.5f, 7.0f));
    const float left = middle - half, right = middle + half;
    lines(g, page, left, right, left + space * (front + 1.75f), instrument, ink);
    const float x = left + space * (front + 3.4f + static_cast<float>(columns) * 1.15f + 1.2f) + (half * 2.0f - space * wide) * 0.35f;
    bool shifted = false; int lastStep = -99; std::array<float, 3> lastLetter { 1.0e9f, 1.0e9f, 1.0e9f };      // the last letter in each of three columns
    for (size_t i = 0; i < notes.size(); ++i)
    {
        const auto& n = notes[i];
        shifted = n.step - lastStep <= 1 && page.upper(n.step) == page.upper(lastStep) ? !shifted : false; lastStep = n.step;      // neighbours stand side by side
        const float nx = x + (shifted ? space * 1.42f : 0.0f), y = page.y(n.step);
        ledgers(g, page, n.step, nx, ink, 1.12f);
        const auto colour = PnordeAccess::now().letters ? stepColour(n.step, ink) : colourOf ? colourOf(n.midi) : ink;
        g.setColour(colour); head(g, whole, nx, y, space);
        if (n.sign != 0) stamp(g, signOf(n.sign), x - space * (1.55f + static_cast<float>(column[i]) * 1.15f), y, space);
        // its letter, on the right. Two that would touch stand beside each other
        const float size = juce::jlimit(7.5f, 13.0f * scale, space * 1.45f);
        int side = 0; while (side < 2 && lastLetter[static_cast<size_t>(side)] - y < size * 0.86f) ++side;
        lastLetter[static_cast<size_t>(side)] = y;
        g.setColour(ink.withMultipliedAlpha(0.88f)); g.setFont(PnordeFonts::ui(size, true));
        PnordeText::draw(g, juce::String(spell.name(n.midi, false)), juce::Rectangle<float>(x + space * 2.75f + static_cast<float>(side) * size * 1.35f, y - size * 0.62f, size * 2.0f, size * 1.24f), juce::Justification::centredLeft);
    }
}

// v0.23.1, for the window ACCESSIBILITY: a staff with one note on every line and space, from E to F.
inline void example(juce::Graphics& g, juce::Rectangle<float> area, juce::Colour ink)
{
    std::vector<Placed> notes; for (int i = 0; i < 9; ++i) { Placed p; p.step = trebleBottom + i; notes.push_back(p); }
    const auto page = fit(area, notes, PnordeChordDiagram::piano, 0.0f, 1.8f, 13.0f, nullptr);
    const float space = page.space, from = area.getX() + space * (letterRoom() + 3.9f), gap = (area.getRight() - from - space) / 9.0f;
    lines(g, page, area.getX(), area.getRight(), area.getX() + space * (letterRoom() + 1.75f), PnordeChordDiagram::piano, ink);
    for (int i = 0; i < 9; ++i)
    {
        const int step = trebleBottom + i; const float x = from + gap * (static_cast<float>(i) + 0.5f);
        g.setColour(PnordeAccess::now().letters ? stepColour(step, ink) : ink); head(g, whole, x, page.y(step), space);
        g.setFont(PnordeFonts::ui(13.0f, true));
        PnordeText::draw(g, juce::String::charToString(static_cast<juce::juce_wchar>("CDEFGAB"[step % 7])), juce::Rectangle<float>(x - 12.0f, page.y(trebleBottom) + space * 1.9f, 24.0f, 15.0f), juce::Justification::centred);
    }
}

// ---- a whole strum ------------------------------------------------------------------------------------
inline constexpr int beat = 24, bar = 4 * beat;                            // ticks
struct Piece { int start = 0, length = 0; };
// How a bar is counted (v0.21.0). ends: where its groups end, in ticks. 4/4 = 24 48 72 96; 6/8 = 36 72; 7/8 = 24 48 84.
// cut: a long note is cut here, too, so that you can see how the bar is felt (5/4 = 3 + 2 beats).
struct Beats
{
    int length = bar, cut = 0;
    std::vector<int> ends { beat, 2 * beat, 3 * beat, bar };
    // Every quarter is a group (triplets always, whatever the meter is).
    static Beats quarters(int ticks)
    { Beats b; b.length = std::max(beat, ticks); b.ends.clear(); for (int t = beat; t < b.length; t += beat) b.ends.push_back(t); b.ends.push_back(b.length); return b; }
    static Beats of(int meter)
    {
        const auto& m = PnordeMeter::get(meter);
        auto b = quarters(static_cast<int>(std::lround(m.barBeats * beat)));
        if (m.denominator == 8) { b.ends.clear(); int t = 0; for (int eighths : m.groups) if (eighths > 0) b.ends.push_back(t += eighths * beat / 2); }
        else if (m.numerator == 5) b.cut = m.groups[0] * beat;
        return b;
    }
    int group(int inBar) const noexcept { int i = 0; while (i + 1 < static_cast<int>(ends.size()) && inBar >= ends[static_cast<size_t>(i)]) ++i; return i; }
    int from(int which) const noexcept { return which > 0 ? ends[static_cast<size_t>(which) - 1] : 0; }
    int to(int which) const noexcept { return ends[static_cast<size_t>(which)]; }
    bool endsAt(int inBar) const noexcept { return std::find(ends.begin(), ends.end(), inBar) != ends.end(); }
};
// Cuts a length into note values. `at` counts from the start of the first bar. triplet: 8 (or 4) ticks are one note.
inline std::vector<Piece> split(int at, int length, int triplet = 0, const Beats& beats = {})
{
    static const int straight[] { 144, 96, 72, 48, 36, 24, 18, 12, 9, 6, 3 }, three[] { 96, 72, 48, 24, 16, 8 }, six[] { 96, 72, 48, 24, 12, 8, 4 };
    const int* values = triplet == 8 ? three : triplet == 4 ? six : straight;
    const int many = triplet == 8 ? 6 : triplet == 4 ? 7 : 11;
    std::vector<Piece> out;
    for (int guard = 0; length > 0 && guard < 256; ++guard)
    {
        const int inBar = at % beats.length, which = beats.group(inBar), inGroup = inBar - beats.from(which), whole = beats.to(which) - beats.from(which);
        const bool eighthsFirst = (triplet == 4 || whole == beat * 3 / 2) && inGroup % 12 != 0;      // three eighths are one group: each of them stays visible
        const int free = eighthsFirst ? 12 - inGroup % 12 : inGroup != 0 ? whole - inGroup : (beats.cut > inBar ? beats.cut : beats.length) - inBar;
        const int room = std::min(length, free);
        int take = room;
        for (int i = 0; i < many; ++i) if (values[i] <= room && (inGroup != 0 || values[i] <= whole || beats.endsAt(inBar + values[i]))) { take = values[i]; break; }
        out.push_back({ at, take });
        at += take; length -= take;
    }
    return out;
}
// How many hooks or beams a value has, and whether it has a dot.
inline int beamsOf(int ticks) noexcept { return ticks >= 24 || ticks == 16 ? 0 : ticks == 18 || ticks == 12 || ticks == 8 ? 1 : ticks == 3 ? 3 : 2; }
inline bool dotted(int ticks) noexcept { return ticks == 144 || ticks == 72 || ticks == 36 || ticks == 18 || ticks == 9; }

// One moment of one staff.
struct Event { int start = 0, length = 0; std::vector<Placed> notes; float power = 1.0f; bool muted = false; };
// What one staff plays. low / high: which of the notes belong to it (both staves of a piano have their own rhythm).
inline std::vector<Event> eventsOf(const PnordeChordDiagram::Strip& s, const Spelling& names, int slot, bool both, bool upper)
{
    std::vector<Event> out;
    const int n = static_cast<int>(s.columns.size());
    const auto end = [&](int tick) { if (!out.empty() && out.back().length == 0) out.back().length = tick - out.back().start; };      // 0 = it still sounds
    for (int i = 0; i < n; ++i)
    {
        const auto& c = s.columns[static_cast<size_t>(i)];
        if (c.stroke == PnordeChordDiagram::none) continue;
        if (c.stroke == PnordeChordDiagram::stop) { end(i * slot); continue; }
        Event e; e.start = i * slot; e.power = c.power; e.muted = c.muted;
        std::vector<int> midi(c.sounds);
        std::sort(midi.begin(), midi.end()); midi.erase(std::unique(midi.begin(), midi.end()), midi.end());
        for (int m : midi) if (const auto p = place(m, s.instrument, names); !both || (p.step >= middleC) == upper) e.notes.push_back(p);
        if (e.notes.empty()) continue;
        end(e.start);
        if (s.once) e.length = bar;                                          // struck once: a whole note
        else if (!s.rings)
        {   // a short stroke may end before the next one
            int next = i + 1; while (next < n && s.columns[static_cast<size_t>(next)].stroke == PnordeChordDiagram::none) ++next;
            e.length = std::clamp(static_cast<int>(std::lround(c.length + 0.2f)), 1, next - i) * slot;
        }
        out.push_back(std::move(e));
    }
    end(n * slot);
    return out;
}

// A silence.
inline void rest(juce::Graphics& g, Piece p, float x, float centre, float space, juce::Colour ink)
{
    g.setColour(ink.withMultipliedAlpha(0.72f));
    if (p.length >= bar) { g.fillRect(x - space * 0.6f, centre - space, space * 1.2f, space * 0.5f); return; }
    if (p.length >= 48) g.fillRect(x - space * 0.6f, centre - space * 0.5f, space * 1.2f, space * 0.5f);
    else if (p.length >= 24 || p.length == 16) stamp(g, quarterRest(), x, centre, space);
    else stamp(g, hookedRest(beamsOf(p.length)), x, centre, space);
    if (dotted(p.length)) g.fillEllipse(x + space * 0.75f, centre - space * 0.66f, space * 0.32f, space * 0.32f);
}

// The notes, rests, beams and ties of one staff.
inline void voice(juce::Graphics& g, const Page& page, const std::vector<Event>& events, int triplet, int phase, int total,
                  bool up, bool upperStaff, const std::function<float(int)>& xOf, juce::Colour ink, float narrow, const Beats& beats = {})
{
    const float space = page.space, thin = juce::jmax(0.9f, space * 0.13f), centre = (upperStaff ? page.trebleY : page.bassY) - space * 2.0f;
    if (events.empty()) { rest(g, { 0, bar }, xOf((total - 1) / 2), centre, space, ink); return; }
    struct Part { int start, length; const Event* from; bool first, tied; };     // one written note; tied: it goes on in the next one
    std::vector<Part> parts;
    const auto silence = [&](int from, int to) { if (to > from) for (const auto& p : split(from + phase, to - from, triplet, beats)) rest(g, p, xOf(p.start - phase), centre, space, ink); };
    int now = 0;
    for (const auto& e : events)
    {
        silence(now, e.start);
        const auto pieces = split(e.start + phase, std::max(1, e.length), triplet, beats);
        for (size_t i = 0; i < pieces.size(); ++i) parts.push_back({ pieces[i].start - phase, pieces[i].length, &e, i == 0, i + 1 < pieces.size() });
        now = e.start + std::max(1, e.length);
    }
    silence(now, total);
    // beams: everything shorter than a quarter, inside one group (half a beat for sixteenth triplets)
    const int group = triplet == 4 ? 12 : beat;                             // of three notes in the time of two
    const auto groupOf = [&](int tick) { const int t = tick + phase, in = t % beats.length; return t / beats.length * 1000 + (triplet == 4 ? in / group : beats.group(in)); };       // counted from the start of its bar
    int marked = -999;                                                      // the triplet that already has its 3
    std::map<int, int> signs; int signBar = -1;                                // which signs count in this bar
    for (size_t i = 0; i < parts.size();)
    {
        size_t end = i + 1;
        if (beamsOf(parts[i].length) > 0)
            while (end < parts.size() && beamsOf(parts[end].length) > 0 && groupOf(parts[end].start) == groupOf(parts[i].start) && parts[end].start == parts[end - 1].start + parts[end - 1].length) ++end;
        // how high the stems of this group go
        float tip = up ? 1.0e9f : -1.0e9f;
        for (size_t k = i; k < end; ++k)
        {
            const auto& notes = parts[k].from->notes;
            tip = up ? juce::jmin(tip, page.y(notes.back().step) - space * 2.9f) : juce::jmax(tip, page.y(notes.front().step) + space * 2.9f);
        }
        if (up) tip = juce::jmin(tip, centre); else tip = juce::jmax(tip, centre);      // never too short for notes far away
        const auto stemX = [&](size_t k) { return xOf(parts[k].start) + (up ? 1.0f : -1.0f) * (headWidth * space * narrow - thin * 0.5f); };
        for (size_t k = i; k < end; ++k)
        {
            const auto& p = parts[k]; const auto& e = *p.from; const float x = xOf(p.start);
            const auto colour = ink.withMultipliedAlpha(juce::jlimit(0.55f, 1.0f, e.power));
            if (const int here = (p.start + phase) / beats.length; here != signBar) { signs.clear(); signBar = here; }
            const Head kind = e.muted ? cross : p.length >= bar ? whole : p.length >= 48 ? open : full;
            bool shifted = false; int last = -99, column = 0, lastSign = -99;
            for (const auto& note : e.notes)
            {
                shifted = note.step - last <= 1 ? !shifted : false; last = note.step;
                const float nx = x + (shifted ? headWidth * 2.0f * space * narrow * (up ? 1.0f : -1.0f) : 0.0f), y = page.y(note.step);
                ledgers(g, page, note.step, nx, ink, 0.95f * narrow);
                g.setColour(PnordeAccess::now().letters ? stepColour(note.step, ink).withMultipliedAlpha(juce::jlimit(0.55f, 1.0f, e.power)) : colour);
                { juce::Graphics::ScopedSaveState keep(g); if (narrow < 0.999f) g.addTransform(juce::AffineTransform::scale(narrow, 1.0f, nx, y)); head(g, kind, nx, y, space); }
                const auto was = signs.find(note.step);
                if (p.first && !e.muted && (was == signs.end() ? note.sign != 0 : was->second != note.sign))
                {
                    column = note.step - lastSign < 5 ? column + 1 : 0; lastSign = note.step;
                    stamp(g, signOf(note.sign), x - space * narrow * (1.35f + 0.95f * static_cast<float>(column)), y, space * juce::jmax(0.72f, narrow));
                    signs[note.step] = note.sign;
                }
                if (dotted(p.length)) g.fillEllipse(nx + space * 1.0f * narrow, y - space * ((note.step % 2 != 0) == (upperStaff ? trebleBottom % 2 != 0 : bassBottom % 2 != 0) ? 0.66f : 0.16f), space * 0.34f, space * 0.34f);
            }
            const float low = page.y(e.notes.front().step), high = page.y(e.notes.back().step);
            if (p.length < bar) { g.setColour(colour); if (up) g.fillRect(stemX(k) - thin * 0.5f, tip, thin, low - tip); else g.fillRect(stemX(k) - thin * 0.5f, high, thin, tip - high); }
            if (p.tied && k + 1 < parts.size())
            {   // the note goes on: a tie from this head to the next one
                const float to = xOf(parts[k + 1].start), in = juce::jmin(space * 0.75f * narrow, (to - x) * 0.18f), a = x + in, b = to - in, y = up ? low + space * 0.75f : high - space * 0.75f, deep = (up ? 1.0f : -1.0f) * space * 0.62f;
                juce::Path tie; tie.startNewSubPath(a, y); tie.quadraticTo((a + b) * 0.5f, y + deep * 1.25f, b, y); tie.quadraticTo((a + b) * 0.5f, y + deep * 0.70f, a, y); tie.closeSubPath();
                g.setColour(ink.withMultipliedAlpha(0.85f)); g.fillPath(tie); g.strokePath(tie, juce::PathStrokeType(0.6f));
            }
        }
        // the beams, or the hooks of a lonely one
        const float thick = space * 0.42f, next = space * 0.66f * (up ? 1.0f : -1.0f);
        g.setColour(ink);
        if (end - i == 1 && beamsOf(parts[i].length) > 0)
            for (int b = 0; b < beamsOf(parts[i].length); ++b)
            {
                const float x = stemX(i), y = tip + next * static_cast<float>(b), way = up ? 1.0f : -1.0f;
                juce::Path hook; hook.startNewSubPath(x, y); hook.cubicTo(x + space * 0.10f, y + way * space * 0.75f, x + space * 1.05f * narrow, y + way * space * 0.95f, x + space * 0.62f * narrow, y + way * space * 2.0f);
                hook.cubicTo(x + space * 0.85f * narrow, y + way * space * 1.25f, x + space * 0.10f, y + way * space * 1.05f, x, y + way * space * 0.62f); hook.closeSubPath(); g.fillPath(hook);
            }
        else
            for (int b = 0; b < 3; ++b)
                for (size_t k = i; k < end; ++k)
                {
                    if (beamsOf(parts[k].length) <= b) continue;
                    const float y = tip + next * static_cast<float>(b) - (up ? 0.0f : thick);
                    const bool toNext = k + 1 < end && beamsOf(parts[k + 1].length) > b, fromLast = k > i && beamsOf(parts[k - 1].length) > b;
                    const float x = stemX(k), stub = juce::jmin(space * 0.9f, std::abs(stemX(k + 1 < end ? k + 1 : k - 1) - x) * 0.45f);
                    if (toNext) g.fillRect(x - thin * 0.5f, y, stemX(k + 1) - x + thin, thick);
                    else if (!fromLast) g.fillRect(k + 1 < end ? x - thin * 0.5f : x - stub, y, stub + thin * 0.5f, thick);
                }
        // three in the time of two
        if (triplet != 0)
        {
            bool odd = false; for (size_t k = i; k < end; ++k) odd = odd || parts[k].length == 8 || parts[k].length == 16 || parts[k].length == 4;
            const int here = parts[i].start + phase, from = here / beats.length * beats.length + here % beats.length / group * group - phase;
            const bool firstOfGroup = i == 0 || groupOf(parts[i - 1].start) != groupOf(parts[i].start) || beamsOf(parts[i - 1].length) == 0;
            if (odd && firstOfGroup && marked != from)
            {
                marked = from;
                const float a = xOf(from), b = xOf(from + group - triplet), size = juce::jlimit(7.5f, 12.0f, space * 1.45f), y = up ? tip - size * 1.02f : tip + size * 0.05f;
                g.setColour(ink.withMultipliedAlpha(0.9f)); g.setFont(PnordeFonts::ui(size, true)); PnordeText::draw(g, "3", juce::Rectangle<float>((a + b) * 0.5f - 8.0f, y, 16.0f, size), juce::Justification::centred);
            }
        }
        i = end;
    }
}

// area, left and w: exactly as in PnordeDiagramView::pattern(). body: between the strokes and the counting.
inline void rhythm(juce::Graphics& g, juce::Rectangle<float> body, float w, const PnordeChordDiagram::Strip& s, juce::Colour ink, float clefRoom, float scale = 1.0f)
{
    const int n = static_cast<int>(s.columns.size());
    if (n == 0) return;
    const int slot = juce::jmax(1, juce::roundToInt(s.slotBeats * beat)), triplet = slot == 8 || slot == 4 ? slot : 0;
    const auto beats = s.meter == PnordeMeter::m44 ? Beats {} : Beats::of(s.meter);      // v0.25.0: a strum in 7/8 has bars of 7/8 ...
    // where the bar begins: the counting knows it (... and begins with one)
    int phase = 0;
    for (int i = 0; i < n && s.meter == PnordeMeter::m44; ++i)
        if (const auto& c = s.columns[static_cast<size_t>(i)]; c.onBeat && !c.count.empty() && c.count[0] >= '1' && c.count[0] <= '4') { phase = (((c.count[0] - '1') * beat - i * slot) % bar + bar) % bar; break; }
    std::vector<int> every;
    for (const auto& c : s.columns) every.insert(every.end(), c.sounds.begin(), c.sounds.end());
    const auto names = Spelling::of(every);
    std::sort(every.begin(), every.end()); every.erase(std::unique(every.begin(), every.end()), every.end());
    std::vector<Placed> all; for (int m : every) all.push_back(place(m, s.instrument, names));
    const bool two = [&] { const auto v = stavesFor(all, s.instrument); return v.treble && v.bass; }();
    auto page = fit(body, all, s.instrument, 3.2f, two ? 3.4f : 0.6f, juce::jmin(clefRoom / (2.9f + letterRoom()), 11.0f * scale));
    const float space = page.space, right = body.getX() + w * static_cast<float>(n), left = body.getX() - clefRoom;
    lines(g, page, left, right, left + space * (letterRoom() + 1.5f), s.instrument, ink);
    const auto xOf = [&](int tick) { return body.getX() + w * (static_cast<float>(tick) / static_cast<float>(slot) + 0.5f); };
    const float topLine = page.staves.treble ? page.trebleY - space * 4.0f : page.bassY - space * 4.0f, bottomLine = page.staves.bass ? page.bassY : page.trebleY;
    for (int t = beats.length - phase; t < n * slot; t += beats.length) { g.setColour(ink.withMultipliedAlpha(0.55f)); g.fillRect(body.getX() + w * static_cast<float>(t) / static_cast<float>(slot) - 0.6f, topLine, 1.2f, bottomLine - topLine); }
    g.setColour(ink.withMultipliedAlpha(0.55f)); g.fillRect(right - 1.4f, topLine, 1.4f, bottomLine - topLine);
    for (int staff = 0; staff < 2; ++staff)
    {
        if (!(staff == 0 ? page.staves.treble : page.staves.bass)) continue;
        const bool stemUp = staff == 0 || !two;
        voice(g, page, eventsOf(s, names, slot, two, staff == 0), triplet, phase, s.once ? bar : n * slot, stemUp, staff == 0, xOf, ink, juce::jmin(1.0f, w / (space * 1.6f)), beats);
    }
}
}
