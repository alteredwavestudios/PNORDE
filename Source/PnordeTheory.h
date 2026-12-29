// ============================================================================
// PnordeTheory.h - v0.12.0 what a chord IS, what it does and where it can go
// ============================================================================
// WHAT IT DOES
//   The COMPOSITION window asks this file every music theory question:
//     notesOf()    which notes are in this chord?
//     inKey()      do they all belong to the scale? (no = drawn grey)
//     roman()      what is its number in the key: I, ii7, bVII ...
//     roleOf()     does it feel like home, like leaving, or like tension?
//     diatonic()   the chords a scale gives you for free
//     whereNext()  good chords to go to from here, with the reason
//     kinds()      every kind of chord the picker offers
//     lessons()    small ready-made examples for the LEARN page
//
// THE FEW IDEAS BEHIND IT
//   * Notes are numbers 0..11: 0 = C, 1 = Db ... 11 = B. A set of notes is one
//     number with a bit per note ("mask"), so "is it in the scale?" is one AND.
//   * A chord's DEGREE is how far its root is above the key (0..11). All rules
//     use degrees, so they work in every key.
//   * Three roles: HOME (rest), AWAY (going somewhere), TENSION (wants home).
//
// HOW TO CHANGE IT
//   * new kind of chord: a line in kinds(). Its notes come from PnordeChordBuilder
//     (quality) and PnordeChordExtensions (added tensions).
//   * new lesson: a line in lessons(). Chords are Roman numerals, spelled as in
//     PnordeBand.h ("ii7 V7(b9) Imaj7"). The tests check that every line parses.
//   * new "go here next" idea: in whereNext(), one offer(...) line.
//
// No JUCE. Never used by the audio thread.
// ============================================================================
#pragma once
#include "PnordeBand.h"
#include <algorithm>
#include <array>
#include <string>
#include <vector>

// What chords are, what they do in a key, and where they like to go.
namespace PnordeTheory
{
using PnordeBand::Mask;
using PnordeBand::ChordToken;
using Q = PnordeChordBuilder::Quality;
using E = PnordeChordExtensions::Tension;
// One colour note (9, 11, 13 ...) as a number.
constexpr Mask plus(E t) noexcept { return PnordeChordExtensions::bit(t); }
// The name of a note without its octave: 0 = C ... 11 = B.
constexpr int pc(int note) noexcept { return ((note % 12) + 12) % 12; }

// One chord, as the ear hears it: no octaves, no fingers yet.
struct Chord
{
    int root = 0;          // 0..11
    int quality = 0;       // PnordeChordBuilder::Quality
    Mask tensions = 0;     // 9, 11, 13 ... (PnordeChordExtensions)
    bool power = false;    // only root + 5th
    int bass = -1;         // another note underneath (C/E), -1 = the root
    bool operator==(const Chord& o) const noexcept
    { return root == o.root && quality == o.quality && tensions == o.tensions && power == o.power && bass == o.bass; }
    bool operator!=(const Chord& o) const noexcept { return !(*this == o); }
};
// Is this a chord PNORDE can play?
inline bool valid(const Chord& c) noexcept
{
    return c.root >= 0 && c.root < 12 && c.bass >= -1 && c.bass < 12
        && (c.power ? c.tensions == 0 : PnordeChordExtensions::valid(c.quality, c.tensions));
}
// Roman numeral world <-> note world.
inline Chord fromToken(const ChordToken& t, int key) noexcept
{
    Chord c;
    c.root = pc(key + t.degree); c.quality = t.quality; c.tensions = t.tensions; c.power = t.power;
    c.bass = t.bassDegree >= 0 && t.bassDegree != t.degree ? pc(key + t.bassDegree) : -1;
    return c;
}
// A chord into the form the composer understands (relative to the key).
inline ChordToken toToken(const Chord& c, int key) noexcept
{
    ChordToken t;
    t.degree = pc(c.root - key); t.quality = c.quality; t.tensions = c.tensions; t.power = c.power;
    t.letter = PnordeBand::user::letterOf(t.degree);
    if (c.bass >= 0 && c.bass != c.root) { t.bassDegree = pc(c.bass - key); t.bassLetter = PnordeBand::user::letterOf(t.bassDegree); }
    t.ok = valid(c);
    return t;
}
// The same chord, some semitones higher or lower.
inline Chord moved(Chord c, int semitones) noexcept
{
    c.root = pc(c.root + semitones);
    if (c.bass >= 0) c.bass = pc(c.bass + semitones);
    return c;
}
// The name people read, e.g. "Am7", and one the text parser reads back.
inline std::string symbol(const Chord& c)
{
    std::string s = c.power ? std::string(PnordeChordBuilder::rootName(c.root)) + "5" : PnordeChordExtensions::generate(c.quality, c.root, 0, c.tensions).symbol;
    if (c.bass >= 0 && c.bass != c.root) s += std::string("/") + PnordeChordBuilder::rootName(c.bass);
    return s;
}

// ---- notes and scales ----------------------------------------------------------
inline int turned(int mask, int by) noexcept { by = pc(by); return ((mask << by) | (mask >> (12 - by))) & 0xfff; }
// The set of notes in a chord.
inline int notesOf(const Chord& c) noexcept
{
    int mask = turned(PnordeBand::user::tokenMask(toToken(c, c.root)), c.root);
    // An altered 5th replaces the plain one.
    if (c.tensions & (plus(E::Flat5) | plus(E::Sharp5))) mask &= ~(1 << pc(c.root + 7));
    if (c.bass >= 0) mask |= 1 << c.bass;
    return mask;
}
// The set of notes in a key and scale.
inline int scaleNotes(int key, int scale) noexcept { return turned(PnordeBand::scaleMask(scale), key); }
// CHROMATIC and FREE have every note: nothing is ever outside.
inline bool everyNote(int scale) noexcept { return PnordeBand::scaleMask(scale) == 0xfff; }
// The notes of a chord that are not in the scale.
inline int outsideNotes(const Chord& c, int key, int scale) noexcept { return notesOf(c) & ~scaleNotes(key, scale) & 0xfff; }
// All notes inside? Then the chord is shown bright, otherwise grey.
inline bool inKey(const Chord& c, int key, int scale) noexcept { return outsideNotes(c, key, scale) == 0; }
// How many notes a set has.
inline int countNotes(int mask) noexcept { return PnordeBand::popcount12(mask); }
// How many notes two chords have in common. Many = a smooth change.
inline int sharedNotes(const Chord& a, const Chord& b) noexcept { return countNotes(notesOf(a) & notesOf(b)); }
// A set of notes as a list, starting from any note.
inline std::vector<int> listNotes(int mask, int from = 0)
{
    std::vector<int> out;
    for (int i = 0; i < 12; ++i) if (mask >> pc(from + i) & 1) out.push_back(pc(from + i));
    return out;
}

// ---- names of qualities ------------------------------------------------------------
inline bool minorThird(int q) noexcept
{
    return q == int(Q::Minor) || q == int(Q::Minor7) || q == int(Q::MinorMajor7) || q == int(Q::Minor6)
        || q == int(Q::Diminished) || q == int(Q::Diminished7) || q == int(Q::HalfDiminished7);
}
// A chord that pulls to another one.
inline bool dominant(const Chord& c) noexcept { return !c.power && c.quality == int(Q::Dominant7); }
// Does this kind have a seventh?
inline bool seventh(int q) noexcept { return PnordeAdvancedVoicings::seventhQuality(q); }

// The chord's number in the key: upper case = major third, lower case = minor.
inline std::string roman(const Chord& c, int key)
{
    static constexpr const char* upper[12] = { "I", "bII", "II", "bIII", "III", "IV", "#IV", "V", "bVI", "VI", "bVII", "VII" };
    static constexpr const char* lower[12] = { "i", "bii", "ii", "biii", "iii", "iv", "#iv", "v", "bvi", "vi", "bvii", "vii" };
    static constexpr const char* tail[int(Q::Count)] = { "", "", "7", "maj7", "7", "maj7", "6", "6", "\xC2\xB0", "\xC2\xB0" "7", "\xC3\xB8" "7", "+", "sus2", "sus4", "7sus4" };
    const int degree = pc(c.root - key);
    std::string s = !c.power && minorThird(c.quality) ? lower[degree] : upper[degree];
    s += c.power ? "5" : tail[std::clamp(c.quality, 0, int(Q::Count) - 1)];
    static constexpr const char* added[unsigned(PnordeChordExtensions::Count)] = { "b9", "9", "#9", "11", "#11", "b13", "13", "b5", "#5" };
    std::string list;
    for (unsigned k = 0; k < unsigned(PnordeChordExtensions::Count); ++k) if (c.tensions >> k & 1u) list += (list.empty() ? "" : ",") + std::string(added[k]);
    if (!list.empty()) s += "(" + list + ")";
    if (c.bass >= 0 && c.bass != c.root) s += std::string("/") + upper[pc(c.bass - key)];
    return s;
}
// The same number, spelled so PnordeBand::parseToken can read it back.
inline std::string romanText(const Chord& c, int key)
{
    static constexpr const char* tail[int(Q::Count)] = { "", "", "7", "maj7", "7", "maj7", "6", "6", "o", "o7", "h7", "+", "sus2", "sus4", "7sus4" };
    auto s = roman(Chord { c.root, c.power || minorThird(c.quality) == false ? int(Q::Major) : int(Q::Minor), 0, false, -1 }, key);
    s += c.power ? "5" : tail[std::clamp(c.quality, 0, int(Q::Count) - 1)];
    const auto full = roman(c, key);
    if (const auto open = full.find('('); open != std::string::npos) s += full.substr(open);
    else if (const auto slash = full.find('/'); slash != std::string::npos) s += full.substr(slash);
    return s;
}

// ---- what a chord does ---------------------------------------------------------------
enum Role { home = 0, away, tension, roleCount };
// The three jobs of a chord, in words.
inline const char* roleName(int r) noexcept { static constexpr const char* n[] { "HOME", "AWAY", "TENSION" }; return n[std::clamp(r, 0, 2)]; }
// HOME, AWAY or TENSION. This is where the colours of the chords come from.
inline Role roleOf(const Chord& c, int key, int scale) noexcept
{
    const int degree = pc(c.root - key);
    // A 7th chord from outside the scale pulls to the chord a 5th below it.
    if (dominant(c) && degree != 7 && !inKey(c, key, scale)) return tension;
    if (c.quality == int(Q::Diminished) || c.quality == int(Q::Diminished7) || c.quality == int(Q::HalfDiminished7)) return degree == 2 ? away : tension;
    switch (degree)
    {
        case 0: case 9: case 4: case 3: return home;
        case 7: case 11: case 10: case 6: return tension;
        default: return away;                     // ii, IV, bVI, bII
    }
}
// Where a 7th chord wants to go: down a 5th. -1 = this chord pulls nowhere special.
inline int pullsTo(const Chord& c) noexcept { return dominant(c) || c.quality == int(Q::Dominant7Sus4) ? pc(c.root + 5) : c.quality == int(Q::Diminished7) || c.quality == int(Q::Diminished) ? pc(c.root + 1) : -1; }

// The chords a scale gives you: one on each of its notes, built from its own notes.
inline std::vector<Chord> diatonic(int key, int scale, bool sevenths = false)
{
    std::vector<Chord> out;
    int mask = PnordeBand::scaleMask(scale);
    // Pentatonic, chromatic, free ...: use the everyday major or minor scale around it.
    if (PnordeBand::popcount12(mask) != 7) mask = mask == 0xfff || (mask >> 4 & 1) ? 0xab5 : 0x5ad;
    const auto steps = listNotes(mask);
    const int n = static_cast<int>(steps.size());
    for (int i = 0; i < n; ++i)
    {
        const auto up = [&](int k) { return pc(steps[static_cast<size_t>((i + k) % n)] - steps[static_cast<size_t>(i)]); };
        const int third = up(2), fifth = up(4), seven = up(6);
        int q = third == 4 ? (fifth == 8 ? int(Q::Augmented) : int(Q::Major)) : third == 3 ? (fifth == 6 ? int(Q::Diminished) : int(Q::Minor))
              : third == 5 ? int(Q::Sus4) : int(Q::Sus2);
        if (sevenths)
        {
            if (q == int(Q::Major)) q = seven == 11 ? int(Q::Major7) : seven == 10 ? int(Q::Dominant7) : q;
            else if (q == int(Q::Minor)) q = seven == 10 ? int(Q::Minor7) : seven == 11 ? int(Q::MinorMajor7) : q;
            else if (q == int(Q::Diminished)) q = seven == 10 ? int(Q::HalfDiminished7) : seven == 9 ? int(Q::Diminished7) : q;
        }
        out.push_back({ pc(key + steps[static_cast<size_t>(i)]), q, 0, false, -1 });
    }
    return out;
}

// ---- where to go next ------------------------------------------------------------------
struct Next { Chord chord; const char* why; int pull; };     // pull 0..100: how natural it feels
// WHERE NEXT?: chords that follow well, the most natural first, each with its reason.
inline std::vector<Next> whereNext(const Chord& now, int key, int scale, int most = 6)
{
    std::vector<Next> list;
    const bool rich = !now.power && (seventh(now.quality) || now.tensions != 0);
    const auto offer = [&](const Chord& c, const char* why, int pull)
    {
        if (c == now || !valid(c)) return;
        for (auto& n : list) if (n.chord == c) { if (pull > n.pull) { n.pull = pull; n.why = why; } return; }
        list.push_back({ c, why, pull });
    };
    const int from = pc(now.root - key), role = roleOf(now, key, scale), target = pullsTo(now);
    const auto own = diatonic(key, scale, rich);
    const bool minorKey = !everyNote(scale) && !(PnordeBand::scaleMask(scale) >> 4 & 1);
    for (const auto& c : own)
    {
        const int to = pc(c.root - key), step = pc(c.root - now.root);
        if (c.root == now.root) continue;
        if (target >= 0 && c.root == target) offer(c, to == 0 ? "comes home" : "where it pulls to", 100);
        else if (from == 7 && (to == 9 || to == 8)) offer(c, "surprise ending", 66);
        else if (role == tension && to == 0) offer(c, "comes home", 96);
        else if (step == 5) offer(c, "falls a fifth", 84);
        else if (to == 0 && (from == 5 || from == 2)) offer(c, "soft landing", 76);
        else if (roleOf(c, key, scale) == tension && role == away) offer(c, "builds tension", 80);
        else if (roleOf(c, key, scale) == away && role == home) offer(c, "sets off", 72);
        else if (step == 9 || step == 8) offer(c, "gentle, shares notes", 62);
        else if (step == 1 || step == 2) offer(c, "one step up", 52);
        else if (step == 10 || step == 11) offer(c, "one step down", 48);
        else offer(c, "a leap", 34);
    }
    // Colours from outside the key, where they are at their best.
    const int plainMinor = rich ? int(Q::Minor7) : int(Q::Minor), plainMajor = rich ? int(Q::Major7) : int(Q::Major);
    if (!minorKey && from == 5) offer({ pc(key + 5), int(Q::Minor), 0, false, -1 }, "borrowed: melts", 74);
    if (!minorKey && from == 0) offer({ pc(key + 10), plainMajor == int(Q::Major7) ? int(Q::Dominant7) : int(Q::Major), 0, false, -1 }, "borrowed: rock colour", 56);
    if (!minorKey && (from == 0 || from == 7)) offer({ pc(key + 8), plainMajor, 0, false, -1 }, "borrowed: wide screen", 50);
    if (from == 2 || from == 5) offer({ pc(key + 7), int(Q::Dominant7), 0, false, -1 }, "strongest pull home", 86);
    if (from == 2 && rich) offer({ pc(key + 1), int(Q::Dominant7), 0, false, -1 }, "slides in from above", 58);
    if (from == 0) offer({ pc(key + (minorKey ? 0 : 9)), int(Q::Dominant7), 0, false, -1 }, minorKey ? "pulls to iv" : "pulls to ii", 46);
    if (from == 0 && !minorKey) offer({ pc(key + 4), int(Q::Dominant7), 0, false, -1 }, "pulls to vi", 54);
    if (minorKey && role == away) offer({ pc(key + 7), int(Q::Dominant7), 0, false, -1 }, "strongest pull home", 86);
    if (minorKey && from == 7) offer({ pc(key), int(Q::Major), 0, false, -1 }, "bright last chord", 44);
    if (from == 9 && !minorKey) offer({ pc(key + 2), plainMinor, 0, false, -1 }, "falls a fifth", 84);
    std::stable_sort(list.begin(), list.end(), [](const Next& a, const Next& b) { return a.pull > b.pull; });
    if (static_cast<int>(list.size()) > most) list.resize(static_cast<size_t>(most));
    return list;
}

// ---- the chord picker ---------------------------------------------------------------------
struct Kind { const char* label; int quality; Mask tensions; bool power; int page; const char* feel; };
// The pages of the chord table.
enum Page { triads = 0, sevenths, colours, pageCount };
// What their tabs say.
inline const char* pageName(int p) noexcept { static constexpr const char* n[] { "BASIC", "SEVENTHS", "COLOURS" }; return n[std::clamp(p, 0, pageCount - 1)]; }
// The rows of the chord table. The last text is how the chord feels.
inline const std::vector<Kind>& kinds()
{
    static const std::vector<Kind> list {
        { "major",   int(Q::Major), 0, false, triads, "bright, at rest" },
        { "minor",   int(Q::Minor), 0, false, triads, "dark, at rest" },
        { "sus2",    int(Q::Sus2), 0, false, triads, "open, airy" },
        { "sus4",    int(Q::Sus4), 0, false, triads, "hangs in the air" },
        { "5",       int(Q::Major), 0, true, triads, "power chord: neither bright nor dark" },
        { "add9",    int(Q::Major), plus(E::Nine), false, triads, "bright with a shimmer" },
        { "m add9",  int(Q::Minor), plus(E::Nine), false, triads, "dark with a shimmer" },
        { "6",       int(Q::Major6), 0, false, triads, "warm, old-school" },
        { "m6",      int(Q::Minor6), 0, false, triads, "smoky, bittersweet" },
        { "dim",     int(Q::Diminished), 0, false, triads, "nervous, wants up" },
        { "aug",     int(Q::Augmented), 0, false, triads, "floating, unreal" },

        { "maj7",    int(Q::Major7), 0, false, sevenths, "soft, dreamy" },
        { "m7",      int(Q::Minor7), 0, false, sevenths, "mellow" },
        { "7",       int(Q::Dominant7), 0, false, sevenths, "wants to move on" },
        { "7sus4",   int(Q::Dominant7Sus4), 0, false, sevenths, "tension without bite" },
        { "m7b5",    int(Q::HalfDiminished7), 0, false, sevenths, "sad and unsure" },
        { "dim7",    int(Q::Diminished7), 0, false, sevenths, "drama, slides up" },
        { "m maj7",  int(Q::MinorMajor7), 0, false, sevenths, "spy film" },
        { "maj7#11", int(Q::Major7), plus(E::Sharp11), false, sevenths, "magic, lydian" },

        { "maj9",    int(Q::Major7), plus(E::Nine), false, colours, "lush" },
        { "m9",      int(Q::Minor7), plus(E::Nine), false, colours, "deep, velvet" },
        { "9",       int(Q::Dominant7), plus(E::Nine), false, colours, "funky" },
        { "6/9",     int(Q::Major6), plus(E::Nine), false, colours, "sunny ending" },
        { "m11",     int(Q::Minor7), plus(E::Nine) | plus(E::Eleven), false, colours, "wide and cool" },
        { "13",      int(Q::Dominant7), plus(E::Nine) | plus(E::Thirteen), false, colours, "rich, soulful" },
        { "9sus4",   int(Q::Dominant7Sus4), plus(E::Nine), false, colours, "gospel lift" },
        { "7b9",     int(Q::Dominant7), plus(E::Flat9), false, colours, "dark pull home" },
        { "7#9",     int(Q::Dominant7), plus(E::Sharp9), false, colours, "gritty, bluesy" },
        { "7b13",    int(Q::Dominant7), plus(E::Flat13), false, colours, "aching pull" },
        { "7alt",    int(Q::Dominant7), plus(E::Flat9) | plus(E::Sharp11) | plus(E::Flat13), false, colours, "maximum tension" } };
    return list;
}
// ---- what a chord is made of --------------------------------------------------------------
// The name of one note inside a chord, counted from its root: "1", "b3", "5", "b7", "9" ...
inline const char* degreeName(const Chord& c, int note) noexcept
{
    const int i = pc(note - c.root), q = c.quality;
    const bool major3 = !minorThird(q) && q != int(Q::Sus2) && q != int(Q::Sus4) && q != int(Q::Dominant7Sus4);
    switch (i)
    {
        case 0: return "1";
        case 1: return "b9";
        case 2: return q == int(Q::Sus2) ? "2" : "9";
        case 3: return major3 ? "#9" : "b3";
        case 4: return "3";
        case 5: return q == int(Q::Sus4) || q == int(Q::Dominant7Sus4) ? "4" : "11";
        case 6: return q == int(Q::Diminished) || q == int(Q::Diminished7) || q == int(Q::HalfDiminished7) || (c.tensions & plus(E::Flat5)) ? "b5" : "#11";
        case 7: return "5";
        case 8: return q == int(Q::Augmented) || (c.tensions & plus(E::Sharp5)) ? "#5" : "b13";
        case 9: return q == int(Q::Major6) || q == int(Q::Minor6) ? "6" : q == int(Q::Diminished7) ? "bb7" : "13";
        case 10: return "b7";
        default: return "7";
    }
}
// Its job: 0 root, 1 third (or what stands in for it), 2 fifth, 3 seventh / sixth, 4 colour.
inline int partOf(const Chord& c, int note) noexcept
{
    const std::string d = degreeName(c, note);
    return d == "1" ? 0 : d == "b3" || d == "3" || d == "2" || d == "4" ? 1 : d == "5" || d == "b5" || d == "#5" ? 2
         : d == "b7" || d == "7" || d == "6" || d == "bb7" ? 3 : 4;
}
// The name of a note INSIDE a chord (UTF-8): the third of E is a G sharp, not an A flat. Names nobody
// likes to read (E sharp, F flat, double signs) stay simple.
// v0.21.0: `rootSays` = the name of the root in this key (PnordeSpelling.h), nullptr = its plain name.
inline std::string spell(const Chord& c, int note, const char* rootSays = nullptr)
{
    static constexpr const char* letters = "CDEFGAB";
    static constexpr int natural[7] { 0, 2, 4, 5, 7, 9, 11 };
    const std::string plain = PnordeChordBuilder::rootName(pc(note)), root = rootSays != nullptr ? rootSays : PnordeChordBuilder::rootName(pc(c.root));
    if (pc(note) == pc(c.root)) return root;
    int first = 0, degree = 0;
    while (first < 6 && letters[first] != root[0]) ++first;
    for (const char d : std::string(degreeName(c, note))) if (d >= '0' && d <= '9') degree = degree * 10 + (d - '0');
    if (degree < 1) return plain;
    const int letter = (first + degree - 1) % 7;
    int by = pc(note) - natural[letter];
    by = by > 6 ? by - 12 : by < -6 ? by + 12 : by;
    const std::string name(1, letters[letter]);
    if (by == 0) return name;
    if (by == 1 && letter != 2 && letter != 6) return name + "\xe2\x99\xaf";
    if (by == -1 && letter != 0 && letter != 3) return name + "\xe2\x99\xad";
    return plain;
}
// "1 b3 5 b7 9"
inline std::string recipe(const Chord& c)
{
    std::string s;
    const int own = notesOf({ c.root, c.quality, c.tensions, c.power, -1 });
    for (int part = 0; part < 5; ++part)
        for (int n : listNotes(own, c.root)) if (partOf(c, n) == part) s += (s.empty() ? "" : " ") + std::string(degreeName(c, n));
    return s;
}
// ---- one step richer / plainer (the + COLOUR and SIMPLER buttons) ------------------------------
// Richer only ever adds notes of your scale: triad -> 7th -> 9th -> 11th / 13th.
inline Chord richer(Chord c, int key, int scale) noexcept
{
    const auto has = [&](int interval) { return (scaleNotes(key, scale) >> pc(c.root + interval) & 1) != 0; };
    const auto with = [](Chord x, Mask t) { x.tensions |= t; return valid(x) ? x : Chord { x.root, x.quality, x.tensions & ~t, x.power, x.bass }; };
    if (c.power) { c.power = false; c.quality = has(3) && !has(4) ? int(Q::Minor) : int(Q::Major); return c; }
    if (!seventh(c.quality) && c.quality != int(Q::Major6) && c.quality != int(Q::Minor6))
    {
        c.tensions = 0;                                              // an add9 becomes a real 7th chord first
        if (c.quality == int(Q::Major)) c.quality = everyNote(scale) ? (pc(c.root - key) == 7 ? int(Q::Dominant7) : int(Q::Major7)) : has(10) && !has(11) ? int(Q::Dominant7) : int(Q::Major7);
        else if (c.quality == int(Q::Minor)) c.quality = !has(10) && has(11) ? int(Q::MinorMajor7) : int(Q::Minor7);
        else if (c.quality == int(Q::Diminished)) c.quality = has(10) ? int(Q::HalfDiminished7) : int(Q::Diminished7);
        else if (c.quality == int(Q::Sus4) && has(10)) c.quality = int(Q::Dominant7Sus4);
        return c;
    }
    if (!(c.tensions & (plus(E::Nine) | plus(E::Flat9) | plus(E::Sharp9))) && c.quality != int(Q::Diminished7) && c.quality != int(Q::HalfDiminished7))
        return with(c, has(2) ? plus(E::Nine) : dominant(c) ? plus(E::Flat9) : 0);
    if (c.quality == int(Q::Minor7) || c.quality == int(Q::HalfDiminished7)) return with(c, has(5) ? plus(E::Eleven) : 0);
    if (dominant(c) || c.quality == int(Q::Major7) || c.quality == int(Q::Dominant7Sus4)) return with(c, has(9) ? plus(E::Thirteen) : dominant(c) && has(8) ? plus(E::Flat13) : 0);
    return c;
}
// PLAINER: one colour less.
inline Chord plainer(Chord c) noexcept
{
    for (const auto e : { E::Thirteen, E::Flat13, E::Sharp11, E::Eleven, E::Sharp5, E::Flat5, E::Sharp9, E::Flat9, E::Nine })
        if (c.tensions & plus(e)) { c.tensions &= ~plus(e); if (valid(c)) return c; }
    c.tensions = 0;
    switch (static_cast<Q>(c.quality))
    {
        case Q::Major7: case Q::Dominant7: case Q::Major6: c.quality = int(Q::Major); break;
        case Q::Minor7: case Q::MinorMajor7: case Q::Minor6: c.quality = int(Q::Minor); break;
        case Q::HalfDiminished7: case Q::Diminished7: c.quality = int(Q::Diminished); break;
        case Q::Dominant7Sus4: c.quality = int(Q::Sus4); break;
        default: break;
    }
    return c;
}
// ---- lessons: the LEARN page -----------------------------------------------------------------
// `idea` is one short sentence; everything else is shown, not told: the chords in your
// own key, on your own instrument. `romans` = one chord per card. mode: 0 any key,
// 1 a major idea, 2 a minor idea. Where they come from: docs/PROGRESSION_RESEARCH_v0.12.0.md.
struct Lesson { int topic; const char* name; const char* term; const char* idea; int mode; const char* romans; };
// The topics of the LEARN page.
enum Topic { yourKey = 0, endings, loops, borrowed, tensions, moves, colour, topicCount };
// The tabs of the LEARN page.
inline const char* topicName(int t) noexcept
{ static constexpr const char* n[] { "YOUR KEY", "ENDINGS", "LOOPS", "BORROWED", "TENSION", "MOVES", "COLOUR" }; return n[std::clamp(t, 0, topicCount - 1)]; }
// All ideas on the LEARN page, the ENDING menu and the well-known loops.
inline const std::vector<Lesson>& lessons()
{
    static const std::vector<Lesson> list {
        // romans "*" = the notes of the scale on the instrument; "" and "7" = worked out from your key and scale.
        { yourKey, "THE NOTES OF YOUR KEY", "scale", "Every note that belongs, all over the instrument. Marked: home.", 0, "*" },
        { yourKey, "THE CHORDS OF YOUR KEY", "diatonic triads", "Stack every other note of the scale. These always fit together.", 0, "" },
        { yourKey, "ONE NOTE RICHER", "diatonic seventh chords", "The same chords with one more scale note on top.", 0, "7" },
        { yourKey, "THE BIG THREE", "I - IV - V", "Home, away, tension: together they hold every note of the key.", 1, "I IV V" },
        { yourKey, "THE BIG THREE IN MINOR", "i - iv - v", "The same three places in a minor key.", 2, "i iv v" },
        { yourKey, "TWINS", "relative major and minor", "Two chords that share two notes can stand in for each other.", 1, "I vi IV ii" },

        { endings, "FULL STOP", "authentic cadence", "Tension, then home. The strongest ending there is.", 1, "IV V7 I" },
        { endings, "SOFT LANDING", "plagal cadence", "From away straight home, no tension. The 'amen' ending.", 1, "I IV I" },
        { endings, "COMMA", "half cadence", "Stop on the tension: the music has to go on.", 1, "I IV V" },
        { endings, "SURPRISE", "deceptive cadence", "The ear expects home and lands next door.", 1, "IV V7 vi" },
        { endings, "JAZZ FULL STOP", "ii - V - I", "Away, tension, home, each a fifth below the last.", 1, "ii7 V7 Imaj7" },
        { endings, "DARK FULL STOP", "minor ii - V - i", "The same three steps in minor.", 2, "iih7 V7(b9) i7" },
        { endings, "BITTERSWEET", "minor plagal cadence", "One note sinks a half step twice: 6, b6, 5.", 1, "IV iv I" },
        { endings, "BACK DOOR", "backdoor cadence", "Home from below instead of from V.", 1, "iv7 bVII7 Imaj7" },
        { endings, "HERO LANDS", "bVI - bVII - I", "Two borrowed steps up into a bright home.", 1, "bVI bVII I" },
        { endings, "SPANISH COMMA", "Phrygian half cadence", "The bass sinks a half step onto V.", 2, "i iv/bVI V" },
        { endings, "SUN COMES OUT", "Picardy third", "A minor song that ends on a major chord.", 2, "iv V I" },
        { endings, "ROCK LANDING", "double plagal cadence", "Two falls of a fourth instead of one: big and proud.", 1, "bVII IV I" },
        { endings, "WALKING HOME", "Aeolian cadence", "Two whole steps up into a minor home.", 2, "bVI bVII i" },
        { endings, "ROUND AGAIN", "turnaround", "The last bar pulls back to the first one.", 1, "I vi ii7 V7" },

        { loops, "FOUR CHORDS", "I - V - vi - IV", "Each chord shares notes with the next. Start on any of them.", 1, "I V vi IV" },
        { loops, "FOUR CHORDS, SAD START", "vi - IV - I - V", "The same loop, entered through its minor chord.", 1, "vi IV I V" },
        { loops, "DOO-WOP", "I - vi - IV - V", "Down in thirds, then the tension.", 1, "I vi IV V" },
        { loops, "ROYAL ROAD", "IV - V - iii - vi", "Starts away from home and never quite arrives.", 1, "IVmaj7 V7 iii7 vi" },
        { loops, "FALLING FIFTHS", "circle progression", "Every root falls a fifth: the smoothest long walk.", 1, "vi7 ii7 V7 Imaj7" },
        { loops, "CANON", "I V vi iii IV I IV V", "Pairs of chords that step down together.", 1, "I V vi iii IV I IV V" },
        { loops, "SPANISH STAIRS", "Andalusian cadence", "Four steps down, the last one bright.", 2, "i bVII bVI V" },
        { loops, "EPIC MINOR", "i - bVI - bIII - bVII", "Minor home, then three major chords.", 2, "i bVI bIII bVII" },
        { loops, "TWO-CHORD GROOVE", "Dorian vamp", "Minor home, major IV: it can turn for ever.", 2, "i7 IV7" },
        { loops, "ROCK LOOP", "Mixolydian I - bVII - IV", "A major key with a flat seventh.", 1, "I bVII IV I" },
        { loops, "DREAM LOOP", "Imaj7 - IVmaj7", "Two soft chords, no tension at all.", 1, "Imaj7 IVmaj7" },
        { loops, "12-BAR BLUES", "blues form", "Three chords, all of them sevenths, twelve bars.", 1, "I7 I7 I7 I7 IV7 IV7 I7 I7 V7 IV7 I7 V7" },

        { borrowed, "THE SAD FOUR", "borrowed iv", "The IV chord of the minor key: one note drops.", 1, "I IV iv I" },
        { borrowed, "THE ROCK SEVEN", "borrowed bVII", "A whole step below home. No tension, only drive.", 1, "I bVII IV I" },
        { borrowed, "WIDE SCREEN", "borrowed bVI", "A bright chord from the dark key: sudden space.", 1, "I bVI I bVII" },
        { borrowed, "THE BLUESY THREE", "borrowed bIII", "Major chords on the notes of the minor key.", 1, "I bIII IV I" },
        { borrowed, "BRIGHT FOUR IN MINOR", "Dorian IV", "One raised note makes the minor key hopeful.", 2, "i IV bVII i" },
        { borrowed, "THE STRONG FIVE", "harmonic minor V", "Raise one note of v and it pulls home.", 2, "i iv V7 i" },
        { borrowed, "HALF STEP ABOVE HOME", "Neapolitan bII", "Dark and grand, then V and home.", 2, "i bII V7 i" },
        { borrowed, "MAJOR ON THREE", "chromatic mediant", "III has one note from outside, and it climbs.", 1, "I III IV iv" },

        { tensions, "PULL TO THE NEXT ONE", "secondary dominant", "Any chord gets its own V7, a fifth above it.", 1, "I VI7 ii V7" },
        { tensions, "PULL TO FOUR", "V7 of IV", "Add a flat seventh to home and it wants to leave.", 1, "I I7 IV V7" },
        { tensions, "PULL TO SIX", "V7 of vi", "The classic lift into the sad chord.", 1, "I III7 vi IV" },
        { tensions, "CHAIN", "extended dominants", "Every 7th chord falls into the next.", 1, "III7 VI7 II7 V7" },
        { tensions, "SLIDE IN FROM ABOVE", "tritone substitution", "bII7 holds the same two pulling notes as V7.", 1, "ii7 bII7 Imaj7" },
        { tensions, "HANG ON", "suspension", "Hold one note too long, then let it fall.", 1, "V7sus4 V7 I" },
        { tensions, "STEP BETWEEN", "passing diminished", "A dim7 fills the gap between two chords.", 1, "I #io7 ii7 V7" },
        { tensions, "AS TENSE AS IT GETS", "altered dominant", "Bend the extra notes of V7 and they all resolve.", 1, "ii7 V7(b9,b13) Imaj7(9)" },

        { moves, "KEEP WHAT YOU SHARE", "common tones", "Shared notes stay. Only one voice moves each time.", 1, "I vi IV ii" },
        { moves, "ONE NOTE WALKS DOWN", "line cliche", "The chord stays, one voice steps down.", 2, "i imaj7 i7 i6" },
        { moves, "ONE NOTE WALKS UP", "rising line", "The fifth climbs by half steps.", 1, "I I+ I6 I7" },
        { moves, "THE FLOOR STAYS", "pedal bass", "One bass note under changing chords.", 1, "I IV/I V/I I" },
        { moves, "BASS WALKS DOWN", "inversions", "Other bass notes turn leaps into steps.", 1, "I V/VII vi I/V" },
        { moves, "BASS WALKS UP", "inversions", "The same trick upwards.", 1, "I V/II I/III IV" },
        { moves, "SEVENTH FALLS TO THIRD", "guide tones", "In ii - V - I the 7th sinks a half step each time.", 1, "ii7 V7 Imaj7" },
        { moves, "ONE SHAPE SLIDES", "parallel motion", "The whole chord moves: strong and simple.", 0, "I5 bIII5 IV5 I5" },
        { moves, "DREAM SLIDE", "planing", "The same soft chord in new places.", 0, "Imaj7 bVIImaj7 bVImaj7 V7sus4" },

        { colour, "BUILD IT UP", "maj7, maj9, 6/9", "The same home, wider each time.", 1, "I Imaj7 Imaj7(9) I6(9)" },
        { colour, "BUILD IT UP, DARK", "m7, m9, m11", "Minor gets deeper, not tenser.", 2, "i i7 i7(9) i7(9,11)" },
        { colour, "OPEN AND CLOSE", "sus4 and sus2", "Move one note and come back.", 1, "Isus4 I Isus2 I" },
        { colour, "SHADES OF FIVE", "dominant colours", "From plain to nervous, always the same pull.", 1, "V V7 V7(9,13) V7(b9)" },
        { colour, "SHIMMER", "add9", "One extra note, no seventh: clear and modern.", 1, "I(9) V vi7 IV(9)" },
        { colour, "MAGIC LIGHT", "Lydian #11", "A major chord over a bass a step below it.", 1, "Imaj7 II/I Imaj7 II/I" },
        { colour, "SOUL COLOURS", "9ths and 13ths", "Every chord with its richest quiet notes.", 1, "IVmaj7(9) iii7 VI7(b13) ii7(9)" } };
    return list;
}
// A lesson's chords in your key.
inline std::vector<Chord> lessonChords(const Lesson& l, int key, int scale)
{
    const std::string romans = l.romans;
    if (romans == "*") return {};
    if (romans.empty() || romans == "7") return diatonic(key, scale, !romans.empty());
    std::vector<Chord> out;
    for (const auto& t : PnordeBand::parseProgression(l.romans)) if (t.ok && !t.hold) out.push_back(fromToken(t, key));
    return out;
}
// A kind of chord on a root.
inline Chord chordOf(const Kind& k, int root) noexcept { return { pc(root), k.quality, k.tensions, k.power, -1 }; }
inline int kindIndex(const Chord& c) noexcept        // its line in kinds(), -1 = none
{
    const auto& all = kinds();
    for (size_t i = 0; i < all.size(); ++i) if (all[i].quality == c.quality && all[i].tensions == c.tensions && all[i].power == c.power) return static_cast<int>(i);
    return -1;
}
// Its row in the table, or nullptr.
inline const Kind* kindOf(const Chord& c) noexcept
{
    for (const auto& k : kinds()) if (k.power == c.power && (c.power || (k.quality == c.quality && k.tensions == c.tensions))) return &k;
    return nullptr;
}
}
