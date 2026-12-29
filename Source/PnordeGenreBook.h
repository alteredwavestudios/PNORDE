// ============================================================================
// PnordeGenreBook.h - v0.12.0 GENRE BOOK: one page per genre (JUCE-free)
// ============================================================================
// WHAT IT IS
//   Everything COMPOSITION knows about a genre, on ONE page: its chord progressions,
//   which rhythm each player uses, how loose the hands are, the swing, the sound.
//   The 29 genres from before v0.12.0 still live in the tables of PnordeBand.h,
//   PnordeFlow.h and PnordeFeel.h; those files ask this book for every newer genre.
//
// HOW TO ADD A GENRE
//   1. Write its page at the END of pages() below. Copy a page that is close to it.
//   2. Add its name at the END of `enum Genre` in PnordeBand.h (before genreCount).
//   3. Raise `count` below by one. Nothing else: the menu, the tests and all four
//      pages of the window find it by themselves.
//   NEVER change the order: saved projects remember a genre by its number.
//
// HOW TO READ A PAGE
//   progressions  Roman numerals. I = major, i = minor, b = lowered root. Endings: 7 maj7
//                 6 5 (= only root and fifth) sus2 sus4 7sus4 o h7 +, colours in brackets
//                 (9) (11) (13) (b9) (#9) (#11), "/V" = bass note, "-" = hold the chord.
//                 scale: number of the PNORDE scale (1 major, 2 minor, 3 dorian, 4 phrygian,
//                 9 harmonic minor, 12 mixolydian, 22 lydian). perBar: chords per bar.
//   more          eight more, their names start with the part of the song they suit.
//   picks         per player "main|variation|fill": short names from PnordeStrum::library().
//   voicing       the chord shape guitar, keys, synth and strings start from.
//   colours       notes added when COLOUR goes up: any chord, dominant, minor, major,
//                 and dominants that resolve.
// WHO USES IT: PnordeBand.h, PnordeFlow.h, PnordeFeel.h and PnordeGenreFit.h ask it for every genre from number `first` on.
// The progressions and rhythms are common practice of each style, written for PNORDE;
// where to read more: docs/PROGRESSION_RESEARCH_v0.12.0.md.
// ============================================================================
#pragma once
#include "PnordeAdvancedVoicings.h"
#include "PnordeChordExtensions.h"
#include "PnordeGroove.h"
#include <array>
#include <algorithm>

namespace PnordeGenreBook
{
constexpr int first = 29;                  // number of the first genre in this book
constexpr int count = 23;                  // pages
inline bool has(int genre) noexcept { return genre >= first && genre < first + count; }

struct Song { const char* chords; int scale; int perBar; const char* name; };
struct Reach { int player, low, high, centre, maxNotes; const char* rule; };   // player: 1 guitar, 2 keys, 3 synth, 4 strings, 9 piano
struct Page
{
    const char* name;
    const char* shelf;                     // heading in the GENRE menu
    const char* say;                       // one line under the STYLE page
    std::array<Song, 6> progressions;
    std::array<Song, 8> more;
    std::array<const char*, 9> picks;      // guitar keys synth strings ukulele banjo mandolin oud piano
    std::array<int, 4> voicing;            // guitar keys synth strings
    int pianoVoicing;
    int player;                            // who plays if you don't choose (1..9)
    int swing;                             // 0 straight, 50..75
    int velocity;
    int sevenths;                          // 0 keep triads, 1 only V becomes V7, 2 sevenths everywhere
    std::array<unsigned, 5> colours;
    std::array<const char*, 3> tune;       // when a melody plays: 16 sixteenths, x = a note
    int gate, low, high, slide;            // melody: length %, range around the key, chance of a slide
    int grammar;                           // "ANYTHING THAT FITS": PnordeBand::grammar::family()
    int human;                             // how loose the hands are, 0..100
    bool builds, pedal;                    // gets fuller over the song / holds the sustain pedal
    int groove, grooveDepth;               // PnordeGroove template and %
    int express;                           // EXPRESS preset (see PnordeBand::expressPreset)
    int guitarFeel, keysFeel;              // PnordeFeel::preset()
    std::array<Reach, 2> reach;            // register of up to two players (player 0 = unused)
};

// All pages. New ones only at the end.
inline const std::array<Page, count>& pages() noexcept
{
    namespace V = PnordeAdvancedVoicings;
    namespace G = PnordeGroove;
    using E = PnordeChordExtensions::Tension;
    constexpr auto b = [](E t) constexpr noexcept { return static_cast<unsigned>(PnordeChordExtensions::bit(t)); };
    constexpr unsigned n9 = b(E::Nine), n11 = b(E::Eleven), s11 = b(E::Sharp11), n13 = b(E::Thirteen), f9 = b(E::Flat9), s9 = b(E::Sharp9), f13 = b(E::Flat13);
    constexpr int inv = 0, comp = V::GuitarComp, shape = V::GuitarShell, wide = V::Wide, drop2 = V::Drop2, drop24 = V::Drop2And4,
                  rootA = V::RootlessA, rootB = V::RootlessB;
    constexpr Song none { nullptr, 0, 0, nullptr };
    constexpr Reach nobody { 0, 0, 0, 0, 0, "" };
    static const std::array<Page, count> book {{
        // ---- 29 INDIE ROCK -------------------------------------------------------------------
        { "Indie Rock", "INDIE / ALTERNATIVE", "Ringing guitars, plain chords with one surprise.",
          {{ {"I iii IV iv", 1, 1, "bright to bittersweet"}, {"I V ii IV", 1, 1, "open road"}, {"vi IV I iii", 1, 1, "restless"},
             {"I bVII IV IV", 12, 1, "garage lift"}, {"i bIII bVII IV", 3, 1, "minor drive"}, none }},
          {{ {"I - IV -", 1, 1, "VERSE: two chords"}, {"ii IV I V", 1, 1, "CHORUS: starts away"}, {"I I/VII vi IV", 1, 1, "VERSE: bass walks down"},
             {"IV V vi I/III", 1, 1, "PRE: climb"}, {"I III IV iv", 1, 1, "CHORUS: major surprise"}, {"vi V IV V", 1, 1, "BRIDGE: back and forth"},
             {"Isus2 vi IVsus2 V", 1, 1, "INTRO: open strings"}, {"IV iv I -", 1, 1, "OUTRO: soft landing"} }},
          {{ "INDIE|8THS|DRIVE", "COMBO|PULSE|BLOCK 4", "ARP UP|ARP UD|ARP 2OC", "SPICC|HALVES|OSTI", "U INDIE|ISLAND|CHUNK", "FWD|ALT|FWD-REV", "M 16|CHOP|TREMOLO", "O PULSE|MAQSUM|RISHA", "P INDIE|P MOTOR|P POP" }},
          {{ comp, inv, wide, wide }}, V::PianoTwoHands, 1, 0, 98, 0, {{ n9, 0, n11, n9, 0 }},
          {{ "x.x.x...x.x.....", "x...x.x.x.x.....", "..x.x.x...x.x..." }}, 72, 0, 14, 0,
          15, 40, false, false, G::pushed, 35, 0, 2, 8, {{ {1, 40, 76, 57, 5, "open and barre shapes"}, nobody }} },
        // ---- 30 INDIE POP ------------------------------------------------------------------------
        { "Indie Pop", "INDIE / ALTERNATIVE", "Jangle, handclap rhythms, major sevenths.",
          {{ {"Imaj7 IVmaj7 Imaj7 IVmaj7", 1, 1, "sunny sway"}, {"I vi IV V", 1, 1, "classic circle"}, {"IVmaj7 iii7 vi7 I", 1, 1, "soft descent"},
             {"I V/VII vi IV", 1, 1, "stepping bass"}, {"ii7 V Imaj7 vi7", 1, 1, "bedroom ii-V"}, none }},
          {{ {"Imaj7 - ii7 -", 1, 1, "VERSE: lazy step"}, {"IV V iii vi", 1, 1, "CHORUS: wistful"}, {"Imaj7 III7 vi7 IVmaj7", 1, 1, "CHORUS: major third lift"},
             {"vi7 ii7 IVmaj7 V", 1, 1, "PRE: gather"}, {"I II IV I", 22, 1, "BRIDGE: lydian blink"}, {"IVmaj7 iv6 Imaj7 -", 1, 1, "OUTRO: minor wink"},
             {"I(9) V(9) vi7 IV(9)", 1, 1, "CHORUS: sparkling"}, {"iii7 vi7 ii7 V7", 1, 1, "TURN: round the circle"} }},
          {{ "JANGLE|POP|FOLK", "RHODES|PULSE|BLOCK 4", "ARP UD|ARP UP|ARP DU", "PIZZ|SPICC|HALVES", "U INDIE|ISLAND|CHUNK", "FWD|ALT|FWD-REV", "M 16|CROSS|CHOP", "MAQSUM|O PULSE|RISHA", "P INDIE|P POP|P QRTR" }},
          {{ comp, inv, drop2, drop24 }}, V::PianoTwoHands, 1, 0, 90, 0, {{ n9, 0, n11, n9, 0 }},
          {{ "x.x.x.x...x.x...", "..x.x.x.x.x.....", "x..x..x.x...x..." }}, 66, 0, 16, 5,
          15, 42, false, true, G::backbeat, 35, 3, 2, 8, {{ {1, 45, 79, 60, 5, "bright open shapes"}, nobody }} },
        // ---- 31 FOLK -----------------------------------------------------------------------------
        { "Folk", "FOLK / COUNTRY", "Picked or strummed, three chords and a story.",
          {{ {"I IV I V", 1, 1, "fireside"}, {"I V vi IV", 1, 1, "storyteller"}, {"i bVII i v", 2, 1, "old ballad"},
             {"i bVII IV i", 3, 1, "dorian tale"}, {"I V/VII vi I/V IV I/III ii V", 1, 2, "walking bass"}, none }},
          {{ {"I - IV I", 1, 1, "VERSE: come home"}, {"IV I V I", 1, 1, "CHORUS: sing along"}, {"i bIII bVII i", 2, 1, "VERSE: minor road"},
             {"vi IV I V", 1, 1, "CHORUS: far away"}, {"I bVII IV I", 12, 1, "VERSE: mountain mode"}, {"ii IV I -", 1, 1, "TURN: soft ending"},
             {"i iv i V", 9, 1, "VERSE: lament"}, {"IV V I vi", 1, 1, "BRIDGE: lift"} }},
          {{ "TRAVIS|PIMA|FOLK", "BALLAD|ROLL|BLOCK 4", "ARP UD|ARP UP|ARP DU", "SUSTAIN|HALVES|SWELL", "U PICK|ISLAND|CHUNK", "CLAW|FWD|ALT", "CROSS|TREMOLO|M 16", "WAHDA|DRONE|RISHA", "P BALL|P 1510|P POP" }},
          {{ comp, inv, wide, drop24 }}, V::PianoTwoHands, 1, 0, 84, 0, {{ n9, 0, n11, n9, 0 }},
          {{ "x...x.x.x...x...", "x.x.x...x.x.x...", "..x.x.x.x......." }}, 80, -3, 14, 0,
          0, 50, false, true, G::laidBack, 25, 0, 2, 8, {{ {1, 40, 76, 55, 6, "open position, all strings"}, nobody }} },
        // ---- 32 COUNTRY -----------------------------------------------------------------------------
        { "Country", "FOLK / COUNTRY", "Bass note, then strum. Dominants that pull home.",
          {{ {"I IV V7 I", 1, 1, "three chords"}, {"I I7 IV V7", 1, 1, "honky-tonk pull"}, {"I vi IV V", 1, 1, "heartland"},
             {"I II7 V7 I", 1, 1, "western swing"}, {"I V/VII vi IV", 1, 1, "modern country"}, none }},
          {{ {"I - V7 -", 1, 1, "VERSE: two-step"}, {"IV I V7 I", 1, 1, "CHORUS: everybody"}, {"I bVII IV I", 12, 1, "VERSE: outlaw"},
             {"IV iv I VI7", 1, 1, "BRIDGE: tear in the glass"}, {"II7 - V7 -", 1, 1, "TURN: walk to the five"}, {"I III7 vi IV", 1, 1, "CHORUS: big third"},
             {"vi IV I V", 1, 1, "CHORUS: radio"}, {"I IV I V7", 1, 1, "VERSE: porch"} }},
          {{ "BOOM|CARTER|TRAIN", "STRIDE|BLOCK 4|OOMPAH", "ARP UP|ARP UD|ARP DN", "HALVES|SUSTAIN|SWELL", "U SWING|CHUNK|U TRIP", "FWD|FWD-REV|BACK", "CHOP|M 16|CROSS", "MALFUF|MAQSUM|RISHA", "P QRTR|P POP|P RAG" }},
          {{ comp, inv, wide, drop24 }}, V::PianoTwoHands, 1, 0, 92, 1, {{ n9, n13, n9, n9, 0 }},
          {{ "x..xx.x.x...x...", "x.x...x.x.x.....", "x.x.xx..x...x..." }}, 62, -5, 12, 20,
          19, 38, false, false, G::backbeat, 40, 0, 2, 8, {{ {1, 40, 76, 55, 5, "open chords, moving bass"}, nobody }} },
        // ---- 33 SHOEGAZE ----------------------------------------------------------------------------
        { "Shoegaze", "INDIE / ALTERNATIVE", "A wall of strummed guitars, open strings left ringing.",
          {{ {"Imaj7(9) IVmaj7(9) - -", 1, 1, "slow bloom"}, {"Isus2 bVII IV(9) Isus2", 12, 1, "haze"}, {"i(9) bVImaj7 bIII bVIIsus2", 2, 1, "undertow"},
             {"I(9) iii7 IVmaj7 iv", 1, 1, "blurred light"}, {"vi(9) IVmaj7 I(9) Vsus4", 1, 1, "wash"}, none }},
          {{ {"Isus2 - IVsus2 -", 1, 1, "VERSE: open strings"}, {"IVmaj7 I(9) Vsus4 vi7", 1, 1, "CHORUS: flood"}, {"I(9) bIII(9) IV(9) -", 1, 1, "CHORUS: sudden colour"},
             {"i7 bVII(9) IV(9) -", 3, 1, "VERSE: drift"}, {"I(9)/III IVmaj7 I(9)/III Vsus4", 1, 1, "PRE: bass hangs"}, {"bVImaj7 bVII(9) I(9) -", 1, 1, "OUTRO: lift off"},
             {"Imaj7 Isus2 IV(9) IVmaj7", 1, 1, "LOOP: one note moves"}, {"vi7 V(9) IVmaj7 -", 1, 1, "BRIDGE: sinking"} }},
          {{ "WASH|DRIVE|8THS", "ORGHOLD|ROLL|TREM", "ARP UD2|ARP RND|ARP UD", "S TREM|SUSTAIN|SWELL", "ISLAND|CHUNK|U TRIP", "FWD|FWD-REV|BACK", "TREMOLO|M 16|CROSS", "DRONE|WAHDA|RISHA", "P SWIRL|P OSTI|P ARP" }},
          {{ comp, wide, wide, wide }}, V::PianoOpen, 1, 0, 96, 0, {{ n9, 0, n11, n9 | s11, 0 }},
          {{ "x.......x...x...", "x.....x.x.......", "x...x.......x..." }}, 95, 0, 14, 30,
          16, 45, true, true, G::off, 0, 2, 2, 8, {{ {1, 40, 79, 58, 6, "every string rings"}, {3, 36, 93, 62, 6, "wide wash"} }} },
        // ---- 34 DREAM POP ------------------------------------------------------------------------------
        { "Dream Pop", "INDIE / ALTERNATIVE", "Slow, soft, major sevenths and ninths.",
          {{ {"Imaj7 iii7 IVmaj7 iv6", 1, 1, "moonlight"}, {"IVmaj7(9) Imaj7(9) - -", 1, 1, "floating"}, {"vi7(9) IVmaj7 Imaj7 V(9)", 1, 1, "slow river"},
             {"Imaj7 II Imaj7 II", 22, 1, "lydian glow"}, {"i7(9) bVImaj7 bIIImaj7 bVII", 2, 1, "night swim"}, none }},
          {{ {"Imaj7 - IVmaj7 -", 1, 1, "VERSE: breathe"}, {"ii7(9) IVmaj7 Imaj7 -", 1, 1, "VERSE: from afar"}, {"IVmaj7 V(9) iii7 vi7", 1, 1, "CHORUS: rise and fall"},
             {"bVImaj7 bIIImaj7 Imaj7 -", 1, 1, "BRIDGE: other room"}, {"I(9) I(9)/VII vi7 IVmaj7", 1, 1, "VERSE: falling bass"}, {"IVmaj7 iv6 Imaj7 VI7", 1, 1, "TURN: ache"},
             {"vi7 iii7 IVmaj7 Imaj7", 1, 1, "CHORUS: tender"}, {"Imaj7 Imaj7 bVIImaj7 IVmaj7", 12, 1, "OUTRO: fade"} }},
          {{ "DREAM|PIMA|HALF", "RHODES|ROLL|BALLAD", "ARP UD|ARP DU|ARP IN", "SWELL|SUSTAIN|HALVES", "U PICK|ISLAND|CHUNK", "BACK|FWD|ALT", "TREMOLO|CROSS|M 16", "WAHDA|DRONE|RISHA", "P SWIRL|P BALL|P NOCT" }},
          {{ comp, drop2, wide, drop24 }}, V::PianoOpen, 3, 0, 78, 2, {{ n9, n13, n11, n9 | s11, 0 }},
          {{ "x.....x...x.....", "..x...x.......x.", "x.......x.x....." }}, 92, 0, 16, 20,
          16, 50, true, true, G::laidBack, 25, 4, 2, 8, {{ {3, 40, 93, 64, 6, "soft, high and wide"}, nobody }} },
        // ---- 35 MIDWEST EMO ------------------------------------------------------------------------------
        { "Midwest Emo", "INDIE / ALTERNATIVE", "Twinkling picked guitars, ninths, no hurry to resolve.",
          {{ {"Imaj7(9) IVmaj7 vi7 V(9)", 1, 1, "twinkle"}, {"IVmaj7(9) I(9)/III vi7 V7sus4", 1, 1, "open tuning"}, {"vi7(11) IVmaj7(9) I(9) -", 1, 1, "kitchen floor"},
             {"ii7(9) IVmaj7 I(9) V", 1, 1, "late summer"}, {"Imaj7 iii7 vi7 IV(9)", 1, 1, "long drive"}, none }},
          {{ {"IVmaj7 - Imaj7 -", 1, 1, "INTRO: two shapes"}, {"I(9) V(9) IVmaj7 -", 1, 1, "VERSE: spoken"}, {"IV V vi iii", 1, 1, "CHORUS: shout it"},
             {"vi7 iii7 IVmaj7 V", 1, 1, "VERSE: old photos"}, {"IVmaj7(#11) - iii7 vi7", 1, 1, "BRIDGE: hanging"}, {"I(9)/III IVmaj7 V7sus4 vi7", 1, 1, "PRE: step by step"},
             {"IVmaj7 iv6 I(9) -", 1, 1, "OUTRO: letting go"}, {"ii7 iii7 IVmaj7 V7sus4", 1, 1, "TURN: stairs"} }},
          {{ "TWINKLE|EMO|PIMAMI", "PIANO16|ALBERTI|BALLAD", "ARP UD|ARP DU|ARP RND", "HALVES|SUSTAIN|SWELL", "U PICK|ISLAND|CHUNK", "FWD-REV|FWD|BACK", "CROSS|M 16|TREMOLO", "O PULSE|MAQSUM|RISHA", "P MATH7|P ARP|P OSTI" }},
          {{ comp, wide, wide, wide }}, V::PianoOpen, 1, 0, 88, 2, {{ n9, 0, n11, n9 | s11, 0 }},
          {{ "x.xx..x.x..x....", "x..x..x...x.x...", "..x.x..xx...x..." }}, 64, 0, 17, 10,
          16, 48, false, false, G::off, 0, 3, 2, 8, {{ {1, 43, 81, 61, 5, "high shapes with open strings"}, nobody }} },
        // ---- 36 PUNK -----------------------------------------------------------------------------------------
        { "Punk", "INDIE / ALTERNATIVE", "Power chords, all downstrokes, straight at you.",
          {{ {"I5 IV5 V5 IV5", 1, 1, "three chords"}, {"I5 V5 vi5 IV5", 1, 1, "pop-punk"}, {"I5 bVII5 IV5 I5", 12, 1, "street"},
             {"i5 bVI5 bVII5 i5", 2, 1, "hardcore"}, {"vi5 IV5 I5 V5", 1, 1, "heart on sleeve"}, none }},
          {{ {"I5 - IV5 V5", 1, 1, "VERSE: go"}, {"IV5 V5 I5 vi5", 1, 1, "CHORUS: whoa-oh"}, {"I5 bIII5 IV5 bVI5", 1, 1, "RIFF: sharp corners"},
             {"I5 iii5 IV5 V5", 1, 1, "VERSE: climbing"}, {"i5 bII5 i5 bVII5", 4, 1, "RIFF: half step"}, {"IV5 - V5 -", 1, 1, "BRIDGE: hold it"},
             {"I V vi IV", 1, 1, "CHORUS: full chords"}, {"V5 IV5 I5 -", 1, 1, "OUTRO: slam"} }},
          {{ "8 DOWN|CHUG|8THS", "COMBO|PULSE|BLOCK 4", "ARP UP|ARP 2OC|ARP UD", "SPICC|MARC|OSTI", "CHUNK|ISLAND|U TRIP", "FWD|FWD-REV|BACK", "M 16|CHOP|TREMOLO", "O PULSE|SAIDI|RISHA", "P ROCK|P MOTOR|P QRTR" }},
          {{ comp, inv, wide, wide }}, V::PianoFifths, 1, 0, 114, 0, {{ 0, 0, 0, 0, 0 }},
          {{ "x.x.x.x.x...x...", "x.x...x.x.x.....", "x.x.x...x.x.x..." }}, 60, 0, 12, 0,
          2, 22, false, false, G::pushed, 50, 0, 1, 1, {{ {1, 40, 67, 52, 3, "power chords"}, nobody }} },
        // ---- 37 GRUNGE ----------------------------------------------------------------------------------------
        { "Grunge", "INDIE / ALTERNATIVE", "Heavy, loose, chords that don't belong together.",
          {{ {"I5 bIII5 IV5 bVI5", 1, 1, "strange thirds"}, {"i bVI bIII bVII", 2, 1, "heavy minor"}, {"I5 - bVI5 bVII5", 2, 1, "drag"},
             {"I bIII bVII IV", 12, 1, "mud and sun"}, {"i5 bII5 i5 bV5", 4, 1, "sour"}, none }},
          {{ {"i - bVI -", 2, 1, "VERSE: quiet"}, {"I5 bVII5 bVI5 V5", 9, 1, "CHORUS: down the stairs"}, {"I III IV bVI", 1, 1, "VERSE: bent major"},
             {"I5 IV5 bIII5 bVI5", 1, 1, "RIFF: fourths apart"}, {"bVI5 bVII5 i5 -", 2, 1, "CHORUS: loud"}, {"IV5 bVI5 I5 -", 1, 1, "BRIDGE: sideways"},
             {"i iv bVII bIII", 2, 1, "VERSE: slow burn"}, {"I5 bII5 I5 -", 4, 1, "OUTRO: feedback"} }},
          {{ "GRUNGE|8THS|DRIVE", "ORGHOLD|BLOCK 4|TREM", "ARP PED|ARP UD|ARP UP", "S TREM|SUSTAIN|SWELL", "CHUNK|ISLAND|U TRIP", "BACK|FWD|FWD-REV", "M 16|TREMOLO|CROSS", "O PULSE|SAIDI|RISHA", "P ROCK|P MOTOR|P POP" }},
          {{ comp, inv, wide, wide }}, V::PianoFifths, 1, 0, 110, 0, {{ 0, 0, 0, 0, 0 }},
          {{ "x...x.x.x.......", "x.x.....x.x.x...", "x.....x.x...x..." }}, 80, -5, 10, 15,
          2, 45, false, false, G::laidBack, 35, 0, 9, 8, {{ {1, 38, 67, 51, 4, "low, thick shapes"}, nobody }} },
        // ---- 38 LO-FI -------------------------------------------------------------------------------------------
        { "Lo-fi", "BEATS", "Dusty jazz chords, late and sleepy.",
          {{ {"ii7(9) V7(13) Imaj7(9) vi7(9)", 1, 1, "study desk"}, {"IVmaj7 iii7 ii7 Imaj7", 1, 1, "stepping down"}, {"i7(9) iv7(9) bVIImaj7 bIIImaj7", 2, 1, "rainy window"},
             {"Imaj7(9) - IVmaj7(9) -", 1, 1, "two-chord nap"}, {"iii7 bIIIo7 ii7 V7(b9)", 1, 1, "sliding inside"}, none }},
          {{ {"IVmaj7(9) III7 vi7(9) -", 1, 1, "LOOP: small ache"}, {"ii7(9) bII7 Imaj7(9) -", 1, 1, "LOOP: side door"}, {"vi7 ii7(9) IVmaj7 V7sus4", 1, 1, "LOOP: tea"},
             {"Imaj7 VI7(b9) ii7(9) V7", 1, 1, "TURN: old record"}, {"i7(9) bVImaj7 iih7 V7(b9)", 9, 1, "LOOP: late night"}, {"IVmaj7 iv6 iii7 VI7", 1, 1, "LOOP: melting"},
             {"bVImaj7(9) bVII7(13) i7(9) -", 2, 1, "LOOP: street light"}, {"Imaj7(9) iii7 IVmaj7(9) iv6", 1, 1, "OUTRO: goodbye"} }},
          {{ "LOFI|PIMA|HALF", "LOFI EP|RHODES|NEOSOUL", "ARP PED|ARP UD|ARP DN", "SUSTAIN|SWELL|PIZZ", "U PICK|ISLAND|CHUNK", "BACK|ALT|FWD", "CROSS|TREMOLO|CHOP", "WAHDA|MAQSUM|RISHA", "P LOFI|P LOOP|P NEO" }},
          {{ shape, rootA, drop2, drop24 }}, V::PianoShell, 2, 58, 74, 2, {{ n9, n13, n11, n9, f9 }},
          {{ "x....x..x.......", "..x...x....x....", "x.....x....x.x.." }}, 58, 0, 12, 8,
          17, 65, false, true, G::drunk, 55, 3, 6, 6, {{ {1, 45, 76, 58, 4, "small jazz shapes"}, {2, 45, 79, 59, 5, "dark electric piano"} }} },
        // ---- 39 NEO SOUL -----------------------------------------------------------------------------------------
        { "Neo Soul", "BEATS", "Rich ninths and elevenths that slide by half steps.",
          {{ {"ii7(9) V7(13) iii7(9) VI7(#9)", 1, 1, "velvet turn"}, {"IVmaj7(9) III7(#9) vi7(9) v7(9)", 1, 1, "deep pull"}, {"i7(9,11) - iv7(9) -", 3, 1, "minor glow"},
             {"Imaj7(9) bIImaj7(9) Imaj7(9) -", 1, 1, "half-step slide"}, {"vi7(11) V7sus4(9) IVmaj7(9) iii7", 1, 1, "easy walk"}, none }},
          {{ {"ii7(9) - iii7(9) -", 1, 1, "VERSE: parallel"}, {"IVmaj7(9) V7sus4(9) iii7 vi7(9)", 1, 1, "CHORUS: open arms"}, {"vi7(9) bVI7(13) V7sus4 Imaj7(9)", 1, 1, "TURN: outside in"},
             {"i7(9) bVII7(13) bVImaj7(9) V7(#9)", 9, 1, "VERSE: down low"}, {"bIIImaj7 bVI7 ii7(9) V7(13)", 1, 1, "BRIDGE: far corner"}, {"Imaj7(9) IV7(9) Imaj7(9) IV7(9)", 12, 1, "LOOP: grit"},
             {"iii7(9) bIII7(9) ii7(9) bII7(9)", 1, 1, "TURN: chromatic"}, {"IVmaj7(9) iv6 Imaj7(9) -", 1, 1, "OUTRO: hush"} }},
          {{ "FUNK24|LOFI|FUNK", "NEOSOUL|RHODES|LOFI EP", "ARP UD|ARP DU|ARP IN", "SUSTAIN|SWELL|PIZZ", "ISLAND|U PICK|CHUNK", "ALT|FWD|BACK", "CROSS|CHOP|TREMOLO", "WAHDA|MAQSUM|RISHA", "P NEO|P LOFI|P 1510" }},
          {{ shape, rootB, drop2, drop24 }}, V::PianoShell, 2, 58, 82, 2, {{ n9, n13, n9 | n11, n9, s9 }},
          {{ "x..x.x....x..x..", "...x.x.xx.......", "x..x...x..x.x..." }}, 66, 0, 15, 28,
          17, 58, false, true, G::drunk, 45, 3, 6, 6, {{ {2, 43, 84, 61, 6, "stacked electric piano"}, {1, 48, 79, 61, 4, "top four strings"} }} },
        // ---- 40 CITY POP -------------------------------------------------------------------------------------------
        { "City Pop", "POP / ROCK", "Glossy seventh chords, cutting guitar, night drive.",
          {{ {"IVmaj7 V7 iii7 vi7", 1, 1, "royal road"}, {"IVmaj7(9) III7 vi7(9) I7", 1, 1, "neon turn"}, {"ii7(9) V7(13) Imaj7(9) VI7(b9)", 1, 1, "harbour lights"},
             {"Imaj7 vi7 ii7 V7sus4", 1, 1, "convertible"}, {"i7(9) IV7(9) bVIImaj7 bIIImaj7", 3, 1, "midnight"}, none }},
          {{ {"IVmaj7(9) - iii7 VI7", 1, 1, "VERSE: city lights"}, {"IVmaj7 IV/V iii7 vi7", 1, 1, "CHORUS: shining"}, {"ii7 iii7 IVmaj7 V7sus4", 1, 1, "PRE: elevator"},
             {"bVImaj7 bVII7 Imaj7 -", 1, 1, "OUTRO: skyline"}, {"Imaj7(9) bVII7(13) IVmaj7 V7sus4", 1, 1, "BRIDGE: detour"}, {"vi7(9) II7(9) ii7(9) V7(13)", 1, 1, "TURN: spin"},
             {"IVmaj7 iv6 iii7 vi7", 1, 1, "CHORUS: memory"}, {"i7 iv7 bVII7 bIIImaj7", 2, 1, "VERSE: after rain"} }},
          {{ "CUTTING|FUNK|FUNK24", "CITY EP|CLAV16|HOUSE", "ARP UD|ARP 2OC|ARP UP", "SPICC|SWELL|OSTI", "U CHOP|CHUNK|U TRIP", "FWD|ALT|BACK", "M 16|CHOP|CROSS", "MAQSUM|O PULSE|RISHA", "P DISCO|P JPOP|P FUNK" }},
          {{ shape, rootA, drop2, drop24 }}, V::PianoTwoHands, 2, 0, 94, 2, {{ n9, n13, n11, n9, f9 }},
          {{ "x.xx..x.x.x.....", "..x.x..xx.x.....", "x..x..x...x.x..." }}, 64, 0, 16, 12,
          10, 32, false, false, G::swing16, 25, 3, 5, 8, {{ {1, 50, 81, 63, 4, "high cutting chords"}, nobody }} },
        // ---- 41 SYNTHWAVE ----------------------------------------------------------------------------------------------
        { "Synthwave", "ELECTRONIC", "Pulsing eighths, minor keys, wide pads.",
          {{ {"i bVI bIII bVII", 2, 1, "night highway"}, {"i bVII bVI bVII", 2, 1, "chrome"}, {"bVI bVII i i", 2, 1, "sunrise"},
             {"i iv bVI V", 9, 1, "chase"}, {"vi IV I V", 1, 1, "arcade"}, none }},
          {{ {"i - bVI -", 2, 1, "VERSE: headlights"}, {"bVI bIII bVII i", 2, 1, "CHORUS: hero"}, {"i(9) bVImaj7 bIII bVIIsus4", 2, 1, "INTRO: grid"},
             {"i i/bVII bVI bVII", 2, 1, "VERSE: falling bass"}, {"iv bVI bVII V", 9, 1, "PRE: tension"}, {"IV V vi I", 1, 1, "CHORUS: victory"},
             {"i bII bVI bVII", 4, 1, "BRIDGE: danger"}, {"bVI - bVII -", 2, 1, "OUTRO: credits"} }},
          {{ "PM VERS|CHUG|8 DOWN", "SYNWAVE|PULSE|BLOCK 4", "ARP 80S|ARP 2OC|ARP UD2", "SPICC|OSTI|S TREM", "CHUNK|ISLAND|U TRIP", "FWD|FWD-REV|BACK", "M 16|TREMOLO|CROSS", "O PULSE|SAIDI|RISHA", "P MOTOR|P OSTI|P POP" }},
          {{ comp, inv, wide, wide }}, V::PianoTwoHands, 3, 0, 96, 0, {{ n9, 0, n11, n9, 0 }},
          {{ "x.....x.x...x...", "x..x..x.........", "x...x...x.x.x..." }}, 86, 0, 15, 18,
          1, 12, true, false, G::off, 0, 4, 1, 1, {{ {3, 33, 93, 60, 6, "analogue pad and bass"}, nobody }} },
        // ---- 42 TRAP -------------------------------------------------------------------------------------------------------
        { "Trap", "BEATS", "Dark minor loops with a lot of space.",
          {{ {"i - bVI -", 2, 1, "cold loop"}, {"i bVI iv V", 9, 1, "bells"}, {"i - bII -", 4, 1, "half-step threat"},
             {"i iv i v", 2, 1, "hollow"}, {"i7 bVImaj7 iv7 -", 2, 1, "melodic"}, none }},
          {{ {"i i bVI V", 9, 1, "LOOP: ghost"}, {"bVI - i -", 2, 1, "LOOP: from below"}, {"i bVII bVI -", 2, 1, "HOOK: descend"},
             {"iv - i -", 2, 1, "LOOP: two minors"}, {"i bIII bVI bVII", 2, 1, "HOOK: anthem"}, {"i iio bVI V", 9, 1, "LOOP: horror"},
             {"i7(9) - bVImaj7(9) -", 2, 1, "LOOP: cloud"}, {"bVImaj7 v7 i7 -", 2, 1, "OUTRO: numb"} }},
          {{ "PIMA|LOFI|TRAVIS", "K TRAP|ROLL|BALLAD", "ARP SLO|ARP PED|ARP RND", "PIZZ|SUSTAIN|SWELL", "U PICK|CHUNK|ISLAND", "BACK|FWD|ALT", "TREMOLO|CROSS|CHOP", "WAHDA|DRONE|RISHA", "P LOOP|P SPARS|P OSTI" }},
          {{ comp, inv, wide, wide }}, V::PianoOpen, 2, 0, 80, 0, {{ n9, 0, n9, n9, 0 }},
          {{ "x.....x...x.....", "x..x..x.........", "x...x.x.x......." }}, 70, 0, 13, 15,
          18, 25, false, true, G::off, 0, 0, 7, 8, {{ {2, 45, 84, 63, 4, "bell or dark keys"}, nobody }} },
        // ---- 43 DRUM & BASS -------------------------------------------------------------------------------------------------
        { "Drum & Bass", "ELECTRONIC", "Long lush chords over fast drums.",
          {{ {"i7(9) - bVImaj7 -", 2, 1, "liquid"}, {"i7(9) iv7(9) bVImaj7 v7", 2, 1, "rolling"}, {"IVmaj7(9) - iii7 vi7(9)", 1, 1, "sunrise set"},
             {"i - bVII -", 2, 1, "dark roller"}, {"vi7(9) IVmaj7 Imaj7 V", 1, 1, "euphoric"}, none }},
          {{ {"i7(11) - - -", 3, 1, "LOOP: one chord"}, {"bVImaj7 bVII i7 -", 2, 1, "DROP: lift"}, {"ii7(9) V7sus4 Imaj7(9) -", 1, 1, "LOOP: jazzy"},
             {"i7 bIIImaj7 bVII iv7", 2, 1, "DROP: rolling minor"}, {"bVImaj7(9) - v7 i7(9)", 2, 1, "INTRO: mist"}, {"i - bII -", 4, 1, "DROP: menace"},
             {"IVmaj7 V7sus4 vi7(9) iii7", 1, 1, "BREAK: open sky"}, {"i7(9) bVII(9) bVImaj7 bVII(9)", 2, 1, "LOOP: tide"} }},
          {{ "HALF|BALLAD|8THS", "RHODES|HOUSE|ROLL", "ARP UD|ARP PED|ARP 2OC", "SUSTAIN|S TREM|SWELL", "ISLAND|CHUNK|U TRIP", "FWD|BACK|FWD-REV", "TREMOLO|M 16|CROSS", "WAHDA|O PULSE|RISHA", "P SPARS|P LOOP|P OSTI" }},
          {{ comp, rootA, wide, wide }}, V::PianoOpen, 3, 0, 86, 2, {{ n9, n13, n11, n9, 0 }},
          {{ "x..x......x.....", "x.....x..x......", "x...x..x........" }}, 82, 0, 14, 12,
          1, 15, true, true, G::off, 0, 4, 1, 1, {{ {3, 40, 91, 62, 6, "warm pad"}, nobody }} },
        // ---- 44 UK GARAGE ----------------------------------------------------------------------------------------------------
        { "UK Garage", "ELECTRONIC", "Skipping organ stabs, soulful minor sevenths.",
          {{ {"i7(9) iv7(9) i7(9) v7", 2, 1, "two-step"}, {"ii7(9) V7(13) Imaj7(9) -", 1, 1, "sweet"}, {"i7(9) bVImaj7 bVII7 i7", 2, 1, "dressed up"},
             {"IVmaj7(9) iii7 vi7(9) -", 1, 1, "vocal cut"}, {"i7(11) - iv7(9) -", 3, 1, "deep"}, none }},
          {{ {"i7(9) - - v7", 2, 1, "LOOP: skip"}, {"iv7(9) v7 i7(9) -", 2, 1, "LOOP: answer"}, {"bVImaj7(9) v7 i7(9) -", 2, 1, "DROP: soul"},
             {"ii7(9) iii7 vi7(9) -", 1, 1, "BREAK: climb"}, {"i7 bIII7 bVI7 V7(#9)", 9, 1, "LOOP: speed"}, {"Imaj7(9) vi7(9) ii7(9) V7(13)", 1, 1, "HOOK: classic"},
             {"i7(9) IV7(9) i7(9) IV7(9)", 3, 1, "LOOP: dorian bounce"}, {"iv7(9) bVII7(13) bIIImaj7(9) V7", 2, 1, "TURN: round"} }},
          {{ "FUNK24|SKA|FUNK", "UKG|HOUSE|NEOSOUL", "ARP UD|ARP UP|ARP 2OC", "SPICC|PIZZ|SWELL", "U CHOP|CHUNK|U TRIP", "ALT|FWD|BACK", "CHOP|M 16|CROSS", "MALFUF|MAQSUM|RISHA", "P HOUSE|P DISCO|P 3-3-2" }},
          {{ comp, rootA, drop2, drop24 }}, V::PianoShell, 2, 57, 94, 2, {{ n9, n13, n11, n9, s9 }},
          {{ "x..x..x....x.x..", "..x..x..x..x....", "x..x...x..x....." }}, 46, 0, 13, 0,
          8, 28, false, false, G::swing16, 45, 3, 5, 8, {{ {2, 48, 84, 62, 4, "short organ stabs"}, nobody }} },
        // ---- 45 AMBIENT -------------------------------------------------------------------------------------------------------
        { "Ambient", "ELECTRONIC", "Few chords, long notes, everything rings.",
          {{ {"Imaj7(9) - - IVmaj7(9)", 1, 1, "stillness"}, {"Isus2 - IVsus2 -", 1, 1, "open air"}, {"Imaj7 II Imaj7 -", 22, 1, "lydian light"},
             {"i(9) - bVImaj7 -", 2, 1, "deep water"}, {"IVmaj7(9) Imaj7(9)/III ii7(9) Imaj7", 1, 1, "slow stairs"}, none }},
          {{ {"I(9) - Isus4 -", 1, 1, "PART: one note moves"}, {"bVImaj7 - bIIImaj7 -", 2, 1, "PART: dusk"}, {"IVmaj7 vi7(9) Imaj7 -", 1, 1, "PART: warm"},
             {"i7(11) - iv7(9) -", 2, 1, "PART: fog"}, {"Imaj7 bIIImaj7 Imaj7 bVImaj7", 1, 1, "PART: colour field"}, {"I(9)/V - IVmaj7 -", 1, 1, "PART: low glow"},
             {"i7(9) IV(9) i7(9) IV(9)", 3, 1, "PART: dorian haze"}, {"Isus2 bVIIsus2 IVsus2 Isus2", 12, 1, "PART: horizon"} }},
          {{ "DREAM|SLOWDN|BALLAD", "ORGHOLD|ROLL|RHODES", "ARP SLO|ARP UD|ARP DU", "SWELL|SUSTAIN|HALVES", "U PICK|ISLAND|CHUNK", "BACK|FWD|ALT", "TREMOLO|CROSS|M 16", "DRONE|WAHDA|RISHA", "P AMB|P SPARS|P BALL" }},
          {{ comp, wide, wide, wide }}, V::PianoOpen, 3, 0, 66, 2, {{ n9, 0, n11, n9 | s11, 0 }},
          {{ "x...............", "x.......x.......", "....x.......x..." }}, 98, 0, 17, 15,
          16, 40, true, true, G::off, 0, 2, 7, 8, {{ {3, 33, 96, 61, 6, "very wide pad"}, {9, 33, 91, 66, 6, "sparse and high"} }} },
        // ---- 46 REGGAE ---------------------------------------------------------------------------------------------------------
        { "Reggae", "WORLD", "Off-beat chops, two or three chords, lots of air.",
          {{ {"I IV I IV", 1, 1, "easy sway"}, {"i iv i iv", 2, 1, "roots minor"}, {"I V vi IV", 1, 1, "sing together"},
             {"i bVII i bVII", 2, 1, "steppers"}, {"I ii I ii", 1, 1, "lovers"}, none }},
          {{ {"I - V -", 1, 1, "VERSE: patient"}, {"i7 - iv7 -", 2, 1, "VERSE: heavy"}, {"I IV V IV", 1, 1, "CHORUS: sunshine"},
             {"i bVI bVII i", 2, 1, "CHORUS: march"}, {"ii V I vi", 1, 1, "TURN: sweet"}, {"I iii ii V", 1, 1, "VERSE: lovers walk"},
             {"i v i v", 2, 1, "DUB: echo"}, {"IV I IV V", 1, 1, "BRIDGE: up"} }},
          {{ "SKANK|2SKANK|SKA", "BUBBLE|ORGSTAB|HOUSE", "ARP UP|ARP UD|ARP DN", "PIZZ|SPICC|MARC", "U CHOP|CHUNK|U TRIP", "BACK|FWD|ALT", "CHOP|M 16|CROSS", "MALFUF|MAQSUM|O PULSE", "P REGG|P SKA|P QRTR" }},
          {{ comp, inv, drop2, drop24 }}, V::PianoTwoHands, 1, 0, 92, 0, {{ n9, n13, n9, n9, 0 }},
          {{ "..x.x.x.....x...", "x..x..x...x.....", "....x.x.x......." }}, 58, -3, 12, 10,
          0, 38, false, false, G::oneDrop, 60, 0, 4, 1, {{ {1, 50, 79, 63, 4, "short high chops"}, {2, 48, 84, 63, 4, "organ bubble"} }} },
        // ---- 47 AFROBEATS --------------------------------------------------------------------------------------------------------
        { "Afrobeats", "WORLD", "Bright loops, interlocking guitar, warm keys.",
          {{ {"I V vi IV", 1, 1, "party loop"}, {"vi IV I V", 1, 1, "smooth"}, {"IVmaj7 V vi7 iii7", 1, 1, "sweet talk"},
             {"i bVI bIII bVII", 2, 1, "moody"}, {"ii7 V I vi7", 1, 1, "easy circle"}, none }},
          {{ {"I IV vi V", 1, 1, "HOOK: wave"}, {"IV - V vi", 1, 1, "VERSE: lean back"}, {"vi7 iii7 IVmaj7 V", 1, 1, "VERSE: night"},
             {"i7 iv7 bVII bIII", 2, 1, "HOOK: slow wine"}, {"IVmaj7 Imaj7 V vi", 1, 1, "HOOK: glow"}, {"ii vi IV V", 1, 1, "PRE: gather"},
             {"I iii IV V", 1, 1, "VERSE: stroll"}, {"i v bVI bVII", 2, 1, "LOOP: deep"} }},
          {{ "AFRO GT|HILIFE|SEBEN", "AFRO EP|BUBBLE|NEOSOUL", "ARP UD|ARP UP|ARP DU", "PIZZ|SPICC|MARC", "U CALYP|ISLAND|CHUNK", "ALT|FWD|FWD-REV", "CROSS|M 16|CHOP", "MAQSUM|MALFUF|O PULSE", "P AFRO|P HILIF|P 3-3-2" }},
          {{ comp, inv, drop2, drop24 }}, V::PianoOctaves, 2, 0, 88, 0, {{ n9, n13, n9, n9, 0 }},
          {{ "x..x..x...x.x...", "..x.x..x..x.....", "x..x....x..x...." }}, 60, 0, 14, 8,
          15, 35, false, false, G::afro, 50, 3, 5, 8, {{ {1, 52, 81, 65, 3, "high single notes"}, nobody }} },
        // ---- 48 AMAPIANO ------------------------------------------------------------------------------------------------------------
        { "Amapiano", "WORLD", "Jazzy keys floating over a slow, deep groove.",
          {{ {"i7(9) iv7(9) bVII7 bIIImaj7", 2, 1, "sunset"}, {"ii7(9) V7(13) Imaj7(9) vi7(9)", 1, 1, "private school"}, {"i7(9) - iv7(9) v7", 2, 1, "log groove"},
             {"IVmaj7(9) iii7 vi7(9) -", 1, 1, "soulful"}, {"i7(11) bVImaj7 iv7(9) v7(11)", 2, 1, "deep"}, none }},
          {{ {"i7(9) - - iv7(9)", 3, 1, "LOOP: patient"}, {"bVImaj7(9) bVII i7(9) -", 2, 1, "LOOP: rise"}, {"ii7(9) iii7 IVmaj7(9) V7sus4", 1, 1, "HOOK: steps"},
             {"iv7(9) i7(9) v7 i7(9)", 2, 1, "LOOP: call"}, {"IVmaj7 V7sus4 vi7(9) iii7", 1, 1, "HOOK: choir"}, {"i7(9) bIIImaj7 iv7(9) bVII7(13)", 2, 1, "LOOP: jazz room"},
             {"vi7(9) ii7(9) V7sus4 Imaj7(9)", 1, 1, "BREAK: light"}, {"i7(9) IV7(9) - -", 3, 1, "LOOP: dorian"} }},
          {{ "AFRO GT|FUNK24|AFROB", "AMAPNO|HOUSE|NEOSOUL", "ARP UD|ARP PED|ARP RND", "SWELL|SUSTAIN|PIZZ", "U CHOP|CHUNK|U TRIP", "ALT|BACK|FWD", "CHOP|CROSS|M 16", "WAHDA|MAQSUM|RISHA", "P AMAPI|P HOUSE|P NEO" }},
          {{ shape, rootA, drop2, drop24 }}, V::PianoShell, 9, 0, 84, 2, {{ n9, n13, n11, n9, s9 }},
          {{ "..x..x..x..x....", "x..x...x..x.....", "...x..x....x.x.." }}, 56, 0, 14, 10,
          17, 32, true, false, G::swing16, 30, 3, 5, 8, {{ {9, 36, 86, 64, 6, "soft jazz keys"}, nobody }} },
        // ---- 49 REGGAETON --------------------------------------------------------------------------------------------------------------
        { "Reggaeton", "WORLD", "Minor loop, stabs that lean on the off-beats.",
          {{ {"i bVI bIII bVII", 2, 1, "club"}, {"vi IV I V", 1, 1, "summer"}, {"i iv bVII bIII", 2, 1, "romantic"},
             {"i bVII bVI V", 9, 1, "spanish stairs"}, {"i iv V i", 9, 1, "old school"}, none }},
          {{ {"i - bVI -", 2, 1, "VERSE: low light"}, {"bVI bVII i -", 2, 1, "HOOK: up"}, {"iv i V i", 9, 1, "VERSE: tango shadow"},
             {"IV V iii vi", 1, 1, "HOOK: sweet"}, {"i v bVI bVII", 2, 1, "HOOK: sad dance"}, {"i7 iv7 bVIImaj7 bIIImaj7", 2, 1, "VERSE: slow"},
             {"bVI bIII bVII i", 2, 1, "HOOK: lifted"}, {"iv bVII bIII bVI", 2, 1, "BRIDGE: circle"} }},
          {{ "DEMBOW|TRESIL|CLAVE", "K DEMBO|HOUSE|PULSE", "ARP UD|ARP UP|ARP PED", "PIZZ|SPICC|MARC", "U CALYP|CHUNK|U CHOP", "ALT|FWD|BACK", "CHOP|M 16|CROSS", "MAQSUM|MALFUF|O PULSE", "P DEMBO|P 3-3-2|P MTUNO" }},
          {{ comp, inv, wide, drop24 }}, V::PianoOctaves, 2, 0, 94, 0, {{ n9, 0, n9, n9, 0 }},
          {{ "x..x..x.x..x..x.", "..x...x.x..x....", "x..x..x........." }}, 56, 0, 13, 8,
          1, 22, false, false, G::off, 0, 3, 1, 1, {{ {2, 48, 86, 65, 4, "plucked or piano stabs"}, nobody }} },
        // ---- 50 K-POP --------------------------------------------------------------------------------------------------------------------
        { "K-Pop", "POP / ROCK", "Big hooks, sections that change colour.",
          {{ {"IVmaj7 V iii7 vi", 1, 1, "dance royal road"}, {"vi IV V I", 1, 1, "bright hook"}, {"i bVI bVII v", 2, 1, "dark concept"},
             {"I V/VII vi7 IVmaj7", 1, 1, "ballad concept"}, {"ii7 V7sus4 Imaj7 vi7", 1, 1, "R&B concept"}, none }},
          {{ {"i - bVII -", 2, 1, "VERSE: minimal"}, {"IV V vi iii", 1, 1, "PRE: wide open"}, {"bVI bVII i bIII", 2, 1, "CHORUS: power"},
             {"I III7 vi IV", 1, 1, "CHORUS: retro"}, {"i7(9) IV7(9) - -", 3, 1, "VERSE: funk"}, {"ii7 iii7 IVmaj7 V7sus4", 1, 1, "PRE: rising steps"},
             {"bVImaj7 bVII I -", 1, 1, "BRIDGE: key opens"}, {"IVmaj7 iv6 iii7 VI7", 1, 1, "BRIDGE: slow part"} }},
          {{ "CUTTING|8THS|FUNK", "PULSE|HOUSE|CITY EP", "ARP UD2|ARP UP|ARP 2OC", "SPICC|OSTI|S TREM", "CHUNK|ISLAND|U TRIP", "FWD|FWD-REV|ALT", "M 16|CROSS|TREMOLO", "O PULSE|MAQSUM|RISHA", "P JPOP|P POP|P 3-3-2" }},
          {{ comp, inv, wide, drop24 }}, V::PianoTwoHands, 3, 0, 98, 1, {{ n9, n13, n11, n9, f9 }},
          {{ "x.xx..x.x.x.x...", "x..x..x.x.......", "..x.x.x.x..xx..." }}, 66, 0, 16, 10,
          10, 20, true, false, G::backbeat, 35, 5, 1, 1, {{ {3, 45, 93, 65, 6, "bright stack"}, nobody }} },
        // ---- 51 TRIP HOP ----------------------------------------------------------------------------------------------------------------------
        { "Trip Hop", "BEATS", "Slow, smoky, minor chords with a film-noir ninth.",
          {{ {"i(9) - bVI -", 2, 1, "smoke"}, {"i7 iv7 i7 V7(b9)", 9, 1, "noir"}, {"i - bVII bVI", 2, 1, "slow stairs"},
             {"i6 - iih7 V7", 11, 1, "late cinema"}, {"i7(9) bIII7 bVImaj7 V7", 9, 1, "torch song"}, none }},
          {{ {"i i/bVII bVI V7", 9, 1, "VERSE: down the steps"}, {"iv7 - i7 -", 2, 1, "VERSE: undertow"}, {"bVImaj7 - i(9) -", 2, 1, "CHORUS: distant"},
             {"i bII i bII", 4, 1, "LOOP: uneasy"}, {"i7 IV7 i7 IV7", 3, 1, "LOOP: basement"}, {"bVI bIII iv i", 2, 1, "CHORUS: heavy heart"},
             {"iih7 V7(b9) i6 -", 11, 1, "TURN: spy"}, {"i(9) iv(9) - -", 2, 1, "OUTRO: ash"} }},
          {{ "LOFI|PIMA|HALF", "TRIPHOP|RHODES|ORGHOLD", "ARP SLO|ARP PED|ARP UD", "S TREM|SUSTAIN|SWELL", "U PICK|ISLAND|CHUNK", "BACK|ALT|FWD", "TREMOLO|CROSS|CHOP", "WAHDA|DRONE|RISHA", "P LOOP|P SPARS|P LOFI" }},
          {{ shape, drop2, wide, wide }}, V::PianoShell, 2, 55, 78, 1, {{ n9, n13, n11, n9, f9 | f13 }},
          {{ "x......x..x.....", "....x..x........", "x.....x.....x..." }}, 78, -5, 12, 18,
          1, 50, false, true, G::laidBack, 50, 1, 6, 6, {{ {2, 40, 79, 57, 5, "low, smoky keys"}, {4, 40, 88, 60, 4, "tremolo strings"} }} },
    }};
    return book;
}
inline const Page& page(int genre) noexcept { return pages()[static_cast<size_t>(std::clamp(genre - first, 0, count - 1))]; }
}
