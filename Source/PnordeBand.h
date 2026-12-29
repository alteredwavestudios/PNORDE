// ============================================================================
// PnordeBand.h - COMPOSITION: writes chords, strums and a melody for a genre (v0.9.2)
// ============================================================================
// WHAT IT DOES
// PNORDE v0.9.3 COMPOSITION (was v0.9.2 BAND) -- a genre-aware composer for
// CHORDS + STRUM + MELODY, a functional harmony grammar, any key / scale.
//
// Pure C++17, no JUCE, never used from the audio callback. The editor turns a
// Result into ordinary, fully editable lane data:
//   * CHORD lane  - one step per chord slot (notes + builder recipe),
//   * STRUM lane  - a pattern per chord slot (main / variation / fill),
//   * SEQ lanes   - an optional melody that aims at chord tones on strong beats.
//
// Harmony is written in Roman numerals relative to the KEY, so the same
// progression works in every key, and the composer can be read and tuned by
// musicians:  "ii7(9) V7(13) Imaj7(9) -"
//   upper case = major-based, lower case = minor-based, b/# = borrowed root,
//   7 maj7 6 o o7 h7 + sus2 sus4 7sus4 5(power) as suffixes,
//   (9,13) adds tensions, /V puts that degree in the bass, '-' holds a chord.
//
// HOW A COMPOSITION IS MADE (generate(), near the end of this file)
//   1. chords      the user's own blocks, one of the genre's progressions, or a new one from
//                  the grammar: HOME goes to AWAY, AWAY to TENSION, TENSION back to HOME
//   2. colour      sevenths and tensions, as much as the genre and COLOUR allow
//   3. voicing     where every note sits, for this player, as smooth as possible
//   4. rhythm      main, variation and fill (PnordeFlow.h)
//   5. melody      chord notes on strong beats, scale notes between them
// HOW TO CHANGE IT
//   * a new genre: a page in PnordeGenreBook.h, and its name at the end of enum Genre.
//   * more progressions for the older genres: extras(), a line of Roman numerals each.
//   * the grammar of a style: family(). "I:6 vi:3" means: I is chosen twice as often as vi.
//   Genres, players and progressions are saved by number: only ever add at the end.
//
// WHO USES IT
//   COMPOSITION (PnordeComposerPanel.inl), APPLY in PluginEditor.cpp, PnordeMidiExport.h, PnordeTheory.h, the starter songs.
// BE CAREFUL
//   Never used from the audio thread.
// ============================================================================
#pragma once
#include "PnordeAdvancedVoicings.h"
#include "PnordeChordBuilderState.h"
#include "PnordeChordExtensions.h"
#include "PnordeCompositionEngine.h"
#include "PnordeGroove.h"
#include "PnordeMelody.h"
#include "PnordeGenreFit.h"
#include "PnordeBassLines.h"
#include "PnordeScales.h"
#include "PnordeStrum.h"
#include "PnordeFlow.h"
#include "PnordeGenreBook.h"
#include "PnordeMeter.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cmath>
#include <cstdlib>
#include <list>
#include <numeric>
#include <string>
#include <vector>
#include <utility>

// The band: genres, players, their progressions and how they play them.
namespace PnordeBand
{
using Mask = PnordeChordExtensions::Mask;
using Q = PnordeChordBuilder::Quality;

// The numbers are saved in projects: new genres go to the end.
enum Genre { Funk, JPop, Metal, HipHop, Jazz, EDM, Techno, House, MathRock, Classical,
             Pop, RnB, Rock, Soul, Bossa, Flamenco, AfroCuban, Highlife,
             Orchestral, Cinematic, Blues, Gospel,
             JRock, Disco, ProgRock,        // v0.9.9 (appended: saved genre numbers never move)
             Ballad, PostPunk, Ska, PsychRock,   // v0.10.0
             // v0.12.0: everything about these is on their page in PnordeGenreBook.h
             IndieRock, IndiePop, Folk, Country, Shoegaze, DreamPop, MidwestEmo, Punk, Grunge, LoFi, NeoSoul, CityPop,
             Synthwave, Trap, DrumAndBass, UKGarage, Ambient, Reggae, Afrobeats, Amapiano, Reggaeton, KPop, TripHop,
             genreCount };
constexpr int tableGenres = PnordeGenreBook::first;            // the genres written out in this file
static_assert(PnordeGenreFit::count == genreCount, "one line per genre in PnordeGenreFit.h");
static_assert(IndieRock == PnordeGenreBook::first && genreCount == PnordeGenreBook::first + PnordeGenreBook::count, "one name per page of the genre book");
// What the GENRE list says.
inline const char* genreName(int g) noexcept
{
    if (PnordeGenreBook::has(g)) return PnordeGenreBook::page(g).name;
    static constexpr const char* names[tableGenres] = {
        "Funk", "J-Pop", "Metal", "Hip Hop", "Jazz", "EDM", "Techno", "House", "Math Rock",
        "Classical", "Pop", "R&B", "Rock", "Soul", "Bossa Nova", "Flamenco", "Afro-Cuban", "Highlife",
        "Orchestral", "Cinematic", "Blues", "Gospel", "J-Rock", "Disco", "Progressive Rock",
        "Ballad", "Post-Punk", "Ska", "Psychedelic Rock" };
    return g >= 0 && g < tableGenres ? names[g] : "?";
}
// v0.9.3: CHORDS or MELODY (one at a time, through chord/note priority) is
// the default; both at once is a deliberate choice.
enum Mode { chordsAndMelody = 0, chordsOnly, melodyOnly, modeCount };
// What is written: chords, a melody, or both.
inline const char* modeName(int m) noexcept
{
    static constexpr const char* names[modeCount] = { "Chords + melody together", "Chords", "Melody" };
    return m >= 0 && m < modeCount ? names[m] : "?";
}
// Who plays the chords. AUTO = the genre's own band leader.
enum Performer { performerAuto = 0, guitar, keys, synth, strings, ukulele, banjo, mandolin, oud, piano, performerCount };   // v0.9.8: + 4 players; v0.10.0: + piano
// What the PLAYER list says.
inline const char* performerName(int p) noexcept
{
    static constexpr const char* names[performerCount] = { "Genre default", "Guitar", "Keys (EP / organ / clav)", "Synth", "Strings / harp",
                                                           "Ukulele", "Banjo", "Mandolin", "Oud", "Piano" };
    return p >= 0 && p < performerCount ? names[p] : "?";
}

// ---- genre tables ----------------------------------------------------------
struct Progression { const char* chords; int scale; int perBar; const char* name; };
// Which rhythms one kind of player uses in a genre.
struct Plan { const char* main; const char* variation; const char* fill; int grid; int voicing; };
// Everything about one of the older genres. (The newer ones: PnordeGenreBook::Page.)
struct Profile
{
    std::array<Progression, 6> progressions;   // nullptr chords = unused slot
    std::array<Plan, 4> plans;                  // guitar, keys, synth, strings
    int defaultPerformer;                       // a Performer
    int swing;                                  // STRUM swing, 0 or 50..75
    int chordVelocity;
    // Harmony colour: 0 keep triads, 1 V->V7 only, 2 7ths everywhere (funk: dominant)
    int sevenths;
    bool dominantFlavour;                       // majors become 7 (funk / blues)
    Mask level1, level2Dom, level2Minor, level2Major, level3Dom; // tension palette
    std::array<const char*, 3> rhythms;         // melody onsets per bar, 16 x 1/16
    int melodyGate, melodyLow, melodyHigh;      // % gate, range in semitones from key
    int slide;                                  // % chance of a slide on a step-wise note
    const char* description;
};

namespace detail
{
using E = PnordeChordExtensions::Tension;
// Short names for the colour notes, so that the tables below stay readable.
constexpr Mask b(E t) noexcept { return PnordeChordExtensions::bit(t); }
constexpr Mask n9 = b(E::Nine), n11 = b(E::Eleven), s11 = b(E::Sharp11), n13 = b(E::Thirteen),
               f9 = b(E::Flat9), s9 = b(E::Sharp9), f13 = b(E::Flat13);
// Voicing kinds (see PnordeAdvancedVoicings::Kind). 0 = inversion + voice-leading.
namespace V = PnordeAdvancedVoicings;
constexpr int vInv = 0, vShell = V::Shell, vRootA = V::RootlessA, vRootB = V::RootlessB, vDrop2 = V::Drop2,
              vWide = V::Wide, vDrop24 = V::Drop2And4, vQuartal = V::Quartal, vSoWhat = V::SoWhat,
              vComp = V::GuitarComp, vGShell = V::GuitarShell, vUke = V::Ukulele, vOrgan = V::OrganBlock;
}

// v0.9.4 EXPRESS preset per genre (0 OFF, 1 STRING SWELL, 2 AMBIENT BLOOM,
// 3 SHIMMER KEYS, 4 DRIFTING PAD, 5 TRANCE GATE, 6 WOBBLE STACK).
inline int expressPreset(int genre) noexcept
{
    if (PnordeGenreBook::has(genre)) return PnordeGenreBook::page(genre).express;
    static constexpr int table[tableGenres] = {
        0, 3, 0, 3, 0, 5, 4, 3, 3, 1,     // Funk J-Pop Metal HipHop Jazz EDM Techno House Math Classical
        0, 3, 0, 1, 0, 0, 0, 0,           // Pop R&B Rock Soul Bossa Flamenco Afro-Cuban Highlife
        1, 2, 0, 1,                       // Orchestral Cinematic Blues Gospel
        0, 1, 4,                          // v0.9.9 J-Rock Disco Prog Rock
        1, 0, 0, 4 };                     // v0.10.0 Ballad Post-Punk Ska Psychedelic
    return table[static_cast<size_t>(std::clamp(genre, 0, tableGenres - 1))];
}

// The table of the older genres.
inline const Profile& profile(int genre) noexcept
{
    using namespace detail;
    if (PnordeGenreBook::has(genre))
    {   // v0.12.0: the page of the book, in the form this file works with
        static const auto book = []
        {
            const auto name = [](const char* list, int n) { static std::list<std::string> kept; kept.push_back(PnordeFlow::pickName(list, n)); return kept.back().c_str(); };
            std::array<Profile, PnordeGenreBook::count> all {};
            for (size_t i = 0; i < all.size(); ++i)
            {
                const auto& from = PnordeGenreBook::pages()[i];
                auto& to = all[i];
                for (size_t k = 0; k < 6; ++k) to.progressions[k] = { from.progressions[k].chords, from.progressions[k].scale, from.progressions[k].perBar, from.progressions[k].name };
                for (size_t k = 0; k < 4; ++k) to.plans[k] = { name(from.picks[k], 0), name(from.picks[k], 1), name(from.picks[k], 2), 0, from.voicing[k] };
                to.defaultPerformer = from.player; to.swing = from.swing; to.chordVelocity = from.velocity;
                to.sevenths = from.sevenths; to.dominantFlavour = false;
                to.level1 = from.colours[0]; to.level2Dom = from.colours[1]; to.level2Minor = from.colours[2]; to.level2Major = from.colours[3]; to.level3Dom = from.colours[4];
                to.rhythms = from.tune; to.melodyGate = from.gate; to.melodyLow = from.low; to.melodyHigh = from.high; to.slide = from.slide;
                to.description = from.say;
            }
            return all;
        }();
        return book[static_cast<size_t>(genre - PnordeGenreBook::first)];
    }
    static const std::array<Profile, tableGenres> table {{
        // FUNK: one- and two-chord dominant vamps, 9ths/13ths, #9 stabs; 16th scratch.
        { {{ {"i7(9) - IV7(9) -", 3, 1, "Dorian vamp"},
             {"I7(9) - IV7(9) I7", 12, 1, "James Brown I-IV"},
             {"i7 i7 i7 bVII7(9)", 3, 1, "one-chord jam + turn"},
             {"I7(#9) - IV7(13) V7(9)", 12, 1, "blues-funk"},
             {"i7(11) bIII7 IV7(9) V7sus4", 3, 1, "minor groove"}, {nullptr, 0, 0, nullptr} }},
          {{ {"FUNK", "FUNK24", "DRIVE", 0, vComp}, {"FUNK", "HOUSE", "BLOCK 4", 0, vRootA},
             {"FUNK24", "ARP UD", "ARP PED", 0, vDrop2}, {"FUNK24", "SKA", "HARP", 0, vDrop24} }},
          guitar, 0, 100, 2, true, n9, n13, n11, n9, s9,
          {{"x..x..x...x.x...", "..x.x..x.x..x...", "x.xx...x..x.x.x."}}, 42, 0, 12, 0,
          "16th scratch guitar on dominant 9th/13th vamps; I7-IV7 and Dorian i7-IV7." },
        // J-POP: royal road (IVmaj7-V7-iii7-vi), marusa (IVmaj7-III7-vi7-v7-I7), canon bass.
        { {{ {"IVmaj7 V7 iii7 vi7", 1, 1, "royal road (Ouji)"},
             {"IVmaj7 III7 vi7 v7 I7", 1, 1, "marusa (Just the two of us)"},
             {"I V/VII vi7 I/V IV iii7 ii7 V7sus4", 1, 2, "canon descent"},
             {"vi7 IVmaj7 V7 Imaj7", 1, 1, "anime chorus lift"},
             {"IVmaj7 V7 iii7 vi7 ii7 V7sus4 Imaj7 Imaj7", 1, 1, "royal road to tonic"}, {nullptr, 0, 0, nullptr} }},
          {{ {"POP", "DRIVE", "8THS", 0, vComp}, {"PULSE", "ROLL", "BLOCK 4", 0, vInv},
             {"ARP UP", "ARP UD2", "GLISS", 0, vWide}, {"HARP", "HARP UD", "GLISS", 0, vDrop24} }},
          piano, 0, 92, 1, false, n9, n13, n11, n9, f9,
          {{"x.x.x.x.x..xx...", "x..x..x.x.x.x...", "..x.x.x.x.x.x.x."}}, 78, 0, 16, 6,
          "Royal road and marusa progressions with 7ths; pop piano / bright strum." },
        // METAL: power chords on i-bVI-bVII and Phrygian i-bII; chugs and gallops.
        { {{ {"I5 I5 bVI5 bVII5", 2, 1, "aeolian riff"},
             {"I5 bII5 I5 bVII5", 4, 1, "phrygian"},
             {"I5 bIII5 bVII5 bVI5", 2, 1, "power descent"},
             {"I5 - bV5 IV5", 6, 1, "tritone grind"},
             {"i bVI bIII bVII", 2, 1, "epic minor"}, {nullptr, 0, 0, nullptr} }},
          {{ {"CHUG", "GALLOP", "SYNCHUG", 0, vComp}, {"BLOCK 4", "TREM", "ROLL", 0, vInv},
             {"ARP PED", "ARP 2OC", "CHUG", 0, vWide}, {"TREM", "BLOCK 4", "CASCADE", 0, vWide} }},
          guitar, 0, 116, 0, false, 0, 0, 0, 0, 0,
          {{"x...x...x...x.x.", "x.x.x...x.x.x...", "x.......x...x..."}}, 70, -2, 12, 0,
          "Palm-muted power chords: chug, gallop and syncopated chug; Aeolian/Phrygian riffs." },
        // HIP HOP: 2-4 bar minor-7/9 loops, lofi ii-V-I with soft swing.
        { {{ {"i7(9) - iv7(9) -", 2, 1, "minor loop"},
             {"bVImaj7 bVII7 i7 i7", 2, 1, "boom-bap soul loop"},
             {"ii7(9) V7(13) Imaj7(9) VI7(b9)", 1, 1, "lofi ii-V-I"},
             {"i7 bIIImaj7 iv7 v7", 2, 1, "dusty minor"},
             {"IVmaj7(9) iii7 vi7(9) -", 1, 1, "neo loop"}, {nullptr, 0, 0, nullptr} }},
          {{ {"SLOWDN", "DOWN", "UP", 0, vComp}, {"BLOCK", "ROLL", "BLOCK 4", 0, vRootA},
             {"BLOCK", "ARP DN", "ARP UD", 0, vDrop2}, {"ROLL", "HARP", "CASCADE", 0, vDrop24} }},
          keys, 58, 84, 2, false, n9, n13, n11, n9, f9,
          {{"x....x....x.x...", "..x...x...x..x..", "x..x......x....."}}, 55, 0, 12, 0,
          "Swung, sparse sample-style loops: minor 7/9 chords held or rolled." },
        // JAZZ: ii-V-I, rhythm changes, minor ii-V, tritone subs; rootless + drop 2.
        { {{ {"ii7 V7 Imaj7 Imaj7", 1, 1, "ii-V-I"},
             {"Imaj7 vi7 ii7 V7", 1, 2, "rhythm changes A"},
             {"iih7 V7(b9) i6 i6", 11, 1, "minor ii-V-i"},
             {"ii7 bII7 Imaj7 VI7(b9)", 1, 1, "tritone sub"},
             {"iii7 VI7 ii7 V7 Imaj7 - ii7 V7", 1, 1, "turnaround"},
             {"i7 - - - bii7 - i7 -", 3, 1, "modal (Dorian)"} }},
          {{ {"4 BAR", "CHARL", "BLOCK 4", 0, vGShell}, {"CHARL", "STRIDE", "BLOCK 4", 0, vRootA},
             {"ARP UD", "CHARL", "ROLL", 3, vDrop2}, {"HARP", "ROLL", "GLISS", 0, vDrop24} }},
          piano, 66, 82, 2, false, n9, n13, n11, n9 | s11, f9 | f13,
          {{"x.x.x.x...x.x...", "..x.x.x.x..x..x.", "x...x.x.x.x.x..."}}, 70, -3, 14, 0,
          "Swing comping: Freddie Green 4-to-the-bar, Charleston, rootless A/B keys." },
        // EDM: i-bVI-bIII-bVII anthems, sus chords, 16th arps and pulse.
        { {{ {"i bVI bIII bVII", 2, 1, "anthem"},
             {"i bVII bVI bVII", 2, 1, "festival"},
             {"bVI bVII i i", 2, 1, "rising drop"},
             {"isus2 bVI bIII bVIIsus4", 2, 1, "sus anthem"},
             {"i v bVI bVII", 2, 1, "melancholy"}, {nullptr, 0, 0, nullptr} }},
          {{ {"8THS", "DRIVE", "UP", 0, vComp}, {"PULSE", "HOUSE", "TREM", 0, vInv},
             {"ARP UP", "ARP UD2", "ARP 2OC", 0, vWide}, {"HARP", "HARP UD", "GLISS", 0, vWide} }},
          synth, 0, 100, 0, false, n9, 0, n11, n9, 0,
          {{"x..x..x...x.x...", "x.x...x.x...x.x.", "x..x..x.x......."}}, 80, 0, 15, 10,
          "Big triads and sus chords with 16th arpeggios; pumping pulse on keys." },
        // TECHNO: one chord, dub stabs, minor 7/9/11.
        { {{ {"i7(9) - - -", 2, 1, "one-chord dub"},
             {"i7(9,11) - - bVII(9)", 3, 1, "dub turn"},
             {"i7(9) - bII(9) -", 4, 1, "phrygian stab"},
             {"i7(11) - iv7(9) -", 3, 1, "deep minor"}, {nullptr, 0, 0, nullptr}, {nullptr, 0, 0, nullptr} }},
          {{ {"DUB", "SKA", "FUNK24", 0, vComp}, {"DUB", "HOUSE", "TREM", 0, vQuartal},
             {"DUB", "ARP PED", "ARP RND", 0, vQuartal}, {"DUB", "TREM", "CASCADE", 0, vQuartal} }},
          synth, 0, 88, 2, false, n9, 0, n11, n9, 0,
          {{"x.......x.......", "..x...x...x...x.", "x...........x..."}}, 40, -2, 10, 0,
          "Dub-techno minor 9/11 stabs on off-16ths; quartal pads; one-chord hypnosis." },
        // HOUSE: off-beat piano stabs; min9 and ii9-V13.
        { {{ {"i7(9) - iv7(9) -", 3, 1, "deep house"},
             {"ii7(9) V7(13) Imaj7(9) -", 1, 1, "garage ii-V"},
             {"vi7(9) ii7(9) V7sus4 Imaj7(9)", 1, 1, "classic piano house"},
             {"i7(9) bVImaj7 bVII6 i7", 2, 1, "soulful minor"},
             {"IVmaj7(9) iii7 ii7(9) Imaj7(9)", 1, 1, "descending"}, {nullptr, 0, 0, nullptr} }},
          {{ {"SKA", "FUNK", "8THS", 0, vComp}, {"HOUSE", "PULSE", "BLOCK 4", 0, vRootA},
             {"HOUSE", "ARP UP", "ARP 2OC", 0, vDrop2}, {"HOUSE", "HARP", "GLISS", 0, vDrop24} }},
          keys, 0, 96, 2, false, n9, n13, n11, n9, 0,
          {{"..x...x...x...x.", "x..x..x...x.....", "x.x...x..x..x..."}}, 50, 0, 12, 0,
          "Off-beat house piano stabs on min9 / ii9-V13 changes." },
        // MATH ROCK: maj7/add9 colours, tapped odd groupings over 4/4.
        { {{ {"Imaj7(9) IVmaj7(#11) vi7(9) V(9)", 22, 1, "Lydian sparkle"},
             {"IVmaj7 V7sus4 iii7 vi7(9)", 1, 1, "midwest emo"},
             {"vi7(9) IVmaj7(9) I(9) V(9)", 1, 1, "twinkle"},
             {"Imaj7(9) iii7 IVmaj7(#11) iv6", 1, 1, "borrowed iv"},
             {nullptr, 0, 0, nullptr}, {nullptr, 0, 0, nullptr} }},
          {{ {"MATH7", "MATH5", "PIMAMI", 0, vComp}, {"MATH5", "ARP UD", "ROLL", 0, vWide},
             {"MATH7", "ARP UD2", "ARP DU", 0, vWide}, {"HARP UD", "MATH5", "GLISS", 0, vWide} }},
          guitar, 0, 90, 2, false, n9, 0, n11, n9 | s11, 0,
          {{"x..x..x..x..x.x.", "x.x.x..x.x.x..x.", "x...x..x..x.x..."}}, 60, 0, 17, 0,
          "Tapped 7- and 5-note figures drifting over the bar; maj7(9)/#11 colours." },
        // CLASSICAL: cadences and functional harmony; Alberti / arpeggios; voice leading.
        { {{ {"I IV V7 I", 1, 1, "authentic cadence"},
             {"I vi ii/IV V7", 1, 1, "pre-dominant"},
             {"I V vi iii IV I IV V", 1, 2, "canon"},
             {"i iv V7 i", 9, 1, "minor cadence"},
             {"I IV viio iii vi ii V7 I", 1, 2, "circle of fifths"},
             {"I I/III IV V7", 1, 1, "rising bass"} }},
          {{ {"PIMA", "PIMAMI", "SLOWDN", 0, vComp}, {"ALBERTI", "ROLL", "BLOCK", 0, vInv},
             {"ARP UD", "ALBERTI", "ARP UP", 0, vInv}, {"HARP", "HARP UD", "HARPBAS", 0, vInv} }},
          keys, 0, 80, 1, false, 0, 0, 0, 0, 0,
          {{"x...x...x...x...", "x.x.x.x.x.x.x.x.", "x.......x...x.x."}}, 85, 0, 14, 0,
          "Functional cadences voiced smoothly; Alberti bass, arpeggios, harp." },
        // POP: axis progressions, 50s, add9 colours.
        { {{ {"I V vi IV", 1, 1, "axis"},
             {"vi IV I V", 1, 1, "axis (minor start)"},
             {"I vi IV V", 1, 1, "50s doo-wop"},
             {"IV I V vi", 1, 1, "lift"},
             {"I V/VII vi IV", 1, 1, "walk-down"}, {nullptr, 0, 0, nullptr} }},
          {{ {"POP", "FOLK", "DRIVE", 0, vComp}, {"PULSE", "BALLAD", "ROLL", 0, vInv},
             {"ARP UP", "PULSE", "ARP UD", 0, vWide}, {"HARP", "HARP UD", "GLISS", 0, vDrop24} }},
          guitar, 0, 92, 0, false, n9, 0, n11, n9, 0,
          {{"x.x...x.x.x.....", "..x.x.x...x.x...", "x...x.x.x...x..."}}, 75, 0, 14, 0,
          "Axis / 50s progressions with strummed pop guitar or pulsing piano." },
        // R&B: ii9-V13, borrowed iv, maj9 descents; swung rolled keys.
        { {{ {"ii7(9) V7(13) Imaj7(9) vi7(9)", 1, 1, "smooth ii-V"},
             {"IVmaj7(9) iv6 Imaj7 vi7", 1, 1, "borrowed iv"},
             {"IVmaj7(9) iii7(9) ii7(9) Imaj7(9)", 1, 1, "neo-soul descent"},
             {"vi7(9) ii7(9) V7(13) Imaj7(9)", 1, 1, "circle"},
             {"i7(9) iv7(9) bVII7(13) bIIImaj7(9)", 2, 1, "minor R&B"}, {nullptr, 0, 0, nullptr} }},
          {{ {"BALLAD", "PIMA", "SLOWDN", 0, vComp}, {"ROLL", "BALLAD", "BLOCK 4", 0, vRootB},
             {"ROLL", "ARP UD", "ARP DN", 0, vDrop2}, {"HARP", "ROLL", "GLISS", 0, vDrop24} }},
          keys, 58, 80, 2, false, n9, n13, n11, n9, f9,
          {{"x..x.xx...x..x..", "...x.x.x..x.x...", "x....x.x.x.x...."}}, 72, 0, 14, 22,
          "Extended maj9/min9/13 chords, rolled keys, gentle swing and slides." },
        // ROCK: mixolydian I-bVII-IV, power-ish drive, Hendrix #9 at full colour.
        { {{ {"I bVII IV I", 12, 1, "mixolydian"},
             {"I IV V IV", 1, 1, "three-chord"},
             {"I bIII IV I", 6, 1, "blues rock"},
             {"i bVI bVII i", 2, 1, "minor rock"},
             {"I V vi IV", 1, 1, "arena"}, {nullptr, 0, 0, nullptr} }},
          {{ {"8 DOWN", "DRIVE", "8THS", 0, vComp}, {"BLOCK 4", "PULSE", "TREM", 0, vInv},
             {"ARP 2OC", "PULSE", "ARP UP", 0, vWide}, {"TREM", "BLOCK 4", "CASCADE", 0, vWide} }},
          guitar, 0, 108, 0, false, n9, 0, 0, n9, s9,
          {{"x.x.x...x.x.x...", "x...x.x.x...x.x.", "x.x...x.x...x..."}}, 72, 0, 12, 0,
          "Driving eighth-note downstrokes over I-bVII-IV and three-chord rock." },
        // SOUL: gospel I-IV, minor iv, slash chords, Cropper stabs on 2 & 4.
        { {{ {"I IV/I I IV/I", 1, 1, "gospel plagal"},
             {"I vi ii V7", 1, 1, "I-vi-ii-V"},
             {"I I7 IV iv", 1, 1, "gospel minor iv"},
             {"IV/V Imaj7 IV/V Imaj7", 1, 1, "slash-chord soul"},
             {"Imaj7 iii7 IV V7sus4", 1, 1, "Motown lift"}, {nullptr, 0, 0, nullptr} }},
          {{ {"FUNK24", "SHUFFLE", "UP", 0, vComp}, {"BLOCK 4", "ROLL", "CHARL", 0, vOrgan},
             {"ROLL", "ARP UD", "BLOCK 4", 0, vDrop2}, {"HARP", "ROLL", "GLISS", 0, vDrop24} }},
          keys, 0, 92, 1, false, n9, n13, n11, n9, s9,
          {{"x..x..x.x.......", "..x.x.x.x..x....", "x...x..xx...x..."}}, 70, 0, 14, 12,
          "Gospel organ blocks, slash chords and 2 & 4 guitar stabs." },
        // BOSSA NOVA: 2-bar batida, maj7(9) and shell voicings, ii-V with b9.
        { {{ {"Imaj7(9) - II7(13) -", 1, 1, "bossa I-II7"},
             {"ii7(9) V7(b9) Imaj7(9) VI7(b9)", 1, 1, "bossa ii-V"},
             {"Imaj7 bIIo7 ii7 V7", 1, 1, "chromatic diminished"},
             {"i6 - iih7 V7(b9)", 11, 1, "minor bossa"}, {nullptr, 0, 0, nullptr}, {nullptr, 0, 0, nullptr} }},
          {{ {"BOSSA", "SAMBA", "BLOCK", 0, vGShell}, {"BOSSA", "ROLL", "BLOCK", 0, vRootA},
             {"BOSSA", "ARP UD", "ROLL", 0, vDrop2}, {"HARP", "BOSSA", "GLISS", 0, vDrop24} }},
          guitar, 0, 78, 2, false, n9, n13, n11, n9, f9,
          {{"x..x..x...x..x..", "..x..x..x..x..x.", "x..x..x..x......"}}, 75, 0, 14, 0,
          "Brazilian batida on maj7(9) / ii-V(b9); guitar shell voicings." },
        // FLAMENCO: Andalusian cadence and Phrygian-dominant I-bII; rasgueado.
        { {{ {"i bVII bVI V7", 9, 1, "Andalusian cadence"},
             {"I bII bIII bII", 30, 1, "Phrygian cadence (por arriba)"},
             {"iv bIII bII I", 30, 1, "cadence home"},
             {"I bII I bII", 30, 1, "Phrygian vamp"}, {nullptr, 0, 0, nullptr}, {nullptr, 0, 0, nullptr} }},
          {{ {"RASG", "RUMBA", "SLOWDN", 0, vComp}, {"ROLL", "TREM", "BLOCK", 0, vInv},
             {"ARP UD", "ROLL", "CASCADE", 0, vWide}, {"HARP", "CASCADE", "GLISS", 0, vWide} }},
          guitar, 0, 104, 1, false, 0, 0, 0, 0, f9,
          {{"x..x..x..x.x.x..", "xxx.x...x...x...", "x.x.x...x..x...."}}, 68, 0, 13, 0,
          "Andalusian and Phrygian cadences with rasgueado and rumba strums." },
        // AFRO-CUBAN: son / salsa I-IV-V; piano montuno locked to clave.
        { {{ {"I IV V7 IV", 1, 2, "son montuno"},
             {"ii7 V7 ii7 V7", 1, 2, "salsa vamp"},
             {"i iv V7 iv", 9, 2, "minor montuno"},
             {"I V7 V7 I", 1, 1, "guajira"}, {nullptr, 0, 0, nullptr}, {nullptr, 0, 0, nullptr} }},
          {{ {"TRESIL", "CLAVE", "MONTUNO", 0, vComp}, {"MONTUNO", "BLOCK 4", "ROLL", 0, vInv},
             {"MONTUNO", "ARP UD", "TRESIL", 0, vInv}, {"MONTUNO", "HARP", "GLISS", 0, vDrop24} }},
          keys, 0, 96, 1, false, 0, 0, 0, 0, 0,
          {{"..x..x..x...x.x.", "x..x..x...x.x...", "x..x...x..x.x..."}}, 58, 0, 12, 0,
          "Clave-locked piano montuno and tresillo guitar over son changes." },
        // HIGHLIFE: bright I-IV-V cycles with interlocking picked guitar.
        { {{ {"I IV I V", 1, 1, "highlife"},
             {"I V IV V", 1, 1, "palm-wine"},
             {"I IV V IV", 1, 2, "soukous cycle"},
             {"vi IV I V", 1, 1, "Afropop"}, {nullptr, 0, 0, nullptr}, {nullptr, 0, 0, nullptr} }},
          {{ {"HILIFE", "SKA", "8THS", 0, vComp}, {"PULSE", "HOUSE", "ROLL", 0, vInv},
             {"HILIFE", "ARP UP", "ARP UD", 0, vWide}, {"HILIFE", "HARP", "GLISS", 0, vDrop24} }},
          guitar, 0, 92, 1, false, n9, 0, 0, n9, 0,
          {{"x.x..x.x.x..x.x.", "..x.x..x..x.x...", "x..x.x..x.x....."}}, 62, 0, 14, 0,
          "Interlocking single-string highlife picking on bright major cycles." },
        // ORCHESTRAL: functional cadences that BUILD: sustained -> pulsing 8ths -> tremolo.
        { {{ {"I IV/I I V/VII vi IV I/V V7", 1, 1, "symphonic cadence"},
             {"i bVI bIII bVII", 2, 1, "heroic minor"},
             {"I iii IV iv", 1, 1, "romantic minor iv"},
             {"i iv bVII bIII bVI iih7 V7 i", 9, 1, "circle of fifths (minor)"},
             {"I bVI IV V7", 1, 1, "chromatic mediant"},
             {"i - iv - bVI - V7 -", 9, 1, "slow minor build"} }},
          {{ {"PIMA", "8THS", "TREM", 0, vInv}, {"BLOCK", "PULSE", "TREM", 0, vInv},
             {"BLOCK", "8THS", "TREM", 0, vWide}, {"BLOCK", "8THS", "TREM", 0, vWide} }},
          strings, 0, 80, 1, false, 0, 0, 0, 0, 0,
          {{"x.......x...x...", "x...x...x.x.x...", "x.......x......."}}, 96, -3, 16, 0,
          "Strings that build: held chords, then pulsing 8ths, then tremolo; CC1/CC11 crescendos." },
        // CINEMATIC: chromatic mediants and minor epics over a driving string ostinato.
        { {{ {"i bVI bIII bVII", 2, 1, "epic trailer"},
             {"i III iv bVI", 2, 1, "chromatic mediant (major III)"},
             {"i bVI iv V", 9, 1, "dark heroic"},
             {"isus2 bVImaj7 bIIImaj7 bVII", 2, 1, "ambient epic"},
             {"i bII i bII", 4, 1, "phrygian ostinato"},
             {"I bVI I bVI", 1, 1, "major/minor shimmer"} }},
          {{ {"8 DOWN", "8THS", "TREM", 0, vComp}, {"PULSE", "8THS", "TREM", 0, vWide},
             {"8THS", "ARP UD2", "TREM", 0, vWide}, {"8THS", "PULSE", "TREM", 0, vWide} }},
          strings, 0, 86, 0, false, n9, 0, 0, n9, 0,
          {{"x.......x.......", "x.....x.....x...", "x...........x..."}}, 98, -2, 14, 0,
          "Driving string ostinati over i-bVI-bIII-bVII and chromatic mediants; builds to tremolo." },
        // BLUES: 8-bar and quick-change forms, dominant 7ths, triplet shuffle.
        { {{ {"I7 V7 IV7 IV7 I7 V7 I7 V7", 6, 1, "8-bar blues"},
             {"I7 IV7 I7 I7 IV7 IV7 I7 V7", 6, 1, "quick change"},
             {"i7 iv7 i7 i7 bVI7 V7 i7 V7", 6, 1, "minor blues"},
             {"I7 IV7 I7 VI7 ii7 V7 I7 V7", 6, 1, "jazz-blues turnaround"} ,
             {"I7 - IV7 - I7 V7 IV7 I7", 6, 1, "slow blues"}, {nullptr, 0, 0, nullptr} }},
          {{ {"SHUFFLE", "BOOGIE", "8 DOWN", 0, vComp}, {"BOOGIE", "SHUFFLE", "STRIDE", 0, vInv},
             {"BOOGIE", "ARP UD", "SHUFFLE", 0, vDrop2}, {"SHUFFLE", "ROLL", "GLISS", 0, vDrop24} }},
          guitar, 66, 96, 2, true, n9, n13, 0, n9, s9,
          {{"x..x..x.....x...", "..x.x.x...x..x..", "x.x.....x.x....."}}, 70, -3, 12, 30,
          "Triplet-shuffle dominant 7ths: 8-bar and quick-change blues, bends and slides." },
        // GOSPEL: plagal motion, passing diminished, slash chords; rolling keys.
        { {{ {"I IV/I I I7 IV #ivo7 I/V V7", 1, 1, "church walk-up"},
             {"IV iii7 vi7 ii7 V7sus4 V7 I -", 1, 1, "Sunday descent"},
             {"I vi7 ii7 IV/V", 1, 1, "praise loop"},
             {"I I7 IV iv6", 1, 1, "minor iv amen"},
             {"vi7 V/VII I IV", 1, 1, "walk-down"}, {nullptr, 0, 0, nullptr} }},
          {{ {"ROLL", "STRIDE", "BLOCK 4", 0, vComp}, {"ROLL", "BLOCK 4", "STRIDE", 0, vOrgan},
             {"ROLL", "ARP UD", "BLOCK 4", 0, vDrop2}, {"HARP", "ROLL", "GLISS", 0, vDrop24} }},
          keys, 60, 92, 2, false, n9, n13, n11, n9, s9,
          {{"x..x..x.x.......", "..x.x.x.x..x....", "x...x..xx...x..."}}, 74, 0, 14, 18,
          "Gospel organ and rolling piano: plagal I-IV, passing #ivo7, IV/V slash chords." },
        // v0.9.9 J-ROCK: royal road and minor anime-rock changes, overdriven cutting guitar, 16th piano.
        { {{ {"IV V iii vi", 1, 1, "royal road (rock)"},
             {"vi IV V I", 1, 1, "anime opening"},
             {"i bVI bVII i", 2, 1, "minor charge"},
             {"I V vi iii IV I IV V", 1, 2, "kanon rock"},
             {"i bVII bVI V", 9, 1, "visual-kei lament"},
             {"IVmaj7 V iii7 vi7", 1, 1, "royal road with 7ths"} }},
          {{ {"CUTTING", "DRIVE", "8THS", 0, vComp}, {"PIANO16", "PULSE", "ROLL", 0, vInv},
             {"ARP UP", "ARP UD2", "ARP 2OC", 0, vWide}, {"TREM", "BLOCK 4", "CASCADE", 0, vWide} }},
          guitar, 0, 112, 1, false, n9, 0, n11, n9, 0,
          {{"x.x.x.x.x.x.xx..", "x..x..x.x.x.x...", "..x.x.x.x..xx.x."}}, 74, 0, 16, 8,
          "Overdriven cutting guitar and fast 16th piano on royal-road and minor anime-rock changes." },
        // v0.9.9 DISCO: four-on-the-floor sevenths - minor vamps, Philly ii-V, string lifts.
        { {{ {"i7(9) - IV7(9) -", 3, 1, "minor disco vamp"},
             {"ii7(9) V7(13) Imaj7(9) vi7(9)", 1, 1, "Philly ii-V"},
             {"Imaj7 iii7 IVmaj7 V7sus4", 1, 1, "string-section lift"},
             {"i7 iv7 bVII7 bIIImaj7 bVImaj7 iih7 V7 -", 9, 2, "minor circle"},
             {"IVmaj7 V7 iii7 vi7", 1, 1, "nu-disco royal road"},
             {"Imaj7(9) - ii7(9) -", 1, 1, "two-chord groove"} }},
          {{ {"FUNK", "FUNK24", "8THS", 0, vComp}, {"HOUSE", "PULSE", "BLOCK 4", 0, vRootA},
             {"ARP 2OC", "ARP UP", "ARP UD", 0, vWide}, {"HARP", "HARP UD", "GLISS", 0, vDrop24} }},
          guitar, 0, 100, 2, false, n9, n13, n11, n9, 0,
          {{"x.x.x.x.x.x.x.x.", "..x...x...x...x.", "x..x..x...x.x..."}}, 60, 0, 14, 0,
          "16th chicken-scratch guitar, off-beat piano and octave synth over 7th-chord vamps; strings lift the chorus." },
        // v0.9.9 PROGRESSIVE ROCK: modal colours (Lydian, Phrygian, Dorian), mediants, long phrases.
        { {{ {"Imaj7 II I/III IVmaj7", 22, 1, "lydian float"},
             {"i bII bIII bII", 4, 1, "phrygian riff"},
             {"i bVII bVI bVII", 2, 1, "aeolian march"},
             {"I III IV iv", 1, 1, "chromatic mediant"},
             {"i bVII bVI bVII i bIII bVII IV", 3, 2, "dorian epic"},
             {"i bVII bVI V7 i bIII IV V", 9, 2, "symphonic minor"} }},
          {{ {"MATH7", "EMO", "MATH5", 0, vWide}, {"ALBERTI", "TREM", "ROLL", 0, vWide},
             {"ARP UD2", "ARP 2OC", "ARP UP", 0, vWide}, {"TREM", "BLOCK 4", "CASCADE", 0, vWide} }},
          keys, 0, 100, 1, false, n9, 0, n11, n9 | s11, 0,
          {{"x..x..x.x..x..x.", "x.x..x.x..x.x...", "x...x..x..x..x.."}}, 65, -3, 17, 10,
          "Organ, mellotron strings and odd-grouped guitar figures over modal and mediant changes; try 7/8, 5/4 or 9/8." },
        // v0.10.0 BALLAD: diatonic songs with walking slash basses and one borrowed chord.
        { {{ {"I V/VII vi I/V IV I/III ii7 V7sus4", 1, 2, "walk-down"},
             {"I iii IV iv", 1, 1, "borrowed minor iv"},
             {"vi IV I V/VII", 1, 1, "minor side"},
             {"IVmaj7 V/IV iii7 vi7", 1, 1, "pedal lift"},
             {"i i/bVII bVI V7", 9, 1, "minor descent"},
             {"I I+ I6 I7 IV iv I V7sus4", 1, 2, "rising inner line"} }},
          {{ {"PIMA", "BALLAD", "HALF", 0, vComp}, {"BALLAD", "ROLL", "BLOCK 4", 0, vInv},
             {"ARP UD", "ARP UP", "ARP DU", 0, vWide}, {"HARP", "ROLL", "GLISS", 0, vDrop24} }},
          piano, 0, 80, 1, false, n9, n13, n9, n9, 0,
          {{"x.....x.x...x...", "..x...x.x.......", "x...x...x...x.x."}}, 88, -3, 14, 12,
          "Piano ballad." },
        // v0.10.0 POST-PUNK: few chords, no 7ths, bass-led minor loops and open fifths.
        { {{ {"i bVI i bVII", 2, 1, "two-step minor"},
             {"i - bVII -", 2, 1, "one step down"},
             {"i v bVI iv", 2, 1, "cold minor"},
             {"I iii IV ii", 1, 1, "new-wave major"},
             {"i bII i bVII", 4, 1, "tense half step"}, {nullptr, 0, 0, nullptr} }},
          {{ {"8 DOWN", "8THS", "DRIVE", 0, vComp}, {"PULSE", "BLOCK 4", "TREM", 0, vInv},
             {"ARP PED", "ARP UP", "ARP UD", 0, vWide}, {"TREM", "BLOCK 4", "CASCADE", 0, vWide} }},
          guitar, 0, 98, 0, false, n9, 0, n9, n9, 0,
          {{"x...x...x...x...", "x.x...x.x.......", "....x.x...x.x..."}}, 70, -5, 9, 0,
          "Driving minor loops." },
        // v0.10.0 SKA: bright three-chord changes, off-beat upstrokes.
        { {{ {"I IV V IV", 1, 1, "three chords"},
             {"I vi ii7 V7", 1, 1, "skank turnaround"},
             {"I I7 IV V7", 1, 1, "lift to IV"},
             {"i bVII bVI V7", 9, 1, "minor descent"},
             {"vi V IV V", 1, 1, "third-wave"},
             {"I IV I V7", 12, 1, "rocksteady"} }},
          {{ {"SKA", "SKANK", "2SKANK", 0, vComp}, {"HOUSE", "PULSE", "BLOCK 4", 0, vInv},
             {"ARP UP", "ARP UD", "ARP DN", 0, vDrop2}, {"PIZZ", "SPICC", "MARC", 0, vDrop24} }},
          guitar, 0, 100, 1, false, n9, n13, n9, n9, 0,
          {{"x.x.x...x.x.x...", "..x...x...x.x...", "x...x.x.x...x.x."}}, 55, 0, 14, 0,
          "Off-beat upstrokes." },
        // v0.10.0 PSYCHEDELIC ROCK: drones, bVII and Lydian colours, chromatic mediants.
        { {{ {"I bVII IV I", 12, 1, "mixolydian loop"},
             {"I - bVII/I -", 12, 1, "drone"},
             {"Imaj7 II/I Imaj7 II/I", 22, 1, "lydian float"},
             {"i IV i IV", 3, 1, "dorian jam"},
             {"I bIII IV bVI", 1, 1, "sliding majors"},
             {"i bII i bII", 4, 1, "eastern half step"} }},
          {{ {"8THS", "PIMA", "DRIVE", 0, vComp}, {"PULSE", "TREM", "ROLL", 0, vInv},
             {"ARP UD2", "ARP RND", "ARP UD", 0, vWide}, {"HARP UD", "TREM", "GLISS", 0, vWide} }},
          keys, 0, 92, 0, false, n9, n9, n11, n9, s9,
          {{"x..x..x...x.....", "x.....x.x.x...x.", "x.x.x...x..x...."}}, 80, -5, 14, 25,
          "Organ drones and modal vamps." },
    }};
    return table[static_cast<size_t>(std::clamp(genre, 0, tableGenres - 1))];
}

// ---- Roman numeral parsing ---------------------------------------------------
struct ChordToken
{
    bool hold = false;     // '-': keep sounding the previous chord
    int degree = 0;        // semitones above the key
    int quality = 0;
    bool power = false;    // root + 5th (+ octave), no 3rd
    Mask tensions = 0;
    int bassDegree = -1;   // -1 none, else semitones above the key
    bool ok = false;
    int letter = 0;        // roman numeral 0..6 (I..VII): which scale step
    int bassLetter = -1;
};
namespace detail
{
// Reads "I" ... "VII" at the start of a word.
inline int romanValue(const std::string& s, size_t& i, bool& upper, int* letter = nullptr) noexcept
{
    static constexpr const char* numerals[] = { "VII", "III", "VI", "IV", "II", "V", "I" };
    static constexpr int degrees[] = { 11, 4, 9, 5, 2, 7, 0 };
    static constexpr int letters[] = { 6, 2, 5, 3, 1, 4, 0 };
    for (int n = 0; n < 7; ++n)
    {
        const std::string r = numerals[n];
        if (i + r.size() > s.size()) continue;
        bool match = true, allUpper = true, allLower = true;
        for (size_t k = 0; k < r.size(); ++k)
        {
            const char c = s[i + k];
            if (c == r[k]) allLower = false;
            else if (c == static_cast<char>(r[k] - 'A' + 'a')) allUpper = false;
            else { match = false; break; }
        }
        if (!match || !(allUpper || allLower)) continue;
        upper = allUpper;
        i += r.size();
        if (letter != nullptr) *letter = letters[n];
        return degrees[n];
    }
    return -1;
}
// Reads "b" and "#".
inline int accidental(const std::string& s, size_t& i) noexcept
{
    if (i < s.size() && s[i] == 'b') { ++i; return -1; }
    if (i < s.size() && s[i] == '#') { ++i; return 1; }
    return 0;
}
}
// One word ("ii7(9)") into a chord.
inline ChordToken parseToken(const std::string& token) noexcept
{
    ChordToken t;
    if (token == "-") { t.hold = true; t.ok = true; return t; }
    size_t i = 0;
    const int acc = detail::accidental(token, i);
    bool upper = true;
    const int base = detail::romanValue(token, i, upper, &t.letter);
    if (base < 0) return t;
    t.degree = (base + acc + 12) % 12;
    const auto rest = [&](const char* s) {
        const std::string w = s;
        if (token.compare(i, w.size(), w) == 0) { i += w.size(); return true; }
        return false;
    };
    if (rest("maj7")) t.quality = int(upper ? Q::Major7 : Q::MinorMajor7);
    else if (rest("7sus4")) t.quality = int(Q::Dominant7Sus4);
    else if (rest("sus2")) t.quality = int(Q::Sus2);
    else if (rest("sus4")) t.quality = int(Q::Sus4);
    else if (rest("o7")) t.quality = int(Q::Diminished7);
    else if (rest("o")) t.quality = int(Q::Diminished);
    else if (rest("h7")) t.quality = int(Q::HalfDiminished7);
    else if (rest("+")) t.quality = int(Q::Augmented);
    else if (rest("6")) t.quality = int(upper ? Q::Major6 : Q::Minor6);
    else if (rest("7")) t.quality = int(upper ? Q::Dominant7 : Q::Minor7);
    else if (rest("5")) { t.power = true; t.quality = int(Q::Major); }
    else t.quality = int(upper ? Q::Major : Q::Minor);
    if (i < token.size() && token[i] == '(')
    {
        const auto close = token.find(')', i);
        if (close == std::string::npos) return t;
        std::string list = token.substr(i + 1, close - i - 1);
        i = close + 1;
        size_t start = 0;
        while (start <= list.size())
        {
            auto comma = list.find(',', start);
            if (comma == std::string::npos) comma = list.size();
            const auto name = list.substr(start, comma - start);
            bool found = false;
            static constexpr const char* labels[] = { "b9", "9", "#9", "11", "#11", "b13", "13" };
            for (unsigned k = 0; k < 7; ++k)
                if (name == labels[k]) { t.tensions |= Mask(1) << k; found = true; }
            if (!found) return t;
            start = comma + 1;
        }
    }
    if (i < token.size() && token[i] == '/')
    {
        ++i;
        const int bassAcc = detail::accidental(token, i);
        bool bassUpper = true;
        const int bass = detail::romanValue(token, i, bassUpper, &t.bassLetter);
        if (bass < 0) return t;
        t.bassDegree = (bass + bassAcc + 12) % 12;
    }
    if (i != token.size()) return t;
    t.ok = t.power ? t.tensions == 0 : PnordeChordExtensions::valid(t.quality, t.tensions);
    return t;
}
// A line of such words into chords.
inline std::vector<ChordToken> parseProgression(const char* text)
{
    std::vector<ChordToken> out;
    if (text == nullptr) return out;
    std::string s = text, word;
    s += ' ';
    for (char c : s)
    {
        if (c == ' ') { if (!word.empty()) out.push_back(parseToken(word)); word.clear(); }
        else word += c;
    }
    return out;
}
// ---- v0.9.6 more progressions per genre, tagged by song section -------------------
// The name starts with the section it suits (VERSE / CHORUS / BRIDGE / TURN /
// LOOP / ...). They follow the 6 classics in each genre's HARMONY list.
inline const std::vector<Progression>& extras(int genre)
{
    if (PnordeGenreBook::has(genre))
    {
        static const auto book = []
        {
            std::array<std::vector<Progression>, PnordeGenreBook::count> all;
            for (size_t i = 0; i < all.size(); ++i)
                for (const auto& s : PnordeGenreBook::pages()[i].more) all[i].push_back({ s.chords, s.scale, s.perBar, s.name });
            return all;
        }();
        return book[static_cast<size_t>(genre - PnordeGenreBook::first)];
    }
    static const std::array<std::vector<Progression>, tableGenres> table {{
        { // Funk
          {"i7(9) - - IV7(9)", 3, 1, "VERSE: one-chord pocket"},
          {"I7(9) bVII7(9) IV7(9) I7(9)", 12, 1, "CHORUS: mixolydian lift"},
          {"ii7(9) V7(13) Imaj7(9) VI7(#9)", 1, 1, "BRIDGE: disco ii-V"},
          {"i7 IV7 i7 IV7 bVI7 bVII7(9) i7 -", 3, 2, "LOOP: two-bar dorian push"},
          {"I7(#9) - bIII7 IV7(9)", 12, 1, "VERSE: rock-funk #9"},
          {"iv7(9) - V7(#9) -", 2, 1, "TURN: minor turnaround"},
          {"Imaj7(9) iii7 vi7(9) II7(9)", 1, 1, "CHORUS: disco-funk major"},
          {"i7(11) - bVII7 - bVI7 - V7(#9) -", 2, 2, "OUTRO: descending minor"} },
        { // J-Pop
          {"IVmaj7 V7 iii7 vi", 1, 1, "CHORUS: royal road"},
          {"vi IV V I", 1, 1, "VERSE: vi-IV-V-I"},
          {"I V/VII vi iii/V IV I/III ii V", 1, 2, "VERSE: canon bass walk"},
          {"IV V iii vi ii V I -", 1, 2, "CHORUS: anime climb"},
          {"vi IV I V", 1, 1, "LOOP: minor-start axis"},
          {"IVmaj7 III7 vi7 - ii7 V7sus4 Imaj7 -", 1, 2, "BRIDGE: secondary III7"},
          {"bVImaj7 bVII7 Imaj7 -", 1, 1, "OUTRO: bVI-bVII-I lift"},
          {"ii7 V7 iii7 vi7", 1, 1, "TURN: city-pop pair"} },
        { // Metal
          {"I5 bII5 I5 bVII5", 4, 1, "VERSE: phrygian chug"},
          {"I5 bVI5 bVII5 I5", 2, 1, "CHORUS: aeolian anthem"},
          {"I5 - bV5 -", 2, 1, "BRIDGE: tritone doom"},
          {"I5 bIII5 IV5 bVI5", 2, 1, "VERSE: gallop riff"},
          {"i bVI bIII bVII", 2, 1, "CHORUS: melodic metal"},
          {"I5 bII5 bIII5 bII5", 4, 1, "LOOP: phrygian climb"},
          {"i - V7 -", 9, 1, "BRIDGE: neoclassical harmonic minor"},
          {"I5 bVII5 bVI5 V5", 2, 1, "OUTRO: descending riff"} },
        { // Hip Hop
          {"i7(9) - iv7(9) -", 2, 1, "VERSE: two-chord loop"},
          {"bVImaj7 - v7 -", 2, 1, "CHORUS: soul-sample pair"},
          {"Imaj7(9) - vi7(9) -", 1, 1, "LOOP: lo-fi major 7ths"},
          {"ii7(9) V7(13) Imaj7(9) vi7(9)", 1, 1, "VERSE: jazz-hop ii-V"},
          {"i7 bVII bVI V7", 2, 1, "CHORUS: minor descent"},
          {"iv7(9) bVII7(13) bIIImaj7 bVImaj7", 2, 1, "LOOP: neo-soul cycle"},
          {"i7(11) - bIIImaj7 bVII", 3, 1, "BRIDGE: dorian float"},
          {"Imaj7 III7 vi7 V7sus4", 1, 1, "TURN: boom-bap turnaround"} },
        { // Jazz
          {"Imaj7 vi7 ii7 V7 iii7 VI7 ii7 V7", 1, 2, "VERSE: rhythm changes A"},
          {"III7 - VI7 - II7 - V7 -", 1, 2, "BRIDGE: rhythm changes bridge"},
          {"iih7 V7(b9) i6 -", 2, 1, "TURN: minor ii-V-i"},
          {"Imaj7 #ivo7 ii7 V7", 1, 1, "VERSE: passing diminished"},
          {"iii7 VI7 ii7 V7", 1, 1, "TURN: iii-VI-ii-V"},
          {"Imaj7 bIIImaj7 bVImaj7 bIImaj7", 1, 1, "BRIDGE: falling major thirds"},
          {"ii7 bII7 Imaj7 -", 1, 1, "TURN: tritone sub ii-bII-I"},
          {"I7 IV7 I7 VI7 ii7 V7 I7 V7", 6, 2, "VERSE: jazz blues"} },
        { // EDM
          {"vi IV I V", 1, 1, "DROP: festival progression"},
          {"i bVI bIII bVII", 2, 1, "BUILD: epic minor"},
          {"i - bVI bVII", 2, 1, "BREAKDOWN: pad swell"},
          {"IV V vi -", 1, 1, "CHORUS: uplift"},
          {"i bVII bVI bVII", 2, 1, "DROP: trance anthem"},
          {"vi(9) IVmaj7 I(9) Vsus4", 1, 1, "BREAKDOWN: future-bass colours"},
          {"i v bVI bVII", 2, 1, "BUILD: minor v"},
          {"IV I V vi", 1, 1, "OUTRO: resolve"} },
        { // Techno
          {"i7 - - -", 3, 1, "LOOP: one-chord dub stab"},
          {"i - bII -", 4, 1, "LOOP: phrygian shift"},
          {"i7(9) - bVII7(9) -", 3, 1, "BREAKDOWN: dorian pad"},
          {"i bVI - -", 2, 1, "BUILD: dark lift"},
          {"isus2 - bVIsus2 -", 2, 1, "LOOP: hypnotic sus"},
          {"i7 - iv7 -", 2, 1, "VERSE: minor 7 stab"},
          {"i - - bVII", 2, 1, "TURN: late push"},
          {"i(9) - bIII(9) -", 2, 1, "BREAKDOWN: deep chords"} },
        { // House
          {"ii7(9) - V7(13) -", 1, 1, "LOOP: deep house ii-V"},
          {"i7(9) iv7(9) bVII7(9) bIIImaj7", 2, 1, "VERSE: Chicago minor"},
          {"Imaj7(9) - IVmaj7(9) -", 1, 1, "CHORUS: garage major 9ths"},
          {"vi7 ii7 V7sus4 Imaj7", 1, 1, "VERSE: piano house"},
          {"i7 - bVImaj7 bVII", 2, 1, "BREAKDOWN: string swell"},
          {"IVmaj7 iii7 ii7 Imaj7", 1, 1, "LOOP: falling sevenths"},
          {"i7(11) - iv7(9) -", 3, 1, "LOOP: dorian organ"},
          {"bVImaj7 bVII7 i7 -", 2, 1, "TURN: soulful lift"} },
        { // Math Rock
          {"Imaj7 IVmaj7(#11) vi7(9) V(9)", 1, 1, "VERSE: twinkly major 7ths"},
          {"IVmaj7(9) iii7 vi7(11) IVmaj7", 1, 1, "CHORUS: midwest emo"},
          {"Isus2 Vsus4 visus2 IVsus2", 1, 1, "LOOP: open-string sus"},
          {"ii7(11) Vsus4 Imaj7 IVmaj7(#11)", 1, 1, "VERSE: lydian float"},
          {"Imaj7 bVIImaj7 IVmaj7 -", 12, 1, "BRIDGE: mixolydian major 7ths"},
          {"vi7 IVmaj7 I(9) V/VII", 1, 1, "CHORUS: tapped descent"},
          {"I(9) iii7 IVmaj7 iv6", 1, 1, "OUTRO: minor iv"},
          {"IVmaj7 - V7sus4 -", 1, 1, "TURN: suspended pause"} },
        { // Classical
          {"I IV V I", 1, 1, "PHRASE: authentic cadence"},
          {"I vi ii V7", 1, 1, "PHRASE: predominant ii"},
          {"i iv V7 i", 9, 1, "PHRASE: minor cadence"},
          {"I V vi iii IV I IV V", 1, 2, "VERSE: canon"},
          {"I I/III IV V", 1, 1, "PHRASE: rising bass"},
          {"i iv6 V7 i", 9, 1, "PHRASE: minor iv6"},
          {"I ii/IV V7 I", 1, 1, "CADENCE: ii6-V7-I"},
          {"i bVI iv V7", 9, 1, "CADENCE: minor approach"} },
        { // Pop
          {"I V vi IV", 1, 1, "CHORUS: axis"},
          {"vi IV I V", 1, 1, "VERSE: minor-start axis"},
          {"I vi IV V", 1, 1, "VERSE: 50s doo-wop"},
          {"IV I V vi", 1, 1, "CHORUS: lift"},
          {"I V/VII vi IV", 1, 1, "PRE-CHORUS: bass walk-down"},
          {"ii IV I V", 1, 1, "BRIDGE: ii start"},
          {"I iii IV iv", 1, 1, "BRIDGE: minor iv"},
          {"IV V iii vi IV V I -", 1, 2, "PRE-CHORUS: climb"} },
        { // R&B
          {"IVmaj7(9) iii7 vi7(9) Imaj7", 1, 1, "VERSE: slow jam"},
          {"ii7(9) iii7 IVmaj7 V7sus4", 1, 1, "CHORUS: climb"},
          {"i7(9) iv7(9) bVII7(13) bIIImaj7", 2, 1, "VERSE: minor 9ths"},
          {"Imaj7 III7(b9) vi7 V7sus4", 1, 1, "TURN: III7 colour"},
          {"IVmaj7 bVII7(9) Imaj7 vi7", 1, 1, "BRIDGE: backdoor"},
          {"vi7(11) V7sus4 IVmaj7(9) iii7", 1, 1, "CHORUS: neo-soul descent"},
          {"ii7 V7(13) Imaj7(9) IV7(9)", 1, 1, "LOOP: 90s R&B"},
          {"Imaj7(9) iv7(9) Imaj7(9) iv7(9)", 1, 1, "OUTRO: minor iv glow"} },
        { // Rock
          {"I bVII IV I", 12, 1, "VERSE: mixolydian rock"},
          {"I IV V IV", 1, 1, "CHORUS: three-chord rock"},
          {"i bVII bVI bVII", 2, 1, "VERSE: aeolian rock"},
          {"I bIII IV I", 12, 1, "RIFF: blues-rock"},
          {"vi IV I V", 1, 1, "CHORUS: stadium"},
          {"I5 bVII5 IV5 I5", 12, 1, "RIFF: power chords"},
          {"IV V vi -", 1, 1, "BRIDGE: build"},
          {"I V vi iii IV I IV V", 1, 2, "OUTRO: ballad"} },
        { // Soul
          {"I vi IV V", 1, 1, "VERSE: 60s soul"},
          {"I IV/I I IV/I", 1, 1, "LOOP: gospel pedal"},
          {"Imaj7 vi7 ii7 V7", 1, 1, "CHORUS: Motown"},
          {"I iii IV V", 1, 1, "VERSE: Philly climb"},
          {"IV I/III ii7 I", 1, 1, "TURN: walk-down"},
          {"I7 IV7 I7 V7", 6, 1, "VERSE: Memphis blues-soul"},
          {"ii7 V7 I vi7", 1, 1, "BRIDGE: smooth ii-V"},
          {"IV iv I -", 1, 1, "OUTRO: minor plagal"} },
        { // Bossa
          {"Imaj7 II7 ii7 bII7", 1, 1, "VERSE: II7 - bII7 walk"},
          {"Imaj7 - II7(#11) -", 1, 1, "VERSE: lydian dominant"},
          {"ii7 V7(b9) Imaj7 VI7(b9)", 1, 1, "TURN: bossa turnaround"},
          {"i6 - iih7 V7(b9)", 2, 1, "VERSE: minor bossa"},
          {"IVmaj7 #ivh7 iii7 VI7(b13)", 1, 1, "BRIDGE: chromatic descent"},
          {"iii7 bIIIo7 ii7 bII7", 1, 1, "TURN: chromatic ii-V"},
          {"Imaj7(9) vi7(9) ii7(9) V7(13)", 1, 1, "LOOP: samba-cancao"},
          {"i7 iv7 bVII7 bIIImaj7", 2, 1, "CHORUS: minor cycle"} },
        { // Flamenco
          {"i bVII bVI V", 9, 1, "VERSE: Andalusian cadence"},
          {"i - bII -", 4, 1, "LOOP: phrygian falseta"},
          {"iv bIII bII I", 9, 1, "CHORUS: cadence onto I"},
          {"I bII I bII", 9, 1, "LOOP: por medio rocking"},
          {"bVI V bVI V", 9, 1, "TURN: alternating"},
          {"i iv V7 i", 9, 1, "VERSE: harmonic minor"},
          {"bII7 I - -", 9, 1, "CADENCE: bII7 to I"},
          {"I bII bIII bII", 4, 1, "RIFF: phrygian climb"} },
        { // Afro-Cuban
          {"I IV V IV", 1, 1, "MONTUNO: I-IV-V-IV"},
          {"ii7 V7 ii7 V7", 1, 1, "MONTUNO: ii-V vamp"},
          {"i iv V7 i", 9, 1, "MONTUNO: minor son"},
          {"I V7 I V7", 1, 1, "VERSE: tonic-dominant son"},
          {"i bVII bVI V7", 9, 1, "CHORUS: Andalusian salsa"},
          {"IV V7 I vi", 1, 1, "VERSE: bolero"},
          {"ii7 V7 Imaj7 VI7", 1, 1, "TURN: cha-cha turnaround"},
          {"i7 iv7 bVII7 bIIImaj7", 2, 1, "LOOP: descarga"} },
        { // Highlife
          {"I IV I V", 1, 1, "VERSE: palm-wine"},
          {"I V IV V", 1, 1, "CHORUS: guitar band"},
          {"I vi IV V", 1, 1, "VERSE: highlife ballad"},
          {"I IV V I", 1, 1, "LOOP: three-chord"},
          {"ii V I -", 1, 1, "TURN: ii-V-I"},
          {"I iii IV V", 1, 1, "CHORUS: rising"},
          {"I7 IV I V7", 12, 1, "VERSE: dance-band lean"},
          {"IV I V I", 1, 1, "OUTRO: plagal"} },
        { // Orchestral
          {"i bVI bIII bVII", 2, 1, "THEME: heroic minor"},
          {"I bVI bVII I", 1, 1, "FANFARE: bVI-bVII lift"},
          {"i iv bVI V", 9, 1, "THEME: minor drama"},
          {"I iii IV iv", 1, 1, "ADAGIO: minor iv"},
          {"I V/VII vi I/V IV I/III ii V", 1, 2, "ADAGIO: descending bass"},
          {"i bVII bVI V", 9, 1, "MARCH: lament bass"},
          {"I IV I/III V", 1, 1, "HYMN: chorale"},
          {"bVI bVII I -", 1, 1, "FINALE: triumphant"} },
        { // Cinematic
          {"i bVI bIII bVII", 2, 1, "THEME: epic"},
          {"i - bVI -", 2, 1, "TENSION: two-chord"},
          {"I III IV iv", 1, 1, "WONDER: chromatic mediant"},
          {"i bII - -", 4, 1, "DREAD: phrygian"},
          {"I bVI I bVI", 1, 1, "HEROIC: mediant shift"},
          {"vi IV I V", 1, 1, "EMOTIONAL: axis"},
          {"i iv bVI bVII", 2, 1, "BUILD: rising"},
          {"Imaj7 bIII bVII IV", 1, 1, "AMBIENT: modal mixture"} },
        { // Blues
          {"I7 IV7 I7 I7 IV7 IV7 I7 I7", 6, 1, "VERSE: 12-bar, first 8"},
          {"V7 IV7 I7 V7", 6, 1, "TURN: 12-bar ending"},
          {"I7 - IV7 -", 6, 1, "LOOP: quick change"},
          {"i7 iv7 i7 V7", 2, 1, "VERSE: minor blues"},
          {"I7 IV7 I7 VI7 ii7 V7 I7 V7", 6, 2, "VERSE: jazz blues 8"},
          {"I7 #ivo7 I7/V VI7", 6, 1, "TURN: gospel blues"},
          {"I7(9) - IV7(9) -", 6, 1, "LOOP: shuffle 9ths"},
          {"i7 bVI7 V7 i7", 2, 1, "OUTRO: minor turnaround"} },
        { // Gospel
          {"I IV/I I IV/I", 1, 1, "LOOP: church pedal"},
          {"I vi7 ii7 V7sus4", 1, 1, "VERSE: praise"},
          {"IV iv I vi7", 1, 1, "CHORUS: minor iv"},
          {"I I7 IV #ivo7", 1, 1, "TURN: 1-1-4-#4dim"},
          {"iii7 VI7 ii7 V7", 1, 1, "TURN: cycle"},
          {"IVmaj7 V7sus4 iii7 vi7", 1, 1, "CHORUS: shout"},
          {"ii7 V7(b9) Imaj7 IV7(9)", 1, 1, "VERSE: contemporary"},
          {"I/III IV V vi", 1, 1, "BRIDGE: climb"} },
        { // v0.9.9 J-Rock
          {"vi IV V I", 1, 1, "CHORUS: anime lift"},
          {"IV V iii vi IV V I -", 1, 2, "CHORUS: royal road to tonic"},
          {"i bVI bIII bVII", 2, 1, "VERSE: minor drive"},
          {"vi V IV V", 1, 1, "VERSE: pedal climb"},
          {"IV V vi -", 1, 1, "PRE: deceptive build"},
          {"bVI bVII I -", 1, 1, "FINALE: bVI-bVII-I"},
          {"i iv bVII bIII bVI iih7 V7 -", 9, 2, "BRIDGE: minor circle"},
          {"I III7 vi IV", 1, 1, "TURN: secondary dominant"} },
        { // v0.9.9 Disco
          {"i7(9) - - bVII7(9)", 3, 1, "VERSE: one-chord pocket"},
          {"IVmaj7(9) iii7 ii7(9) Imaj7(9)", 1, 1, "CHORUS: descending sevenths"},
          {"vi7 ii7 V7 Imaj7", 1, 1, "CHORUS: Philly cycle"},
          {"ii7 iii7 IVmaj7 V7sus4", 1, 1, "PRE: string climb"},
          {"i7 bVI7 bVII7 i7", 2, 1, "LOOP: minor strut"},
          {"Imaj7 VI7 ii7 V7", 1, 1, "TURN: I-VI-ii-V"},
          {"bVImaj7 bVII7 Imaj7 -", 1, 1, "BREAK: bVI-bVII lift"},
          {"ii7(9) - V7(13) -", 1, 1, "BRIDGE: ii-V vamp"} },
        { // v0.9.9 Progressive Rock
          {"I II IV I", 22, 1, "VERSE: lydian lift"},
          {"i bVI bVII i bVI bIII bVII -", 2, 2, "CHORUS: aeolian anthem"},
          {"i iv bVII bIII", 2, 1, "VERSE: circle"},
          {"I bVI bVII I", 1, 1, "FINALE: bVI-bVII-I"},
          {"i - bII -", 4, 1, "INTRO: phrygian drone"},
          {"IV V vi iii ii V7sus4 I -", 1, 2, "BRIDGE: long cadence"},
          {"i7 IV7 i7 bVII7", 3, 1, "JAM: dorian groove"},
          {"I bIII IV bVI", 1, 1, "TURN: chromatic mediants"} },
        { // v0.10.0 Ballad
          {"I V vi iii IV I IV V", 1, 2, "VERSE: canon walk"},
          {"vi V IV I/III ii7 I/III IV V7sus4", 1, 2, "PRE: bass climbs back"},
          {"I V/VII vi IV", 1, 1, "CHORUS: big four"},
          {"IV V iii vi", 1, 1, "BRIDGE: royal road"},
          {"I bVII IV iv", 1, 1, "BRIDGE: borrowed colours"},
          {"IVmaj7 iv6 Imaj7 VI7(b9)", 1, 1, "CHORUS: bittersweet"},
          {"i bVII/II bIII iv", 2, 1, "VERSE: minor climb"},
          {"IV iv I -", 1, 1, "OUTRO: minor plagal"} },
        { // v0.10.0 Post-Punk
          {"i bIII bVII IV", 3, 1, "VERSE: dorian drive"},
          {"bVI bVII i -", 2, 1, "CHORUS: lift to minor"},
          {"i iv i iv", 2, 1, "LOOP: two minors"},
          {"I ii IV I", 1, 1, "VERSE: jangle"},
          {"i bVII bVI bVII", 2, 1, "CHORUS: aeolian"},
          {"Isus2 IVsus2 Isus2 Vsus4", 1, 1, "VERSE: open strings"},
          {"i5 - bVI5 bVII5", 2, 1, "RIFF: bare fifths"},
          {"i i bVI V", 9, 1, "TURN: dark cadence"} },
        { // v0.10.0 Ska
          {"I V vi IV", 1, 1, "CHORUS: third wave"},
          {"i iv i V7", 9, 1, "VERSE: minor ska"},
          {"I ii7 I ii7", 1, 1, "LOOP: rocksteady sway"},
          {"IV I V I", 1, 1, "BRIDGE: singalong"},
          {"I VI7 ii7 V7", 1, 1, "TURN: jazz-school horns"},
          {"i bVII i V7", 9, 1, "RIFF: spy theme"},
          {"I bVII IV I", 12, 1, "VERSE: two-tone"},
          {"ii7 V7 I vi7", 1, 1, "BRIDGE: ii-V"} },
        { // v0.10.0 Psychedelic Rock
          {"I v IV I", 12, 1, "VERSE: soft fifth"},
          {"I II IV I", 22, 1, "CHORUS: raised fourth"},
          {"i bVII IV bVI", 3, 1, "VERSE: dorian drift"},
          {"I bVI I bVI", 1, 1, "LOOP: colour shift"},
          {"IV iv I I7", 1, 1, "BRIDGE: melting minor"},
          {"I7(#9) - IV7 -", 12, 1, "JAM: fuzz blues"},
          {"i i/bVII i/VI bVI", 2, 1, "VERSE: falling bass"},
          {"bVII IV I -", 12, 1, "OUTRO: double plagal"} },
    }};
    return table[static_cast<size_t>(std::clamp(genre, 0, tableGenres - 1))];
}

// ---- v0.9.6 each genre's players: register, how many notes, what they do ----------
struct Hands { int low, high, centre, maxNotes; const char* rule; };
// What the player's instrument can reach: lowest, highest and middle note, most notes at once.
inline Hands hands(int genre, int performer) noexcept
{
    if (performer == 5) return { 60, 81, 67, 4, "4 nylon strings, re-entrant G-C-E-A" };
    if (performer == 6) return { 50, 79, 64, 5, "5-string open G, thumb drone" };
    if (performer == 7) return { 55, 88, 67, 4, "4 paired courses, G3-E6" };
    if (performer == 8) return { 40, 72, 55, 3, "fretless oud: root, 5th, octave" };
    if (PnordeGenreBook::has(genre))
        for (const auto& r : PnordeGenreBook::page(genre).reach)
            if (r.player != 0 && r.player == performer) return { r.low, r.high, r.centre, r.maxNotes, r.rule };
    if (performer == piano)   // v0.10.0: centre = the middle of the right hand
        switch (genre)
        {
            case Jazz: case Bossa:           return { 33, 81, 63, 7, "piano: shell left, colours right" };
            case Gospel: case RnB:           return { 33, 84, 65, 8, "piano: full hands" };
            case House: case EDM: case AfroCuban: case Highlife: return { 36, 88, 69, 7, "piano: bright octaves" };
            case Metal: case PostPunk:       return { 33, 81, 62, 6, "piano: open fifths" };
            case Cinematic: case Orchestral: case Ballad: return { 33, 86, 66, 7, "piano: wide left hand" };
            case HipHop:                     return { 33, 79, 61, 6, "piano: dark and close" };
            default:                         return { 33, 86, 65, 7, "piano: two hands" };
        }
    Hands h = performer == 1 ? Hands { 40, 79, 58, 6, "6 strings, E2-G5" }
            : performer == 2 ? Hands { 36, 86, 60, 6, "two hands, C2-D6" }
            : performer == 3 ? Hands { 36, 96, 64, 6, "wide pad, C2-C7" }
                             : Hands { 36, 93, 62, 4, "4-part section, C2-A6" };
    switch (genre)
    {
        case Metal:
            if (performer == 1) h = { 40, 64, 50, 3, "low power chords, palm-muted" };
            if (performer == 2) h.maxNotes = 4;
            break;
        case Funk:
            if (performer == 1) h = { 52, 79, 64, 4, "high-neck 9th / 13th chops, 4 strings" };
            if (performer == 2) h = { 48, 84, 62, 4, "clavinet / Rhodes stabs, 4 notes" };
            break;
        case Jazz:
            if (performer == 1) h = { 45, 76, 57, 4, "3-4 note shells and grips" };
            if (performer == 2) h = { 45, 81, 60, 5, "rootless left hand, A2-A5" };
            if (performer == 4) h.maxNotes = 5;
            break;
        case Bossa:
            if (performer == 1) h = { 43, 72, 57, 4, "nylon: thumb bass + 3 fingers" };
            if (performer == 2) h.maxNotes = 5;
            break;
        case Classical:
        case Orchestral:
            if (performer == 4) h = { 36, 91, 60, 4, "SATB section, C2-G6" };
            if (performer == 2) h = { 36, 84, 60, 5, "piano, close upper voices" };
            break;
        case Cinematic:
            if (performer == 4) h = { 33, 96, 60, 6, "divisi strings, wide" };
            if (performer == 3) h = { 28, 96, 58, 6, "huge pad, sub to air" };
            break;
        case EDM:
            if (performer == 3) h = { 45, 93, 66, 6, "supersaw stack, A2-A6" };
            break;
        case Techno:
            if (performer == 3) h = { 45, 84, 60, 4, "dub stab, 4 notes" };
            break;
        case House:
            if (performer == 2) h = { 48, 84, 62, 5, "house piano stabs" };
            if (performer == 3) h = { 48, 84, 62, 4, "organ / pad stabs" };
            break;
        case Gospel:
            if (performer == 2) h = { 36, 88, 62, 7, "full two-hand gospel voicing" };
            break;
        case HipHop:
            if (performer == 2) h = { 45, 84, 60, 5, "lo-fi Rhodes, 5 notes" };
            break;
        case Rock:
            if (performer == 1) h = { 40, 72, 55, 5, "open and barre chords" };
            break;
        case Blues:
            if (performer == 1) h = { 40, 76, 55, 4, "dominant grips" };
            break;
        case RnB:
            if (performer == 2) h = { 45, 84, 62, 6, "neo-soul keys" };
            break;
        case Flamenco:
            if (performer == 1) h = { 40, 76, 54, 6, "open-position rasgueado" };
            break;
        case AfroCuban:
            if (performer == 2) h = { 48, 86, 64, 4, "montuno, octave-doubled" };
            break;
        case Highlife:
            if (performer == 1) h = { 52, 79, 64, 3, "high triads, interlocking" };
            break;
        case JRock:   // v0.9.9
            if (performer == 1) h = { 40, 76, 55, 5, "overdriven open and barre chords" };
            if (performer == 2) h = { 40, 88, 62, 6, "two-hand rock piano, C2-E6" };
            break;
        case Disco:
            if (performer == 1) h = { 52, 79, 64, 3, "high 3-string scratch chords" };
            if (performer == 2) h = { 48, 86, 64, 5, "Rhodes / string-machine stabs" };
            break;
        case ProgRock:
            if (performer == 2) h = { 36, 96, 60, 6, "organ + mellotron, wide" };
            if (performer == 3) h = { 36, 96, 60, 6, "analogue synth stack" };
            break;
        case Ballad:   // v0.10.0
            if (performer == 2) h = { 45, 84, 61, 5, "soft electric piano" };
            if (performer == 1) h = { 40, 76, 55, 5, "fingerpicked open chords" };
            break;
        case PostPunk:
            if (performer == 1) h = { 45, 79, 60, 4, "bright 4-string shapes" };
            if (performer == 2) h = { 48, 84, 64, 4, "combo organ" };
            break;
        case Ska:
            if (performer == 1) h = { 52, 79, 64, 4, "high upstrokes" };
            if (performer == 2) h = { 52, 84, 66, 4, "organ off-beats" };
            break;
        case PsychRock:
            if (performer == 2) h = { 36, 88, 60, 6, "organ, full chord over a pedal" };
            break;
        default: break;
    }
    return h;
}
// Keep a voicing within a player's note count: drop doubled notes first, then
// the 5th, then the note just above the bass (never the bass or the top).
inline void trimTo(PnordeChordBuilder::Chord& c, int rootPc, int maxNotes) noexcept
{
    while (c.count > std::max(2, maxNotes))
    {
        int drop = -1;
        for (int i = 1; i < c.count - 1 && drop < 0; ++i)
            for (int j = 0; j < c.count && drop < 0; ++j)
                if (j != i && ((c.notes[size_t(i)] - c.notes[size_t(j)]) % 12 + 12) % 12 == 0) drop = i;
        for (int i = 1; i < c.count - 1 && drop < 0; ++i)
            if (((c.notes[size_t(i)] - rootPc) % 12 + 12) % 12 == 7) drop = i;
        if (drop < 0) drop = 1;
        for (int i = drop; i < c.count - 1; ++i) c.notes[size_t(i)] = c.notes[size_t(i + 1)];
        --c.count;
    }
}

// Can this progression be read? The tests ask it for every line.
inline bool progressionValid(const Progression& p)
{
    if (p.chords == nullptr) return false;
    const auto tokens = parseProgression(p.chords);
    if (tokens.empty() || tokens.front().hold) return false;
    for (const auto& t : tokens) if (!t.ok) return false;
    return p.perBar >= 1 && p.perBar <= 2;
}
// The genre's classics first (their numbers never change), then the v0.9.6
// section-tagged extras.
inline int progressionCount(int genre)
{
    int n = 0;
    for (const auto& p : profile(genre).progressions) if (progressionValid(p)) ++n;
    for (const auto& p : extras(genre)) if (progressionValid(p)) ++n;
    return n;
}
// One progression of a genre, nullptr = there is no such number.
inline const Progression* progressionAt(int genre, int index)
{
    int n = 0;
    for (const auto& p : profile(genre).progressions)
        if (progressionValid(p) && n++ == index) return &p;
    for (const auto& p : extras(genre))
        if (progressionValid(p) && n++ == index) return &p;
    return nullptr;
}

// ---- scale help --------------------------------------------------------------
// Pitch classes (relative to the key) of any PNORDE scale. Maqam / makam notes are
// rounded to the nearest semitone (used for chord names / chord colours only).
inline int scaleMask(int scale) noexcept
{
    if (scale >= 0 && scale < static_cast<int>(PnordeScales::legacyMasks.size()))
        return PnordeScales::legacyMasks[static_cast<size_t>(scale)];
    scale = PnordeTunings::effective(scale);
    if (scale == 13) return 0xfff; // FREE
    if (scale >= PnordeScales::legacyCount && scale < PnordeTunings::firstReserved)
    {
        const auto& shape = PnordeScales::extras[static_cast<size_t>(scale - PnordeScales::legacyCount)];
        int mask = 0;
        for (int n = 0; n < shape.size; ++n)
        {
            const int tenths = shape.offsetsTenths[static_cast<size_t>(n)];
            if (tenths % 10 == 0) mask |= 1 << ((tenths / 10) % 12);
        }
        return mask;
    }
    if (PnordeTunings::isTuned(scale))
    {
        int mask = 0;
        for (int d = 0; d < PnordeTunings::sizeOf(scale); ++d)
            mask |= 1 << (static_cast<int>(std::lround(PnordeTunings::degreeSemitones(scale, d))) % 12);
        return mask;
    }
    return 0xfff;
}
// Exact scale degrees in semitones (fractions for maqam / makam notes), one octave.
inline std::vector<double> scaleTones(int scale)
{
    std::vector<double> tones;
    scale = PnordeTunings::effective(scale);
    if (PnordeTunings::isTuned(scale))
    {
        for (int d = 0; d < PnordeTunings::sizeOf(scale); ++d) tones.push_back(PnordeTunings::degreeSemitones(scale, d));
    }
    else if (scale >= PnordeScales::legacyCount && scale < PnordeTunings::firstReserved && scale != 13)
    {
        const auto& shape = PnordeScales::extras[static_cast<size_t>(scale - PnordeScales::legacyCount)];
        for (int n = 0; n < shape.size; ++n) tones.push_back(shape.offsetsTenths[static_cast<size_t>(n)] / 10.0);
    }
    else
    {
        const int mask = scaleMask(scale);
        for (int n = 0; n < 12; ++n) if ((mask >> n) & 1) tones.push_back(n);
    }
    std::sort(tones.begin(), tones.end());
    if (tones.empty() || tones.front() != 0.0) tones.insert(tones.begin(), 0.0);
    return tones;
}
// True when the melody must leave the 12 piano keys (quarter tones, commas ...).
inline bool microtonal(int scale) noexcept
{
    return PnordeTunings::isMicrotonal(scale) || scale == 32 || scale == 33;
}
// How many notes a set of notes has.
inline int popcount12(int mask) noexcept
{
    int n = 0;
    for (int i = 0; i < 12; ++i) n += (mask >> i) & 1;
    return n;
}
// A 12-TET seven-note scale: chords can be re-spelled in it (modal / jazz modes).
inline bool heptatonic(int scale) noexcept
{
    return scale != 0 && scale != 13 && !microtonal(scale) && popcount12(scaleMask(scale)) == 7
        && (scaleMask(scale) & 1) != 0;
}

// ---- consonance (for maqam / makam melodies) --------------------------------------------
// How simple an interval is: the Tenney height log2(p*q) of the simplest just
// ratio within `tolerance` cents (+ the tuning error). Lower = more consonant.
// This is a small, deterministic stand-in for harmonic entropy.
inline double tenneyHeight(double semitones, double tolerance = 15.0) noexcept
{
    struct Ratio { int p, q; };
    static constexpr Ratio ratios[] = {
        {1,1},{2,1},{3,2},{4,3},{5,4},{6,5},{5,3},{8,5},{7,4},{7,6},{9,8},{9,7},{7,5},{10,7},
        {11,8},{11,9},{12,7},{13,8},{16,15},{15,8},{9,5},{16,9},{10,9},{14,9},{11,6},{8,7},{18,11} };
    double cents = std::fmod(semitones * 100.0, 1200.0);
    if (cents < 0) cents += 1200.0;
    double best = 99.0;
    for (const auto& r : ratios)
    {
        const double target = 1200.0 * std::log2(static_cast<double>(r.p) / r.q);
        const double error = std::min(std::abs(cents - target), std::abs(cents - target + 1200.0));
        if (error <= tolerance)
            best = std::min(best, std::log2(static_cast<double>(r.p * r.q)) + error / 10.0);
    }
    return best;
}

// ---- v0.9.5 YOUR CHORDS: a progression typed by the user --------------------------
// Chord names ("C Am F G7", "Dm7 G7 Cmaj7", "F#m7b5 B7b9 Em") or Roman numerals
// ("I vi IV V", "ii7 V7 Imaj7"), '|' between bars (up to 2 chords per bar),
// '-' = keep the chord going. PNORDE's own symbols (♯ ♭ Δ ° ø) are understood,
// so FROM LANE can paste the CHORD lane's names straight in.
namespace user
{
// Typographic signs to plain letters (a flat sign becomes "b").
inline std::string ascii(std::string s)
{
    static const std::array<std::pair<const char*, const char*>, 9> map {{
        { "\xC3\xB8" "7", "m7b5" }, { "\xC3\xB8", "m7b5" }, { "\xE2\x99\xAF", "#" }, { "\xE2\x99\xAD", "b" },
        { "\xCE\x94", "maj" }, { "\xC2\xB0", "dim" }, { "\xE2\x80\x93", "-" }, { "\xE2\x80\x94", "-" }, { "\t", " " } }};
    for (const auto& m : map)
    {
        const std::string from = m.first;
        for (size_t at = s.find(from); at != std::string::npos; at = s.find(from, at))
        { s.replace(at, from.size(), m.second); at += std::string(m.second).size(); }
    }
    return s;
}
// Which Roman-numeral step a root a number of semitones above the key takes.
inline int letterOf(int degree) noexcept
{
    static constexpr int letters[12] = { 0, 1, 1, 2, 2, 3, 3, 4, 5, 5, 6, 6 };
    return letters[((degree % 12) + 12) % 12];
}
// Reads a note name.
inline int notePc(const std::string& w, size_t& i) noexcept
{
    static constexpr int pcs[7] = { 9, 11, 0, 2, 4, 5, 7 };   // A B C D E F G
    if (i >= w.size() || w[i] < 'A' || w[i] > 'G') return -1;
    int pc = pcs[w[i] - 'A'];
    ++i;
    while (i < w.size() && (w[i] == '#' || w[i] == 'b'))
    {
        // "Bb" = B flat, but "Cbm"? also fine; a 'b' followed by a digit stays an accidental.
        pc += w[i] == '#' ? 1 : -1;
        ++i;
    }
    return ((pc % 12) + 12) % 12;
}
// "maj7", "m7b5" ... and the chord they mean.
struct Suffix { const char* text; int quality; Mask add; bool power; };
// Longest spellings first: the first prefix that matches wins.
inline const std::vector<Suffix>& suffixes()
{
    using E = PnordeChordExtensions::Tension;
    const auto b = [](E e) { return Mask(1) << unsigned(e); };
    static const std::vector<Suffix> table {
        { "m(maj7)", int(Q::MinorMajor7), 0, false }, { "minmaj7", int(Q::MinorMajor7), 0, false },
        { "mmaj9", int(Q::MinorMajor7), b(E::Nine), false }, { "mmaj7", int(Q::MinorMajor7), 0, false },
        { "mMaj7", int(Q::MinorMajor7), 0, false }, { "mM7", int(Q::MinorMajor7), 0, false }, { "-maj7", int(Q::MinorMajor7), 0, false },
        { "maj13", int(Q::Major7), b(E::Nine) | b(E::Thirteen), false }, { "maj9", int(Q::Major7), b(E::Nine), false },
        { "maj7", int(Q::Major7), 0, false }, { "maj", int(Q::Major7), 0, false },
        { "M13", int(Q::Major7), b(E::Nine) | b(E::Thirteen), false }, { "M9", int(Q::Major7), b(E::Nine), false },
        { "M7", int(Q::Major7), 0, false }, { "ma7", int(Q::Major7), 0, false },
        { "min7b5", int(Q::HalfDiminished7), 0, false }, { "m7b5", int(Q::HalfDiminished7), 0, false },
        { "m7-5", int(Q::HalfDiminished7), 0, false }, { "-7b5", int(Q::HalfDiminished7), 0, false },
        { "dim7", int(Q::Diminished7), 0, false }, { "o7", int(Q::Diminished7), 0, false },
        { "dim", int(Q::Diminished), 0, false }, { "o", int(Q::Diminished), 0, false },
        { "aug7", int(Q::Dominant7), b(E::Sharp5), false }, { "+7", int(Q::Dominant7), b(E::Sharp5), false },
        { "aug", int(Q::Augmented), 0, false }, { "+", int(Q::Augmented), 0, false },
        { "min13", int(Q::Minor7), b(E::Nine) | b(E::Thirteen), false }, { "m13", int(Q::Minor7), b(E::Nine) | b(E::Thirteen), false },
        { "min11", int(Q::Minor7), b(E::Nine) | b(E::Eleven), false }, { "m11", int(Q::Minor7), b(E::Nine) | b(E::Eleven), false },
        { "min9", int(Q::Minor7), b(E::Nine), false }, { "m9", int(Q::Minor7), b(E::Nine), false },
        { "min7", int(Q::Minor7), 0, false }, { "m7", int(Q::Minor7), 0, false }, { "-7", int(Q::Minor7), 0, false },
        { "m6/9", int(Q::Minor6), b(E::Nine), false }, { "m69", int(Q::Minor6), b(E::Nine), false },
        { "min6", int(Q::Minor6), 0, false }, { "m6", int(Q::Minor6), 0, false }, { "-6", int(Q::Minor6), 0, false },
        { "m(add9)", int(Q::Minor), b(E::Nine), false }, { "madd9", int(Q::Minor), b(E::Nine), false },
        { "madd2", int(Q::Minor), b(E::Nine), false },
        { "min", int(Q::Minor), 0, false }, { "m", int(Q::Minor), 0, false }, { "-", int(Q::Minor), 0, false },
        { "13sus4", int(Q::Dominant7Sus4), b(E::Nine) | b(E::Thirteen), false }, { "13sus", int(Q::Dominant7Sus4), b(E::Nine) | b(E::Thirteen), false },
        { "9sus4", int(Q::Dominant7Sus4), b(E::Nine), false }, { "9sus", int(Q::Dominant7Sus4), b(E::Nine), false },
        { "7sus4", int(Q::Dominant7Sus4), 0, false }, { "7sus", int(Q::Dominant7Sus4), 0, false },
        { "sus2", int(Q::Sus2), 0, false }, { "sus4", int(Q::Sus4), 0, false }, { "sus", int(Q::Sus4), 0, false },
        { "7alt", int(Q::Dominant7), b(E::Flat9) | b(E::Sharp11) | b(E::Flat13), false },
        { "13", int(Q::Dominant7), b(E::Nine) | b(E::Thirteen), false },
        { "11", int(Q::Dominant7Sus4), b(E::Nine), false },          // an "11 chord" is played as 9sus4
        { "9", int(Q::Dominant7), b(E::Nine), false },
        { "7", int(Q::Dominant7), 0, false },
        { "6/9", int(Q::Major6), b(E::Nine), false }, { "69", int(Q::Major6), b(E::Nine), false },
        { "6", int(Q::Major6), 0, false },
        { "(add9)", int(Q::Major), b(E::Nine), false }, { "add9", int(Q::Major), b(E::Nine), false },
        { "add2", int(Q::Major), b(E::Nine), false },
        { "5", int(Q::Major), 0, true },
    };
    return table;
}
// A chord name -> token relative to the key. Empty "why" = understood.
inline ChordToken parseName(const std::string& word, int key, std::string& why)
{
    using E = PnordeChordExtensions::Tension;
    ChordToken t;
    size_t i = 0;
    const int root = notePc(word, i);
    if (root < 0) { why = "'" + word + "' is not a chord"; return t; }
    t.degree = ((root - key) % 12 + 12) % 12;
    t.letter = letterOf(t.degree);
    t.quality = int(Q::Major);
    for (const auto& s : suffixes())
    {
        const std::string text = s.text;
        if (word.compare(i, text.size(), text) != 0) continue;
        // "m" must not swallow "maj"; the table order already puts longer words first.
        t.quality = s.quality; t.tensions = s.add; t.power = s.power;
        i += text.size();
        break;
    }
    // Alterations / extra tensions: 7b9, 7(#9,b13), 9#11, maj7#11 ...
    static constexpr std::array<std::pair<const char*, E>, 11> alter {{
        { "b13", E::Flat13 }, { "#11", E::Sharp11 }, { "b9", E::Flat9 }, { "#9", E::Sharp9 }, { "13", E::Thirteen },
        { "11", E::Eleven }, { "9", E::Nine }, { "b5", E::Flat5 }, { "#5", E::Sharp5 }, { "-5", E::Flat5 }, { "+5", E::Sharp5 } }};
    while (i < word.size() && word[i] != '/')
    {
        if (word[i] == '(' || word[i] == ')' || word[i] == ',') { ++i; continue; }
        if (word.compare(i, 3, "add") == 0) { i += 3; continue; }
        bool found = false;
        for (const auto& a : alter)
        {
            const std::string text = a.first;
            if (word.compare(i, text.size(), text) != 0) continue;
            const Mask next = PnordeChordExtensions::toggle(t.quality, t.tensions, a.second);
            if ((next & (Mask(1) << unsigned(a.second))) && PnordeChordExtensions::valid(t.quality, next)) t.tensions = next;
            else if (why.empty()) why = text + " does not fit " + word + " (ignored)";
            i += text.size();
            found = true;
            break;
        }
        if (!found) { why = "can't read '" + word.substr(i) + "' in " + word; t.ok = false; return t; }
    }
    if (i < word.size() && word[i] == '/')
    {
        ++i;
        const int bass = notePc(word, i);
        if (bass < 0 || i != word.size()) { why = "bad bass note in " + word; return t; }
        t.bassDegree = ((bass - key) % 12 + 12) % 12;
        t.bassLetter = letterOf(t.bassDegree);
    }
    if (t.power) t.tensions = 0;
    t.ok = t.power || PnordeChordExtensions::valid(t.quality, t.tensions);
    if (!t.ok) why = word + " has tensions PNORDE can't build";
    if (why.find("ignored") != std::string::npos) why.clear();   // a warning, not an error
    return t;
}
// A chord as text the parser reads back exactly (FROM LANE uses the lane's
// builder recipe, so rootless / shell voicings keep their real name).
inline std::string nameOf(int root, int quality, Mask tensions, int bass)
{
    static constexpr const char* roots[12] = { "C", "Db", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
    static constexpr const char* suffix[int(Q::Count)] = { "", "m", "7", "maj7", "m7", "mmaj7", "6", "m6", "dim", "dim7",
                                                           "m7b5", "aug", "sus2", "sus4", "7sus4" };
    static constexpr const char* tension[unsigned(PnordeChordExtensions::Count)] = { "b9", "9", "#9", "11", "#11", "b13", "13", "b5", "#5" };
    std::string out = std::string(roots[((root % 12) + 12) % 12]) + suffix[std::clamp(quality, 0, int(Q::Count) - 1)];
    std::string list;
    for (unsigned k = 0; k < unsigned(PnordeChordExtensions::Count); ++k)
        if (tensions & (Mask(1) << k)) list += (list.empty() ? "" : ",") + std::string(tension[k]);
    if (!list.empty()) out += "(" + list + ")";
    if (bass >= 0 && bass != ((root % 12) + 12) % 12) out += std::string("/") + roots[bass % 12];
    return out;
}
// Does this word start like a Roman numeral?
inline bool romanStart(const std::string& w) noexcept
{
    size_t i = 0;
    while (i < w.size() && (w[i] == 'b' || w[i] == '#')) ++i;
    return i < w.size() && (w[i] == 'I' || w[i] == 'V' || w[i] == 'i' || w[i] == 'v');
}
// The answer of parse(): chords, or what is wrong.
struct Parsed
{
    bool ok = false;
    std::string error;
    std::vector<ChordToken> tokens;   // perBar per bar ('-' = hold)
    int perBar = 1, bars = 0;
};
// Typed text into chords. Names (Am F C G) and numerals (vi IV I V) both work.
inline Parsed parse(const std::string& text, int key)
{
    Parsed out;
    const std::string s = ascii(text);
    std::vector<std::vector<std::string>> groups;
    const bool barLines = s.find('|') != std::string::npos;
    std::vector<std::string> current;
    std::string word;
    const auto flushWord = [&] { if (!word.empty()) current.push_back(word); word.clear(); };
    const auto flushGroup = [&] { groups.push_back(current); current.clear(); };
    int depth = 0;                         // commas inside "(9,13)" belong to the chord
    for (char c : s + " ")
    {
        if (c == '(') ++depth;
        if (c == ')') depth = std::max(0, depth - 1);
        if (c == '|') { depth = 0; flushWord(); flushGroup(); }
        else if (c == ' ' || (c == ',' && depth == 0) || c == '\n' || c == '\r' || c == ';')
        {
            flushWord();
            if (!barLines && !current.empty()) flushGroup();
        }
        else word += c;
    }
    flushWord();
    if (!current.empty()) flushGroup();
    // "| C | F |": drop the empty bars at either end; an empty bar inside = hold.
    while (!groups.empty() && groups.front().empty()) groups.erase(groups.begin());
    while (!groups.empty() && groups.back().empty()) groups.pop_back();
    if (groups.empty()) { out.error = "type chords: C Am F G7  or  I vi IV V  ( | between bars )"; return out; }
    if (groups.size() > 8) { out.error = "up to 8 bars (" + std::to_string(groups.size()) + " typed)"; return out; }
    for (size_t g = 0; g < groups.size(); ++g)
    {
        if (groups[g].size() > 2)
        { out.error = "up to 2 chords per bar (bar " + std::to_string(g + 1) + " has " + std::to_string(groups[g].size()) + ")"; return out; }
        if (groups[g].size() == 2) out.perBar = 2;
    }
    for (const auto& g : groups)
    {
        std::vector<std::string> words = g.empty() ? std::vector<std::string>{ "-" } : g;
        if (out.perBar == 2 && words.size() == 1) words.push_back("-");
        for (const auto& w : words)
        {
            ChordToken t;
            std::string why;
            if (w == "-" || w == "%" || w == ".") { t.hold = true; t.ok = true; }
            else if (romanStart(w)) { t = parseToken(w); if (!t.ok) why = "can't read " + w; }
            else t = parseName(w, key, why);
            if (!t.ok || !why.empty()) { out.error = why.empty() ? "can't read " + w : why; return out; }
            if (out.tokens.empty() && t.hold) { out.error = "the first bar needs a chord"; return out; }
            out.tokens.push_back(t);
        }
    }
    out.bars = static_cast<int>(groups.size());
    out.ok = true;
    return out;
}
// Pitch classes (relative to the key) a token's chord uses.
inline int tokenMask(const ChordToken& t) noexcept
{
    if (t.hold) return 0;
    const auto& recipe = PnordeChordBuilder::recipes[static_cast<size_t>(std::clamp(t.quality, 0, int(Q::Count) - 1))];
    int mask = 0;
    const int voices = t.power ? 2 : recipe.voices;
    for (int v = 0; v < voices; ++v) mask |= 1 << ((t.degree + (t.power && v == 1 ? 7 : recipe.intervals[static_cast<size_t>(v)])) % 12);
    for (unsigned k = 0; k < unsigned(PnordeChordExtensions::Count); ++k)
        if (t.tensions & (Mask(1) << k)) mask |= 1 << ((t.degree + PnordeChordExtensions::options[k].semitones) % 12);
    return mask;
}
// The 7-note scale that fits the chords best (fewest outside notes); the
// first chord breaks ties (a minor first chord prefers the minor family).
inline int guessScale(const std::vector<ChordToken>& tokens) noexcept
{
    bool minorStart = false;
    for (const auto& t : tokens)
        if (!t.hold)
        {
            minorStart = t.degree == 0 && (t.quality == int(Q::Minor) || t.quality == int(Q::Minor7)
                                            || t.quality == int(Q::Minor6) || t.quality == int(Q::MinorMajor7));
            break;
        }
    // Major, Mixolydian, Minor, Dorian, Harmonic minor, Phrygian
    const std::array<int, 6> order = minorStart ? std::array<int, 6>{ 2, 3, 9, 4, 1, 12 } : std::array<int, 6>{ 1, 12, 2, 3, 9, 4 };
    int best = order[0], fewest = 1000;
    for (int scale : order)
    {
        const int mask = PnordeScales::legacyMasks[static_cast<size_t>(scale)];
        int outside = 0;
        for (const auto& t : tokens)
        {
            const int m = tokenMask(t);
            for (int n = 0; n < 12; ++n) if ((m >> n & 1) && !(mask >> n & 1)) ++outside;
        }
        if (outside < fewest) { fewest = outside; best = scale; }
    }
    return best;
}
// REHARMONISE: what a session player does with a lead sheet.
//   1. Approach chords in the second half of a bar, leading into the next
//      chord: its own V7 (secondary dominant), the tritone substitute a
//      half step above it, a passing diminished 7th a half step below it
//      (when the bass climbs a whole step) or a backdoor bVII7 into I.
//   2. Substitutes that share most of their notes with the original:
//      I -> vi / iii (tonic family), IV -> ii7 or borrowed iv,
//      V7 -> bII7 (tritone sub) or V7sus4.
// Chance grows with COMPLEXITY; every REROLL gives another reharmonisation.
// marks: 1 = substituted, 2 = approach chord added.
template <typename Rng>
// Other chords under the same tune: stand-ins that share most notes, and small chords that lead on.
inline void reharmonise(std::vector<ChordToken>& tokens, int& perBar, std::vector<std::uint8_t>& marks, int complexity, Rng& rng)
{
    const auto make = [](int degree, int quality) {
        ChordToken t; t.degree = ((degree % 12) + 12) % 12; t.quality = quality; t.ok = true; t.letter = letterOf(t.degree); return t; };
    const int bars = static_cast<int>(tokens.size()) / std::max(1, perBar);
    if (perBar == 1 && bars > 1)
    {
        std::vector<ChordToken> two;
        for (const auto& t : tokens) { two.push_back(t); ChordToken h; h.hold = true; h.ok = true; two.push_back(h); }
        tokens = two;
        perBar = 2;
    }
    marks.assign(tokens.size(), 0);
    const int n = static_cast<int>(tokens.size());
    // 2. substitutes (never the first chord: it sets the key)
    for (int s = perBar; s < n; ++s)
    {
        auto& t = tokens[static_cast<size_t>(s)];
        if (t.hold || t.power || t.bassDegree >= 0 || !rng.chance(std::max(8, complexity / 3))) continue;
        const bool major = t.quality == int(Q::Major) || t.quality == int(Q::Major7) || t.quality == int(Q::Major6);
        const bool dominant = t.quality == int(Q::Dominant7) || (t.degree == 7 && t.quality == int(Q::Major));
        ChordToken sub = t;
        if (t.degree == 0 && major) sub = rng.chance(60) ? make(9, int(Q::Minor7)) : make(4, int(Q::Minor7));
        else if (t.degree == 5 && major) sub = rng.chance(60) ? make(2, int(Q::Minor7)) : make(5, int(Q::Minor6));
        else if (t.degree == 7 && dominant) sub = rng.chance(55) ? make(1, int(Q::Dominant7)) : make(7, int(Q::Dominant7Sus4));
        else continue;
        sub.tensions = 0;
        t = sub;
        marks[static_cast<size_t>(s)] = 1;
    }
    // 1. approach chords on the free half bars
    for (int s = 0; s < n; ++s)
    {
        if (!tokens[static_cast<size_t>(s)].hold || s == 0) continue;
        int before = s - 1;
        while (before > 0 && tokens[static_cast<size_t>(before)].hold) --before;
        int after = (s + 1) % n;
        for (int guard = 0; guard < n && tokens[static_cast<size_t>(after)].hold; ++guard) after = (after + 1) % n;
        const auto& from = tokens[static_cast<size_t>(before)];
        const auto& to = tokens[static_cast<size_t>(after)];
        if (to.hold || to.power || (to.degree == from.degree && to.quality == from.quality)) continue;
        if (!rng.chance(std::max(25, complexity))) continue;
        std::array<int, 4> weights { 4, complexity >= 45 ? 2 : 0, ((to.degree - from.degree + 12) % 12) == 2 ? 4 : 0, to.degree == 0 ? 2 : 0 };
        int total = 0;
        for (int w : weights) total += w;
        int roll = rng.below(std::max(1, total)), pick = 0;
        for (; pick < 3; ++pick) { roll -= weights[static_cast<size_t>(pick)]; if (roll < 0) break; }
        ChordToken a;
        if (pick == 0) a = make(to.degree + 7, int(Q::Dominant7));          // V7 of the next chord
        else if (pick == 1) a = make(to.degree + 1, int(Q::Dominant7));     // its tritone substitute
        else if (pick == 2) a = make(to.degree - 1, int(Q::Diminished7));   // passing diminished
        else a = make(10, int(Q::Dominant7));                               // backdoor bVII7 -> I
        if (a.degree == from.degree && a.quality == from.quality) continue;
        tokens[static_cast<size_t>(s)] = a;
        marks[static_cast<size_t>(s)] = 2;
    }
}
}

// ---- generation ----------------------------------------------------------------
struct ChordSlot
{
    int root = 0;               // absolute pitch class
    int quality = 0;
    Mask tensions = 0;
    bool power = false;
    int bass = -1;              // absolute pitch class or -1
    int voicing = 0;            // recipe voicing (inversion 0-3 or kind)
    std::array<int, 12> notes {};
    int count = 0;
    int recipe = 0;             // PnordeChordBuilderState packed, 0 = raw notes
    int strumPacked = 0;
    int role = 0;               // 0 main, 1 variation, 2 fill, 3 a rhythm of its own (v0.13.0)
    std::string symbol;
    // v0.12.0
    bool held = false;          // this step only continues the chord before it
    std::array<int, 12> slideFrom {};   // per note: slide in from this many semitones away (0 = no slide)
};
// v0.12.0 One chord block of your own progression (PnordeProgression.h makes them).
struct BlockIn
{
    int root = 0, quality = 0;  // absolute pitch class, PnordeChordBuilder quality
    Mask tensions = 0;
    bool power = false;
    int bass = -1;              // absolute pitch class or -1
    int beats = 4;              // how long, in beats of the meter
    std::array<int, 12> notes {};       // the exact voicing ...
    int count = 0;                      // ... 0 = the genre's player chooses it
    std::array<int, 12> slideFrom {};   // ropes, see ChordSlot
    int rhythm = 0;                     // v0.13.0: which rhythm plays this chord, see PnordeBand::ownRhythm
};
// v0.13.0 The rhythm of one chord: 0 = PNORDE decides (by its place in the phrase), 1 = MAIN,
// 2 = VARIATION, 3 = FILL, ownRhythm + n = strum pattern n, only for this chord.
constexpr int ownRhythm = 10;
// v0.14.0: borrowedRhythm + n = the same, but the strum of ANOTHER instrument, taken on purpose (the
// list of strums, INSTRUMENT). A number from ownRhythm on waits when the player cannot play it;
// a borrowed one always plays, as long as it fits the bar.
constexpr int borrowedRhythm = 5000;
// v0.25.0: acrossRhythm + n = a strum in ANOTHER TIME SIGNATURE, taken on purpose (the TIME box of the
// list). It always plays: a strum in 7/8 runs across the bars of a song in 4/4. (Older versions do not know
// the number: there PNORDE chooses for this chord.)
constexpr int acrossRhythm = 10000;
// Which strum a block asks for by itself (-1 = none of its own).
inline int ownPattern(int r) noexcept
{
    const int n = r >= acrossRhythm ? r - acrossRhythm : r >= borrowedRhythm ? r - borrowedRhythm : r >= ownRhythm ? r - ownRhythm : -1;
    return n >= 0 && PnordeStrum::validIndex(n) == n ? n : -1;
}
// The number a block keeps for this strum. meter = the bar of the song (-1 = never mind).
inline int rhythmFor(int pattern, int player, int meter = -1) noexcept
{
    if (pattern < 0) return 0;
    if (PnordeStrum::isEditable(pattern)) return ownRhythm + pattern;
    if (meter >= 0 && !PnordeFlow::fitsMeter(pattern, meter)) return acrossRhythm + pattern;
    return (PnordeFlow::playerUses(player, PnordeStrum::pattern(pattern).family) ? ownRhythm : borrowedRhythm) + pattern;
}
// Is this a rhythm a block may ask for?
inline bool validRhythm(int r) noexcept { return (r >= 0 && r <= 3) || ownPattern(r) >= 0; }
// Everything the COMPOSITION window can ask for. -1 = "let the genre decide".
struct Options
{
    int genre = Pop;
    int mode = chordsOnly;      // v0.9.3: CHORDS by default (one at a time)
    int performer = performerAuto;
    int bars = 4;               // 2, 4 or 8
    int progression = -1;       // -1 = seed chooses (library or grammar), -2 = harmony grammar, -3 YOUR CHORDS,
                                // 0.. = library
    int complexity = 50;        // 0..100: pattern variation, fills, B section
    int extensions = 40;        // 0..100: 7ths, 9ths, 11ths, 13ths, alterations
    bool voiceLeading = true;   // smooth voice motion between chords
    bool bassNote = false;      // add the root (or slash bass) an octave below
    int key = 0;                // pitch class of the key (C = 0)
    int scale = -1;             // -1 = the progression's own; else any PNORDE scale (modes, jazz, maqam)
    int swing = -1;             // -1 = the genre's feel, 0 = straight, 50..75
    int humanise = -1;          // -1 = the genre's feel, 0..100
    int noteLength = -1;        // v0.13.1 LENGTH of short strokes, 0..100; -1 = natural (PnordeStrum.h, NOTE LENGTH)
    std::uint32_t seed = 1;
    // MELODY over the user's own CHORD lane: those chords (notes are
    // what matter) and how many 1/16 steps each lasts. Scale = current one.
    std::vector<ChordSlot> given;
    int givenSlotSteps = 16;
    int givenScale = -1;
    // v0.9.5 YOUR CHORDS + more control --------------------------------------
    std::string userChords;     // typed progression, used when progression == -3
    int treatment = 1;          // YOUR CHORDS: 0 exact, 1 colour (EXTENSIONS), 2 reharmonise
    int voicing = -1;           // -1 genre + player's pick, -2 vary with each REROLL, 0.. PnordeAdvancedVoicings kind
    int groove = -1;            // -1 genre feel, else a PnordeGroove template
    int grooveDepth = -1;       // -1 genre feel, 0..100
    int balance = -1;           // -1 the player's default, 0..100
    int feel = -1;              // v0.9.7 HUMAN FEEL: -1 the genre / player's, -2 keep yours, 0.. a PnordeFeel preset
    int meter = 0;              // v0.9.8 PnordeMeter index (0 = 4/4)
    // v0.12.0 YOUR OWN PROGRESSION: when there are blocks they ARE the harmony, chord
    // for chord. progression, bars, extensions and userChords are then not used.
    std::vector<BlockIn> blocks;
    int mainPattern = -1, variationPattern = -1, fillPattern = -1;   // your own strum rhythms (-1 = the style's)
    // v0.16.0 STRUM PATTERNS. false = BLOCK chords: all notes together, held until the next chord. The
    // strums of the genre are still worked out (Result::mainPattern ...), so they can be shown and switched on.
    bool strums = true;
    int exactBars = 0;          // melody over `given` chords: this many bars (0 = `bars`)
    // v0.15.0 A MELODY FROM THE CHORDS (PnordeMelody.h). false = the melody PNORDE wrote before
    // v0.15.0, so that older songs stay as they are. Only the wishes of `tune` are read (chordNotes,
    // tension, busy, shape, above, height, borrow, seed); key, scale, meter and chords come from here.
    bool tuneOn = false;
    bool fit = false;           // v0.23.0 FIT TO GENRE (PnordeGenreFit.h). Only read when tuneOn; false = as before
    PnordeMelody::Wishes tune;
    // v0.21.0: the line in SEQ + PITCH is a melody or a bass line. Only read when tuneOn. tune.borrow counts for both.
    int lineKind = 0;                   // LineKind
    PnordeBassLines::Wish bass;
};
enum LineKind { melodyLine = 0, bassLine };
// Beats in one bar of a block progression, and the most bars that fit the lanes
// (128 chord steps, and a melody of 128 eighth notes).
inline int beatsPerBar(int meter) noexcept { return meter == PnordeMeter::m44 ? 4 : PnordeMeter::get(meter).units; }
// The longest piece that fits into 128 steps in this meter.
inline int mostBars(int meter) noexcept
{ return std::max(1, std::min({ 16, 128 / beatsPerBar(meter), 2 * PnordeCompositionEngine::maxSteps / PnordeMeter::steps16(meter) })); }
// The finished piece: chords with voicings, rhythms, melody, and the reasons for them.
struct Result
{
    int genre = 0, mode = 0, performer = 1, bars = 4, perBar = 1;
    int scale = 1, swing = 0, chordVelocity = 96, key = 0;
    int chordDivision = 5;      // PNORDE divisions[]: 5 = one bar, 4 = half bar
    std::vector<ChordSlot> chords;
    PnordeCompositionEngine::Phrase melody;
    bool hasMelody = false;
    bool fit = false;           // v0.23.0 FIT TO GENRE went over the line; `rolls` is for a RATCHET lane, one number per step
    std::vector<int> rolls;
    std::int64_t rollMark = 0;  // the RATCHET lane as APPLY left it the last time (set by the panel): only then, or when it is empty, is it written
    bool overLane = false;      // v0.23.0: MELODY ONLY, made over the chords that are in the CHORD lane (set by the panel)
    std::string progressionName, progressionNameB;
    const char* handRule = "";          // v0.9.6: how this genre's player plays
    bool valid = false;
    // v0.9.3 performance data. Every lane is an ordinary, editable PNORDE
    // lane (never a CC MACRO).
    int humanise = 0;               // STRUM HUMAN feel 0..100
    int noteLength = 0;             // v0.13.1 NOTE LENGTH 0..100 (0 = as written)
    bool slides = false;            // guitar slides between shapes (pitch bend)
    bool pedal = false;             // SUSTAIN lane: lift + re-press at each chord
    std::vector<int> slotVelocity;  // VELOCITY per chord, 1..100
    std::vector<int> slotPressure;  // AFTERTOUCH per chord, 0..100
    std::vector<int> dynamics;      // MOD WHEEL (CC1, orchestral dynamics) per beat; empty = none
    std::vector<int> expression;    // EXPRESSION (CC11) per beat; empty = none
    bool grammar = false;           // the progression came from the harmony grammar
    bool remapped = false;          // chords re-spelled in the chosen scale / mode
    bool microMelody = false;       // melody uses notes between the piano keys
    int melodyDivision = 1;         // SEQ clock for the melody: 1 = 1/16, 2 = 1/8 (swung 8ths)
    // v0.9.4 MOVE WITH OCTAVE per chord slot (set by the panel; empty = all follow).
    std::vector<std::uint8_t> moveOctave;
    bool setSound = false;          // v0.9.4: APPLY also sets OUT (microtonal chords -> MPE) + the genre's EXPRESS
    std::string functions;          // "T PD D T": tonic / predominant / dominant
    // v0.9.5
    bool user = false;              // the harmony is YOUR CHORDS
    std::string userError;          // why the typed chords can't be used (empty = fine)
    int userBars = 0;               // bars typed
    std::vector<std::uint8_t> reharm;   // per slot: 1 = substitute, 2 = approach chord (REHARMONISE)
    int voicingKind = 0;            // PnordeAdvancedVoicings kind used (0 = close, voice-led inversions)
    int groove = 0, grooveDepth = 0, balance = 0;   // STRUM GROOVE template / depth, VOICE BALANCE
    int feelPreset = 0;             // v0.9.7 HUMAN FEEL preset written on APPLY
    bool keepFeel = false;          // v0.9.7: APPLY leaves your HUMAN FEEL alone
    // v0.9.8 FLOW
    int meter = 0;                  // PnordeMeter index
    int stepsPerSlot = 1;           // CHORD-lane steps per chord (beats / eighths in other meters)
    int barSteps = 16;              // 1/16 steps in a bar (melody grid)
    int mainPattern = 0, variationPattern = 0, fillPattern = 0;
    int arpGrid = 0;                // v0.13.0: the note value this genre plays arpeggios in (0 = the pattern's own)
    bool strums = true;             // v0.16.0: false = BLOCK chords, see strumCell()
    // v0.15.0 what every melody note does (empty: ask melodyNotes()), and the chords it was measured against
    PnordeMelody::Line line;
    int lineKind = 0;                  // v0.21.0: LineKind of `melody` and `line`
    PnordeMelody::Wishes asked;
    std::vector<PnordeMelody::ChordIn> under;
};
// v0.16.0 BLOCK chords in the STRUM lane. A BLOCK cell with a note value of its own strikes the chord, a
// plain BLOCK cell lets it ring on (PNORDE has read them like that since v0.9.1, so older versions play
// these songs the same). The first step of every chord strikes, the others hold.
constexpr int blockStrike = PnordeStrum::g4 << 8;
// What step `unit` of a chord writes into the STRUM lane (a chord may last several steps).
inline int strumCell(const Result& r, const ChordSlot& c, int unit) noexcept
{ return !r.strums && (unit > 0 || c.held) ? 0 : c.strumPacked; }
// v0.13.0 The STRUM cell that `pattern` gets as main rhythm, variation or fill (which = 0..2) or as
// the own rhythm of one chord (3). The pictures and the preview use it, so they show what will be played.
// v0.14.0: the newer arpeggios are written rhythms (triplets, gates): they keep their own note value.
inline bool keepsItsClock(int pattern) noexcept { return PnordeStrum::libraryPosition(pattern) >= PnordeStrum::classicCount; }
inline int packedFor(const Result& r, int which, int pattern) noexcept
{
    const auto arp = [](int p) { return PnordeStrum::pattern(p).family == PnordeStrum::arp; };
    const bool clocked = !keepsItsClock(pattern) && (which == 0 ? arp(pattern) : arp(r.mainPattern) && (which < 3 || arp(pattern)));
    return PnordeStrum::pack(pattern, clocked ? r.arpGrid : 0);
}

// v0.9.5 GROOVE per genre: { template, depth }.
inline int grooveFor(int genre, int& depth) noexcept
{
    if (PnordeGenreBook::has(genre)) { depth = PnordeGenreBook::page(genre).grooveDepth; return PnordeGenreBook::page(genre).groove; }
    static constexpr int table[tableGenres][2] = {
        { PnordeGroove::backbeat, 60 }, { PnordeGroove::backbeat, 40 }, { PnordeGroove::pushed, 50 },   // Funk, J-Pop, Metal
        { PnordeGroove::drunk, 45 }, { PnordeGroove::laidBack, 40 }, { PnordeGroove::off, 0 },        // Hip Hop, Jazz, EDM
        { PnordeGroove::off, 0 }, { PnordeGroove::backbeat, 40 }, { PnordeGroove::off, 0 },            // Techno, House, Math Rock
        { PnordeGroove::off, 0 }, { PnordeGroove::backbeat, 50 }, { PnordeGroove::laidBack, 50 },      // Classical, Pop, R&B
        { PnordeGroove::pushed, 45 }, { PnordeGroove::laidBack, 55 }, { PnordeGroove::samba, 60 },     // Rock, Soul, Bossa
        { PnordeGroove::off, 0 }, { PnordeGroove::afro, 55 }, { PnordeGroove::afro, 50 },             // Flamenco, Afro-Cuban, Highlife
        { PnordeGroove::off, 0 }, { PnordeGroove::off, 0 }, { PnordeGroove::laidBack, 50 },           // Orchestral, Cinematic, Blues
        { PnordeGroove::laidBack, 50 },                                                              // Gospel
        { PnordeGroove::pushed, 45 }, { PnordeGroove::backbeat, 55 }, { PnordeGroove::off, 0 },      // v0.9.9 J-Rock, Disco, Prog
        { PnordeGroove::laidBack, 35 }, { PnordeGroove::pushed, 40 }, { PnordeGroove::backbeat, 45 }, { PnordeGroove::laidBack, 30 } };   // v0.10.0
    const int g = std::clamp(genre, 0, tableGenres - 1);
    depth = table[g][1];
    return table[g][0];
}
// VOICE BALANCE a player of this kind uses (top line sings, inner voices tucked in).
inline int defaultBalance(int performer) noexcept
{
    return performer == piano ? 60 : performer == keys ? 45 : performer == strings ? 40 : performer == guitar ? 25
         : performer == oud ? 35 : performer >= ukulele ? 30 : 20;
}
// Voicings that make sense for a player (the genre's own pick is offered first).
inline std::vector<int> voicingChoices(int performer, int genrePick)
{
    using V = PnordeAdvancedVoicings::Kind;
    std::vector<int> list { genrePick };
    std::vector<int> more;
    if (performer == guitar) more = { V::GuitarComp, V::GuitarShell, 0, V::Ukulele };
    else if (performer == keys) more = { 0, V::Shell, V::RootlessA, V::RootlessB, V::Drop2, V::GuideTones, V::Wide, V::Quartal, V::Cluster, V::OrganBlock };
    else if (performer == piano) more = { V::PianoTwoHands, V::PianoShell, V::PianoOpen, V::PianoOctaves, V::PianoLocked, V::PianoFifths, V::RootlessA, V::RootlessB };
    else if (performer == synth) more = { 0, V::Drop2, V::Drop3, V::Wide, V::Quartal, V::SoWhat, V::Quintal, V::Cluster, V::OctaveDoubling };
    else if (performer == ukulele || performer == banjo || performer == mandolin) more = { V::Ukulele, 0 };
    else if (performer == oud) more = { 0 };
    else more = { 0, V::Drop2, V::Drop2And4, V::Drop3, V::Wide, V::OctaveDoubling };
    for (int k : more) if (std::find(list.begin(), list.end(), k) == list.end()) list.push_back(k);
    return list;
}

namespace detail
{
// A dice that always rolls the same numbers for the same seed: the same settings give the same song.
struct Rng
{
    std::uint32_t s;
    explicit Rng(std::uint32_t seed) : s(seed ? seed : 0x9e3779b9u) {}
    std::uint32_t next() noexcept { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    int below(int n) noexcept { return n <= 1 ? 0 : static_cast<int>(next() % static_cast<std::uint32_t>(n)); }
    bool chance(int percent) noexcept { return below(100) < percent; }
};
// "Genre's own" player into a real one.
inline int resolvedPerformer(const Profile& p, int performer) noexcept
{
    return performer >= guitar && performer < performerCount ? performer : p.defaultPerformer;
}
// Upgrade triads to sevenths and add genre colours, always keeping a valid mask.
inline void colour(const Profile& p, ChordToken& t, int level, int nextDegree, Rng& rng)
{
    if (t.power || t.hold) return;
    using E = PnordeChordExtensions::Tension;
    auto add = [&](Mask m) {
        for (unsigned k = 0; k < unsigned(E::Count); ++k)
            if (m & (Mask(1) << k))
            {
                // Never overwrite a tension the progression asked for (#9 stays #9).
                bool sameDegree = false;
                for (unsigned j = 0; j < unsigned(E::Count); ++j)
                    sameDegree |= j != k && (t.tensions & (Mask(1) << j))
                        && PnordeChordExtensions::options[j].degree == PnordeChordExtensions::options[k].degree;
                if (sameDegree) continue;
                const Mask next = PnordeChordExtensions::toggle(t.quality, t.tensions, static_cast<E>(k));
                if ((next & (Mask(1) << k)) && PnordeChordExtensions::valid(t.quality, next)) t.tensions = next;
            }
    };
    const bool triad = t.quality == int(Q::Major) || t.quality == int(Q::Minor) || t.quality == int(Q::Diminished);
    if (triad && level >= 1)
    {
        const bool dominantDegree = t.degree == 7 && t.quality == int(Q::Major);
        if (p.sevenths >= 1 && dominantDegree && level >= 2) t.quality = int(Q::Dominant7);
        if (p.sevenths >= 2)
        {
            if (t.quality == int(Q::Major)) t.quality = int(dominantDegree || p.dominantFlavour ? Q::Dominant7 : Q::Major7);
            else if (t.quality == int(Q::Minor)) t.quality = int(Q::Minor7);
            else if (t.quality == int(Q::Diminished)) t.quality = int(Q::HalfDiminished7);
        }
    }
    const bool dom = t.quality == int(Q::Dominant7) || t.quality == int(Q::Dominant7Sus4);
    const bool minorish = t.quality == int(Q::Minor7) || t.quality == int(Q::Minor6) || t.quality == int(Q::Minor);
    const bool majorish = t.quality == int(Q::Major7) || t.quality == int(Q::Major6) || t.quality == int(Q::Major);
    if (level >= 1 && (dom || minorish || majorish || t.quality == int(Q::Sus2) || t.quality == int(Q::Sus4)))
        if (!(t.quality == int(Q::Sus2))) add(p.level1);
    if (level >= 2)
    {
        if (dom) add(p.level2Dom);
        if (minorish && t.quality != int(Q::Minor)) add(p.level2Minor);
        if (majorish && t.quality != int(Q::Major)) add(p.level2Major);
    }
    // Altered dominants only where they resolve down a fifth (or by half step).
    const bool resolves = nextDegree >= 0 && (((t.degree - nextDegree + 12) % 12) == 7 || ((t.degree - nextDegree + 12) % 12) == 1);
    if (level >= 3 && dom && resolves && p.level3Dom && rng.chance(70)) add(p.level3Dom);
}
// One chord as MIDI notes in a given voicing.
inline PnordeChordBuilder::Chord build(int quality, int root, Mask tensions, int kind, int inversion)
{
    auto chord = PnordeChordExtensions::generate(quality, root, kind < 4 ? inversion : 0, tensions);
    if (kind >= 4 && chord.valid)
    {
        const auto arranged = PnordeAdvancedVoicings::arrange(chord, root, quality, kind);
        if (arranged.valid && arranged.count > 0) chord = arranged;
    }
    return chord;
}
// v0.10.0: how far the voices really travel (PnordeHands::motion: the best partner
// for every voice, both ways). Voices below `skip` don't count: a pianist's left
// hand jumps between bass notes on purpose, only the right hand must be smooth.
inline double movement(const std::array<int, 12>& a, int na, const std::array<int, 12>& b, int nb, int skipA = 0, int skipB = 0) noexcept
{
    if (skipA >= na || skipB >= nb) skipA = skipB = 0;
    return PnordeHands::motion(a.data() + skipA, na - skipA, b.data() + skipB, nb - skipB);
}
// The middle of a chord: how high the hand is.
inline double centreOf(const std::array<int, 12>& a, int n) noexcept
{
    double s = 0.0;
    for (int i = 0; i < n; ++i) s += a[size_t(i)];
    return n > 0 ? s / n : 60.0;
}
}

// ---- genre feel ---------------------------------------------------------------
struct Style
{
    int grammar;      // harmony grammar family (see grammar::family)
    int humanise;     // how loosely a player of this genre plays (0..100)
    bool buildUp;     // sustained -> pulsing -> tremolo across the song, crescendo lanes
    bool strict;      // classical voice leading: no parallel 5ths / octaves
    bool pedal;       // keys use the sustain pedal
    int swing;        // 0 straight, 50..75 (66 = triplet swing)
};
// The grammar and the freedom of a genre.
inline Style style(int genre) noexcept
{
    if (PnordeGenreBook::has(genre))
    {
        const auto& p = PnordeGenreBook::page(genre);
        return { p.grammar, p.human, p.builds, false, p.pedal, p.swing };
    }
    static constexpr Style table[tableGenres] = {
        { 8, 35, false, false, false, 54 },  // Funk: tight, slight 16th swing
        {10, 40, false, false, true,   0 },  // J-Pop
        {11, 20, false, false, false,  0 },  // Metal: machine-tight
        { 1, 45, false, false, true,  58 },  // Hip Hop: lazy swing
        { 3, 60, false, false, false, 66 },  // Jazz: triplet swing
        { 1, 10, true,  false, false,  0 },  // EDM: builds
        { 8,  8, false, false, false,  0 },  // Techno
        { 8, 22, false, false, false, 54 },  // House
        { 0, 40, false, false, false,  0 },  // Math Rock
        { 4, 55, false, true,  true,   0 },  // Classical
        { 0, 40, false, false, true,   0 },  // Pop
        {10, 50, false, false, true,  58 },  // R&B
        { 2, 30, false, false, false,  0 },  // Rock
        { 7, 45, false, false, true,  54 },  // Soul
        { 3, 50, false, false, false,  0 },  // Bossa Nova (straight 16ths)
        { 9, 55, false, false, false,  0 },  // Flamenco
        { 0, 35, false, false, false,  0 },  // Afro-Cuban (clave is straight)
        { 0, 40, false, false, false, 52 },  // Highlife
        { 4, 50, true,  true,  false,  0 },  // Orchestral
        { 5, 40, true,  false, false,  0 },  // Cinematic
        { 6, 60, false, false, false, 66 },  // Blues: shuffle
        { 7, 55, false, false, true,  60 },  // Gospel
        {12, 30, false, false, false,  0 },  // v0.9.9 J-Rock
        {13, 25, false, false, false,  0 },  // v0.9.9 Disco (straight 16ths)
        {14, 45, true,  false, false,  0 },  // v0.9.9 Progressive Rock: builds
        {10, 50, false, false, true,   0 },  // v0.10.0 Ballad
        { 2, 20, false, false, false,  0 },  // v0.10.0 Post-Punk
        { 0, 30, false, false, false,  0 },  // v0.10.0 Ska
        {14, 45, false, false, false,  0 },  // v0.10.0 Psychedelic Rock
    };
    return table[static_cast<size_t>(std::clamp(genre, 0, tableGenres - 1))];
}

// ---- harmony grammar ------------------------------------------------------------
// A functional-harmony Markov grammar. Every chord has a FUNCTION:
//   T  tonic (rest), PD predominant (moving away), D dominant (tension).
// The grammar walks T -> PD -> D -> T with genre-specific weights, picks a
// chord for each function from the genre family's pool, frames the phrase
// with a cadence (authentic V-I, half cadence on V, plagal IV-I), then adds
// applied (secondary) dominants and tritone substitutions. It writes Roman
// numerals, so the result is parsed, coloured and voiced like the library.
namespace grammar
{
// One dialect of harmony: which chords are HOME, AWAY and TENSION, and how often.
struct Family
{
    const char* name;
    int scale;                       // default PNORDE scale
    const char* tonic;               // "roman:weight ..."
    const char* predominant;
    const char* dominant;
    std::array<int, 9> moves;        // from T/PD/D to T/PD/D (weights)
    int halfCadence;                 // % of loops ending on D (else PD: plagal / modal)
    int applied;                     // % chance of an applied dominant
    int tritone;                     // % chance V7 -> bII7
};
// The table of dialects.
inline const Family& family(int f) noexcept
{
    static const std::array<Family, 20> table {{
        { "major",      1, "I:6 vi:4 iii:1",              "IV:6 ii:3",                   "V:6 V7sus4:1",
          {{15,55,30, 15,20,65, 70,15,15}}, 65, 15, 0 },
        { "minor",      2, "i:6 bIII:3 bVI:2",            "iv:4 bVI:4 iih7:1",           "bVII:5 V7:2 v:2",
          {{15,50,35, 15,20,65, 65,20,15}}, 70, 10, 0 },
        { "modal rock", 12, "I:6 vi:1",                   "IV:6 bVII:4 bIII:1 ii:1",     "V:4 bVII:3",
          {{15,60,25, 20,25,55, 60,30,10}}, 55, 5, 0 },
        { "jazz",       1, "Imaj7:5 iii7:2 vi7:3 I6:1",   "ii7:7 IVmaj7:2 iv7:1 II7:1",  "V7:6 bII7:1 bVII7:1 viih7:1",
          {{10,60,30, 10,10,80, 75,15,10}}, 75, 45, 30 },
        { "classical",  1, "I:6 vi:3 I/III:1",            "IV:4 ii:3 ii/IV:2",           "V:5 V7:4 viio/II:1",
          {{10,55,35, 10,15,75, 70,20,10}}, 50, 20, 0 },
        { "cinematic",  2, "i:5 bVI:3 bIII:2 III:1",      "iv:3 bVI:2 IV:2 bII:1",       "bVII:4 V:2 v:1",
          {{20,50,30, 20,25,55, 55,30,15}}, 60, 5, 0 },
        { "blues",      6, "I7:6",                        "IV7:6 ii7:1",                 "V7:5 IV7:1",
          {{35,45,20, 40,20,40, 60,30,10}}, 80, 10, 5 },
        { "gospel",     1, "I:5 vi7:2 iii7:2",            "IV:5 ii7:3 iv6:2 #ivo7:1",    "V7sus4:3 IV/V:3 V7:3",
          {{15,60,25, 15,25,60, 70,20,10}}, 60, 35, 10 },
        { "dorian vamp", 3, "i7:6",                       "IV7:5 ii7:2 bIIImaj7:1",      "bVII7:3 v7:2",
          {{30,50,20, 40,20,40, 60,30,10}}, 50, 5, 0 },
        { "andalusian", 9, "i:6",                         "bVII:4 bVI:4 iv:2",           "V7:6 bII:2",
          {{10,70,20, 10,40,50, 80,10,10}}, 90, 0, 0 },
        { "city pop",   1, "vi7:3 I:3 iii7:3 Imaj7:2",    "IVmaj7:6 ii7:3 iv6:1",        "V7:5 III7:2 V7sus4:2",
          {{15,55,30, 15,20,65, 65,20,15}}, 65, 30, 5 },
        { "metal",      2, "I5:6",                        "bVI5:4 bVII5:4 bIII5:2 IV5:1", "bII5:2 bVII5:3 V5:1",
          {{25,45,30, 20,30,50, 60,30,10}}, 60, 0, 0 },
        // v0.9.9
        { "j-rock",     1, "vi:4 I:3 iii:2",              "IV:7 ii:2 bVI:1",             "V:6 III7:2 bVII:1",
          {{15,55,30, 15,20,65, 65,20,15}}, 55, 20, 0 },
        { "disco",      1, "Imaj7:4 vi7:4 iii7:2",        "ii7:6 IVmaj7:4",              "V7:4 V7sus4:3 bVII7:1",
          {{10,60,30, 10,20,70, 75,15,10}}, 70, 30, 5 },
        { "prog",       2, "i:5 bIII:3 bVI:2 I:1",        "iv:3 bVII:3 bII:1 IV:2",      "V:3 bVII:3 bVI:2",
          {{20,45,35, 20,30,50, 50,30,20}}, 55, 5, 0 },
        // v0.12.0 (numbers 15..19, used by PnordeGenreBook.h)
        { "indie",      1, "I:5 vi:3 iii:2 I/III:1",      "IV:6 ii:3 iv:1",              "V:5 bVII:1 V/VII:1",
          {{15,60,25, 20,25,55, 60,30,10}}, 50, 10, 0 },
        { "dream",      1, "Imaj7:5 vi7:3 iii7:2",        "IVmaj7:7 ii7:2 iv6:2",        "V7sus4:3 bVII:2 Vsus4:2",
          {{20,60,20, 25,35,40, 60,30,10}}, 30, 0, 0 },
        { "neo soul",   1, "Imaj7:3 vi7:4 iii7:3",        "ii7:6 IVmaj7:5 iv7:1",        "V7sus4:3 V7:3 III7:3 bII7:1",
          {{10,60,30, 15,25,60, 65,25,10}}, 60, 40, 25 },
        { "dark loop",  2, "i:7 bVI:2 bIII:1",            "bVI:5 iv:4 bII:1",            "v:3 V:2 bVII:3",
          {{15,60,25, 25,25,50, 65,25,10}}, 50, 0, 0 },
        { "country",    1, "I:7 vi:2 I/III:1",            "IV:6 ii:2 II7:1",             "V7:5 V:3",
          {{15,55,30, 25,10,65, 80,15,5}}, 65, 25, 0 },
    }};
    return table[static_cast<size_t>(std::clamp(f, 0, static_cast<int>(table.size()) - 1))];
}
// A chord and how often it is chosen.
struct Weighted { std::string roman; int weight; };
// Reads "I:6 vi:3" into such a list.
inline std::vector<Weighted> pool(const char* text)
{
    std::vector<Weighted> out;
    std::string s = text, word;
    s += ' ';
    for (char c : s)
    {
        if (c != ' ') { word += c; continue; }
        if (word.empty()) continue;
        const auto colon = word.find(':');
        out.push_back({ word.substr(0, colon), colon == std::string::npos ? 1 : std::max(1, std::atoi(word.c_str() + colon + 1)) });
        word.clear();
    }
    return out;
}
// Throws the dice, heavier entries win more often.
template <typename Rng>
// Rolls the dice, but some sides come up more often.
inline int weightedPick(const int* weights, int count, Rng& rng)
{
    int total = 0;
    for (int i = 0; i < count; ++i) total += std::max(0, weights[i]);
    if (total <= 0) return 0;
    int roll = rng.below(total);
    for (int i = 0; i < count; ++i) { roll -= std::max(0, weights[i]); if (roll < 0) return i; }
    return count - 1;
}
// Roman numeral for a root a number of semitones above the key (major spelling).
inline std::string romanFor(int semis, bool upper)
{
    static constexpr const char* names[12] = { "I", "bII", "II", "bIII", "III", "IV", "#IV", "V", "bVI", "VI", "bVII", "VII" };
    std::string r = names[((semis % 12) + 12) % 12];
    if (!upper) for (auto& c : r) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return r;
}
// A new progression as text.
struct Generated { std::string chords, functions, name; int scale = 1; int perBar = 1; };
// THE composer. Everything above exists for this function.
template <typename Rng>
// Makes a new progression by walking from chord to chord.
inline Generated generate(int familyIndex, int slots, int complexity, Rng& rng)
{
    const auto& f = family(familyIndex);
    const std::array<std::vector<Weighted>, 3> pools { pool(f.tonic), pool(f.predominant), pool(f.dominant) };
    std::vector<int> fn(static_cast<size_t>(slots), 0);
    // Cadence frame. Long phrases in classical style close with V-I; loops
    // usually end on the dominant (or plagal IV) so they fall back to bar 1.
    const bool authentic = slots >= 6 && (familyIndex == 4 ? rng.chance(75) : rng.chance(25));
    const bool half = !authentic && rng.chance(f.halfCadence);
    for (int s = 1; s < slots; ++s)
    {
        const int from = fn[static_cast<size_t>(s - 1)];
        int next = weightedPick(&f.moves[static_cast<size_t>(from * 3)], 3, rng);
        if (authentic && s == slots - 1) next = 0;
        else if (authentic && s == slots - 2) next = 2;
        else if (authentic && s == slots - 3) next = 1;
        else if (!authentic && s == slots - 1) next = half ? 2 : 1;
        // Don't sit on the tonic function for the second chord of a loop.
        if (s == 1 && next == 0 && slots > 2) next = 1;
        fn[static_cast<size_t>(s)] = next;
    }
    std::vector<std::string> romans(static_cast<size_t>(slots));
    for (int s = 0; s < slots; ++s)
    {
        const auto& choices = pools[static_cast<size_t>(fn[static_cast<size_t>(s)])];
        if (s == 0 || (authentic && s == slots - 1)) { romans[0 + static_cast<size_t>(s)] = choices.front().roman; continue; }
        std::vector<int> weights;
        for (const auto& c : choices)
        {
            int w = c.roman == romans[static_cast<size_t>(s - 1)] && choices.size() > 1 ? 0 : c.weight * 2;
            // Avoid ping-ponging between two chords (A B A B ...).
            if (s >= 2 && c.roman == romans[static_cast<size_t>(s - 2)] && choices.size() > 2) w /= 2;
            weights.push_back(w);
        }
        romans[static_cast<size_t>(s)] = choices[static_cast<size_t>(weightedPick(weights.data(), static_cast<int>(weights.size()), rng))].roman;
    }
    // Cadential 6/4 (I/V before V7) in classical style.
    if (familyIndex == 4 && authentic && slots >= 8 && complexity >= 40)
    { romans[static_cast<size_t>(slots - 3)] = "I/V"; fn[static_cast<size_t>(slots - 3)] = 2; romans[static_cast<size_t>(slots - 2)] = "V7"; }
    // Applied dominants: a dominant 7th a fifth above the NEXT chord.
    for (int s = 1; s < slots - 1; ++s)
    {
        if (fn[static_cast<size_t>(s)] == 2 || !rng.chance(f.applied * std::max(20, complexity) / 100)) continue;
        const auto target = parseToken(romans[static_cast<size_t>(s + 1)]);
        if (!target.ok || target.hold || target.power || target.degree == 0) continue;
        const bool stable = target.quality == int(Q::Major) || target.quality == int(Q::Minor)
            || target.quality == int(Q::Major7) || target.quality == int(Q::Minor7)
            || target.quality == int(Q::Dominant7) || target.quality == int(Q::Minor6) || target.quality == int(Q::Major6);
        if (!stable) continue;
        const int root = (target.degree + 7) % 12;
        if (root == 7) continue;                 // that's the ordinary V7
        romans[static_cast<size_t>(s)] = romanFor(root, true) + "7";
        fn[static_cast<size_t>(s)] = 2;
    }
    // Tritone substitution: V7 -> bII7 when it resolves to the tonic.
    for (int s = 0; s < slots; ++s)
    {
        const auto& next = romans[static_cast<size_t>((s + 1) % slots)];
        if (romans[static_cast<size_t>(s)] == "V7" && (next == "I" || next == "Imaj7" || next == "I6" || next == "i")
            && rng.chance(f.tritone)) romans[static_cast<size_t>(s)] = "bII7";
    }
    Generated g;
    for (int s = 0; s < slots; ++s)
    {
        g.chords += (s ? " " : "") + romans[static_cast<size_t>(s)];
        g.functions += std::string(s ? " " : "") + (fn[static_cast<size_t>(s)] == 0 ? "T" : fn[static_cast<size_t>(s)] == 1 ? "PD" : "D");
    }
    g.scale = f.scale;
    g.name = std::string("new ") + f.name + (authentic ? " (authentic cadence)" : half ? " (half cadence)" : " (plagal loop)");
    return g;
}
}

namespace detail
{
// Re-spell a chord in another 7-note scale: the same Roman numeral (scale
// step), with the quality that scale gives it (stacked thirds). In C Dorian
// ii7-V7-Imaj7 becomes Dm7-Gm7-Cm7: the real modal harmony on those steps.
// Tensions outside the scale are dropped after colouring.
inline void respell(ChordToken& t, int mask)
{
    if (t.hold || !t.ok) return;
    const ChordToken original = t;
    std::array<int, 7> notes {};
    int n = 0;
    for (int pc = 0; pc < 12 && n < 7; ++pc) if ((mask >> pc) & 1) notes[static_cast<size_t>(n++)] = pc;
    if (n != 7) return;
    const auto at = [&](int k) { return notes[static_cast<size_t>(((t.letter + k) % 7 + 7) % 7)]; };
    const int root = at(0);
    const auto rel = [&](int k) { return (at(k) - root + 12) % 12; };
    if (t.bassLetter >= 0) t.bassDegree = notes[static_cast<size_t>(t.bassLetter % 7)];
    t.degree = root;
    if (t.power) return;
    const int q = t.quality;
    const bool wantsSeventh = q == int(Q::Dominant7) || q == int(Q::Major7) || q == int(Q::Minor7) || q == int(Q::MinorMajor7)
        || q == int(Q::HalfDiminished7) || q == int(Q::Diminished7) || q == int(Q::Major6) || q == int(Q::Minor6) || q == int(Q::Dominant7Sus4);
    // The chord this scale step really has: the first quality, in order of
    // preference, whose every tone belongs to the scale. Stacked thirds
    // decide major vs minor; exotic steps (G-B-Db in double harmonic) fall
    // through to diminished, sus or augmented shapes instead of leaving it.
    const auto fits = [&](int quality) {
        const auto& recipe = PnordeChordBuilder::recipes[quality];
        for (int v = 0; v < recipe.voices; ++v)
            if (!((mask >> ((root + recipe.intervals[static_cast<size_t>(v)]) % 12)) & 1)) return false;
        return true;
    };
    std::vector<int> order;
    if (q == int(Q::Sus2)) order.push_back(int(Q::Sus2));
    if (q == int(Q::Dominant7Sus4)) order.push_back(int(Q::Dominant7Sus4));
    if (q == int(Q::Sus4) || q == int(Q::Dominant7Sus4)) order.push_back(int(Q::Sus4));
    const bool majorThird = rel(2) == 4;
    if (wantsSeventh)
    {
        if (majorThird) for (Q k : {Q::Major7, Q::Dominant7, Q::Major6}) order.push_back(int(k));
        for (Q k : {Q::Minor7, Q::MinorMajor7, Q::Minor6, Q::HalfDiminished7, Q::Diminished7, Q::Major7, Q::Dominant7, Q::Major6, Q::Dominant7Sus4})
            order.push_back(int(k));
    }
    if (majorThird) order.push_back(int(Q::Major));
    for (Q k : {Q::Minor, Q::Major, Q::Diminished, Q::Augmented, Q::Sus4, Q::Sus2}) order.push_back(int(k));
    t.quality = int(Q::Sus2);
    bool found = false;
    for (int quality : order) if (fits(quality)) { t.quality = quality; found = true; break; }
    if (!found)
    {
        // A dominant 7th with a flat 5th (G-B-Db-F in double harmonic major)?
        const bool b5 = ((mask >> ((root + 4) % 12)) & 1) && ((mask >> ((root + 6) % 12)) & 1) && ((mask >> ((root + 10) % 12)) & 1);
        if (b5) { t.quality = int(Q::Dominant7); t.tensions = PnordeChordExtensions::bit(PnordeChordExtensions::Flat5); return; }
        // Otherwise this step has no chord of its own: keep the written chord
        // (a borrowed, chromatic chord - modal mixture).
        t = original;
        return;
    }
    if (!PnordeChordExtensions::valid(t.quality, t.tensions)) t.tensions = 0;
}
// Does every chord tone of this quality on this root lie in the scale?
inline bool qualityInScale(int quality, int rootRelative, int mask) noexcept
{
    const auto& recipe = PnordeChordBuilder::recipes[quality];
    for (int v = 0; v < recipe.voices; ++v)
        if (!((mask >> ((rootRelative + recipe.intervals[static_cast<size_t>(v)]) % 12)) & 1)) return false;
    return true;
}
// Drop tensions that are not in the scale (after colouring a re-spelled chord).
inline Mask tensionsInScale(int quality, int root, Mask tensions, int mask, int key)
{
    Mask kept = tensions;
    for (unsigned k = 0; k < static_cast<unsigned>(PnordeChordExtensions::Tension::Count); ++k)
    {
        if (!(tensions & (Mask(1) << k))) continue;
        const int pc = ((root + PnordeChordExtensions::options[k].semitones - key) % 12 + 12) % 12;
        if (!((mask >> pc) & 1)) kept &= ~(Mask(1) << k);
    }
    return PnordeChordExtensions::valid(quality, kept) ? kept : 0;
}
// Parallel perfect 5ths / octaves between two voicings of the same size.
inline int parallels(const std::array<int, 12>& a, int na, const std::array<int, 12>& b, int nb) noexcept
{
    if (na != nb || na < 2) return 0;
    int found = 0;
    for (int i = 0; i < na; ++i)
        for (int j = i + 1; j < na; ++j)
        {
            const int ia = ((a[size_t(j)] - a[size_t(i)]) % 12 + 12) % 12, ib = ((b[size_t(j)] - b[size_t(i)]) % 12 + 12) % 12;
            const int mi = b[size_t(i)] - a[size_t(i)], mj = b[size_t(j)] - a[size_t(j)];
            if (ia == ib && (ia == 7 || ia == 0) && mi != 0 && (mi > 0) == (mj > 0)) ++found;
        }
    return found;
}
// One possible voicing with its price.
struct Candidate
{
    PnordeChordBuilder::Chord chord;
    int inversion = 0;
    int kind = 0;
    int left = 0;         // PIANO: notes in the left hand
    double cost = 0.0;
    bool fixed = false;   // v0.12.0: exact notes you chose
};
// PIANO voicing per genre (v0.10.0).
inline int pianoVoicing(int genre) noexcept
{
    using K = PnordeAdvancedVoicings::Kind;
    if (PnordeGenreBook::has(genre)) return PnordeGenreBook::page(genre).pianoVoicing;
    switch (genre)
    {
        case Jazz: case Bossa: case Funk: case RnB: case Techno: case HipHop: return K::PianoShell;
        case House: case AfroCuban: case Highlife: case Flamenco: return K::PianoOctaves;
        case Metal: case PostPunk: return K::PianoFifths;
        case Cinematic: case Orchestral: case Ballad: case MathRock: case ProgRock: return K::PianoOpen;
        default: return K::PianoTwoHands;
    }
}
}

// v0.9.8: the genre's plan for a player. The four original players have one per
// genre; ukulele, banjo and mandolin use the ukulele grip, the oud thin root voicings
// (their rhythms come from PnordeFlow's instrumentation data).
inline Plan planFor(int genre, int performer) noexcept
{
    const auto& p = profile(std::clamp(genre, 0, genreCount - 1));
    if (performer >= guitar && performer <= strings) return p.plans[static_cast<size_t>(performer - 1)];
    if (performer == piano) return Plan { "", "", "", 0, detail::pianoVoicing(genre) };
    return Plan { "", "", "", 0, performer == oud ? detail::vInv : detail::vUke };
}
namespace detail
{
// The same melody on a 1/8 grid: an off-16th note moves to its 8th.
inline PnordeCompositionEngine::Phrase inEighths(const PnordeCompositionEngine::Phrase& m)
{
    PnordeCompositionEngine::Phrase eighths = m;
    eighths.length = std::max(1, m.length / 2);
    for (int j = 0; j < eighths.length; ++j)
    {
        const size_t a = static_cast<size_t>(2 * j), b = a + 1, k = static_cast<size_t>(j);
        const size_t from = !m.gates[a] && b < static_cast<size_t>(m.length) && m.gates[b] ? b : a;
        eighths.gates[k] = m.gates[a] || (b < static_cast<size_t>(m.length) && m.gates[b]);
        eighths.pitch[k] = m.pitch[from]; eighths.octave[k] = m.octave[from];
        eighths.velocity[k] = m.velocity[from]; eighths.duration[k] = m.duration[from];
        eighths.slide[k] = m.slide[from]; eighths.pressure[k] = m.pressure[from];
    }
    for (int j = eighths.length; j < m.length; ++j) eighths.gates[static_cast<size_t>(j)] = false;
    return eighths;
}
}
// ---- v0.15.0 the melody from the chords (PnordeMelody.h does the thinking) -----------------------
namespace detail
{
// The scale the melody may use, in tenths of a semitone. A chromatic or free scale says nothing about
// the key, so then the major or minor scale that fits the chords best is taken.
inline std::vector<int> melodyScale(int scale, int key, const std::vector<PnordeMelody::ChordIn>& chords)
{
    const auto tones = scaleTones(scale);
    if (tones.size() >= 5 && tones.size() <= 8)
    {
        std::vector<int> out;
        for (double t : tones) out.push_back(static_cast<int>(std::lround(t * 10.0)));
        return out;
    }
    int best = 1, most = -1;
    for (int candidate : { 1, 2, 3, 12, 9 })                    // major, minor, dorian, mixolydian, harmonic minor
    {
        const int mask = scaleMask(candidate);
        int fits = 0;
        for (const auto& c : chords) for (int n = 0; n < 12; ++n) if (c.notes >> n & 1) fits += (mask >> (((n - key) % 12 + 12) % 12) & 1) ? c.length : 0;
        if (fits > most) { most = fits; best = candidate; }
    }
    return melodyScale(best, key, {});
}
// The chords as the melody sees them: held steps joined, note names, the highest note.
inline std::vector<PnordeMelody::ChordIn> underMelody(const std::vector<ChordSlot>& chords, int slotSteps, int length, int key, int scale)
{
    std::vector<PnordeMelody::ChordIn> out;
    if (chords.empty()) return out;
    const int mask = scaleMask(scale);
    for (int at = 0, s = 0; at < length; at += slotSteps, ++s)
    {
        const auto& c = chords[static_cast<size_t>(s) % chords.size()];
        PnordeMelody::ChordIn in;
        in.start = at; in.length = std::min(slotSteps, length - at); in.root = ((c.root % 12) + 12) % 12; in.top = 0;
        for (int v = 0; v < c.count; ++v)
            if (const int n = c.notes[static_cast<size_t>(v)]; n >= 0) { in.notes |= 1 << (n % 12); in.top = std::max(in.top, n); }
        if (in.notes == 0) { if (!out.empty()) out.back().length += in.length; continue; }
        const bool named = c.recipe != 0 || c.power || c.quality != 0;
        // A 5th the player left out still belongs. A power chord takes the scale's own 3rd.
        if (c.power)
            for (int third : { 4, 3 })
                if (mask >> (((in.root + third - key) % 12 + 12) % 12) & 1) { in.notes |= 1 << ((in.root + third) % 12); break; }
        if (named && !c.power && c.quality >= 0 && c.quality < PnordeChordBuilder::qualityCount()
            && !PnordeChordExtensions::has(c.tensions, PnordeChordExtensions::Flat5) && !PnordeChordExtensions::has(c.tensions, PnordeChordExtensions::Sharp5)
            && !PnordeChordExtensions::has(c.tensions, PnordeChordExtensions::Flat13))
        {
            const auto& recipe = PnordeChordBuilder::recipes[c.quality];
            for (int v = 0; v < recipe.voices; ++v) if (recipe.intervals[static_cast<size_t>(v)] == 7) in.notes |= 1 << ((in.root + 7) % 12);
        }
        if (!named)
        {   // notes without a name (a CHORD lane played in by hand): the lowest one is the root
            int low = 127;
            for (int v = 0; v < c.count; ++v) if (c.notes[static_cast<size_t>(v)] >= 0) low = std::min(low, c.notes[static_cast<size_t>(v)]);
            in.root = low % 12;
        }
        if (!out.empty() && PnordeMelody::detail::sameHarmony(out.back(), in) && out.back().top == in.top) out.back().length += in.length;
        else out.push_back(in);
    }
    if (!out.empty() && out.front().start > 0) { out.front().length += out.front().start; out.front().start = 0; }
    return out;
}
// Meter and scale for PnordeMelody.
inline PnordeMelody::Wishes melodyWishes(const Result& r, const PnordeMelody::Wishes& wishes, const Profile& p)
{
    auto w = wishes;
    w.key = r.key; w.barSteps = r.barSteps;
    w.length = std::min(r.bars * r.barSteps, 2 * PnordeCompositionEngine::maxSteps);
    // Swung eighths, and more than 128 sixteenths, are written in eighth notes.
    w.grid = r.swing >= 62 || w.length > PnordeCompositionEngine::maxSteps ? 2 : 1;
    if (microtonal(r.scale)) w.borrow = false;                       // a quarter-tone scale is played as it is
    const auto& m = PnordeMeter::get(r.meter);
    w.beats.clear();
    if (m.denominator == 4) w.beats.assign(static_cast<size_t>(m.units), 4);
    else for (int g : m.groups) if (g > 0) w.beats.push_back(g * 2);
    w.rhythms.clear();
    if (r.meter == PnordeMeter::m44) for (const char* row : p.rhythms) w.rhythms.push_back(row);
    return w;
}
// Fills r.melody (the lanes) and r.line (what every note does).
inline void writeTune(Result& r, const Options& o, const Profile& p, int slotSteps)
{
    r.asked = melodyWishes(r, o.tune, p);
    r.under = underMelody(r.chords, slotSteps, r.asked.length, r.key, r.scale);
    r.asked.scale = melodyScale(r.scale, r.key, r.under);
    r.line = PnordeMelody::make(r.under, r.asked);
    auto& m = r.melody;
    m = {};
    r.melodyDivision = r.asked.grid;
    m.length = std::min(PnordeCompositionEngine::maxSteps, r.asked.length / r.asked.grid);
    r.microMelody = microtonal(r.scale);
    // PNORDE plays PITCH through the song's SCALE. A note borrowed from a chord needs all twelve.
    m.scale = r.line.borrowed ? 0 : r.scale;
    const auto steps = PnordeMelody::toSteps(r.line, r.asked.length, r.asked.grid, std::clamp(p.melodyGate + 12, 70, 96));
    int held = 0;
    for (int i = 0; i < m.length; ++i)
    {
        const auto k = static_cast<size_t>(i);
        const auto& s = steps[k];
        m.gates[k] = s.on; m.velocity[k] = s.on ? s.velocity : 70; m.duration[k] = s.gate; m.slide[k] = s.slide;
        PnordeCompositionEngine::encodePitch(s.pitch / 10.0 - 60.0 - r.key, r.key, m.pitch[k], m.octave[k]);
        held = s.on && s.slide > 0 ? held + 1 : 0;                    // a long note grows a little
        m.pressure[k] = std::clamp((s.on ? s.velocity - 45 : 20) + 4 * std::min(held, 6), 0, 100);
    }
    r.hasMelody = !r.line.empty();
}
}
struct BassNote { double start = 0.0, end = 0.0; int note = 0, strength = 100; };      // v0.21.0: beats, MIDI note, 1..127
// ---- v0.21.0 the bass line -------------------------------------------------------------------------
// A bass line is a low melody: the same lanes (SEQ, PITCH, OCTAVE, VELOCITY, GATE, SLIDE), the same picture,
// the same APPLY. Only the way it is thought up is another one (PnordeBassLines.h).
namespace detail
{
// Where the strum strikes, one number per sixteenth (0 = nothing), for LIKE THE STRUM.
inline std::vector<int> strumHits(const Result& r, int slotSteps)
{
    std::vector<int> out(static_cast<size_t>(std::max(1, static_cast<int>(r.chords.size()) * slotSteps)), 0);
    for (size_t s = 0; s < r.chords.size(); ++s)
    {
        const auto& c = r.chords[s];
        const double from = static_cast<double>(s) * slotSteps * 0.25, to = from + slotSteps * 0.25;
        if (!c.held && c.count > 0) out[s * static_cast<size_t>(slotSteps)] = std::max(out[s * static_cast<size_t>(slotSteps)], r.strums ? 0 : 100);
        if (!r.strums || c.count <= 0) continue;
        const auto& p = PnordeStrum::pattern(PnordeStrum::patternOf(c.strumPacked));
        const int g = PnordeStrum::gridOf(c.strumPacked);
        const double grid = PnordeStrum::gridBeats(g > 0 ? g : p.grid);
        if (p.oneShot || !(grid > 0.01)) { out[s * static_cast<size_t>(slotSteps)] = 100; continue; }
        for (auto k = static_cast<std::int64_t>(std::ceil(from / grid - 1.0e-6)); k * grid < to - 1.0e-6; ++k)
        {
            const auto h = PnordeStrum::hitAt(p.score, k, std::clamp(c.count, 1, 12), c.notes.data());
            if (h.kind != PnordeStrum::Hit::strike || h.muted) continue;
            const auto at = static_cast<size_t>(std::lround(k * grid * 4.0));
            if (at < out.size()) out[at] = std::max(out[at], std::clamp(static_cast<int>(std::lround(90.0f * h.velocity)), 1, 127));
        }
    }
    return out;
}
// The chords as a bass player sees them.
inline PnordeBassLines::Song bassSong(const Result& r, int slotSteps)
{
    PnordeBassLines::Song song;
    const int mask = scaleMask(r.scale);
    song.meter = r.meter;
    song.tonality = { r.key, ((mask << r.key) | (mask >> (12 - r.key))) & 0xfff };
    int at = 0;
    for (const auto& c : r.chords)
    {
        PnordeBass::Harmony h;
        int notes = 0, low = 127;
        for (int v = 0; v < c.count; ++v) if (const int n = c.notes[static_cast<size_t>(v)]; n >= 0) { notes |= 1 << (n % 12); low = std::min(low, n); }
        if (notes != 0)
        {
            const bool named = c.recipe != 0 || c.power || c.quality != 0;
            h = PnordeBass::harmonyOf(named ? c.root : PnordeBass::rootOf(notes, low % 12), notes, song.tonality.scale, named ? c.bass : -1);
        }
        else if (!song.chords.empty()) h = song.chords.back().harmony;
        const double beats = slotSteps * 0.25;
        if (!song.chords.empty() && song.chords.back().harmony == h) song.chords.back().beats += beats;
        else song.chords.push_back({ at * 0.25, beats, h });
        at += slotSteps;
    }
    song.hits = strumHits(r, slotSteps);
    return song;
}
// STAY IN THE SCALE: a leading note from outside goes to the nearest note of the scale that is not in its chord's way.
inline int insideScale(int note, int mask) noexcept
{ for (int d = 0; d < 4; ++d) for (int way : { -d, d }) if (mask >> PnordeBass::pc(note + way) & 1) return note + way; return note; }
// Notes of a bass -> SEQ, PITCH, OCTAVE, VELOCITY, GATE and SLIDE. `unit` = beats of one step. A note that lasts several
// steps is held: full gates, and a slide on every step after the first. `drawn` gets the notes as the lanes play them, in steps.
inline void fillBassLanes(PnordeCompositionEngine::Phrase& m, const std::vector<BassNote>& notes, double unit, int count, int key, std::vector<PnordeMelody::Note>* drawn)
{
    struct Cell { bool on = false; int note = 60, velocity = 70, gate = 100, slide = 0; };
    std::vector<Cell> cells(static_cast<size_t>(std::max(1, count)));
    std::vector<PnordeMelody::Note> list;
    for (const auto& n : notes)
    {
        const int from = static_cast<int>(std::floor(n.start / unit + 1.0e-6));
        if (from < 0 || from >= count) continue;
        auto& first = cells[static_cast<size_t>(from)];
        if (first.on)
        {
            if (first.slide == 0) continue;                              // written in eighth notes: the sixteenth between them has no room
            auto& before = list.back();                                   // the end of the note before reaches into this step: it ends earlier
            before.length = std::max(1, from - before.start);
            cells[static_cast<size_t>(from - 1)].gate = 96;
            for (int k = from; k < count && cells[static_cast<size_t>(k)].slide != 0; ++k) cells[static_cast<size_t>(k)] = {};
        }
        const double long_ = std::max(0.1, n.end / unit - from);
        const int full = std::max(1, static_cast<int>(std::ceil(long_ - 1.0e-6)));
        for (int k = from; k < from + full && k < count; ++k)
            cells[static_cast<size_t>(k)] = { true, n.note, std::clamp(static_cast<int>(std::lround(n.strength / 1.27)), 1, 100),
                                              k == from + full - 1 ? std::clamp(static_cast<int>(std::lround(100.0 * (long_ - (full - 1)))), 5, 99) : 100, k > from ? 1 : 0 };
        PnordeMelody::Note d;
        d.start = from; d.length = std::min(full, count - from); d.pitch = n.note * 10; d.velocity = first.velocity;
        list.push_back(d);
    }
    m.length = count;
    int kept = list.empty() ? 36 : list.front().pitch / 10;               // a step without a note keeps the pitch before it
    for (int i = 0; i < count; ++i)
    {
        const auto k = static_cast<size_t>(i);
        const auto& c = cells[k];
        if (c.on) kept = c.note;
        m.gates[k] = c.on; m.velocity[k] = c.velocity; m.duration[k] = c.gate; m.slide[k] = c.slide; m.pressure[k] = 0;
        PnordeCompositionEngine::encodePitch(kept - 60.0 - key, key, m.pitch[k], m.octave[k]);
    }
    if (drawn != nullptr) *drawn = std::move(list);
}
// A bass line -> notes and lanes, exactly as writeTune() does it with a melody.
inline void writeBassLine(Result& r, const Options& o, const Profile& p, int slotSteps)
{
    r.lineKind = bassLine;
    r.asked = melodyWishes(r, o.tune, p);
    r.under = underMelody(r.chords, slotSteps, r.asked.length, r.key, r.scale);
    r.asked.scale = melodyScale(r.scale, r.key, r.under);
    r.line = {};
    const auto song = bassSong(r, slotSteps);
    auto lane = PnordeBassLines::write(song, o.bass).lane;
    lane.swing = PnordeSwing::straight;                              // the SEQ lane swings, not the notes
    const int grid = r.asked.grid, length = r.asked.length;
    const int count = std::min(PnordeCompositionEngine::maxSteps, length / grid);
    std::vector<BassNote> notes;
    PnordeBass::listen(lane, song.tonality, 0.0, length * 0.25, [&](double at) { return song.at(at); }, [&](double at) { return song.after(at); },
        [&](double start, double end, int note, int strength)
        {
            if (!r.asked.borrow) { note = insideScale(note, song.tonality.scale); if (note < o.bass.lowest) note += 12; }
            notes.push_back({ start, end, note, strength });
        });
    auto& m = r.melody;
    m = {};
    fillBassLanes(m, notes, 0.25 * grid, count, r.key, &r.line.notes);
    int bottom = 1279, topmost = 0;
    for (auto& n : r.line.notes)
    {
        n.start *= grid; n.length *= grid;
        bottom = std::min(bottom, n.pitch); topmost = std::max(topmost, n.pitch);
        r.line.borrowed = r.line.borrowed || std::find(r.asked.scale.begin(), r.asked.scale.end(), PnordeBass::pc(n.pitch / 10 - r.key) * 10) == r.asked.scale.end();
    }
    r.line.low = r.line.notes.empty() ? 0 : bottom; r.line.high = topmost;
    if (!r.line.notes.empty() && !r.under.empty()) PnordeMelody::jobsOf(r.line.notes, r.under, r.asked);
    for (const auto& n : r.line.notes) ++r.line.count[static_cast<size_t>(n.job)];
    r.melodyDivision = grid;
    r.microMelody = microtonal(r.scale);
    m.scale = r.line.borrowed && !microtonal(r.scale) ? 0 : r.scale;
    r.hasMelody = !r.line.empty();
}
}
// What every note of the melody does, for any result: also the melodies of older songs.
inline std::vector<PnordeMelody::Note> melodyNotes(const Result& r)
{
    if (!r.line.empty()) return r.line.notes;
    std::vector<PnordeMelody::Note> out;
    if (!r.hasMelody) return out;
    const auto& m = r.melody;
    const int grid = r.melodyDivision == 2 ? 2 : 1;
    int before = 0;
    for (int i = 0; i < std::min(m.length, PnordeCompositionEngine::maxSteps); ++i)
    {
        const auto k = static_cast<size_t>(i);
        if (!m.gates[k]) continue;
        const int pitch = 600 + 10 * r.key + 120 * m.octave[k] + m.pitch[k];
        if (i > 0 && !out.empty() && PnordeMelody::carriesOn(m.gates[k - 1], before, m.duration[k - 1], true, pitch, m.slide[k])) { out.back().length += grid; continue; }
        PnordeMelody::Note n;
        n.start = i * grid; n.length = grid; n.pitch = pitch; n.velocity = m.velocity[k];
        out.push_back(n); before = pitch;
    }
    const auto w = detail::melodyWishes(r, {}, profile(r.genre));
    auto wishes = w;
    const auto under = detail::underMelody(r.chords, std::max(1, r.barSteps / std::max(1, r.perBar)), std::max(16, m.length * grid), r.key, r.scale);
    wishes.scale = detail::melodyScale(r.scale, r.key, under);
    PnordeMelody::jobsOf(out, under, wishes);
    return out;
}

// The whole job: chords, voices, strum, melody and feel for these settings.
inline Result generate(const Options& o)
{
    using namespace detail;
    Result r;
    const int genre = std::clamp(o.genre, 0, genreCount - 1);
    const auto& p = profile(genre);
    const auto feel = style(genre);
    Rng rng(o.seed * 2654435761u + static_cast<std::uint32_t>(genre) * 40503u + 17u);
    r.genre = genre;
    r.key = ((o.key % 12) + 12) % 12;
    r.mode = std::clamp(o.mode, 0, modeCount - 1);
    r.performer = resolvedPerformer(p, o.performer);
    r.bars = o.bars <= 2 ? 2 : o.bars <= 4 ? 4 : 8;
    r.swing = o.swing < 0 ? feel.swing : o.swing == 0 ? 0 : std::clamp(o.swing, 50, 75);
    r.chordVelocity = p.chordVelocity;
    r.humanise = o.humanise < 0 ? feel.humanise : std::clamp(o.humanise, 0, 100);
    r.noteLength = o.noteLength < 0 ? PnordeStrum::lengthNatural : std::clamp(o.noteLength, 0, 100);
    {
        int depth = 0;
        const int g = grooveFor(genre, depth);
        r.groove = o.groove >= 0 ? std::clamp(o.groove, 0, PnordeGroove::templateCount - 1) : g;
        r.grooveDepth = o.grooveDepth >= 0 ? std::clamp(o.grooveDepth, 0, 100) : (o.groove >= 0 && depth == 0 ? 60 : depth);
        r.balance = o.balance >= 0 ? std::clamp(o.balance, 0, 100) : defaultBalance(r.performer);
        r.keepFeel = o.feel == -2;
        r.feelPreset = o.feel >= 0 ? std::clamp(o.feel, 0, PnordeFeel::presetCount - 1) : PnordeFeel::presetFor(genre, r.performer);
    }
    const int count = progressionCount(genre);
    if (count == 0) return r;
    // v0.12.0: `line` comes straight from the blocks; `blockOf` = which block a slot plays.
    const bool useBlocks = !o.blocks.empty() && !(r.mode == melodyOnly && !o.given.empty());
    std::vector<int> blockOf;

    // ---- where the harmony comes from: the curated library or the grammar --
    std::string chordsA, chordsB;
    int sourceScale = 1;
    // v0.9.5 YOUR CHORDS: typed by the user (progression == -3).
    const bool useUser = o.progression == -3 && !useBlocks;
    user::Parsed typed;
    if (useUser)
    {
        typed = user::parse(o.userChords, r.key);
        if (!typed.ok) { r.userError = typed.error; return r; }
    }
    // (-4 was an experimental mode of v0.9.9; anything unknown means "surprise me".)
    const bool surprise = o.progression == -1 || o.progression == -4;
    const bool useGrammar = !useUser && !useBlocks && (o.progression == -2 || (surprise && rng.chance(40)));
    if (useBlocks)
    {
        // The coarsest grid that every chord change fits on: a bar, half a bar or a beat.
        const int meter = PnordeMeter::clampIndex(o.meter), barBeats = beatsPerBar(meter);
        int total = 0, grid = barBeats;
        for (const auto& b : o.blocks) { total += std::max(1, b.beats); grid = std::gcd(grid, std::max(1, b.beats)); }
        if (meter != PnordeMeter::m44 && grid != barBeats) grid = 1;
        r.bars = std::clamp((total + barBeats - 1) / barBeats, 1, mostBars(meter));
        r.perBar = barBeats / grid;
        int block = 0, left = std::max(1, o.blocks[0].beats);
        for (int slot = 0; slot < r.bars * r.perBar; ++slot)
        {
            // The last chord rings on until its bar is full.
            while (left <= 0 && block + 1 < static_cast<int>(o.blocks.size())) left += std::max(1, o.blocks[static_cast<size_t>(++block)].beats);
            blockOf.push_back(block);
            left -= grid;
        }
        sourceScale = o.scale >= 0 ? o.scale : 1;
        r.user = true;
        r.userBars = r.bars;
        r.progressionName = r.progressionNameB = "YOUR PROGRESSION";
    }
    else if (useUser)
    {
        r.user = true;
        r.userBars = typed.bars;
        r.perBar = typed.perBar;
        r.bars = std::max(r.bars, typed.bars <= 2 ? 2 : typed.bars <= 4 ? 4 : 8);   // a short progression loops
        sourceScale = user::guessScale(typed.tokens);
        if (o.treatment == 2) user::reharmonise(typed.tokens, r.perBar, r.reharm, o.complexity, rng);
        r.progressionName = r.progressionNameB = std::string("YOUR CHORDS")
            + (o.treatment == 0 ? " (exact)" : o.treatment == 2 ? " (reharmonised)" : " (coloured)");
    }
    else if (useGrammar)
    {
        r.perBar = r.bars == 2 || (feel.grammar == 3 && o.complexity >= 70) ? 2 : 1;
        const auto g = grammar::generate(feel.grammar, r.bars * r.perBar, o.complexity, rng);
        chordsA = chordsB = g.chords;
        sourceScale = g.scale;
        r.progressionName = r.progressionNameB = g.name + ": " + g.chords;
        r.functions = g.functions;
        r.grammar = true;
    }
    else
    {
        const int pick = o.progression >= 0 && o.progression < count ? o.progression : rng.below(count);
        const Progression* a = progressionAt(genre, pick);
        // A B section (second half of 8 bars) when complexity asks for contrast.
        const Progression* b = a;
        if (r.bars == 8 && o.complexity >= 50 && count > 1)
        {
            int other = rng.below(count - 1);
            if (other >= pick) ++other;
            const Progression* candidate = progressionAt(genre, other);
            if (candidate != nullptr && candidate->perBar == a->perBar && candidate->scale == a->scale) b = candidate;
        }
        r.perBar = a->perBar;
        sourceScale = a->scale;
        chordsA = a->chords; chordsB = b->chords;
        r.progressionName = a->name;
        r.progressionNameB = b->name;
    }
    r.scale = PnordeTunings::effective(o.scale >= 0 && o.scale < PnordeScales::count ? o.scale : sourceScale);
    if (r.mode == melodyOnly && !o.given.empty() && o.scale < 0 && o.givenScale >= 0) r.scale = PnordeTunings::effective(o.givenScale);
    // Re-spell the chords in the chosen 7-note scale (modes, jazz minor modes...).
    const bool respelling = !useUser && !useBlocks && o.scale >= 0 && heptatonic(r.scale) && r.scale != sourceScale;
    r.remapped = respelling;
    const int chordMask = scaleMask(r.scale);
    // v0.9.8 METER: other time signatures count in beats (x/4) or eighths (x/8).
    r.meter = PnordeMeter::clampIndex(o.meter);
    const auto& meterInfo = PnordeMeter::get(r.meter);
    const bool otherMeter = r.meter != PnordeMeter::m44;
    if (otherMeter && !useBlocks && r.perBar == 2 && (meterInfo.units % 2) != 0) r.perBar = 1;   // 3/4, 5/4, 7/8, 9/8: a chord a bar
    r.barSteps = PnordeMeter::steps16(r.meter);
    if (o.exactBars > 0 && !useBlocks) r.bars = std::clamp(o.exactBars, 1, 16);
    if (otherMeter && !useBlocks && r.mode != chordsOnly)
        while (r.bars > 2 && r.bars * r.barSteps > PnordeCompositionEngine::maxSteps) r.bars /= 2;
    r.chordDivision = otherMeter ? meterInfo.unitDivision : r.perBar == 4 ? 3 : r.perBar == 2 ? 4 : 5;
    r.stepsPerSlot = otherMeter ? std::max(1, meterInfo.units / r.perBar) : 1;
    const int slots = r.bars * r.perBar;
    const auto tokensA = useUser ? typed.tokens : parseProgression(chordsA.c_str());
    const auto tokensB = useUser ? typed.tokens : parseProgression(chordsB.c_str());
    if (!useBlocks && (tokensA.empty() || tokensB.empty())) return r;
    const int level = o.extensions < 20 ? 0 : o.extensions < 50 ? 1 : o.extensions < 80 ? 2 : 3;
    // v0.9.8 FLOW: the player's own instrument, the genre's instrumentation data,
    // and variations / fills that stay close in density (see PnordeFlow.h).
    const Plan plan = planFor(r.genre, r.performer);
    const auto flow = PnordeFlow::choose(genre, r.performer, r.meter, o.seed, genreName(genre), o.mainPattern);
    const int mainPattern = flow.main;
    const auto mayPlay = [&r](int pattern) { return pattern >= 0 && PnordeFlow::usable(pattern, r.performer, r.meter); };
    const int variationPattern = mayPlay(o.variationPattern) ? o.variationPattern : flow.variation;
    const int fillPattern = mayPlay(o.fillPattern) ? o.fillPattern : flow.fill;
    r.mainPattern = mainPattern; r.variationPattern = variationPattern; r.fillPattern = fillPattern;
    r.arpGrid = otherMeter ? 0 : plan.grid;
    // The old per-genre note value only re-clocks arpeggios in 4/4 (anything else plays its own).
    const int planGrid = !otherMeter && PnordeStrum::pattern(mainPattern).family == PnordeStrum::arp ? plan.grid : 0;
    // v0.9.5 VOICING: the genre + player's pick, one the user chose, or a new one each REROLL.
    int kind = plan.voicing;
    if (o.voicing >= 0 && o.voicing < int(PnordeAdvancedVoicings::Count)) kind = o.voicing;
    else if (o.voicing == -2)
    {
        const auto list = voicingChoices(r.performer, plan.voicing);
        kind = list[static_cast<size_t>(((o.seed * 2654435761u) >> 16) % static_cast<std::uint32_t>(list.size()))];
    }
    r.voicingKind = kind;
    const bool guitarShape = kind == detail::vComp || kind == detail::vGShell || kind == detail::vUke;
    // v0.9.6: each genre's player has its own register and note count.
    const Hands hand = hands(genre, r.performer);
    r.handRule = hand.rule;
    const double centre = hand.centre;

    // Pass 1: the chord tokens for each slot (holds resolved to the last chord).
    std::vector<ChordToken> line;
    line.reserve(static_cast<size_t>(slots));
    for (int s = 0; s < slots && useBlocks; ++s)
    {
        const auto& b = o.blocks[static_cast<size_t>(blockOf[static_cast<size_t>(s)])];
        ChordToken t;
        t.degree = ((b.root - o.key) % 12 + 12) % 12; t.quality = b.quality; t.tensions = b.tensions; t.power = b.power;
        t.letter = user::letterOf(t.degree); t.ok = true;
        if (b.bass >= 0 && b.bass != b.root) { t.bassDegree = ((b.bass - o.key) % 12 + 12) % 12; t.bassLetter = user::letterOf(t.bassDegree); }
        t.hold = s > 0 && blockOf[static_cast<size_t>(s)] == blockOf[static_cast<size_t>(s - 1)];
        line.push_back(t);
    }
    for (int s = 0; s < slots && !useBlocks; ++s)
    {
        // A real B section restarts its own progression half-way; otherwise
        // the progression simply continues (8-chord progressions play whole).
        const bool secondHalf = r.bars == 8 && s >= slots / 2 && chordsB != chordsA;
        const auto& tokens = secondHalf ? tokensB : tokensA;
        const int local = secondHalf ? s - slots / 2 : s;
        ChordToken t = tokens[static_cast<size_t>(local % static_cast<int>(tokens.size()))];
        if (t.hold && !line.empty()) { ChordToken h = line.back(); h.hold = true; line.push_back(h); continue; }
        if (respelling) respell(t, chordMask);
        line.push_back(t);
    }
    if (!r.reharm.empty())
    {
        std::vector<std::uint8_t> perSlot(static_cast<size_t>(slots), 0);
        for (int s = 0; s < slots; ++s) perSlot[static_cast<size_t>(s)] = r.reharm[static_cast<size_t>(s) % r.reharm.size()];
        r.reharm = perSlot;
    }
    // Pass 2: colour each chord (it needs to know the next one) and list the
    // voicings it could take.
    std::vector<ChordSlot> identity(static_cast<size_t>(slots));
    std::vector<std::vector<Candidate>> candidates(static_cast<size_t>(slots));
    for (int s = 0; s < slots; ++s)
    {
        ChordToken t = line[static_cast<size_t>(s)];
        if (t.hold && s > 0) continue;
        int next = -1;
        for (int k = s + 1; k < slots + 1; ++k)
        {
            const auto& n = line[static_cast<size_t>(k % slots)];
            if (!n.hold || k == slots) { next = n.degree; break; }
        }
        const int before = t.quality;
        if (!useBlocks && !(useUser && o.treatment == 0)) colour(p, t, level, next, rng);   // EXACT: as written
        // A re-spelled chord keeps colour only if the new 7th stays in the scale.
        if (respelling && !t.power && !qualityInScale(t.quality, t.degree, chordMask)) t.quality = before;
        auto& slot = identity[static_cast<size_t>(s)];
        slot.root = (o.key + t.degree) % 12;
        slot.quality = t.quality;
        slot.tensions = respelling ? tensionsInScale(t.quality, slot.root, t.tensions, chordMask, o.key) : t.tensions;
        slot.power = t.power;
        slot.bass = t.bassDegree >= 0 ? (o.key + t.bassDegree) % 12 : (o.bassNote ? slot.root : -1);
        if (useBlocks && o.blocks[static_cast<size_t>(blockOf[static_cast<size_t>(s)])].count > 0)
        {   // your own voicing: the only candidate, so the chords around it lead to it
            const auto& b = o.blocks[static_cast<size_t>(blockOf[static_cast<size_t>(s)])];
            Candidate c;
            c.chord.valid = true;
            c.chord.count = std::clamp(b.count, 1, 12);
            for (int v = 0; v < c.chord.count; ++v) c.chord.notes[static_cast<size_t>(v)] = b.notes[static_cast<size_t>(v)];
            c.fixed = true;
            candidates[static_cast<size_t>(s)].push_back(c);
            continue;
        }
        if (t.power) continue;
        // v0.10.0 PIANO: every two-hand position is a candidate; the path below picks.
        if (PnordeAdvancedVoicings::isPiano(kind))
        {
            const auto full = PnordeChordExtensions::generate(slot.quality, slot.root, 0, slot.tensions);
            for (int style : { kind - int(PnordeAdvancedVoicings::PianoTwoHands), 0 })
            {
                // A triad has no 7th for a shell: two plain hands instead.
                if (style + int(PnordeAdvancedVoicings::PianoTwoHands) == int(PnordeAdvancedVoicings::PianoShell)
                    && !PnordeAdvancedVoicings::seventhQuality(slot.quality)) continue;
                for (const auto& position : PnordePiano::positions(full, slot.root, slot.quality, style, slot.bass, hand.maxNotes, centre))
                {
                    Candidate c;
                    c.chord = position.chord; c.left = position.left; c.cost = position.cost; c.kind = int(PnordeAdvancedVoicings::PianoTwoHands) + style;
                    if (slot.bass >= 0 && slot.bass != slot.root)
                    {
                        const auto slash = c.chord.symbol.find('/');
                        if (slash != std::string::npos && c.chord.symbol.substr(slash) != "/9") c.chord.symbol.erase(slash);
                        c.chord.symbol += std::string("/") + PnordeChordBuilder::rootName(slot.bass);
                    }
                    candidates[static_cast<size_t>(s)].push_back(c);
                }
                if (!candidates[static_cast<size_t>(s)].empty()) break;
            }
        }
        const bool pianoDone = !candidates[static_cast<size_t>(s)].empty();
        const int useKind = PnordeAdvancedVoicings::isPiano(kind) ? 0 : kind;
        // v0.10.0: the style's rootless voicing may change form (A <-> B) from chord to
        // chord, as pianists do when the roots move by a 4th. A voicing you chose stays.
        const bool swapForms = o.voicing == -1 && o.voiceLeading && (useKind == detail::vRootA || useKind == detail::vRootB);
        const int inversions = useKind < 4 && o.voiceLeading ? PnordeChordBuilder::voicingCount(slot.quality) : swapForms ? 2 : 1;
        for (int inv = 0; inv < inversions && !pianoDone; ++inv)
        {
            const int thisKind = swapForms && inv == 1 ? (useKind == detail::vRootA ? detail::vRootB : detail::vRootA) : useKind;
            auto chord = build(slot.quality, slot.root, slot.tensions, thisKind, inv);
            if (!chord.valid || chord.count <= 0) continue;
            trimTo(chord, slot.root, hand.maxNotes);
            for (int shift : {0, -12, 12})
            {
                if (guitarShape && shift != 0) continue;
                if (!o.voiceLeading && shift != 0) continue;
                Candidate c;
                c.chord = chord;
                c.kind = thisKind;
                c.inversion = useKind < 4 ? inv : 0;
                bool inRange = true;
                for (int v = 0; v < chord.count; ++v)
                {
                    c.chord.notes[size_t(v)] = chord.notes[size_t(v)] + shift;
                    inRange &= c.chord.notes[size_t(v)] >= 28 && c.chord.notes[size_t(v)] <= 96;
                }
                if (!inRange) continue;
                std::array<int, 12> shifted {};
                for (int v = 0; v < chord.count; ++v) shifted[size_t(v)] = c.chord.notes[size_t(v)];
                c.cost = std::abs(centreOf(shifted, chord.count) - centre) * 0.6;
                // v0.10.0: muddy low intervals cost as much as they sound rough.
                c.cost += 3.0 * PnordeHands::roughness(shifted.data(), chord.count);
                // Outside the player's range costs a lot (but is still possible).
                for (int v = 0; v < chord.count; ++v)
                    c.cost += 3.0 * (std::max(0, hand.low - shifted[size_t(v)]) + std::max(0, shifted[size_t(v)] - hand.high));
                // Two hands must reach it (keys only: everyone else has strings or players).
                if (r.performer == keys && !PnordeHands::playable(shifted.data(), chord.count)) c.cost += 12.0;
                // Root position unless smoother motion wins; 6/4 chords are rare.
                c.cost += c.inversion * 1.5 + (c.inversion == 2 ? 3.0 : 0.0);
                if (s == 0 || s == slots - 1) c.cost += c.inversion * 4.0;
                candidates[static_cast<size_t>(s)].push_back(c);
            }
        }
        if (candidates[static_cast<size_t>(s)].empty())
        {
            Candidate c;
            c.chord = build(slot.quality, slot.root, slot.tensions, 0, 0);
            if (!c.chord.valid) return r;
            candidates[static_cast<size_t>(s)].push_back(c);
        }
    }
    // Pass 3: VOICE LEADING as a shortest path (Viterbi / dynamic programming)
    // over the whole progression: each voicing's own cost + how far every
    // voice moves (+ parallel 5ths/octaves in classical styles). The best
    // path is globally smooth, not just greedy chord-to-chord.
    std::vector<int> chosen(static_cast<size_t>(slots), 0);
    {
        std::vector<int> order;
        for (int s = 0; s < slots; ++s) if (!candidates[static_cast<size_t>(s)].empty()) order.push_back(s);
        std::vector<std::vector<double>> total(order.size());
        std::vector<std::vector<int>> back(order.size());
        for (size_t k = 0; k < order.size(); ++k)
        {
            const auto& here = candidates[static_cast<size_t>(order[k])];
            total[k].assign(here.size(), 0.0);
            back[k].assign(here.size(), 0);
            for (size_t c = 0; c < here.size(); ++c)
            {
                if (k == 0) { total[k][c] = here[c].cost; continue; }
                const auto& before = candidates[static_cast<size_t>(order[k - 1])];
                double best = 1.0e18;
                for (size_t q = 0; q < before.size(); ++q)
                {
                    std::array<int, 12> a {}, b {};
                    for (int v = 0; v < before[q].chord.count; ++v) a[size_t(v)] = before[q].chord.notes[size_t(v)];
                    for (int v = 0; v < here[c].chord.count; ++v) b[size_t(v)] = here[c].chord.notes[size_t(v)];
                    double step = o.voiceLeading ? movement(b, here[c].chord.count, a, before[q].chord.count, here[c].left, before[q].left) * 2.0 : 0.0;
                    if (feel.strict) step += 6.0 * parallels(a, before[q].chord.count, b, here[c].chord.count);
                    const double value = total[k - 1][q] + step;
                    if (value < best - 1.0e-9) { best = value; back[k][c] = static_cast<int>(q); }
                }
                total[k][c] = best + here[c].cost;
            }
        }
        if (!order.empty())
        {
            size_t k = order.size() - 1;
            int c = static_cast<int>(std::min_element(total[k].begin(), total[k].end()) - total[k].begin());
            for (;;)
            {
                chosen[static_cast<size_t>(order[k])] = c;
                if (k == 0) break;
                c = back[k][static_cast<size_t>(c)];
                --k;
            }
        }
    }
    // Pass 4: write the slots and choose how each is performed.
    for (int s = 0; s < slots; ++s)
    {
        ChordSlot slot;
        if (line[static_cast<size_t>(s)].hold && s > 0) { slot = r.chords.back(); slot.held = true; slot.slideFrom.fill(0); }
        else
        {
            slot = identity[static_cast<size_t>(s)];
            const bool fixed = !candidates[static_cast<size_t>(s)].empty() && candidates[static_cast<size_t>(s)].front().fixed;
            if (fixed)
            {
                const auto& b = o.blocks[static_cast<size_t>(blockOf[static_cast<size_t>(s)])];
                slot.count = std::clamp(b.count, 1, 12);
                slot.notes.fill(-1);
                for (int v = 0; v < slot.count; ++v) slot.notes[size_t(v)] = b.notes[size_t(v)];
                slot.slideFrom = b.slideFrom;
                if (slot.power) slot.symbol = std::string(PnordeChordBuilder::rootName(slot.root)) + "5";
                else
                {
                    slot.symbol = user::nameOf(slot.root, slot.quality, slot.tensions, slot.bass == slot.root ? -1 : slot.bass);
                    PnordeChordBuilderState::Recipe recipe;       // only gives the chord its name on the lane
                    recipe.quality = slot.quality; recipe.root = slot.root;
                    recipe.voicing = kind >= 4 ? kind : 0;
                    recipe.bass = slot.bass == slot.root ? -1 : slot.bass; recipe.extensions = slot.tensions;
                    slot.recipe = PnordeChordBuilderState::encode(recipe);
                }
            }
            else if (slot.power)
            {
                const int root = 36 + slot.root;         // C2..B2: drop-C / drop-D / standard low riffs
                slot.notes.fill(-1);
                slot.notes[0] = root; slot.notes[1] = root + 7; slot.notes[2] = root + 12;
                slot.count = 3;
                slot.symbol = std::string(PnordeChordBuilder::rootName(slot.root)) + "5";
                slot.recipe = 0;
            }
            else
            {
                const auto& pick = candidates[static_cast<size_t>(s)][static_cast<size_t>(chosen[static_cast<size_t>(s)])];
                auto best = pick.chord;
                if (slot.bass >= 0 && pick.left == 0)   // (a pianist's left hand already plays it)
                {
                    const auto withBass = PnordeAdvancedVoicings::addBass(best, slot.root, slot.bass, 2);
                    if (withBass.valid) best = withBass;
                }
                slot.notes.fill(-1);
                slot.count = std::min(best.count, 12);
                for (int v = 0; v < slot.count; ++v) slot.notes[size_t(v)] = best.notes[size_t(v)];
                slot.symbol = best.symbol;
                slot.voicing = pick.kind >= 4 ? pick.kind : pick.inversion;
                PnordeChordBuilderState::Recipe recipe;
                recipe.quality = slot.quality; recipe.root = slot.root; recipe.voicing = slot.voicing;
                recipe.bass = pick.left > 0 && slot.bass == slot.root ? -1 : slot.bass; recipe.extensions = slot.tensions;
                slot.recipe = PnordeChordBuilderState::encode(recipe);   // names the chord on the lane
            }
        }
        // Performance: main groove, a variation on alternate bars, a fill at
        // the end of each 4-bar phrase. BUILD-UP styles grow instead:
        // held chords -> pulsing -> tremolo / fill towards the end.
        const int bar = s / r.perBar;
        bool lastSlotOfBar = (s % r.perBar) == r.perBar - 1;
        // Blocks: every step of the bar's LAST CHORD counts, so one chord keeps one pattern.
        if (useBlocks) lastSlotOfBar = blockOf[static_cast<size_t>(s)] == blockOf[static_cast<size_t>((bar + 1) * r.perBar - 1)];
        const int phraseBars = std::min(4, r.bars);
        const bool phraseEnd = lastSlotOfBar && (bar % phraseBars) == phraseBars - 1;
        int role = 0;
        if (feel.buildUp)
        {
            const double position = useBlocks ? static_cast<double>(bar) / r.bars : static_cast<double>(s) / std::max(1, slots);
            role = position < 0.5 ? 0 : position < 0.75 ? 1 : 2;
            if (o.complexity < 25 && role == 2) role = 1;
        }
        else if (o.complexity >= 20 && phraseEnd) role = 2;
        else if (o.complexity >= 35 && (bar % 2) == 1 && lastSlotOfBar) role = 1;
        else if (o.complexity >= 75 && (bar % 2) == 1) role = 1;
        int pattern = -1;
        if (useBlocks)
        {   // v0.13.0: you may choose the rhythm of one chord yourself. A pattern this player
            // cannot play, or that does not fit the bar, is ignored until it can be used again.
            const int own = o.blocks[static_cast<size_t>(blockOf[static_cast<size_t>(s)])].rhythm;
            if (own >= 1 && own <= 3) role = own - 1;
            else if (const int mine = ownPattern(own); mine >= 0 && (own >= acrossRhythm || (own >= borrowedRhythm ? PnordeFlow::fitsMeter(mine, r.meter) : mayPlay(mine)))) { role = 3; pattern = mine; }
        }
        slot.role = role;
        const bool single = pattern >= 0;
        if (!single) pattern = role == 2 ? fillPattern : role == 1 ? variationPattern : mainPattern;
        slot.strumPacked = PnordeStrum::pack(pattern, keepsItsClock(pattern) || (single && PnordeStrum::pattern(pattern).family != PnordeStrum::arp) ? 0 : planGrid);
        if (!o.strums) slot.strumPacked = slot.held ? 0 : blockStrike;
        r.chords.push_back(slot);
    }

    // ---- dynamics: how a player shapes the phrase -------------------------
    {
        const int base = std::clamp(r.chordVelocity * 100 / 127, 20, 100);
        for (int s = 0; s < slots; ++s)
        {
            const int bar = s / r.perBar;
            int v = base;
            if (feel.buildUp)
                v = base - 28 + static_cast<int>(std::lround(40.0 * s / std::max(1, slots - 1)));
            else
            {
                static constexpr int arc[4] = { 5, -3, 2, -5 };   // strong-weak-medium-weak bars
                v += arc[bar % 4];
                if ((s % r.perBar) != 0) v -= 4;                  // second chord in a bar: lighter
            }
            // v0.9.5: a little white noise + slow DRIFT (a phrase leans louder, then settles).
            v += (rng.below(7) - 3) / 2 + static_cast<int>(std::lround(3.0 * PnordeGroove::drift(4.0 * s / std::max(1, r.perBar), o.seed)));
            r.slotVelocity.push_back(std::clamp(v, 20, 100));
            int pressure = 0;
            if (r.performer == strings || r.performer == synth)
                pressure = std::clamp(35 + (feel.buildUp ? 40 * s / std::max(1, slots - 1) : rng.below(25)), 0, 100);
            else if (r.performer == keys || r.performer == piano) pressure = 12 + rng.below(18);
            r.slotPressure.push_back(pressure);
        }
        r.slides = r.performer == guitar || r.performer == oud;   // v0.9.8: the fretless oud slides too
        r.pedal = r.performer == piano ? feel.pedal || PnordeStrum::pattern(mainPattern).letRing : feel.pedal && r.performer == keys;
        if (!o.strums)
        {   // v0.16.0 BLOCK: exactly together and exactly on the beat. The chord rings by itself, so no pedal.
            r.strums = r.pedal = false;
            r.humanise = r.grooveDepth = r.feelPreset = 0;
        }
        if (feel.buildUp)
        {
            // CC1 = orchestral dynamics (one long crescendo), CC11 = expression
            // (a hairpin every two bars on top of it).
            const int beats = r.bars * 4;
            for (int b = 0; b < beats; ++b)
            {
                const double x = static_cast<double>(b) / std::max(1, beats - 1);
                r.dynamics.push_back(std::clamp(static_cast<int>(std::lround(30.0 + 70.0 * x)), 0, 100));
                const double hairpin = std::sin(3.14159265358979 * static_cast<double>(b % 8) / 8.0);
                r.expression.push_back(std::clamp(static_cast<int>(std::lround(62.0 + 30.0 * hairpin)), 0, 100));
            }
        }
    }

    // ---- melody -------------------------------------------------------------
    int slotSteps = r.barSteps / r.perBar;
    if (o.tuneOn && r.mode != chordsOnly)
    {   // v0.15.0: made from the movement of the chords
        if (r.mode == melodyOnly && !o.given.empty())
        {
            r.chords = o.given;
            slotSteps = std::clamp(o.givenSlotSteps, 1, 64);
            r.progressionName = r.progressionNameB = "your CHORD lane";
        }
        if (r.chords.empty()) return r;
        if (o.lineKind == bassLine) writeBassLine(r, o, p, slotSteps); else writeTune(r, o, p, slotSteps);
        if (o.fit && r.hasMelody)
        {
            r.fit = true;
            r.rolls = PnordeGenreFit::dress(genre, o.lineKind == bassLine ? o.bass.seed + 7u : o.tune.seed, r.barSteps, r.melodyDivision == 2 ? 2 : 1, o.lineKind == bassLine, r.melody, r.line.notes);
        }
        r.valid = true;
        return r;
    }
    // v0.12.0: more than 128 sixteenths do not fit in one lane. Compose the melody in two
    // halves over the same chords and write both in eighth notes.
    if (useBlocks && r.mode != chordsOnly && r.bars * r.barSteps > PnordeCompositionEngine::maxSteps)
    {
        const int firstBars = PnordeCompositionEngine::maxSteps / r.barSteps;
        auto& m = r.melody;
        m = {};
        for (int half = 0, at = 0; half < 2; ++half)
        {
            Options part = o;
            part.mode = melodyOnly; part.scale = r.scale; part.seed = o.seed + static_cast<std::uint32_t>(half) * 977u;
            part.exactBars = half == 0 ? firstBars : r.bars - firstBars;
            part.givenSlotSteps = slotSteps;
            const auto from = r.chords.begin() + (half == 0 ? 0 : firstBars * r.perBar);
            part.given.assign(from, from + part.exactBars * r.perBar);
            const auto made = generate(part);
            const auto eighths = made.melodyDivision == 2 ? made.melody : inEighths(made.melody);
            for (int i = 0; i < eighths.length && at < PnordeCompositionEngine::maxSteps; ++i, ++at)
            {
                const auto a = static_cast<size_t>(at), b = static_cast<size_t>(i);
                m.gates[a] = eighths.gates[b]; m.pitch[a] = eighths.pitch[b]; m.octave[a] = eighths.octave[b];
                m.velocity[a] = eighths.velocity[b]; m.duration[a] = eighths.duration[b]; m.slide[a] = eighths.slide[b]; m.pressure[a] = eighths.pressure[b];
            }
            m.length = at;
            m.scale = r.scale;
            r.microMelody = made.microMelody;
        }
        r.hasMelody = r.valid = true;
        r.melodyDivision = 2;
        return r;
    }
    if (r.mode == melodyOnly && !o.given.empty())
    {
        r.chords = o.given;
        slotSteps = std::clamp(o.givenSlotSteps, 1, 64);
        r.progressionName = "your CHORD lane";
        r.progressionNameB = r.progressionName;
    }
    if (r.mode != chordsOnly && microtonal(r.scale))
    {
        // ---- maqam / makam melody ---------------------------------------------
        // Works in scale DEGREES, never 12-TET notes. Strong beats go to the most
        // consonant degrees (lowest Tenney height of the just ratio they
        // approximate) and to degrees close to the chord's tones; weak beats move
        // step-wise, and the line comes home to the tonic by step.
        auto& m = r.melody;
        m = {};
        r.microMelody = true;
        const int length = std::min(PnordeCompositionEngine::maxSteps, r.bars * r.barSteps);
        m.length = length;
        m.scale = r.scale;
        const auto tones = scaleTones(r.scale);
        const int n = static_cast<int>(tones.size());
        const auto floorDiv = [](int a, int b) { return a >= 0 ? a / b : -((-a + b - 1) / b); };
        const auto semisOf = [&](int d) { const int oct = floorDiv(d, n); return 12.0 * oct + tones[static_cast<size_t>(d - oct * n)]; };
        std::vector<double> height(static_cast<size_t>(n));
        for (int d = 0; d < n; ++d) height[static_cast<size_t>(d)] = tenneyHeight(tones[static_cast<size_t>(d)]);
        int dLow = 0, dHigh = 0;
        while (semisOf(dLow - 1) >= p.melodyLow) --dLow;
        while (semisOf(dLow) < p.melodyLow) ++dLow;
        while (semisOf(dHigh + 1) <= p.melodyHigh) ++dHigh;
        int last = 0;
        for (int d = dLow; d <= dHigh; ++d)                  // start near a 5th above the tonic
            if (std::abs(semisOf(d) - 7.0) < std::abs(semisOf(last) - 7.0)) last = d;
        std::array<int, 3> rhythmChoice {};
        for (int i = 0; i < 3; ++i) rhythmChoice[size_t(i)] = rng.below(3);
        for (int step = 0; step < length; ++step)
        {
            const int bar = step / r.barSteps, pos = step % r.barSteps;
            const int rhythmIndex = (bar % 2 == 0) ? rhythmChoice[0] : rhythmChoice[1 + (bar / 2) % 2];
            bool onset = p.rhythms[static_cast<size_t>(rhythmIndex)][pos % 16] == 'x' || PnordeMeter::groupStart16(r.meter, pos);
            if (o.complexity > 60 && !onset && pos % 2 == 0 && rng.chance((o.complexity - 60) / 2)) onset = true;
            if (o.complexity < 30 && onset && pos % 4 != 0 && rng.chance(30 - o.complexity)) onset = false;
            const bool finalBar = bar == r.bars - 1;
            if (finalBar && pos > r.barSteps - 8) onset = pos == r.barSteps - 4;
            m.gates[size_t(step)] = onset;
            const bool strong = pos % 4 == 0;
            int slide = 0;
            if (onset)
            {
                const auto& chord = r.chords.empty() ? ChordSlot {} : r.chords[static_cast<size_t>((step / slotSteps) % static_cast<int>(r.chords.size()))];
                int target = last;
                if (strong)
                {
                    double best = 1.0e9;
                    for (int d = dLow; d <= dHigh; ++d)
                    {
                        const int k = d - floorDiv(d, n) * n;
                        // Consonance matters, but the tonic is saved for cadences.
                        double cost = height[static_cast<size_t>(k)] * 0.45 + std::abs(semisOf(d) - semisOf(last)) * 0.3;
                        if (k == 0 && !(finalBar || pos == 0 && bar % 4 == 0)) cost += 1.6;
                        // Close to a chord tone (12-TET chords): a gentle pull.
                        for (int v = 0; v < chord.count; ++v)
                        {
                            const double rel = std::fmod(chord.notes[size_t(v)] - o.key - semisOf(d) + 1200.0, 12.0);
                            if (std::min(rel, 12.0 - rel) < 0.35) { cost -= 1.5; break; }
                        }
                        if (d == last) cost += 2.0;
                        cost += (rng.below(100) / 100.0) * 2.2;
                        if (cost < best) { best = cost; target = d; }
                    }
                }
                else
                {
                    int direction = rng.chance(50) ? 1 : -1;
                    if (semisOf(last) >= p.melodyHigh - 2) direction = -1;
                    if (semisOf(last) <= p.melodyLow + 2) direction = 1;
                    const int jump = rng.chance(75) ? 1 : 2;
                    target = std::clamp(last + direction * jump, dLow, dHigh);
                }
                if (finalBar && pos == 12)
                {
                    // Cadence: home to the tonic (approached by step, maqam-style).
                    int best = 0;
                    for (int d = dLow; d <= dHigh; ++d)
                        if (d - floorDiv(d, n) * n == 0 && std::abs(semisOf(d) - semisOf(last)) < std::abs(semisOf(best) - semisOf(last))) best = d;
                    target = best;
                    slide = 0;
                }
                if (slide == 0 && std::abs(semisOf(target) - semisOf(last)) <= 1.6 && rng.chance(p.slide + 25)) slide = 30;
                m.slide[size_t(step)] = slide;
                last = target;
            }
            PnordeCompositionEngine::encodePitch(semisOf(last) + 12.0, o.key, m.pitch[size_t(step)], m.octave[size_t(step)]);
            const int accent = pos == 0 ? 22 : pos % 4 == 0 ? 12 : pos % 2 == 0 ? 4 : 0;
            // v0.9.5 phrased velocity: metric accent + higher = louder + phrase arc + drift.
            m.velocity[size_t(step)] = PnordeGroove::melodyVelocity(60 + (rng.below(11) - 5) / 2 + 5, pos,
                semisOf(last) - 0.5 * (p.melodyLow + p.melodyHigh), (step % 64) / 64.0, PnordeGroove::drift(step / 4.0, o.seed));
            int gate = p.melodyGate + rng.below(9) - 4;
            if (finalBar && pos == 12) gate = 95;
            m.duration[size_t(step)] = std::clamp(gate, 10, 100);
            m.pressure[size_t(step)] = std::clamp(30 + accent + rng.below(20), 0, 100);
        }
        r.hasMelody = true;
    }
    else if (r.mode != chordsOnly)
    {
        auto& m = r.melody;
        m = {};
        const int length = std::min(PnordeCompositionEngine::maxSteps, r.bars * r.barSteps);
        m.length = length;
        m.scale = r.scale;
        const int scale = scaleMask(r.scale);
        int last = 7 + (rng.below(3) - 1) * 3;      // start near the middle (5th)
        std::array<int, 3> rhythmChoice {};
        for (int i = 0; i < 3; ++i) rhythmChoice[size_t(i)] = rng.below(3);
        const auto inScale = [&](int semis) { return ((scale >> (((semis % 12) + 12) % 12)) & 1) != 0; };
        // Nearest scale tone inside the genre's range (ties go downwards).
        const auto snap = [&](int c) {
            for (int d = 0; d < 12; ++d)
                for (int candidate : {c - d, c + d})
                    if (candidate >= p.melodyLow && candidate <= p.melodyHigh && inScale(candidate)) return candidate;
            return std::clamp(c, p.melodyLow, p.melodyHigh);
        };
        last = snap(last);
        for (int step = 0; step < length; ++step)
        {
            const int bar = step / r.barSteps, pos = step % r.barSteps;
            // Call-and-response: bars 1 & 3 share a rhythm, 2 & 4 answer.
            const int rhythmIndex = (bar % 2 == 0) ? rhythmChoice[0] : rhythmChoice[1 + (bar / 2) % 2];
            const char* rhythm = p.rhythms[static_cast<size_t>(rhythmIndex)];
            bool onset = rhythm[pos % 16] == 'x' || PnordeMeter::groupStart16(r.meter, pos);
            if (o.complexity > 60 && !onset && pos % 2 == 0 && rng.chance((o.complexity - 60) / 2)) onset = true;
            if (o.complexity < 30 && onset && pos % 4 != 0 && rng.chance(30 - o.complexity)) onset = false;
            const bool finalBar = bar == r.bars - 1;
            if (finalBar && pos > r.barSteps - 8) onset = pos == r.barSteps - 4; // land the phrase
            m.gates[size_t(step)] = onset;
            const auto& chord = r.chords[static_cast<size_t>((step / slotSteps) % static_cast<int>(r.chords.size()))];
            // Chord tones relative to the key, kept inside the melody's scale.
            std::array<int, 12> tones {};
            int toneCount = 0;
            for (int v = 0; v < chord.count; ++v)
            {
                const int rel = ((chord.notes[size_t(v)] - o.key) % 12 + 12) % 12;
                bool seen = false;
                for (int k = 0; k < toneCount; ++k) seen |= tones[size_t(k)] == rel;
                if (!seen && inScale(rel)) tones[size_t(toneCount++)] = rel;
            }
            int target = last;
            const bool strong = pos % 4 == 0 || (step % slotSteps) == 0;
            if (onset)
            {
                if (toneCount > 0 && (strong || rng.chance(45)))
                {
                    // Nearest chord tone to the previous note (smooth line), sometimes a leap.
                    int best = last, bestDistance = 1000;
                    const bool leap = rng.chance(o.complexity / 3);
                    for (int oct = -1; oct <= 2; ++oct)
                        for (int k = 0; k < toneCount; ++k)
                        {
                            const int c = tones[size_t(k)] + 12 * oct;
                            if (c < p.melodyLow || c > p.melodyHigh) continue;
                            int d = std::abs(c - last);
                            if (leap) d = std::abs(d - 7);
                            if (d == 0 && rng.chance(50)) d = 2;
                            if (d < bestDistance) { bestDistance = d; best = c; }
                        }
                    target = best;
                }
                else
                {
                    // Passing / neighbour scale tone (bebop and chromatic
                    // scales supply their own passing tones here).
                    int direction = rng.chance(50) ? 1 : -1;
                    if (last >= p.melodyHigh - 2) direction = -1;
                    if (last <= p.melodyLow + 2) direction = 1;
                    int c = last + direction;
                    while (!inScale(c) && std::abs(c - last) < 4) c += direction;
                    target = snap(c);
                }
                if (finalBar && pos == 12)
                {
                    // Land on the tonic when the last chord holds it, else on
                    // that chord's root (if it belongs to the scale).
                    const int root = ((chord.root - o.key) % 12 + 12) % 12;
                    bool tonicInChord = false;
                    for (int k = 0; k < toneCount; ++k) tonicInChord |= tones[size_t(k)] == 0;
                    const int home = tonicInChord || !inScale(root) ? 0 : root;
                    int best = snap(home), bestDistance = 1000;
                    for (int oct = -1; oct <= 2; ++oct)
                    {
                        const int c = home + 12 * oct;
                        if (c >= p.melodyLow && c <= p.melodyHigh && std::abs(c - last) < bestDistance)
                        { bestDistance = std::abs(c - last); best = c; }
                    }
                    target = best;
                }
                m.slide[size_t(step)] = (std::abs(target - last) <= 2 && rng.chance(p.slide)) ? 30 : 0;
                last = target;
            }
            // Octave +1: the melody sings above the chords.
            PnordeCompositionEngine::encodePitch(static_cast<double>(last + 12), o.key,
                m.pitch[size_t(step)], m.octave[size_t(step)]);
            const int accent = pos == 0 ? 22 : pos % 4 == 0 ? 12 : pos % 2 == 0 ? 4 : 0;
            m.velocity[size_t(step)] = PnordeGroove::melodyVelocity(62 + (rng.below(9) - 4) / 2 + 4, pos,
                last - 0.5 * (p.melodyLow + p.melodyHigh), (step % 64) / 64.0, PnordeGroove::drift(step / 4.0, o.seed));
            int gate = p.melodyGate + rng.below(9) - 4;
            if (finalBar && pos == 12) gate = 95;
            m.duration[size_t(step)] = std::clamp(gate, 10, 100);
            m.pressure[size_t(step)] = std::clamp(30 + accent + rng.below(15), 0, 100);
        }
        r.hasMelody = true;
    }
    // Triplet-swing styles swing EIGHTH notes: write the melody on a 1/8
    // grid (an off-16th onset moves to its 8th) so SWING moves the off-beats.
    if (r.hasMelody && r.swing >= 62)
    {
        r.melody = detail::inEighths(r.melody);
        r.melodyDivision = 2;
    }
    r.valid = !r.chords.empty();
    return r;
}
}
