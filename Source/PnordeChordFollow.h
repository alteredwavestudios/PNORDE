// ============================================================================
// PnordeChordFollow.h - a chord goes along with KEY and SCALE   (v0.25.1)
// ============================================================================
// WHAT IT DOES
//   Says which note a stored note of a chord plays now, when the chord follows the global KEY and SCALE. C major written
//   in C major is C minor in C minor, D major in D major, and Ebmaj7 written in C minor is Em7 in C major.
// WHO USES IT
//   PolyrhythmMIDIProcessor::chordExact(), and everything asks that: the engine, the bass line, chord names, colours.
// HOW IT WORKS
//   Every chord can remember where it comes from ("From"): the scale it was written in. The key it was written in has always
//   been saved ("recorded key"). A note is first found in its old scale ("the 3rd step"), and then the same step of the new
//   scale is played. So Cm becomes C again, and not Csus2, which is what "the nearest note" gives.
//   When both scales do not have the same number of notes, the note with the same letter is taken (a third stays a third),
//   and only when there is none, the nearest one.
//   A note that is not in its own scale (a borrowed chord) goes to the letter it belongs to: Bb7 in C major is Bm7b5.
// HOW TO CHANGE IT
//   sameLetter() has the table of the letters.
// BE CAREFUL
//   - The stored notes never change. That is why everything comes back when you go back.
//   - From = 0: nobody knows the scale. A song from before v0.25.1 has only that, and then the old rule plays
//     (PnordeChordTransform.h), so it sounds exactly as it did.
//   - `old` in From: such a song, and SCALE was turned by hand since. In its first scale it still sounds as before.
//   - The audio thread uses it: no memory, no locks. The numbers are saved in songs, so their meaning can never change.
// Words and the big picture: docs/SOURCE_GUIDE.md
// ============================================================================

#pragma once
#include "PnordeChordTransform.h"
#include "PnordeScales.h"
#include <array>
#include <cmath>
#include <cstdint>

namespace PnordeChordFollow
{
// ---- where a chord comes from: one bit for each of the 12 notes above its key, and `old` ----------
constexpr int unknown = 0, everyNote = 0xfff, old = 0x1000, highest = 0x1fff;
constexpr int major = 0xAB5, minor = 0x5AD;
constexpr int notesOf(int from) noexcept { return from & 0xfff; }
constexpr bool isOld(int from) noexcept { return (from & old) != 0; }
inline int tidy(int from) noexcept { return from < 0 || from > highest || (from & 1) == 0 ? unknown : from; }       // a scale has its key note
constexpr int howMany(int mask) noexcept { int n = 0; for (int i = 0; i < 12; ++i) n += (mask >> i) & 1; return n; }

// ---- the notes of a scale, above its key ---------------------------------------
struct Notes { std::array<double, 24> at {}; int count = 0; bool tuned = false; };      // tuned: they lie between the piano keys
// The notes of a scale, in half steps above its key.
inline Notes notesOfScale(int scale) noexcept
{
    Notes n;
    scale = PnordeTunings::effective(scale);
    const auto add = [&n](double v) noexcept { if (n.count < 24) { n.at[static_cast<std::size_t>(n.count++)] = v; n.tuned = n.tuned || std::abs(v - std::round(v)) > 0.001; } };
    if (PnordeTunings::isTuned(scale)) for (int d = 0; d < PnordeTunings::sizeOf(scale); ++d) add(PnordeTunings::degreeSemitones(scale, d));
    else if (scale >= PnordeScales::legacyCount && scale < PnordeTunings::firstReserved)
    {
        const auto& shape = PnordeScales::extras[static_cast<std::size_t>(scale - PnordeScales::legacyCount)];
        for (int d = 0; d < shape.size; ++d) add(shape.offsetsTenths[static_cast<std::size_t>(d)] / 10.0);
    }
    else if (scale > 0 && scale < static_cast<int>(PnordeScales::legacyMasks.size()))
        for (int d = 0; d < 12; ++d) if ((PnordeScales::legacyMasks[static_cast<std::size_t>(scale)] >> d) & 1) add(d);
    return n;                                                // nothing: CHROMATIC and FREE, every note is allowed
}
// The scale as a chord remembers it.
inline int fromOf(int scale) noexcept
{
    const auto n = notesOfScale(scale);
    int mask = n.count == 0 ? everyNote : 0;
    for (int d = 0; d < n.count; ++d) mask |= 1 << (static_cast<int>(std::lround(n.at[static_cast<std::size_t>(d)])) % 12);
    return mask;
}

// ---- finding a note in a scale ---------------------------------------------------
// note: 0 to 11 above the key. Its neighbour with the same letter: Eb and E, Bb and B. fourth: is F# an F# (or a Gb)?
constexpr int sameLetter(int note, bool fourth) noexcept
{
    constexpr int other[12] { 0, 2, 1, 4, 3, 6, 5, 6, 9, 8, 11, 10 };
    return note == 6 && !fourth ? 7 : other[note];
}
// The note of this mask that belongs to `note`. It can be 12 (the key note above).
inline int belongsTo(int note, int mask, bool fourth, bool letters = true) noexcept
{
    if ((mask >> note) & 1) return note;
    if (!letters) {}
    else if (const int friendly = sameLetter(note, fourth); (mask >> friendly) & 1) return friendly;
    for (int away = 1; away < 12; ++away)
    {
        if (note - away >= 0 && ((mask >> (note - away)) & 1)) return note - away;      // the lower one of two
        if (note + away <= 12 && ((mask >> ((note + away) % 12)) & 1)) return note + away;
    }
    return note;
}

// ---- the answer --------------------------------------------------------------------
// written: the note after SEMITONES and the octaves. recordedKey, from: where it comes from. Exact, so with cents.
inline double exact(int written, int recordedKey, int from, int key, int scale) noexcept
{
    from = tidy(from);
    const int above = written - recordedKey, octave = static_cast<int>(std::floor(above / 12.0));
    int note = above - 12 * octave;
    const auto now = notesOfScale(scale);
    const double floor = key + 12.0 * octave;
    if (now.count == 0) return isOld(from) && scale == 0 ? written : floor + note;      // every note is allowed: it only goes along with the key
    const int was = notesOf(from), is = fromOf(scale);
    const bool known = was != 0 && was != everyNote, fourth = !known || ((was >> 7) & 1) != 0 || ((was >> 5) & 1) == 0;
    if (known && !(isOld(from) && was == is))
    {
        note = belongsTo(note, was, fourth, !isOld(from));
        if (howMany(was) == now.count)
        {   // the same step of the other scale
            int step = 0;
            for (int d = 0; d < note % 12; ++d) step += (was >> d) & 1;
            return floor + (note >= 12 ? 12.0 : 0.0) + now.at[static_cast<std::size_t>(step)];
        }
    }
    if (now.tuned || isOld(from)) return floor + PnordeRelativePitch::scaleRelativeSemitones((note % 12) * 10, scale) + (note >= 12 ? 12.0 : 0.0);
    return floor + (note >= 12 ? 12 : 0) + belongsTo(note % 12, is, fourth);
}

// ---- guessing ----------------------------------------------------------------------
// Which scale were these chords written in? counts: how often each of the 12 notes above their key is there.
// The scale that is set now, unless major or minor explains clearly more of the notes.
inline int guess(const std::array<int, 12>& counts, int scale) noexcept
{
    int all = 0;
    for (int n : counts) all += n;
    const auto fits = [&](int mask) noexcept { int n = 0; for (int i = 0; i < 12; ++i) if ((mask >> i) & 1) n += counts[static_cast<std::size_t>(i)]; return all > 0 ? static_cast<double>(n) / all : 0.0; };
    const int now = fromOf(scale), better = fits(minor) > fits(major) ? minor : major;
    if (now == everyNote) return better;
    return fits(better) > fits(now) + 0.08 ? better : now;
}
} // namespace PnordeChordFollow
