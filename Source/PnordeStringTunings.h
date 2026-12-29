// ============================================================================
// PnordeStringTunings.h - how the strings are tuned, and the capo (v0.11.0)
// ============================================================================
// WHAT IT DOES
//   One list per instrument. A "setup" is one number: which tuning (its place in
//   the instrument's list) + the capo fret. Setup 0 = standard tuning, no capo.
//   Songs save setups, so the lists are APPEND-ONLY: never reorder or remove.
//
//   Strings are written the way you look at a chord chart: left to right, which
//   is thickest to thinnest (a banjo's short 5th string comes first). A small
//   letter marks a string that sounds higher than its place suggests.
//
//   Pure C++17, no JUCE.
//
// HOW TO ADD A TUNING
//   One line at the end of the instrument's list: name, menu group, number of strings, the
//   open strings as MIDI notes (40 = low E of a guitar), and the letters to show.
//   Chord shapes, tabs and voice leading follow by themselves.
//
// WHO USES IT
//   PnordeChordDiagram.h, PnordeFingering.h, COMPOSITION (tuning and capo).
// ============================================================================
#pragma once
#include <algorithm>
#include <array>
#include <string>
#include <vector>

namespace PnordeStringTunings
{
enum Instrument { guitar = 0, piano, ukulele, banjo, mandolin, oud, instrumentCount };
constexpr int highestCapo = 9;

struct Tuning
{
    const char* name;
    const char* group;                    // menu heading
    int strings;
    std::array<int, 6> open;              // MIDI notes
    std::array<const char*, 6> string;
    int drone = -1;                       // a string that is never fretted (banjo 5th)
};
// All tunings of an instrument, from the lowest string up. Songs save their number: new ones only at the end.
inline const std::vector<Tuning>& tunings(int instrument)
{
    static const std::vector<Tuning> none;
    static const std::vector<Tuning> guitars {
        { "STANDARD",        "STANDARD", 6, { 40, 45, 50, 55, 59, 64 }, { "E", "A", "D", "G", "B", "e" } },
        { "HALF STEP DOWN",  "STANDARD", 6, { 39, 44, 49, 54, 58, 63 }, { "Eb", "Ab", "Db", "Gb", "Bb", "eb" } },
        { "WHOLE STEP DOWN", "STANDARD", 6, { 38, 43, 48, 53, 57, 62 }, { "D", "G", "C", "F", "A", "d" } },
        { "BARITONE B",      "STANDARD", 6, { 35, 40, 45, 50, 54, 59 }, { "B", "E", "A", "D", "F#", "b" } },
        { "DROP D",          "DROP", 6, { 38, 45, 50, 55, 59, 64 }, { "D", "A", "D", "G", "B", "e" } },
        { "DOUBLE DROP D",   "DROP", 6, { 38, 45, 50, 55, 59, 62 }, { "D", "A", "D", "G", "B", "d" } },
        { "DROP C#",         "DROP", 6, { 37, 44, 49, 54, 58, 63 }, { "C#", "G#", "C#", "F#", "A#", "d#" } },
        { "DROP C",          "DROP", 6, { 36, 43, 48, 53, 57, 62 }, { "C", "G", "C", "F", "A", "d" } },
        { "DROP B",          "DROP", 6, { 35, 42, 47, 52, 56, 61 }, { "B", "F#", "B", "E", "G#", "c#" } },
        { "OPEN D",          "OPEN", 6, { 38, 45, 50, 54, 57, 62 }, { "D", "A", "D", "F#", "A", "d" } },
        { "OPEN D MINOR",    "OPEN", 6, { 38, 45, 50, 53, 57, 62 }, { "D", "A", "D", "F", "A", "d" } },
        { "OPEN E",          "OPEN", 6, { 40, 47, 52, 56, 59, 64 }, { "E", "B", "E", "G#", "B", "e" } },
        { "OPEN G",          "OPEN", 6, { 38, 43, 50, 55, 59, 62 }, { "D", "G", "D", "G", "B", "d" } },
        { "OPEN G MINOR",    "OPEN", 6, { 38, 43, 50, 55, 58, 62 }, { "D", "G", "D", "G", "Bb", "d" } },
        { "OPEN A",          "OPEN", 6, { 40, 45, 52, 57, 61, 64 }, { "E", "A", "E", "A", "C#", "e" } },
        { "OPEN C",          "OPEN", 6, { 36, 43, 48, 55, 60, 64 }, { "C", "G", "C", "G", "C", "e" } },
        { "DADGAD",          "OTHER", 6, { 38, 45, 50, 55, 57, 62 }, { "D", "A", "D", "G", "A", "d" } },
        { "ALL FOURTHS",     "OTHER", 6, { 40, 45, 50, 55, 60, 65 }, { "E", "A", "D", "G", "C", "f" } },
        { "NEW STANDARD",    "OTHER", 6, { 36, 43, 50, 57, 64, 67 }, { "C", "G", "D", "A", "E", "g" } },
        { "NASHVILLE",       "OTHER", 6, { 52, 57, 62, 67, 59, 64 }, { "e", "a", "d", "g", "B", "e" } },
    };
    static const std::vector<Tuning> ukuleles {
        { "STANDARD",        "SOPRANO / CONCERT / TENOR", 4, { 67, 60, 64, 69, 0, 0 }, { "g", "C", "E", "A", "", "" } },
        { "LOW G",           "SOPRANO / CONCERT / TENOR", 4, { 55, 60, 64, 69, 0, 0 }, { "G", "C", "E", "A", "", "" } },
        { "D TUNING",        "SOPRANO / CONCERT / TENOR", 4, { 69, 62, 66, 71, 0, 0 }, { "a", "D", "F#", "B", "", "" } },
        { "SLACK KEY",       "SOPRANO / CONCERT / TENOR", 4, { 67, 60, 64, 67, 0, 0 }, { "g", "C", "E", "G", "", "" } },
        { "BARITONE",        "BARITONE", 4, { 50, 55, 59, 64, 0, 0 }, { "D", "G", "B", "E", "", "" } },
    };
    static const std::vector<Tuning> banjos {
        { "OPEN G",          "5-STRING", 5, { 67, 50, 55, 59, 62, 0 }, { "g", "D", "G", "B", "d", "" }, 0 },
        { "DOUBLE C",        "5-STRING", 5, { 67, 48, 55, 60, 62, 0 }, { "g", "C", "G", "C", "d", "" }, 0 },
        { "SAWMILL",         "5-STRING", 5, { 67, 50, 55, 60, 62, 0 }, { "g", "D", "G", "C", "d", "" }, 0 },
        { "DROP C",          "5-STRING", 5, { 67, 48, 55, 59, 62, 0 }, { "g", "C", "G", "B", "d", "" }, 0 },
        { "OPEN D",          "5-STRING", 5, { 66, 50, 54, 57, 62, 0 }, { "f#", "D", "F#", "A", "d", "" }, 0 },
        { "DOUBLE D",        "5-STRING", 5, { 69, 50, 57, 62, 64, 0 }, { "a", "D", "A", "D", "e", "" }, 0 },
        { "TENOR",           "4-STRING", 4, { 48, 55, 62, 69, 0, 0 }, { "C", "G", "D", "A", "", "" } },
        { "IRISH TENOR",     "4-STRING", 4, { 43, 50, 57, 64, 0, 0 }, { "G", "D", "A", "E", "", "" } },
    };
    static const std::vector<Tuning> mandolins {
        { "STANDARD",        "MANDOLIN", 4, { 55, 62, 69, 76, 0, 0 }, { "G", "D", "A", "E", "", "" } },
        { "CROSS A",         "MANDOLIN", 4, { 57, 64, 69, 76, 0, 0 }, { "A", "E", "A", "E", "", "" } },
        { "OPEN G",          "MANDOLIN", 4, { 55, 62, 67, 74, 0, 0 }, { "G", "D", "G", "D", "", "" } },
        { "GDAD",            "MANDOLIN", 4, { 55, 62, 69, 74, 0, 0 }, { "G", "D", "A", "D", "", "" } },
        { "MANDOLA",         "BIGGER ONES", 4, { 48, 55, 62, 69, 0, 0 }, { "C", "G", "D", "A", "", "" } },
        { "OCTAVE MANDOLIN", "BIGGER ONES", 4, { 43, 50, 57, 64, 0, 0 }, { "G", "D", "A", "E", "", "" } },
        { "IRISH BOUZOUKI",  "BIGGER ONES", 4, { 43, 50, 57, 62, 0, 0 }, { "G", "D", "A", "D", "", "" } },
    };
    static const std::vector<Tuning> ouds {
        { "ARABIC, LOW C",   "ARABIC", 6, { 36, 41, 45, 50, 55, 60 }, { "C", "F", "A", "D", "G", "c" } },
        { "ARABIC, LOW D",   "ARABIC", 6, { 38, 43, 45, 50, 55, 60 }, { "D", "G", "A", "D", "G", "c" } },
        { "TURKISH",         "TURKISH", 6, { 37, 42, 47, 52, 57, 62 }, { "C#", "F#", "B", "E", "A", "d" } },
    };
    switch (instrument)
    {
        case guitar: return guitars;
        case ukulele: return ukuleles;
        case banjo: return banjos;
        case mandolin: return mandolins;
        case oud: return ouds;
        default: return none;
    }
}
// ---- setup = tuning + capo in one number --------------------------------------------
constexpr int pack(int tuning, int capo) noexcept { return (tuning & 255) | (capo << 8); }
constexpr int tuningOf(int setup) noexcept { return setup & 255; }
constexpr int capoOf(int setup) noexcept { return (setup >> 8) & 15; }
inline bool hasCapo(int instrument) noexcept { return instrument != oud && instrument != piano; }   // no frets, no capo
inline int clean(int instrument, int setup) noexcept
{
    const int count = static_cast<int>(tunings(instrument).size());
    if (count == 0 || setup < 0) return 0;
    const int t = tuningOf(setup), capo = hasCapo(instrument) ? std::min(capoOf(setup), highestCapo) : 0;
    return pack(t < count ? t : 0, capo);
}
inline const Tuning* tuning(int instrument, int setup) noexcept
{
    const auto& all = tunings(instrument);
    return all.empty() ? nullptr : &all[static_cast<size_t>(tuningOf(clean(instrument, setup)))];
}
inline std::string strings(const Tuning& t)
{
    std::string s;
    for (int i = 0; i < t.strings; ++i) s += (i ? " " : "") + std::string(t.string[static_cast<size_t>(i)]);
    return s;
}
inline std::string describe(int instrument, int setup)
{
    const auto* t = tuning(instrument, setup);
    if (t == nullptr) return {};
    const int capo = capoOf(clean(instrument, setup));
    return std::string(t->name) + "  (" + strings(*t) + ")" + (capo > 0 ? "  CAPO " + std::to_string(capo) : "");
}
}
