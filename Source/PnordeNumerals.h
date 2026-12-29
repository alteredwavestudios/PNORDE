// ============================================================================
// PnordeNumerals.h - v0.25.0 chords as Roman numerals: "ii7" instead of "Dm7"
// ============================================================================
// WHAT IT DOES
//   Turns the name of a chord into its place in the key. In C major Dm7 is ii7, G7 is V7, Am is vi. A progression
//   reads the same in every key then: ii7 V7 Imaj7 is Dm7 G7 Cmaj7 in C and Em7 A7 Dmaj7 in D.
//
// WHO USES IT
//   The CHORD lane (chordLabelForStep() in PluginEditor.cpp, and everything that asks it: the bass line, the arrows
//   on a chord, MUTATE, the strum editor) and COMPOSITION (nameOf() and sideNameOf() in PnordeComposerPanel.inl).
//   One switch for all of them: on(). You find it in COMPOSITION (NUMERALS), in the menu of the CHORD lane, in the
//   gear menu and in the Preferences. It belongs to you and not to a song ("romanNumerals" in the preferences).
//
// HOW IT WORKS
//   of() reads a name from left to right: the root, the ending, and "/bass" when there is one.
//     root      its distance to the key note becomes the numeral. BIG letters for chords with a major third, small
//               ones for a minor third. A flat or sharp in front: the root is not on the major scale.
//     ending    stays as it is (7, maj9, sus4 ...). Only the "m" for minor goes, the small letters say that already.
//               "dim" and "m7b5" become the signs that everybody writes behind a numeral.
//     bass      becomes a numeral, too: I/III is a I chord with the third step of the key at the bottom.
//   The numerals always count along the major scale. So in A minor C is bIII and G is bVII. PNORDE's own progressions
//   are written like that, and so is most of what you find about chords.
//   What is not the name of a chord stays as it is: "OFF", "4N" (four notes without a name), "MIC".
//
// HOW TO CHANGE IT
//   other numerals        big[] and little[] in degree()
//   other signs           the swaps in of()
//
// BE CAREFUL
//   Only for your eyes: nothing here changes a chord or is saved in a song.
//   PnordeTheory::romanText() writes numerals that PNORDE reads again. Do not mix the two up.
// ============================================================================
#pragma once
#include "PnordeSpelling.h"
#include <cstring>
#include <string>

namespace PnordeNumerals
{
// The switch. All windows of this program share it (message thread only).
inline bool& on() noexcept { static bool roman = false; return roman; }
// Whoever keeps the preferences: the editor. The windows inside it find it this way (flip()).
struct Switch
{
    virtual void setNumerals(bool shown) = 0;
    virtual ~Switch() = default;
};

// The numeral of one note of the key. little = for a chord with a minor third.
inline std::string degree(int note, int key, bool little = false)
{
    static constexpr const char* big[12] { "I", "\xe2\x99\xad" "II", "II", "\xe2\x99\xad" "III", "III", "IV", "\xe2\x99\xaf" "IV", "V", "\xe2\x99\xad" "VI", "VI", "\xe2\x99\xad" "VII", "VII" };
    static constexpr const char* small[12] { "i", "\xe2\x99\xad" "ii", "ii", "\xe2\x99\xad" "iii", "iii", "iv", "\xe2\x99\xaf" "iv", "v", "\xe2\x99\xad" "vi", "vi", "\xe2\x99\xad" "vii", "vii" };
    const int step = PnordeSpelling::pc(note - key);
    return little ? small[step] : big[step];
}

// "Dm7" in C is "ii7". name: any way PNORDE writes a chord, with signs or written out.
inline std::string of(const std::string& name, int key)
{
    size_t used = 0;
    const int root = PnordeSpelling::read(name, 0, used);
    if (root < 0) return name;                                   // not a chord
    std::string ending = name.substr(used), bass;
    if (const auto slash = ending.rfind('/'); slash != std::string::npos)
    {   // "/E" is a bass note, the slash of "6/9" is not
        size_t n = 0;
        if (const int low = PnordeSpelling::read(ending, slash + 1, n); low >= 0 && slash + 1 + n == ending.size())
        { bass = "/" + degree(low, key); ending.resize(slash); }
    }
    const auto begins = [&ending](const char* with) { return ending.compare(0, std::strlen(with), with) == 0; };
    const auto swap = [&](const char* from, const char* to) { if (!begins(from)) return false; ending = to + ending.substr(std::strlen(from)); return true; };
    bool little = false;
    if (swap("dim", "\xc2\xb0") || swap("m7b5", "\xc3\xb8" "7") || swap("m7\xe2\x99\xad" "5", "\xc3\xb8" "7") || begins("\xc2\xb0") || begins("\xc3\xb8")) little = true;
    else if (begins("m") && !begins("maj"))
    {
        little = true; ending.erase(0, 1);
        while (begins(" ")) ending.erase(0, 1);
        if (begins("maj") || begins("add")) ending.insert(0, " ");   // small letters behind small letters need a gap: "i maj7", "ii add9"
    }
    return degree(root, key, little) + ending + bass;
}
// The name as you want to see it: as it is, or as a numeral.
inline std::string shown(const std::string& name, int key) { return on() ? of(name, key) : name; }
}
