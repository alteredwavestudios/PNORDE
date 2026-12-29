// ============================================================================
// PnordeSongBook.h - v0.15.0 progressions people really use, and what real songs do next
// ============================================================================
// WHAT IT DOES
//   lines()        progressions sorted by mood, as Roman numerals, so they work in every key.
//                  Chord successions are common property: these are the patterns that harmony books
//                  and players pass on. No song is quoted.
//   counted[][]      how often one root follows another in 99 rock songs, counted by hand by
//                  Trevor de Clercq and David Temperley: "A corpus analysis of rock harmony",
//                  Popular Music 30/1 (2011), pages 47-70, table 3.
//                  https://rockcorpus.midside.com/2011_paper/declercq_temperley_2011.pdf
//   share()        the same as a percentage: after V comes I in 53 of 100 cases.
//   likeSongs()    a new progression that behaves like those songs (GENERATE: LIKE REAL SONGS).
//
// WHO USES IT
//   COMPOSITION: the GENERATE menu (PnordeComposerChords.inl), YOUR SONG on the LEARN page.
//
// HOW IT WORKS (likeSongs)
//   The table is a Markov chain: the next root depends on the root before it. The progression has to
//   go round, so the last chord must lead back to the first. Taking chords one after the other and
//   hoping for a good end would bend the odds, so the way back is worked out first: back[k][c] is the
//   weight of all paths from chord c that are home again after k more steps. Every chord is then drawn
//   with weight move * back. That is exactly "the chain, given that it comes home".
//
// HOW TO CHANGE IT
//   another progression   a line in lines(): mood, name, scale (1 major, 2 minor, 3 dorian, 12 mixolydian),
//                         numerals. Put it at the END OF THE LIST: its place in the list is saved in projects.
//   a mood for a genre    moodsFor().
//
// BE CAREFUL
//   tests/test_v1500_theory.cpp reads every line and checks the table's sums against the paper.
// ============================================================================
#pragma once
#include "PnordeTheory.h"
#include <array>
#include <cstdint>
#include <vector>

namespace PnordeSongBook
{
using Chord = PnordeTheory::Chord;

enum Mood { bright = 0, warm, longing, dark, epic, dreamy, jazzy, soulful, bluesy, latin, daring, film, moodCount };
inline const char* moodName(int m) noexcept
{
    static constexpr const char* n[moodCount] { "BRIGHT", "WARM", "LONGING", "DARK", "EPIC", "DREAMY", "JAZZY", "SOULFUL", "BLUESY", "LATIN", "DARING", "FILM" };
    return n[std::clamp(m, 0, moodCount - 1)];
}
struct Line { int mood; const char* name; int scale; const char* romans; };
// One chord = one bar; with more chords than bars, half a bar.
inline const std::vector<Line>& lines()
{
    static const std::vector<Line> list {
        { bright, "OPEN WINDOW", 1, "I IV I V" },
        { bright, "SUMMER ROAD", 1, "I IV vi V" },
        { bright, "HANDS UP", 1, "IV I V vi" },
        { bright, "FRONT PORCH", 1, "I I IV V" },
        { bright, "ROUND TRIP", 1, "I V IV V" },
        { bright, "SKIPPING STONES", 1, "I iii IV V" },
        { bright, "CONFETTI", 1, "I V/VII vi IV" },
        { bright, "TAKE THE STAIRS", 1, "I ii iii IV" },
        { bright, "FLAG IN THE WIND", 12, "I bVII IV IV" },
        { bright, "PARADE", 1, "I IV V IV" },
        { bright, "FIRST LIGHT", 1, "I(9) IV(9) vi7 Vsus4" },
        { bright, "KITES", 1, "IVmaj7 Imaj7 V6 vi7" },
        { bright, "LONG WAY ROUND", 1, "I V vi iii IV I ii V" },

        { warm, "FIREPLACE", 1, "I vi ii V" },
        { warm, "OLD FRIENDS", 1, "I iii vi IV" },
        { warm, "SLOW DANCE", 1, "I vi7 IVmaj7 V7" },
        { warm, "WOOL BLANKET", 1, "Imaj7 vi7 ii7 V7sus4" },
        { warm, "COMING IN FROM THE COLD", 1, "IV iv I I" },
        { warm, "CANDLE", 1, "I I7 IV iv" },
        { warm, "SOFT STEPS DOWN", 1, "I V/VII vi7 I/V IV I/III ii7 V7" },
        { warm, "SUNDAY", 1, "I IV/I V/I I" },
        { warm, "PORCH LIGHT", 1, "I(9) iii7 IVmaj7 V7sus4" },
        { warm, "KIND WORDS", 1, "IVmaj7 iii7 ii7 Imaj7" },
        { warm, "SHARED ROOF", 1, "I #io7 ii7 V7" },
        { warm, "HONEY", 1, "Imaj7 iii7 vi7 IVmaj7" },

        { longing, "LAST TRAIN", 1, "vi IV I V" },
        { longing, "WINDOW SEAT", 1, "vi V IV V" },
        { longing, "HALF A LETTER", 1, "IV V vi I" },
        { longing, "FAR FROM HERE", 1, "ii IV vi V" },
        { longing, "EMPTY CHAIR", 2, "i bVII bVI bVII" },
        { longing, "RAIN ON GLASS", 2, "i7 iv7 bVImaj7 bVII" },
        { longing, "WHAT WE HAD", 2, "i v bVI bIII" },
        { longing, "STILL HERE", 1, "I III7 vi iv" },
        { longing, "PHOTOGRAPH", 1, "IVmaj7 V iii7 vi7" },
        { longing, "GREY MORNING", 2, "i bIII iv bVI" },
        { longing, "ALMOST", 1, "I iii IV iv" },
        { longing, "ACROSS THE WATER", 2, "bVI bIII bVII i" },
        { longing, "UNSENT", 1, "vi7 iii7 IVmaj7 Imaj7" },

        { dark, "CELLAR DOOR", 2, "i bII i bVII" },
        { dark, "UNDERTOW", 2, "i iv i V7" },
        { dark, "BLACK ICE", 2, "i bVI iv V7" },
        { dark, "NIGHT BUS", 2, "i7 bVImaj7 iv7 v7" },
        { dark, "THE LOW ROAD", 2, "i bVII iv i" },
        { dark, "COLD WIRE", 2, "i5 bII5 i5 bVI5" },
        { dark, "SHADOW WALK", 2, "i iih7 V7(b9) i" },
        { dark, "RUST", 2, "i5 bIII5 iv5 bVI5" },
        { dark, "DEEP WELL", 2, "i v iv i" },
        { dark, "NO MOON", 2, "i bV bVI V" },
        { dark, "IRON GATE", 2, "i bVI bVII v" },
        { dark, "SPIRAL", 2, "i viio7 bVII IV7" },

        { epic, "OVER THE RIDGE", 2, "i bVI bIII bVII" },
        { epic, "BANNERS", 2, "bVI bVII i i" },
        { epic, "THE CHARGE", 2, "i bVII bVI V" },
        { epic, "STONE AND STEEL", 2, "i bIII bVII iv" },
        { epic, "SUNRISE BATTLE", 1, "I bVI bVII I" },
        { epic, "TITANS", 2, "i iv bVI bVII" },
        { epic, "SKY BRIDGE", 1, "vi IV I V/VII" },
        { epic, "FINAL CLIMB", 1, "IV V vi vi" },
        { epic, "RETURN OF THE LIGHT", 2, "iv bVI bVII I" },
        { epic, "THE LONG MARCH", 2, "i bVI bVII bIII iv i V7 i" },
        { epic, "WIDE HORIZON", 1, "I V ii IV" },

        { dreamy, "FLOATING", 1, "Imaj7 IVmaj7" },
        { dreamy, "PAPER LANTERNS", 1, "Imaj7 II/I Imaj7 II/I" },
        { dreamy, "BLUE HOUR", 1, "IVmaj7(9) Imaj7(9) ii7(9) vi7(9)" },
        { dreamy, "GLASS CITY", 3, "i7(9) IV7 i7(9) IV7" },
        { dreamy, "SLEEPING TRAIN", 1, "Imaj7 bVIImaj7 IVmaj7 Imaj7" },
        { dreamy, "WEIGHTLESS", 1, "I(9) III7 IVmaj7 iv6" },
        { dreamy, "SLOW TIDE", 1, "Imaj7 bIIImaj7 bVImaj7 bIImaj7" },
        { dreamy, "HAZE", 1, "ii7(9) iii7 IVmaj7(9) iii7" },
        { dreamy, "SOFT FOCUS", 1, "Imaj7 vi7(9) IVmaj7 iv6" },
        { dreamy, "MIRROR LAKE", 1, "IVmaj7 #ivh7 iii7 vi7" },
        { dreamy, "LATE SWIM", 2, "i7(9) bVImaj7 bIIImaj7 bVII6" },
        { dreamy, "POLAROID", 1, "Imaj7 I7 IVmaj7 iv7" },

        { jazzy, "TWO FIVE ONE", 1, "ii7(9) V7(13) Imaj7(9) Imaj7(9)" },
        { jazzy, "TURNAROUND", 1, "Imaj7 vi7 ii7 V7" },
        { jazzy, "BRIGHT TURNAROUND", 1, "iii7 VI7 ii7 V7" },
        { jazzy, "MINOR TWO FIVE", 2, "iih7 V7(b9) i7(9) i7(9)" },
        { jazzy, "ALL THE FIFTHS", 1, "iii7 vi7 ii7 V7 Imaj7 IVmaj7 viih7 III7" },
        { jazzy, "BY THE BACK DOOR", 1, "Imaj7 iv7 bVII7 Imaj7" },
        { jazzy, "HALF STEP HOME", 1, "ii7 bII7 Imaj7 Imaj7" },
        { jazzy, "DIMINISHED STAIRS", 1, "Imaj7 #io7 ii7 #iio7 iii7 VI7 ii7 V7" },
        { jazzy, "BRIDGE OF FIFTHS", 1, "III7 III7 VI7 VI7 II7 II7 V7 V7" },
        { jazzy, "MINOR LINE", 2, "i imaj7 i7 i6" },
        { jazzy, "FALLING LEAF", 2, "iv7 bVII7 bIIImaj7 bVImaj7 iih7 V7(b9) i7 i7" },
        { jazzy, "SIDE STEP", 1, "Imaj7 bIIImaj7 ii7 bIImaj7" },
        { jazzy, "THREE HOMES", 1, "Imaj7 bIII7 bVImaj7 VII7 IIImaj7 V7 Imaj7 V7" },
        { jazzy, "MODAL ROOM", 3, "i7(9,11) i7(9,11) bII7 i7(9,11)" },

        { soulful, "VELVET", 1, "IVmaj7(9) iii7 ii7(9) Imaj7(9)" },
        { soulful, "LATE CHECKOUT", 1, "IVmaj7 III7 vi7(9) I7(9)" },
        { soulful, "CHURCH WINDOW", 1, "I I7 IV #ivo7 I/V VI7 ii7 V7" },
        { soulful, "AMEN AND UP", 1, "IV I/III ii7 I" },
        { soulful, "SLOW BURN", 2, "i7(9) iv7(9) i7(9) V7(#9)" },
        { soulful, "GOLD TEETH", 2, "bVImaj7 V7(#9) i7(9) bIII7(13)" },
        { soulful, "LEAN BACK", 1, "ii7(9) V7(13) Imaj7(9) VI7(b13)" },
        { soulful, "SILK STAIRS", 1, "Imaj7(9) iii7 vi7(9) V7sus4(9)" },
        { soulful, "TESTIFY", 1, "I III7 vi7 II7 IV V7 I V7" },
        { soulful, "TWO IN THE MORNING", 3, "i7(9) IV7(9)" },
        { soulful, "NEW SHOES", 1, "IVmaj7(9) V6 iii7 vi7(9)" },

        { bluesy, "QUICK CHANGE BLUES", 1, "I7 IV7 I7 I7 IV7 IV7 I7 I7 V7 IV7 I7 V7" },
        { bluesy, "EIGHT BAR BLUES", 1, "I7 V7 IV7 IV7 I7 V7 I7 V7" },
        { bluesy, "MINOR BLUES", 2, "i7 i7 i7 i7 iv7 iv7 i7 i7 bVI7 V7 i7 V7" },
        { bluesy, "JAZZ BLUES", 1, "I7 IV7 I7 I7 IV7 #ivo7 I7 VI7 ii7 V7 I7 V7" },
        { bluesy, "SHUFFLE HOME", 1, "I7 IV7 I7 V7" },
        { bluesy, "RAG TURN", 1, "I VI7 II7 V7" },
        { bluesy, "GRAVEL", 12, "I bIII IV I" },
        { bluesy, "DIRT ROAD", 12, "I7 bVII IV I7" },
        { bluesy, "WHISKEY STEPS", 1, "I7 bVII7 bVI7 V7" },

        { latin, "HARBOUR STAIRS", 2, "i bVII bVI V7" },
        { latin, "CAFE AT NOON", 1, "Imaj7 II7 ii7 V7" },
        { latin, "BEACH AT DUSK", 1, "Imaj7 #io7 ii7 V7(b9)" },
        { latin, "RED SKIRT", 2, "i iv V7 i" },
        { latin, "PLAZA", 1, "I IV V IV" },
        { latin, "WARM STONE", 2, "iv7 bVII7 bIIImaj7 bVImaj7" },
        { latin, "MIDNIGHT GUITAR", 2, "V bVI V bII" },
        { latin, "OPEN SHIRT", 1, "I vi7 ii7 V7" },
        { latin, "SMALL HOURS", 2, "i6 iih7 V7(b9) i6" },
        { latin, "SEA WALL", 1, "Imaj7 iii7 bIIIo7 ii7 bII7 Imaj7" },

        { daring, "TRAPDOOR", 1, "I bVI bIII bVII" },
        { daring, "THIRDS APART", 1, "I III bVI I" },
        { daring, "GLASS STAIRS", 1, "I bIII bVI VII" },
        { daring, "SHAPESHIFTER", 1, "Imaj7 bVImaj7 IIImaj7 Imaj7" },
        { daring, "WRONG ROOM", 1, "I bII I VII" },
        { daring, "SIX DOORS", 1, "I vi IV ii bVII V" },
        { daring, "LIFT", 1, "I II IV I" },
        { daring, "GREAT ESCAPE", 1, "I V bVII IV" },
        { daring, "UPSIDE DOWN", 1, "IV iv bVII III" },
        { daring, "NIGHT DRIVE NORTH", 2, "i IV bVI bII" },
        { daring, "ZIGZAG", 1, "I iii bVII IV" },
        { daring, "FOLDING PAPER", 1, "I+ IV iv I" },

        { film, "THE MAP", 2, "i bVI i bVI" },
        { film, "OLD MAGIC", 2, "i #iv i bVI" },
        { film, "SPACE WALK", 1, "I bV I bV" },
        { film, "WONDER", 1, "I II I II" },
        { film, "THE CHILD REMEMBERS", 1, "I iii bVI bVII" },
        { film, "CREDITS", 1, "I V/VII bVII6 IV iv I/V V7sus4 V7" },
        { film, "UNDER THE CITY", 2, "i bVI iii i" },
        { film, "HEROINE", 1, "I bIII IV bVI" },
        { film, "SNOWFALL", 1, "I(9) vi(9) iii7 IV(9)" },
        { film, "VILLAIN ENTERS", 2, "i bvi i V7(b9)" },
        { film, "GOODBYE, SHIP", 1, "IV V iii vi ii I/III IV V" } };
    return list;
}
// The chords of a line in this key.
inline std::vector<Chord> chordsOf(const Line& line, int key)
{
    std::vector<Chord> out;
    for (const auto& t : PnordeBand::parseProgression(line.romans)) if (t.ok && !t.hold) out.push_back(PnordeTheory::fromToken(t, key));
    return out;
}
// Which moods suit a genre: GENERATE with ANYTHING THAT FITS looks here, too.
inline std::vector<int> moodsFor(int genre)
{
    using namespace PnordeBand;
    switch (genre)
    {
        case Funk: case Soul: case RnB: case Gospel: return { soulful, warm };
        case HipHop: return { soulful, dark, dreamy };
        case Disco: case House: return { soulful, longing, bright };
        case Pop: case Highlife: return { bright, warm, longing };
        case Ballad: return { warm, longing };
        case JPop: case JRock: return { longing, bright, daring };
        case Rock: return { bright, bluesy, epic, daring };
        case Blues: return { bluesy };
        case Metal: return { dark, epic };
        case MathRock: case ProgRock: case PsychRock: return { daring, dreamy, dark };
        case PostPunk: return { dark, longing };
        case Ska: return { bright, bluesy };
        case EDM: return { epic, longing, bright };
        case Techno: return { dark, film };
        case Jazz: return { jazzy };
        case Bossa: case AfroCuban: case Flamenco: return { latin };
        case Classical: case Orchestral: case Cinematic: return { film, epic, longing };
        default: return { dreamy, longing, warm };
    }
}

// ---- what 99 rock songs do next --------------------------------------------------------------------
// counted[from][to], both counted in half steps above the key.
inline constexpr int counted[12][12] {
    {    0, 25, 132, 94, 44, 1052,  2, 710, 104, 302, 470, 16 },      // I
    {   31,  0,   0,  0,  0,    2,  0,   0,   0,   0,   0, 12 },      // bII
    {  120,  1,   0,  2, 20,   58,  0,  97,   0,  24,  10,  0 },      // II
    {   50,  6,   6,  0,  0,   64,  2,   2,  67,   0,  41,  0 },      // bIII
    {   16,  0,  39,  0,  0,   46,  0,   6,   0,  60,   3,  4 },      // III
    { 1162, 14,  30, 98, 45,    0,  4, 514,  57,  72,  90,  4 },      // IV
    {    7,  0,   0,  6,  0,   10,  0,   0,   0,   0,   0,  0 },      // #IV
    {  788,  0,  36,  6, 17,  392,  4,   0,   6, 191,  48,  0 },      // V
    {  208,  0,   1, 20,  0,   22,  6,  22,   0,  10,  78,  0 },      // bVI
    {  144,  0,  87,  0, 32,  260,  0, 124,  21,   0,   3,  0 },      // VI
    {  386,  0,   0, 11,  2,  188,  2,  26, 114,   6,   0,  0 },      // bVII
    {   18,  0,   0,  0, 12,    0,  4,   0,   0,   3,   0,  0 } };    // VII
inline int leaving(int from) noexcept { int sum = 0; for (int to = 0; to < 12; ++to) sum += counted[from][to]; return sum; }
// Of 100 times that this root was left, how often did it go there? -1 = too few cases to say.
inline int share(int from, int to) noexcept
{
    from = PnordeTheory::pc(from); to = PnordeTheory::pc(to);
    const int all = leaving(from);
    return all < 60 || from == to ? -1 : (200 * counted[from][to] + all) / (2 * all);
}
// The chord that stands on a step of the key in this scale: the scale's own one, or the usual borrowed
// one (major on bIII, bVI and bVII). false = songs in this scale leave that step alone.
inline bool chordOn(int step, int key, int scale, Chord& out)
{
    const int root = PnordeTheory::pc(key + step);
    for (const auto& c : PnordeTheory::diatonic(key, scale))
        if (c.root == root)
        {
            if (c.quality == static_cast<int>(PnordeChordBuilder::Quality::Diminished) || c.quality == static_cast<int>(PnordeChordBuilder::Quality::Augmented)) return false;
            out = c; return true;
        }
    if (step != 3 && step != 8 && step != 10) return false;
    out = { root, static_cast<int>(PnordeChordBuilder::Quality::Major), 0, false, -1 };
    return true;
}
// The weights of every way home: back[k][c] = all paths that start on step c and are on step 0 after k moves.
inline std::vector<std::array<double, 12>> waysHome(int moves_, const std::array<bool, 12>& allowed)
{
    std::vector<std::array<double, 12>> back(static_cast<size_t>(std::max(0, moves_)) + 1);
    for (auto& b : back) b.fill(0.0);
    back[0][0] = 1.0;
    for (size_t k = 1; k < back.size(); ++k)
        for (size_t c = 0; c < 12; ++c)
        {
            if (!allowed[c] || leaving(static_cast<int>(c)) == 0) continue;
            for (size_t to = 0; to < 12; ++to) if (allowed[to]) back[k][c] += static_cast<double>(counted[c][to]) / leaving(static_cast<int>(c)) * back[k - 1][to];
        }
    return back;
}
// `count` chords that start at home and lead home again, drawn from the table.
inline std::vector<Chord> likeSongs(int count, int key, int scale, std::uint32_t seed)
{
    std::array<Chord, 12> chord {}; std::array<bool, 12> allowed {};
    for (int s = 0; s < 12; ++s) allowed[static_cast<size_t>(s)] = chordOn(s, key, scale, chord[static_cast<size_t>(s)]);
    std::vector<Chord> out;
    if (!allowed[0] || count < 2) return out;
    const auto back = waysHome(count, allowed);
    std::uint64_t state = seed * 0x9E3779B97F4A7C15ull + 0x632BE59BD9B4E019ull;
    const auto random = [&state]                             // splitmix64: the same on every computer
    {
        std::uint64_t z = (state += 0x9E3779B97F4A7C15ull);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull; z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return static_cast<double>((z ^ (z >> 31)) >> 11) / 9007199254740992.0;
    };
    size_t now = 0;
    out.push_back(chord[0]);
    for (int i = 1; i < count; ++i)
    {
        std::array<double, 12> w {}; double sum = 0.0;
        for (size_t to = 0; to < 12; ++to) if (allowed[to]) sum += w[to] = counted[now][to] * back[static_cast<size_t>(count - i)][to];
        if (sum <= 0.0) return {};
        double at = random() * sum; size_t pick = 12;
        for (size_t to = 0; to < 12; ++to) { if (w[to] <= 0.0) continue; pick = to; if ((at -= w[to]) < 0.0) break; }
        now = pick; out.push_back(chord[now]);
    }
    return out;
}
}
