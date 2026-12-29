// ============================================================================
// PnordeSpelling.h - v0.21.0 the right name for a note: G sharp or A flat?
// ============================================================================
// WHAT IT DOES
//   Twelve keys on the piano, but more than twelve names. In B major the sixth chord is G#m, never Abm.
//   This picks the name a musician in that key would write.
//
// WHO USES IT
//   The COMPOSITION window (every chord and note name) and the CHORD lane (chordLabelForStep in PluginEditor.cpp).
//   Only what you READ changes. Notes, MIDI and saved songs do not.
//
// HOW IT WORKS
//   1. The key note: the name that needs the fewest signs for the whole scale (5 flats for Db, not 7 sharps for C#).
//   2. The notes of the scale: one letter each, in order.
//   3. The notes outside: b2 b3 #4 b6 b7, the way borrowed chords are written. A diminished chord leads UP to the
//      next chord, so its root takes the sharp name (C#dim in C major).
//   Names nobody likes to read (E sharp, C flat, double signs) stay plain.
//
// HOW TO CHANGE IT
//   Which letter a note outside the scale gets: `outside` in Names.
// No JUCE. Editor thread only.
// ============================================================================
#pragma once
#include <array>
#include <cstdlib>
#include <string>
#include <cmath>

namespace PnordeSpelling
{
inline int pc(int n) noexcept { return ((n % 12) + 12) % 12; }
constexpr int naturals[7] { 0, 2, 4, 5, 7, 9, 11 };                 // C D E F G A B
constexpr const char* letters = "CDEFGAB";
// How many half steps is `note` above the plain letter? -1 = flat, 1 = sharp.
inline int signFor(int note, int letter) noexcept { int by = pc(note - naturals[letter]); return by > 6 ? by - 12 : by; }
inline std::string plain(int note)
{
    static constexpr const char* n[12] { "C", "D\xe2\x99\xad", "D", "E\xe2\x99\xad", "E", "F", "F\xe2\x99\xaf", "G", "A\xe2\x99\xad", "A", "B\xe2\x99\xad", "B" };
    return n[pc(note)];
}
// A letter with its sign, or the plain name when that one is awkward.
inline std::string name(int note, int letter)
{
    const int by = signFor(note, letter);
    const std::string l(1, letters[letter]);
    if (by == 0) return l;
    if (by == 1 && letter != 2 && letter != 6) return l + "\xe2\x99\xaf";
    if (by == -1 && letter != 0 && letter != 3) return l + "\xe2\x99\xad";
    return plain(note);
}
inline int count(int mask) noexcept { int n = 0; for (int i = 0; i < 12; ++i) n += mask >> i & 1; return n; }

// All twelve names in one key.
struct Names
{
    std::array<std::string, 12> note {}, leading {};                // leading: as the root of a diminished chord
    int tonicLetter = 0;
    const std::string& of(int n) const noexcept { return note[static_cast<size_t>(pc(n))]; }
    const std::string& root(int n, bool diminished) const noexcept { return (diminished ? leading : note)[static_cast<size_t>(pc(n))]; }

    Names() { for (int n = 0; n < 12; ++n) note[static_cast<size_t>(n)] = leading[static_cast<size_t>(n)] = plain(n); }
    // steps: the scale above its key note, 12 bits (bit 0 = the key note itself).
    Names(int key, int steps) : Names()
    {
        key = pc(key); steps &= 0xfff;
        constexpr int major = 0xAB5, minor = 0x5AD;
        if (steps == 0xfff || steps == 0) return;                   // no key to speak of
        if (count(steps) != 7) steps = (steps >> 4 & 1) || !(steps >> 3 & 1) ? major : minor;      // five, six, eight notes: the key they live in
        int best = 1000;
        for (int l = 0; l < 7; ++l)
        {
            if (std::abs(signFor(key, l)) > 1) continue;
            int cost = std::abs(signFor(key, l)) == 0 ? 0 : key == 6 ? (signFor(key, l) < 0) : key == 3 ? (signFor(key, l) > 0) : 0;      // six signs either way: F sharp, E flat
            for (int s = 0, degree = 0; s < 12; ++s)
                if (steps >> s & 1) { const int by = std::abs(signFor(key + s, (l + degree) % 7)); cost += by > 1 ? 40 : 4 * by; ++degree; }
            if ((key == 0 || key == 2 || key == 4 || key == 5 || key == 7 || key == 9 || key == 11) && signFor(key, l) != 0) cost += 1000;      // never B sharp for C
            if (cost < best) { best = cost; tonicLetter = l; }
        }
        static constexpr int outside[12] { 0, 1, 1, 2, 2, 3, 3, 4, 5, 5, 6, 6 };      // b2 2 b3 3 4 #4 5 b6 6 b7 7
        static constexpr int raised[12] { 0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6 };       // #1 #2 #4 #5 #6
        for (int s = 0, degree = 0; s < 12; ++s)
        {
            const bool own = (steps >> s & 1) != 0;
            const int letter = (tonicLetter + (own ? degree : outside[s])) % 7;
            note[static_cast<size_t>(pc(key + s))] = name(key + s, letter);
            leading[static_cast<size_t>(pc(key + s))] = own ? name(key + s, letter) : name(key + s, (tonicLetter + raised[s]) % 7);
            if (own) ++degree;
        }
    }
};

// Reads the note at the start of a text: "Ab", "F#", with real or typed signs. -1 = there is none. `used` = its bytes.
inline int read(const std::string& text, size_t from, size_t& used)
{
    used = 0;
    if (from >= text.size() || text[from] < 'A' || text[from] > 'G') return -1;
    int letter = 0; while (letters[letter] != text[from]) ++letter;
    used = 1;
    int by = 0;
    if (text.compare(from + 1, 3, "\xe2\x99\xaf") == 0) { by = 1; used = 4; }
    else if (text.compare(from + 1, 3, "\xe2\x99\xad") == 0) { by = -1; used = 4; }
    else if (text.compare(from + 1, 1, "#") == 0) { by = 1; used = 2; }
    else if (text.compare(from + 1, 1, "b") == 0) { by = -1; used = 2; }
    return pc(naturals[letter] + by);
}
// A finished chord name ("A flat m11 / E flat") with the names of this key.
inline std::string respell(const std::string& symbol, const Names& names)
{
    size_t used = 0;
    const int root = read(symbol, 0, used);
    if (root < 0) return symbol;
    std::string rest = symbol.substr(used), bass;
    if (const auto slash = rest.rfind('/'); slash != std::string::npos)
    {
        size_t n = 0;
        if (const int b = read(rest, slash + 1, n); b >= 0 && slash + 1 + n == rest.size())
        { bass = "/" + names.of(b); rest.resize(slash); }
    }
    const bool diminished = rest.rfind("\xc2\xb0", 0) == 0 || rest.rfind("\xc3\xb8", 0) == 0 || rest.rfind("dim", 0) == 0 || rest.rfind("m7b5", 0) == 0;
    return names.root(root, diminished) + rest + bass;
}
}
