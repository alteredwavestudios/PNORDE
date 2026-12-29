// ============================================================================
// PnordePiano.h - v0.10.0: how a pianist lays a chord out over two hands
// ============================================================================
// WHAT IT DOES
//   A piano chord is not "the notes of the chord in a row". The left hand
//   gives the bass and opens the sound (root, octave, fifth, tenth or a
//   root + 7th shell); the right hand takes the notes that name the chord
//   (3rd and 7th) and its colours, close together around middle C and up.
//   What gets left out matters as much: the plain 5th goes first, then the
//   root (the left hand has it). Colours never go below about F3.
//
//   Each style lists every hand position that works; the caller picks one by
//   how rough it sounds and how little the hands move (PnordeHands).
// GUI / generator side only (never called from the audio thread).
//
// WHO USES IT
//   PnordeAdvancedVoicings.h, for the voicings that begin with "Piano".
// HOW TO CHANGE IT
//   What each style may do: parts of voice(), one for each style.
// ============================================================================
#pragma once
#include "PnordeChordBuilder.h"
#include "PnordeHands.h"
#include <algorithm>
#include <array>
#include <vector>

namespace PnordePiano
{
using Chord = PnordeChordBuilder::Chord;
// Same order as the Piano... kinds in PnordeAdvancedVoicings.
enum Style { twoHands = 0, shell, open, fifths, locked, octaves, styleCount };
struct Position
{
    Chord chord;
    int left = 0;         // notes in the left hand
    double cost = 0.0;    // how rough / out of register it is (lower = better)
};
constexpr int colourFloor = 53;    // F3: tensions stay above it
constexpr int rightLow = 52, rightHigh = 84;

namespace detail
{
struct Tones
{
    int third = -1, fifth = -1, seventh = -1;   // semitones above the root (-1 = not in the chord)
    std::vector<int> colours;                    // 1..11, everything that is not a chord tone
};
// Which notes are in the chord, and which of them matter most.
inline Tones tonesOf(const Chord& source, int root, int quality)
{
    Tones t;
    std::array<bool, 12> has {};
    for (int i = 0; i < source.count; ++i) has[static_cast<size_t>(((source.notes[static_cast<size_t>(i)] - root) % 12 + 12) % 12)] = true;
    const auto& recipe = PnordeChordBuilder::recipes[static_cast<size_t>(quality)];
    std::array<bool, 12> used {};
    used[0] = true;
    for (int v = 1; v < recipe.voices; ++v)
    {
        const int s = recipe.intervals[static_cast<size_t>(v)] % 12;
        if (!has[static_cast<size_t>(s)]) continue;
        used[static_cast<size_t>(s)] = true;
        if (s <= 5) t.third = s; else if (s <= 8) t.fifth = s; else t.seventh = s;
    }
    for (int s = 1; s < 12; ++s) if (has[static_cast<size_t>(s)] && !used[static_cast<size_t>(s)]) t.colours.push_back(s);
    return t;
}
inline bool isColour(const Tones& t, int semitone) noexcept
{
    return std::find(t.colours.begin(), t.colours.end(), semitone) != t.colours.end();
}
}

// Every playable two-hand position of a style. `source` is the full chord,
// `bass` the pitch class under it (-1 = the root), maxNotes the most fingers.
inline std::vector<Position> positions(const Chord& source, int root, int quality, int style, int bass = -1,
                                       int maxNotes = 8, double centre = 64.0)
{
    std::vector<Position> out;
    if (!source.valid || source.count < 2 || root < 0 || root > 11 || style < 0 || style >= styleCount
        || quality < 0 || quality >= int(PnordeChordBuilder::Quality::Count)) return out;
    const auto t = detail::tonesOf(source, root, quality);
    const int low = bass >= 0 && bass < 12 ? bass : root;
    const bool slash = low != root;
    const int bassNote = low >= 10 ? 24 + low : 36 + low;           // Bb1 .. A2
    const int fifth = t.fifth >= 0 ? t.fifth : 7;

    // ---- the right hand's notes, most important first ----
    std::vector<int> right;
    const auto want = [&](int s) { if (s >= 0 && std::find(right.begin(), right.end(), s) == right.end()) right.push_back(s); };
    std::vector<std::vector<int>> lefts;                              // semitones above the bass note
    const bool shellLeft = style == shell && t.seventh >= 0 && !slash;
    if (style == fifths) { want(0); want(fifth); if (detail::isColour(t, 2)) want(2); }
    else if (style == octaves)
    {
        if (t.seventh >= 0) { want(t.third); want(t.seventh); want(t.colours.empty() ? t.fifth : t.colours.front()); }
        else { want(0); want(t.third); want(t.fifth); }
        if (right.size() < 3) want(0);
    }
    else
    {
        want(t.third); want(t.seventh);
        for (int c : t.colours) want(c);
        // A plain triad keeps its root on top of the left hand's; a 9th takes its place.
        const bool ninth = detail::isColour(t, 1) || detail::isColour(t, 2) || (detail::isColour(t, 3) && t.third != 3);
        // A plain 5th only fights with a b13 or a #11 beside it.
        const bool clash = t.fifth == 7 && (detail::isColour(t, 8) || detail::isColour(t, 6));
        if (!clash && (style != open || t.colours.empty())) want(t.fifth);
        if ((t.seventh < 0 && !ninth) || slash || style == open || style == locked) want(0);
    }
    // ---- the left hand ----
    if (style == shell && shellLeft) { lefts.push_back({ 0, t.seventh }); if (t.third >= 0 && t.third != 2 && t.third != 5) lefts.push_back({ 0, t.third + 12 }); }
    else if (style == open)
    {
        if (slash) lefts.push_back({ 0, 12 });
        else if (t.third == 3 || t.third == 4) { lefts.push_back({ 0, fifth, t.third + 12 }); lefts.push_back({ 0, fifth, 12 }); }
        else lefts.push_back({ 0, fifth, 12 });
    }
    else if (style == locked) lefts.push_back({});
    else { lefts.push_back({ 0, 12 }); if (!slash && style == twoHands) lefts.push_back({ 0, fifth }); }

    for (const auto& leftShape : lefts)
    {
        auto tones = right;
        // The left hand already has it: the right hand spends its fingers elsewhere.
        if (shellLeft || style == open)
            for (int s : leftShape)
                if (s % 12 != 0 && tones.size() > 2) tones.erase(std::remove(tones.begin(), tones.end(), s % 12), tones.end());
        const size_t most = static_cast<size_t>(std::clamp(maxNotes - static_cast<int>(leftShape.size()), 2, style == open ? 3 : 4));
        // locked hands: four close notes, the top one doubled an octave below by the left hand
        while (tones.size() > most) tones.pop_back();
        if (tones.size() < 2) continue;
        std::sort(tones.begin(), tones.end());
        const int n = static_cast<int>(tones.size());
        for (int inversion = 0; inversion < n; ++inversion)
            for (int octave = 48; octave <= 72; octave += 12)
            {
                Position p;
                p.chord = source;
                p.chord.notes.fill(-1);
                p.chord.count = 0;
                std::vector<int> notes;
                for (int s : leftShape) notes.push_back(bassNote + s);
                p.left = static_cast<int>(notes.size());
                std::vector<int> upper;
                for (int k = 0; k < n; ++k)
                {
                    const int i = (inversion + k) % n;
                    upper.push_back(octave + root + tones[static_cast<size_t>(i)] + (inversion + k >= n ? 12 : 0));
                }
                if (style == octaves || style == fifths) upper.push_back(upper.front() + 12);
                if (style == locked) { notes.push_back(upper.back() - 12); p.left = 1; }
                bool good = true;
                for (int note : upper)
                {
                    good &= note >= rightLow && note <= rightHigh && (p.left == 0 || style == locked || note > notes[static_cast<size_t>(p.left - 1)]);
                    if (detail::isColour(t, ((note - root) % 12 + 12) % 12)) good &= note >= colourFloor;
                }
                if (!good || upper.back() - upper.front() > PnordeHands::widestSpan) continue;
                for (int note : upper) notes.push_back(note);
                std::sort(notes.begin(), notes.end());
                if (std::adjacent_find(notes.begin(), notes.end()) != notes.end()) continue;
                double middle = 0.0;
                for (int note : upper) middle += note;
                middle /= static_cast<double>(upper.size());
                p.cost = 7.0 * PnordeHands::roughness(notes.data(), static_cast<int>(notes.size())) + 0.6 * std::abs(middle - centre);
                // A half step between the top two notes hides the tune; a b9 between inner voices grates.
                if (upper.size() > 1 && upper.back() - upper[upper.size() - 2] == 1) p.cost += 4.0;
                for (size_t i = 0; i < notes.size(); ++i)
                    for (size_t j = i + 1; j < notes.size(); ++j)
                        if (notes[j] - notes[i] == 13 && ((notes[i] - root) % 12 + 12) % 12 != 0) p.cost += 3.0;
                // A gap over an octave between the hands sounds like two instruments.
                if (style != locked && p.left > 0)
                    p.cost += 0.5 * std::max(0, upper.front() - notes[static_cast<size_t>(p.left - 1)] - 14);
                for (int note : notes) p.chord.notes[static_cast<size_t>(p.chord.count++)] = note;
                out.push_back(p);
            }
    }
    return out;
}
// The one position the CHORD BUILDER shows for a style.
inline Chord voice(const Chord& source, int root, int quality, int style, int bass = -1)
{
    const auto all = positions(source, root, quality, style, bass);
    if (all.empty()) { Chord none = source; none.valid = false; return none; }
    return std::min_element(all.begin(), all.end(), [](const Position& a, const Position& b) { return a.cost < b.cost; })->chord;
}
}
