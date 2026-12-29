// ============================================================================
// PnordeStarterSongs.h - small songs to begin with: chords, a strum and a bass line (v0.19.0)
// ============================================================================
// WHAT IT DOES
//   The list behind LOAD > STARTER SONGS. Each one is a few bars: chords that belong together, who plays
//   them in which genre, and a bass line that goes with them.
// WHO USES IT
//   PnordeStarterSongs.inl (the menu, and writing a song into the lanes).
// HOW IT WORKS
//   A song is not a recording. It is what you would choose in the COMPOSITION window: memoryOf() writes
//   those choices as the text that window remembers in a project. So you can open COMPOSITION afterwards,
//   see the whole song there, and change anything.
// HOW TO CHANGE IT
//   A new song: one more line in songs(). Chords are Roman numerals as in PnordeBand.h ("ii7(9) V7(13)"),
//   so they work in every KEY; "-" holds the chord before it. `perBar` = chords in one bar.
//   `seed` chooses which strums of the genre are used: another number, another performance.
//   tests/test_v1900_finishing.cpp opens every song and listens to it.
// BE CAREFUL
//   The songs are ideas of our own on chord movements everybody uses. Never copy an existing song.
//   Nothing here is saved by number, so the order may change.
// ============================================================================
#pragma once
#include "PnordeBand.h"
#include "PnordeBassLines.h"
#include "PnordeProgression.h"
#include <algorithm>
#include <string>
#include <vector>

namespace PnordeStarterSongs
{
struct Song
{
    const char* name;
    const char* about;             // what the menu says beside the name
    int bpm;                       // it feels good at this speed (your DAW sets the real one)
    int genre, performer;          // PnordeBand::Genre, ::Performer
    int key, scale, meter;         // 0 = C; PnordeScales: 1 major, 2 minor, 3 dorian; PnordeMeter: 0 = 4/4
    const char* chords;
    int perBar;
    int bass;                      // PnordeBassLines::Role of the line
    std::uint32_t seed;
};
// The songs, in the order of the list.
inline const std::vector<Song>& songs()
{
    using namespace PnordeBand;
    using namespace PnordeBassLines;
    static const std::vector<Song> list {
        { "PAPER LANTERNS",    "lo-fi, electric piano",        80, LoFi,      keys,    2, 1, 0, "ii7(9) V7(13) Imaj7(9) vi7(9)", 1, longNotes, 11 },
        { "LATE TRAIN HOME",   "folk, guitar",                 96, Folk,      guitar,  7, 1, 0, "I V/VII vi7 IV I V/VII IV V", 1, rootFive, 5 },
        { "WINTER WINDOW",     "ballad in 6/8, piano",         58, Ballad,    piano,   0, 1, 2, "vi IV I V vi IV I/III V", 1, longNotes, 7 },
        { "BICYCLE BELLS",     "indie pop, ukulele",          112, IndiePop,  ukulele, 0, 1, 0, "I iii7 IV V I iii7 ii7 V", 1, singing, 9 },
        { "SALT AND SUNLIGHT", "bossa nova, guitar",          124, Bossa,     guitar,  9, 1, 0, "Imaj7 VI7(b9) ii7 V7(13) iii7 VI7(b9) ii7 V7(13)", 1, bossa, 3 },
        { "LION IN THE GARDEN", "reggae, guitar",              74, Reggae,    guitar,  4, 2, 0, "i7 iv7 i7 v7", 1, reggae, 13 },
        { "NEON HARBOUR",      "city pop, guitar",            108, CityPop,   guitar,  5, 1, 0, "IVmaj7 III7 vi7 I7 IVmaj7 III7 vi7 -", 1, octaves, 21 },
        { "RED SHOES",         "funk, guitar",                104, Funk,      guitar,  4, 3, 0, "i7(9) - i7(9) IV7(13)", 1, funk, 17 },
        { "SLOW RIVER",        "neo soul, electric piano",     76, NeoSoul,   keys,    3, 1, 0, "ii7(9) V7(13) iii7 VI7(b9) IVmaj7(9) iii7 ii7(9) Imaj7(9)", 1, soul, 15 },
        { "GLASS ELEVATOR",    "house, piano",                122, House,     piano,   9, 2, 0, "i7 bVImaj7 bIIImaj7 bVII", 1, offbeat, 19 },
        { "CHROME HORIZON",    "synthwave, synth",            100, Synthwave, synth,   2, 2, 0, "i bVI bIII bVII i bVI iv V", 1, eighths, 23 },
        { "BASEMENT HEROES",   "J-rock, guitar",              168, JRock,     guitar,  4, 1, 0, "IV V iii7 vi IV V I I", 1, eighths, 25 },
    };
    return list;
}
// The chords as the COMPOSITION window holds them.
inline PnordeProgression::Progression progressionOf(const Song& s)
{ return PnordeProgression::Progression::fromRoman(s.chords, s.perBar, s.key, PnordeBand::beatsPerBar(s.meter)); }
// All choices as the text the COMPOSITION window remembers. Its lists count from 1, SCALE from 2 (1 = automatic).
// Whatever is not named here takes the usual value of the genre.
inline std::string memoryOf(const Song& s)
{
    const auto line = [](const char* name, long long value) { return std::string(name) + "=" + std::to_string(value) + "\n"; };
    return line("v", 1) + line("page", 0) + line("selected", 0) + line("genre", s.genre + 1) + line("mode", PnordeBand::chordsAndMelody + 1) + line("performer", s.performer + 1)
         + line("key", s.key + 1) + line("scale", s.scale + 2) + line("meter", s.meter + 1) + line("sound", 1) + line("strums", 1) + line("withRhythm", 1)
         + line("complexity", 60) + line("seed", s.seed) + line("views", 15) + line("chordTab", 0) + line("tuneKind", PnordeBand::bassLine) + line("tuneBassIdea", s.bass) + "blocks=" + progressionOf(s).encode();      // v0.21.0: the bass is a line in SEQ + PITCH
}
}
