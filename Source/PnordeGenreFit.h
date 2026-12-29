// ============================================================================
// PnordeGenreFit.h - v0.23.0 FIT TO GENRE: how a genre plays its notes
// ============================================================================
// WHAT IT DOES
//   One line per genre: which style of the RHYTHM window belongs to it, how long its short and its ringing notes are,
//   how many weak notes are only touched (ghost notes), and whether it likes rolls.
//
// WHO USES IT
//   RHYTHM (PnordeRhythmPanel.inl): FIT TO GENRE picks the style, and `contrast` makes strong notes longer and weak
//   notes shorter in GATE LENGTH.
//   COMPOSITION, page 4 (PnordeBand.h, generate()): dress() goes over a finished melody or bass line. The notes stay
//   the same. It changes VELOCITY and GATE LENGTH, and says where a RATCHET lane could roll.
//   Swing, groove and the places of the hits already come from the genre itself (PnordeBand::profile, PnordeGenreBook).
//
// HOW TO CHANGE IT
//   another feel for a genre: its line in table(). A new genre: one line at the end, in the order of PnordeBand::Genre.
//
// BE CAREFUL
//   A song keeps only "FIT TO GENRE is on", not these numbers. If you change a line, a song made with it is written a
//   little differently the next time somebody presses APPLY there (never by itself).
//   No JUCE, no memory of its own; runs on the editor's thread only.
// ============================================================================
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>
#include "PnordeCompositionEngine.h"
#include "PnordeMelody.h"

namespace PnordeGenreFit
{
struct Feel
{
    const char* style;       // a name in PnordeRhythm::styles()
    int brief;               // a short note between other notes, % of its step
    int plain;               // a note on a beat
    int ring;                // the last bit of a long note, or a note before a rest
    int ghosts;              // % of the weak short notes that are only touched
    int rolls, hits;         // % of the good places that roll, and into how many hits (0 = this genre does not roll)
};
constexpr int count = 52;
// The rhythm of each genre, in the order of enum Genre.
inline const Feel& feel(int genre) noexcept
{
    static constexpr std::array<Feel, count> table {{
        /* Funk         */ { "FUNK",              38, 60, 80, 55,  0, 0 }, /* J-Pop       */ { "STRAIGHT 8THS",   62, 82, 95, 10,  0, 0 },
        /* Metal        */ { "METAL CHUG",        35, 55, 92,  0, 20, 3 }, /* Hip Hop     */ { "BOOM BAP",        50, 74, 92, 35, 10, 3 },
        /* Jazz         */ { "SWING RIDE",        58, 80, 90, 35,  0, 0 }, /* EDM         */ { "BIG ROOM",        55, 72, 95,  0, 25, 4 },
        /* Techno       */ { "TECHNO",            35, 50, 70, 15, 15, 4 }, /* House       */ { "HOUSE",           42, 62, 85, 15,  0, 0 },
        /* Math Rock    */ { "ODD CELLS",         50, 70, 88, 15,  0, 0 }, /* Classical   */ { "EVEN SPREAD",     72, 90, 96, 10,  0, 0 },
        /* Pop          */ { "FOUR ON THE FLOOR", 62, 82, 95, 10,  0, 0 }, /* R&B         */ { "NEO SOUL",        60, 84, 96, 35, 10, 3 },
        /* Rock         */ { "ROCK RIFF",         55, 78, 94,  5,  0, 0 }, /* Soul        */ { "NEO SOUL",        58, 80, 94, 35,  0, 0 },
        /* Bossa Nova   */ { "BOSSA NOVA",        52, 74, 92, 20,  0, 0 }, /* Flamenco    */ { "GALLOP",          40, 62, 86, 20, 20, 3 },
        /* Afro-Cuban   */ { "SON CLAVE",         42, 60, 82, 15,  0, 0 }, /* Highlife    */ { "SOUKOUS",         45, 64, 82, 10,  0, 0 },
        /* Orchestral   */ { "EVEN SPREAD",       80, 94, 96,  0,  0, 0 }, /* Cinematic   */ { "AMBIENT",         85, 95, 96,  0,  0, 0 },
        /* Blues        */ { "SHUFFLE",           55, 78, 92, 25,  0, 0 }, /* Gospel      */ { "NEO SOUL",        60, 84, 95, 25,  0, 0 },
        /* J-Rock       */ { "ROCK RIFF",         52, 74, 93,  5,  0, 0 }, /* Disco       */ { "OFF-BEAT",        40, 58, 84, 25,  0, 0 },
        /* Prog. Rock   */ { "ODD CELLS",         58, 80, 95, 10,  0, 0 }, /* Ballad      */ { "AMBIENT",         82, 94, 96,  5,  0, 0 },
        /* Post-Punk    */ { "STRAIGHT 8THS",     48, 66, 86,  0,  0, 0 }, /* Ska         */ { "OFF-BEAT",        32, 48, 74, 10,  0, 0 },
        /* Psychedelic  */ { "ROCK RIFF",         64, 85, 96, 10,  0, 0 }, /* Indie Rock  */ { "ROCK RIFF",       58, 80, 95, 10,  0, 0 },
        /* Indie Pop    */ { "STRAIGHT 8THS",     56, 76, 92, 10,  0, 0 }, /* Folk        */ { "STRAIGHT 8THS",   70, 88, 96, 15,  0, 0 },
        /* Country      */ { "STRAIGHT 8THS",     48, 68, 88, 15,  0, 0 }, /* Shoegaze    */ { "AMBIENT",         88, 95, 96,  0,  0, 0 },
        /* Dream Pop    */ { "AMBIENT",           82, 94, 96,  5,  0, 0 }, /* Midwest Emo */ { "3 + 3 + 2",       62, 82, 95, 15,  0, 0 },
        /* Punk         */ { "STRAIGHT 8THS",     50, 66, 88,  0,  0, 0 }, /* Grunge      */ { "ROCK RIFF",       60, 82, 96,  5,  0, 0 },
        /* Lo-fi        */ { "BOOM BAP",          58, 82, 95, 40,  0, 0 }, /* Neo Soul    */ { "NEO SOUL",        56, 80, 95, 45, 10, 3 },
        /* City Pop     */ { "FUNK",              46, 68, 90, 30,  0, 0 }, /* Synthwave   */ { "STRAIGHT 8THS",   52, 66, 92,  0,  0, 0 },
        /* Trap         */ { "TRAP",              38, 62, 94, 10, 45, 4 }, /* Drum & Bass */ { "DRUM + BASS",     42, 64, 90, 25, 20, 3 },
        /* UK Garage    */ { "UK GARAGE",         36, 54, 80, 35, 15, 3 }, /* Ambient     */ { "AMBIENT",         92, 96, 96,  0,  0, 0 },
        /* Reggae       */ { "REGGAE",            34, 52, 82, 15,  0, 0 }, /* Afrobeats   */ { "AFROBEATS",       46, 66, 88, 20,  0, 0 },
        /* Amapiano     */ { "AMAPIANO",          48, 68, 92, 20, 15, 3 }, /* Reggaeton   */ { "REGGAETON",       44, 62, 84,  5, 10, 3 },
        /* K-Pop        */ { "TRAP",              46, 68, 92, 10, 25, 4 }, /* Trip Hop    */ { "BOOM BAP",        60, 84, 96, 35,  0, 0 },
    }};
    return table[static_cast<std::size_t>(std::clamp(genre, 0, count - 1))];
}
// 0..100: how much longer a strong note is than a weak one.
inline int contrast(int genre) noexcept { const auto& f = feel(genre); return std::clamp(2 * (f.ring - f.brief), 10, 100); }

// The same number for the same place in the same song: nothing jumps when you change something else.
inline int dice(std::uint32_t seed, int place, int what) noexcept
{
    std::uint32_t x = seed * 2654435761u + static_cast<std::uint32_t>(place) * 40503u + static_cast<std::uint32_t>(what) * 977u + 11u;
    x ^= x >> 15; x *= 2246822519u; x ^= x >> 13; x *= 3266489917u; x ^= x >> 16;
    return static_cast<int>(x % 100u);
}

// Goes over a finished line. `phrase` holds the lanes, `notes` the same notes for the picture (sixteenths), `grid` is 1 or 2
// sixteenths per step. ownLengths: a bass line already has the exact lengths of its idea. Gives back the RATCHET lane.
inline std::vector<int> dress(int genre, std::uint32_t seed, int barSteps, int grid, bool ownLengths, PnordeCompositionEngine::Phrase& phrase, std::vector<PnordeMelody::Note>& notes)
{
    const auto& f = feel(genre);
    grid = std::max(1, grid);
    const int length = std::clamp(phrase.length, 1, PnordeCompositionEngine::maxSteps), bar = std::max(1, barSteps / grid), beat = std::max(1, 4 / grid);
    std::vector<int> rolls(static_cast<std::size_t>(length), 0);
    const auto at = [](int i) { return static_cast<std::size_t>(i); };
    const auto pitch = [&](int i) { return phrase.pitch[at(i)] + 120 * phrase.octave[at(i)]; };
    const auto goesOn = [&](int i)            // does step i carry on the note before it?
    { return i > 0 && i < length && PnordeMelody::carriesOn(phrase.gates[at(i - 1)], pitch(i - 1), phrase.duration[at(i - 1)], phrase.gates[at(i)], pitch(i), phrase.slide[at(i)]); };
    for (int from = 0; from < length; )
    {
        if (!phrase.gates[at(from)]) { ++from; continue; }
        int to = from + 1;
        while (goesOn(to)) ++to;                                                    // one note, `to` is behind its last step
        const int inBar = from % bar;
        const bool brief = to - from == 1, strong = inBar % beat == 0, rest = to >= length || !phrase.gates[at(to)];
        // A step that slides into the next note needs all of its length.
        const bool slides = to < length && phrase.gates[at(to)] && phrase.slide[at(to)] > 0;
        if (!ownLengths && !slides)
            phrase.duration[at(to - 1)] = std::clamp(!brief ? f.ring : strong ? (rest ? std::max(f.plain, f.ring - 8) : f.plain) : rest ? (f.brief + f.plain) / 2 : f.brief, 5, 96);
        if (brief && !strong && dice(seed, from, 1) < f.ghosts)
        {
            const int soft = std::clamp(phrase.velocity[at(from)] * 11 / 20, 12, 100);
            phrase.velocity[at(from)] = soft;
            for (auto& n : notes) if (n.start == from * grid) n.velocity = soft;
        }
        else if (brief && from > 0 && f.hits > 1)
        {   // rolls lead into something: the end of a bar, or the next beat. Elsewhere they are rare
            const bool end = inBar >= bar - beat, before = (inBar + 1) % beat == 0;
            if (dice(seed, from, 2) < (end && before ? 2 * f.rolls : end || before ? f.rolls : f.rolls / 3)) rolls[at(from)] = f.hits;
        }
        from = to;
    }
    return rolls;
}
}
