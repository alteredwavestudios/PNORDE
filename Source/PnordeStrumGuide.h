// ============================================================================
// PnordeStrumGuide.h - v0.14.0: which strum suits which genre, and what it is good for
// ============================================================================
// WHAT IT DOES
//   Every strum of the library gets two things here:
//     tags    M = MAIN (carries most bars), V = VARIATION (a change now and then),
//             F = FILL (the end of a phrase). A strum can have more than one tag.
//             On the screen they are called STEADY, CHANGE and ENDING.
//     moods   the kinds of music it belongs to, the best one first.
//   Every genre has a list of moods, too. Strum and genre together give the STARS:
//     3 = made for this genre    2 = suits it well    1 = works    0 = unusual here
//
// WHO USES IT
//   The list of strums in COMPOSITION (stars, tags and filters: PnordeRhythmPicker.inl) and
//   NEW PERFORMANCE, which takes strums with more stars more often (PnordeFlow::perform).
//   It never decides what an old song sounds like.
//
// HOW TO CHANGE IT
//   * a new strum: add it in PnordeStrum::library(), then one line to rows() below. Without a
//     line it still works: it has no stars and shows up under SHOW ALL.
//   * a genre should use other strums: change its moods in genreMoods(), or name the
//     strum in the genre's own list (PnordeFlow::instrumentation = always 3 stars).
//   * a new genre: one line at the END of genreMoods().
//
// BE CAREFUL
//   Use only the mood words of moodNames(). A word it does not know counts for nothing
//   (no error: the strum just gets fewer stars).
// ============================================================================
#pragma once
#include "PnordeStrum.h"
#include <map>
#include <string>
#include <vector>

namespace PnordeStrumGuide
{
enum Tag { tagMain = 1, tagVariation = 2, tagFill = 4 };

// ---- moods ---------------------------------------------------------------------
inline const std::vector<std::string>& moodNames()
{
    static const std::vector<std::string> names { "funk", "disco", "soul", "gospel", "beats", "pop", "rock", "punk", "metal", "math", "soft", "jazz", "blues", "house",
        "techno", "trance", "latin", "bossa", "afro", "reggae", "ska", "folk", "country", "classic", "film", "flamenco", "arab", "psych" };
    return names;
}
// "pop soft folk" -> the numbers of these moods, in the same order. Unknown words give -1.
inline std::vector<int> moodsOf(const char* text)
{
    std::vector<int> found;
    std::string word;
    for (const char* c = text; ; ++c)
    {
        if (*c != 0 && *c != ' ') { word += *c; continue; }
        if (!word.empty())
        {
            int n = -1;
            for (size_t i = 0; i < moodNames().size(); ++i) if (moodNames()[i] == word) n = static_cast<int>(i);
            found.push_back(n);
            word.clear();
        }
        if (*c == 0) return found;
    }
}
// One line per genre, in the order of PnordeBand::Genre. The first mood counts most.
inline const std::vector<const char*>& genreMoods()
{
    static const std::vector<const char*> table {
        "funk disco soul",              // Funk
        "pop disco rock trance",        // J-Pop
        "metal punk rock",              // Metal
        "beats soul funk",              // Hip Hop
        "jazz blues bossa",             // Jazz
        "trance house pop",             // EDM
        "techno trance house",          // Techno
        "house disco techno",           // House
        "math rock folk",               // Math Rock
        "classic film soft",            // Classical
        "pop soft folk rock",           // Pop
        "soul beats soft",              // R&B
        "rock punk blues",              // Rock
        "soul gospel funk",             // Soul
        "bossa latin jazz soft",        // Bossa Nova
        "flamenco latin arab",          // Flamenco
        "latin afro bossa",             // Afro-Cuban
        "afro latin reggae",            // Highlife
        "film classic soft",            // Orchestral
        "film soft metal classic",      // Cinematic
        "blues jazz gospel country",    // Blues
        "gospel soul blues",            // Gospel
        "rock pop metal punk",          // J-Rock
        "disco funk house",             // Disco
        "math rock film psych",         // Progressive Rock
        "soft pop folk classic",        // Ballad
        "punk rock techno",             // Post-Punk
        "ska reggae punk",              // Ska
        "psych rock soft film",         // Psychedelic Rock
        "rock pop punk",                // Indie Rock
        "pop folk disco",               // Indie Pop
        "folk country soft",            // Folk
        "country folk blues",           // Country
        "psych rock soft",              // Shoegaze
        "soft psych film pop",          // Dream Pop
        "math folk rock",               // Midwest Emo
        "punk rock metal",              // Punk
        "rock metal psych punk",        // Grunge
        "beats soft jazz soul",         // Lo-fi
        "soul beats jazz",              // Neo Soul
        "disco funk pop",               // City Pop
        "trance disco film punk",       // Synthwave
        "beats film soft",              // Trap
        "trance soft beats house",      // Drum & Bass
        "house soul disco",             // UK Garage
        "soft film psych",              // Ambient
        "reggae ska beats",             // Reggae
        "afro reggae latin house",      // Afrobeats
        "house afro soul",              // Amapiano
        "latin reggae house",           // Reggaeton
        "pop disco trance",             // K-Pop
        "beats soft film psych" };      // Trip Hop
    return table;
}

// ---- the strums ------------------------------------------------------------------
struct Row { int family; const char* shortName; const char* tags; const char* moods; };
inline const std::vector<Row>& rows()
{
    static const std::vector<Row> table {
        // BLOCK
        { PnordeStrum::block, "BLOCK", "-", "" },
        // GUITAR
        { PnordeStrum::guitar, "DOWN", "M", "soft folk psych film" },
        { PnordeStrum::guitar, "UP", "-", "soft" },
        { PnordeStrum::guitar, "SLOWDN", "M", "soft folk psych film country" },
        { PnordeStrum::guitar, "4 DOWN", "MV", "rock pop punk blues country" },
        { PnordeStrum::guitar, "8 DOWN", "MVF", "punk rock metal pop" },
        { PnordeStrum::guitar, "FOLK", "MV", "folk pop country rock" },
        { PnordeStrum::guitar, "POP", "MVF", "pop folk rock country" },
        { PnordeStrum::guitar, "8THS", "MVF", "rock pop punk folk psych soul" },
        { PnordeStrum::guitar, "BALLAD", "MV", "soft pop folk soul country rock" },
        { PnordeStrum::guitar, "DRIVE", "MVF", "rock pop punk trance psych" },
        { PnordeStrum::guitar, "SHUFFLE", "MVF", "blues country rock gospel jazz" },
        { PnordeStrum::guitar, "BOOM", "MV", "country folk blues" },
        { PnordeStrum::guitar, "CARTER", "MV", "country folk" },
        { PnordeStrum::guitar, "WALTZ", "MVF", "folk soft country pop" },
        { PnordeStrum::guitar, "WALTZ B", "MV", "country folk soft jazz" },
        { PnordeStrum::guitar, "6/8", "MVF", "folk rock soft pop soul" },
        { PnordeStrum::guitar, "SKANK", "MV", "reggae ska techno" },
        { PnordeStrum::guitar, "2SKANK", "MV", "reggae techno house" },
        { PnordeStrum::guitar, "SKA", "MV", "ska reggae house punk" },
        { PnordeStrum::guitar, "FUNK", "MVF", "funk disco soul" },
        { PnordeStrum::guitar, "FUNK24", "MV", "funk soul disco house beats" },
        { PnordeStrum::guitar, "TRESIL", "MV", "latin funk afro house" },
        { PnordeStrum::guitar, "CLAVE", "MV", "latin bossa afro jazz" },
        { PnordeStrum::guitar, "BOSSA", "M", "bossa latin jazz soft" },
        { PnordeStrum::guitar, "SAMBA", "VF", "bossa latin afro" },
        { PnordeStrum::guitar, "RUMBA", "MVF", "flamenco latin arab" },
        { PnordeStrum::guitar, "RASG", "F", "flamenco latin arab metal" },
        { PnordeStrum::guitar, "CHARL", "MV", "jazz blues soul beats" },
        { PnordeStrum::guitar, "4 BAR", "MV", "jazz blues gospel" },
        { PnordeStrum::guitar, "CHUG", "MVF", "metal punk rock trance" },
        { PnordeStrum::guitar, "GALLOP", "VF", "metal punk" },
        { PnordeStrum::guitar, "SYNCHUG", "MVF", "metal rock math" },
        { PnordeStrum::guitar, "TRAVIS", "MVF", "folk country soft film beats classic" },
        { PnordeStrum::guitar, "PIMA", "MVF", "soft folk film classic beats psych" },
        { PnordeStrum::guitar, "PIMAMI", "MVF", "classic soft film folk gospel" },
        { PnordeStrum::guitar, "ARP 6/8", "MVF", "soft folk film classic pop" },
        { PnordeStrum::guitar, "HILIFE", "MV", "afro latin disco" },
        { PnordeStrum::guitar, "MATH7", "MVF", "math rock film" },
        { PnordeStrum::guitar, "MATH5", "MVF", "math rock film" },
        { PnordeStrum::guitar, "POMPE", "MV", "jazz blues" },
        { PnordeStrum::guitar, "TRAIN", "MVF", "country blues punk folk" },
        { PnordeStrum::guitar, "B-CHUCK", "MV", "country folk blues" },
        { PnordeStrum::guitar, "SEBEN", "VF", "afro latin" },
        { PnordeStrum::guitar, "AFROB", "MV", "afro funk disco house" },
        { PnordeStrum::guitar, "EMO", "MVF", "math rock folk film soft" },
        { PnordeStrum::guitar, "CUTTING", "MVF", "pop disco rock funk trance" },
        { PnordeStrum::guitar, "HALF", "MV", "soft rock pop psych trance beats" },
        { PnordeStrum::guitar, "12/8", "MVF", "blues gospel soul jazz" },
        { PnordeStrum::guitar, "ARP12/8", "MVF", "gospel soul soft blues" },
        { PnordeStrum::guitar, "5/4", "MVF", "math rock film" },
        { PnordeStrum::guitar, "7/8", "MVF", "math arab rock" },
        { PnordeStrum::guitar, "9/8", "MVF", "arab math folk" },
        { PnordeStrum::guitar, "INDIE", "MVF", "rock pop folk punk" },
        { PnordeStrum::guitar, "JANGLE", "MV", "pop folk rock psych" },
        { PnordeStrum::guitar, "WASH", "MVF", "psych rock soft" },
        { PnordeStrum::guitar, "DREAM", "MV", "soft psych film pop" },
        { PnordeStrum::guitar, "TWINKLE", "MV", "math folk rock pop" },
        { PnordeStrum::guitar, "PM VERS", "MV", "punk rock trance metal pop" },
        { PnordeStrum::guitar, "GRUNGE", "MV", "rock metal punk psych" },
        { PnordeStrum::guitar, "CHICKEN", "VF", "country blues" },
        { PnordeStrum::guitar, "LOFI", "MVF", "beats soul soft jazz" },
        { PnordeStrum::guitar, "AFRO GT", "MV", "afro house reggae latin" },
        { PnordeStrum::guitar, "DEMBOW", "MV", "latin reggae house techno afro" },
        { PnordeStrum::guitar, "POP 16", "MV", "pop rock disco" },
        { PnordeStrum::guitar, "BASS FO", "MV", "folk country pop soft" },
        { PnordeStrum::guitar, "DISCO", "MV", "disco funk house pop" },
        { PnordeStrum::guitar, "SOUL 24", "M", "soul gospel funk reggae ska" },
        { PnordeStrum::guitar, "DBLSTOP", "MV", "soul beats gospel soft" },
        { PnordeStrum::guitar, "PUNK", "MVF", "punk rock metal" },
        { PnordeStrum::guitar, "DJENT", "MV", "metal rock math" },
        { PnordeStrum::guitar, "POWER", "MV", "rock metal punk psych" },
        { PnordeStrum::guitar, "BLUSTAB", "MV", "blues jazz soul" },
        { PnordeStrum::guitar, "TANGOS", "MV", "flamenco latin arab" },
        { PnordeStrum::guitar, "BOSSA 2", "MV", "bossa latin jazz" },
        { PnordeStrum::guitar, "CHACHA", "MV", "latin bossa reggae" },
        { PnordeStrum::guitar, "WALTZ 2", "MV", "folk country soft pop" },
        { PnordeStrum::guitar, "6/8 DRV", "MVF", "rock folk pop punk" },
        { PnordeStrum::guitar, "PALM", "MV", "afro latin folk reggae" },
        { PnordeStrum::guitar, "TRAP GT", "MV", "beats soft film" },
        { PnordeStrum::guitar, "DRIFT", "M", "soft psych film" },
        { PnordeStrum::guitar, "STOPTIM", "F", "rock funk soul blues pop punk disco ska" },
        { PnordeStrum::guitar, "FALL", "F", "math folk film country classic" },
        { PnordeStrum::guitar, "PICK332", "MVF", "latin afro house reggae" },
        { PnordeStrum::guitar, "UPTURN", "F", "reggae ska techno house disco latin afro" },
        { PnordeStrum::guitar, "ANSWER", "F", "beats soul soft psych jazz film" },
        { PnordeStrum::guitar, "TURN", "F", "jazz blues bossa gospel" },
        // UKULELE
        { PnordeStrum::ukulele, "ISLAND", "MV", "pop folk soft country rock reggae soul bossa" },
        { PnordeStrum::ukulele, "CHUNK", "MVF", "pop reggae funk country rock soul punk" },
        { PnordeStrum::ukulele, "U TRIP", "F", "pop folk soul film flamenco latin gospel soft classic psych trance" },
        { PnordeStrum::ukulele, "U SWING", "MVF", "jazz blues country gospel" },
        { PnordeStrum::ukulele, "U CHOP", "MV", "reggae ska house techno disco funk" },
        { PnordeStrum::ukulele, "U PICK", "MVF", "folk soft classic film beats math pop psych" },
        { PnordeStrum::ukulele, "U 3/4", "MVF", "folk soft pop" },
        { PnordeStrum::ukulele, "U 6/8", "MVF", "folk rock pop" },
        { PnordeStrum::ukulele, "U 5/4", "MVF", "math film" },
        { PnordeStrum::ukulele, "U 7/8", "MVF", "math arab" },
        { PnordeStrum::ukulele, "U 9/8", "MVF", "arab math" },
        { PnordeStrum::ukulele, "U CALYP", "MVF", "afro latin reggae pop bossa" },
        { PnordeStrum::ukulele, "U INDIE", "MVF", "pop rock folk" },
        { PnordeStrum::ukulele, "U BALL", "MV", "soft soul gospel folk film classic beats" },
        { PnordeStrum::ukulele, "U LAZY", "MV", "reggae beats latin afro ska soul" },
        { PnordeStrum::ukulele, "U 4", "MV", "jazz blues pop country gospel bossa" },
        { PnordeStrum::ukulele, "U 16", "MVF", "pop trance rock disco math" },
        { PnordeStrum::ukulele, "U FUNK", "MVF", "funk disco house pop" },
        { PnordeStrum::ukulele, "U ROLL", "MVF", "soft classic film folk psych math gospel" },
        { PnordeStrum::ukulele, "U BOSSA", "MV", "bossa latin jazz afro flamenco" },
        { PnordeStrum::ukulele, "U BLUES", "MVF", "blues country jazz gospel rock" },
        { PnordeStrum::ukulele, "U DRIVE", "MVF", "rock punk metal trance pop" },
        { PnordeStrum::ukulele, "U STOP", "F", "jazz blues funk soul rock ska country punk disco" },
        { PnordeStrum::ukulele, "U SKIP", "MV", "house techno disco beats afro latin" },
        { PnordeStrum::ukulele, "U CHUG", "MV", "metal punk techno trance rock" },
        { PnordeStrum::ukulele, "U WALTZ", "MVF", "folk soft pop jazz classic" },
        { PnordeStrum::ukulele, "U PCK68", "MVF", "soft folk pop classic film" },
        { PnordeStrum::ukulele, "U LONG", "M", "soft psych film beats techno" },
        { PnordeStrum::ukulele, "U RASG", "F", "flamenco latin arab metal" },
        // BANJO
        { PnordeStrum::banjo, "FWD", "MVF", "country folk pop rock punk film" },
        { PnordeStrum::banjo, "ALT", "MV", "country folk soul pop funk jazz blues beats disco" },
        { PnordeStrum::banjo, "FWD-REV", "MVF", "country folk pop math rock film" },
        { PnordeStrum::banjo, "BACK", "MVF", "country folk beats soft reggae soul psych" },
        { PnordeStrum::banjo, "CLAW", "MV", "folk country blues" },
        { PnordeStrum::banjo, "B 3/4", "MVF", "country folk soft classic" },
        { PnordeStrum::banjo, "B 6/8", "MVF", "folk country rock" },
        { PnordeStrum::banjo, "B 5/4", "MVF", "math film" },
        { PnordeStrum::banjo, "B 7/8", "MVF", "math arab" },
        { PnordeStrum::banjo, "B 9/8", "MVF", "arab math" },
        { PnordeStrum::banjo, "FOGGY", "MVF", "country folk blues punk rock" },
        { PnordeStrum::banjo, "MIDDLE", "MVF", "country folk metal trance math" },
        { PnordeStrum::banjo, "LICK", "VF", "country folk rock math blues pop" },
        { PnordeStrum::banjo, "INDEX", "MVF", "folk country pop film classic trance soft" },
        { PnordeStrum::banjo, "B VAMP", "MV", "country folk soul gospel pop blues funk" },
        { PnordeStrum::banjo, "B SKANK", "MV", "reggae ska house disco techno funk afro" },
        { PnordeStrum::banjo, "PINCH", "MV", "soft folk soul gospel film psych classic" },
        { PnordeStrum::banjo, "B STRUM", "MVF", "folk pop rock country punk" },
        { PnordeStrum::banjo, "B SPARS", "MV", "beats soft film psych soul" },
        { PnordeStrum::banjo, "B 4 BAR", "MV", "jazz blues gospel soul country" },
        { PnordeStrum::banjo, "B 16", "MVF", "trance math house pop metal disco funk rock" },
        { PnordeStrum::banjo, "B 3-3-2", "MV", "latin afro reggae bossa pop beats house flamenco" },
        { PnordeStrum::banjo, "B CLAVE", "MV", "latin bossa afro jazz funk" },
        { PnordeStrum::banjo, "B STOP", "F", "jazz blues country soul funk rock ska punk disco" },
        { PnordeStrum::banjo, "B WALTZ", "MV", "country folk soft jazz" },
        { PnordeStrum::banjo, "B JIG", "MVF", "folk country pop rock" },
        { PnordeStrum::banjo, "B FALL", "F", "classic film folk latin flamenco soul afro reggae" },
        // MANDOLIN
        { PnordeStrum::mandolin, "CHOP", "MV", "country folk blues soul funk" },
        { PnordeStrum::mandolin, "TREMOLO", "MVF", "soft film folk classic psych" },
        { PnordeStrum::mandolin, "CROSS", "MVF", "folk country math film beats" },
        { PnordeStrum::mandolin, "M 3/4", "MV", "country folk soft" },
        { PnordeStrum::mandolin, "M 6/8", "MVF", "folk rock" },
        { PnordeStrum::mandolin, "M 5/4", "MVF", "math film" },
        { PnordeStrum::mandolin, "M 7/8", "MVF", "math arab" },
        { PnordeStrum::mandolin, "M 9/8", "MVF", "arab math" },
        { PnordeStrum::mandolin, "M 16", "MVF", "folk pop rock punk trance disco metal" },
        { PnordeStrum::mandolin, "M BALL", "MV", "soft folk soul gospel film psych classic beats" },
        { PnordeStrum::mandolin, "M FOLK", "MVF", "folk pop country rock" },
        { PnordeStrum::mandolin, "M 8", "MVF", "rock pop punk folk trance metal" },
        { PnordeStrum::mandolin, "M SKANK", "MV", "reggae ska house disco techno afro" },
        { PnordeStrum::mandolin, "M BOOM", "MV", "country folk blues gospel soul pop" },
        { PnordeStrum::mandolin, "M SWING", "MV", "jazz blues gospel soul" },
        { PnordeStrum::mandolin, "M FUNK", "MVF", "funk disco soul math pop" },
        { PnordeStrum::mandolin, "M 3-3-2", "MV", "latin pop afro folk house reggae bossa flamenco film" },
        { PnordeStrum::mandolin, "M ARP", "MVF", "classic soft film folk psych math gospel" },
        { PnordeStrum::mandolin, "CROSS 2", "MVF", "folk country math film pop classic" },
        { PnordeStrum::mandolin, "M HOLD", "M", "soft psych film beats techno" },
        { PnordeStrum::mandolin, "M CHORO", "MVF", "bossa latin afro jazz funk" },
        { PnordeStrum::mandolin, "M TREM", "VF", "film classic metal flamenco psych trance" },
        { PnordeStrum::mandolin, "M SPARS", "MV", "beats soul soft jazz techno" },
        { PnordeStrum::mandolin, "M STOP", "F", "jazz blues country soul funk rock ska punk disco" },
        { PnordeStrum::mandolin, "M GALOP", "MVF", "metal punk rock trance film" },
        { PnordeStrum::mandolin, "M WALTZ", "MVF", "folk soft country pop classic" },
        { PnordeStrum::mandolin, "M JIG", "MVF", "folk country rock pop" },
        { PnordeStrum::mandolin, "M TURN", "F", "latin afro reggae bossa ska house flamenco" },
        // KEYS
        { PnordeStrum::keys, "ROLL", "M", "soft psych film beats" },
        { PnordeStrum::keys, "BLOCK 4", "MV", "pop gospel rock soul country punk" },
        { PnordeStrum::keys, "PULSE", "MVF", "pop rock punk trance disco" },
        { PnordeStrum::keys, "HOUSE", "MV", "house disco techno ska" },
        { PnordeStrum::keys, "ALBERTI", "MVF", "classic film math" },
        { PnordeStrum::keys, "STRIDE", "MVF", "jazz country blues" },
        { PnordeStrum::keys, "OOMPAH", "MV", "country folk ska classic" },
        { PnordeStrum::keys, "WALTZ", "MV", "soft folk classic jazz" },
        { PnordeStrum::keys, "BALLAD", "MVF", "soft classic folk film soul" },
        { PnordeStrum::keys, "BOOGIE", "MVF", "blues country rock" },
        { PnordeStrum::keys, "TREM", "VF", "film soft rock psych metal classic" },
        { PnordeStrum::keys, "CHARL", "MV", "jazz blues bossa" },
        { PnordeStrum::keys, "MONTUNO", "MVF", "latin afro bossa" },
        { PnordeStrum::keys, "DUB", "MV", "techno house reggae" },
        { PnordeStrum::keys, "SHOUT", "MVF", "gospel blues soul" },
        { PnordeStrum::keys, "NEOSOUL", "MV", "soul beats jazz house bossa" },
        { PnordeStrum::keys, "BUBBLE", "MVF", "reggae ska house afro" },
        { PnordeStrum::keys, "PIANO16", "MVF", "pop classic math trance rock" },
        { PnordeStrum::keys, "K 6/8", "MVF", "soft classic pop folk" },
        { PnordeStrum::keys, "K 12/8", "MVF", "gospel soul blues" },
        { PnordeStrum::keys, "K 5/4", "MVF", "math jazz film" },
        { PnordeStrum::keys, "K 7/8", "MVF", "math arab" },
        { PnordeStrum::keys, "CLAV16", "MVF", "funk disco soul" },
        { PnordeStrum::keys, "ORGHOLD", "M", "psych gospel rock soft metal film" },
        { PnordeStrum::keys, "ORGSTAB", "MV", "ska reggae house soul" },
        { PnordeStrum::keys, "RHODES", "MVF", "soul soft beats pop jazz" },
        { PnordeStrum::keys, "COMBO", "MVF", "punk rock psych" },
        { PnordeStrum::keys, "K 9/8", "MVF", "math arab" },
        { PnordeStrum::keys, "SYNWAVE", "MV", "trance pop punk rock" },
        { PnordeStrum::keys, "PUMP", "MV", "house trance disco techno pop" },
        { PnordeStrum::keys, "AMAPNO", "MVF", "house afro soul techno" },
        { PnordeStrum::keys, "UKG", "MV", "house soul beats" },
        { PnordeStrum::keys, "K DEMBO", "MV", "latin reggae house afro" },
        { PnordeStrum::keys, "K TRAP", "MV", "beats soft film" },
        { PnordeStrum::keys, "LOFI EP", "MV", "beats soul jazz soft" },
        { PnordeStrum::keys, "CITY EP", "MV", "disco funk pop house" },
        { PnordeStrum::keys, "AFRO EP", "MV", "afro reggae house latin" },
        { PnordeStrum::keys, "TRIPHOP", "MV", "beats soft film psych" },
        { PnordeStrum::keys, "K SOUL", "MV", "soul gospel funk pop beats" },
        { PnordeStrum::keys, "K FUNK", "MV", "funk disco soul afro house latin" },
        { PnordeStrum::keys, "WURLI", "MVF", "pop rock folk punk psych country" },
        { PnordeStrum::keys, "ORG PSH", "MV", "psych rock gospel blues metal soul" },
        { PnordeStrum::keys, "K COMP", "MV", "jazz blues bossa soul beats" },
        { PnordeStrum::keys, "GATES", "MVF", "trance techno pop house metal" },
        { PnordeStrum::keys, "STAB 3", "MV", "techno trance house afro latin math" },
        { PnordeStrum::keys, "K DNB", "MV", "trance soft beats film psych techno" },
        { PnordeStrum::keys, "K BOSSA", "MV", "bossa latin jazz afro" },
        { PnordeStrum::keys, "K CNTRY", "MV", "country folk blues ska" },
        { PnordeStrum::keys, "K 3/4 L", "MV", "soft folk pop gospel" },
        { PnordeStrum::keys, "K 6/8 P", "MVF", "pop rock folk soul gospel country" },
        { PnordeStrum::keys, "K STOP", "F", "funk soul rock blues jazz pop ska disco punk metal gospel country latin" },
        { PnordeStrum::keys, "K RISE", "F", "soft film beats classic psych folk soul" },
        { PnordeStrum::keys, "K SKIP", "F", "reggae ska latin flamenco afro house techno beats" },
        // HARP
        { PnordeStrum::harp, "GLISS", "M", "soft film classic" },
        { PnordeStrum::harp, "CASCADE", "F", "soft film classic" },
        { PnordeStrum::harp, "HARP", "MVF", "classic film soft psych folk" },
        { PnordeStrum::harp, "HARP UD", "MVF", "classic film soft psych math" },
        { PnordeStrum::harp, "HARPBAS", "MV", "film soft classic pop" },
        // ARP
        { PnordeStrum::arp, "ARP UP", "MVF", "trance pop disco house classic punk rock latin afro folk" },
        { PnordeStrum::arp, "ARP DN", "MVF", "trance classic soft beats country" },
        { PnordeStrum::arp, "ARP UD", "MVF", "pop soul house soft classic film folk jazz bossa afro gospel blues rock country" },
        { PnordeStrum::arp, "ARP DU", "MVF", "soul soft jazz bossa funk folk pop latin gospel blues" },
        { PnordeStrum::arp, "ARP IN", "MVF", "jazz soft soul bossa film" },
        { PnordeStrum::arp, "ARP OUT", "MVF", "jazz math film psych" },
        { PnordeStrum::arp, "ARP PED", "MVF", "techno trance beats film punk metal classic" },
        { PnordeStrum::arp, "ARP RND", "MVF", "psych techno math soft beats" },
        { PnordeStrum::arp, "ARP 2OC", "MVF", "trance pop disco house rock metal" },
        { PnordeStrum::arp, "ARP UD2", "MVF", "trance film pop psych math rock metal" },
        { PnordeStrum::arp, "ARP 80S", "MVF", "trance pop punk disco" },
        { PnordeStrum::arp, "ARP SLO", "MV", "soft beats film psych" },
        { PnordeStrum::arp, "ARPGATE", "MVF", "techno trance house pop disco" },
        { PnordeStrum::arp, "ARPACID", "MVF", "techno house trance punk metal" },
        { PnordeStrum::arp, "ARP 332", "MVF", "latin afro pop math house bossa flamenco reggae disco" },
        { PnordeStrum::arp, "ARP TRI", "MVF", "soft soul gospel blues jazz classic folk country" },
        { PnordeStrum::arp, "ARPLATE", "MV", "beats soul soft jazz bossa reggae psych" },
        { PnordeStrum::arp, "ARP OCT", "MVF", "disco funk trance pop ska rock" },
        // OUD
        { PnordeStrum::oud, "MAQSUM", "MVF", "arab funk pop disco afro latin house soul" },
        { PnordeStrum::oud, "BALADI", "MVF", "arab soul gospel blues" },
        { PnordeStrum::oud, "SAIDI", "MVF", "arab rock metal flamenco punk" },
        { PnordeStrum::oud, "MALFUF", "MVF", "arab latin afro reggae ska country" },
        { PnordeStrum::oud, "WAHDA", "MV", "arab soft jazz beats film classic soul folk psych" },
        { PnordeStrum::oud, "RISHA", "F", "arab soft film classic flamenco psych beats folk rock metal trance pop soul jazz funk techno house disco latin afro math punk blues gospel bossa ska" },
        { PnordeStrum::oud, "SAMAI", "MVF", "arab classic" },
        { PnordeStrum::oud, "DAWR", "MVF", "arab math" },
        { PnordeStrum::oud, "AKSAK", "MVF", "arab math" },
        { PnordeStrum::oud, "O PULSE", "MVF", "arab pop trance funk rock punk metal disco math country" },
        { PnordeStrum::oud, "DRONE", "MVF", "arab psych film soft techno" },
        { PnordeStrum::oud, "MASMUDI", "MV", "arab film soul gospel blues psych soft" },
        { PnordeStrum::oud, "AYYUB", "MVF", "arab house trance techno funk punk metal disco afro" },
        { PnordeStrum::oud, "KARACHI", "MV", "arab afro latin reggae house ska" },
        { PnordeStrum::oud, "FALLAHI", "MVF", "arab folk country disco pop punk rock ska" },
        { PnordeStrum::oud, "CIFTE", "MV", "arab jazz psych beats soul film soft" },
        { PnordeStrum::oud, "O 3-3-2", "MV", "latin flamenco afro pop reggae house bossa" },
        { PnordeStrum::oud, "O STRUM", "MVF", "pop folk rock country punk" },
        { PnordeStrum::oud, "O ARP", "MVF", "classic folk soft film math pop gospel" },
        { PnordeStrum::oud, "O LONG", "MV", "soft film psych beats soul gospel jazz" },
        { PnordeStrum::oud, "O OFF", "MV", "reggae ska house disco techno funk" },
        { PnordeStrum::oud, "O DRIVE", "MVF", "metal rock trance punk film math" },
        { PnordeStrum::oud, "O LAZY", "MV", "beats soul jazz soft bossa blues" },
        { PnordeStrum::oud, "O SWING", "MVF", "jazz blues gospel bossa soul" },
        { PnordeStrum::oud, "O 3/4", "MVF", "arab folk soft classic" },
        { PnordeStrum::oud, "YURUK", "MVF", "arab folk rock" },
        { PnordeStrum::oud, "O FALL", "F", "classic film psych beats soft folk" },
        // BOWED
        { PnordeStrum::bowed, "SUSTAIN", "M", "soft film soul beats psych gospel trance folk" },
        { PnordeStrum::bowed, "HALVES", "MVF", "soft classic soul gospel pop country folk jazz" },
        { PnordeStrum::bowed, "SWELL", "MVF", "soft film psych house beats soul" },
        { PnordeStrum::bowed, "S TREM", "MVF", "film psych metal techno rock" },
        { PnordeStrum::bowed, "PIZZ", "MV", "jazz classic latin beats pop afro reggae ska bossa folk" },
        { PnordeStrum::bowed, "SPICC", "MVF", "film pop disco rock trance funk house punk" },
        { PnordeStrum::bowed, "MARC", "MVF", "rock film metal punk latin funk" },
        { PnordeStrum::bowed, "OSTI", "MVF", "film math trance metal techno punk" },
        { PnordeStrum::bowed, "S 3/4", "MV", "classic folk soft" },
        { PnordeStrum::bowed, "S 6/8", "MVF", "folk classic film" },
        { PnordeStrum::bowed, "S 3-3-2", "MV", "pop disco film latin afro reggae trance house" },
        { PnordeStrum::bowed, "S OFF", "MV", "disco house ska reggae techno funk" },
        { PnordeStrum::bowed, "S DISCO", "MVF", "disco funk house pop soul" },
        { PnordeStrum::bowed, "S PULSE", "MV", "pop rock film trance soft folk punk" },
        { PnordeStrum::bowed, "S ARP", "MVF", "classic film math soft folk pop psych" },
        { PnordeStrum::bowed, "S LIFT", "MVF", "soul pop gospel soft folk country rock" },
        { PnordeStrum::bowed, "S STAB", "MV", "beats funk soul techno afro" },
        { PnordeStrum::bowed, "GALLOPS", "MVF", "metal film rock punk trance" },
        { PnordeStrum::bowed, "PIZZ 2", "MV", "latin beats afro bossa jazz reggae flamenco soft" },
        { PnordeStrum::bowed, "S TANGO", "MVF", "flamenco latin afro metal ska" },
        { PnordeStrum::bowed, "S SWING", "MV", "jazz blues gospel country soul bossa" },
        { PnordeStrum::bowed, "S PAD", "MV", "soft psych beats film soul folk bossa" },
        { PnordeStrum::bowed, "S 3/4 L", "MV", "soft classic film folk pop" },
        { PnordeStrum::bowed, "S 6/8 P", "MVF", "folk film classic pop" },
        { PnordeStrum::bowed, "S KICK", "F", "jazz blues gospel soul country funk" },
        { PnordeStrum::bowed, "S RISE", "F", "soft beats soul bossa gospel film folk classic pop" },
        { PnordeStrum::bowed, "S LATIN", "F", "latin flamenco afro reggae ska house bossa" },
        // PIANO
        { PnordeStrum::piano, "P BALL", "MVF", "soft pop folk soul film" },
        { PnordeStrum::piano, "P 1510", "MVF", "soft classic soul folk film" },
        { PnordeStrum::piano, "P POP", "MVF", "pop rock folk" },
        { PnordeStrum::piano, "P ROCK", "MVF", "rock punk metal blues" },
        { PnordeStrum::piano, "P QRTR", "MV", "pop gospel soul rock country reggae" },
        { PnordeStrum::piano, "P JPOP", "MVF", "pop disco rock" },
        { PnordeStrum::piano, "P JROCK", "MVF", "rock metal pop punk" },
        { PnordeStrum::piano, "P STRID", "MV", "jazz blues" },
        { PnordeStrum::piano, "P RAG", "MVF", "jazz blues country flamenco" },
        { PnordeStrum::piano, "P CHARL", "MV", "jazz blues" },
        { PnordeStrum::piano, "P COMP", "MV", "jazz bossa blues" },
        { PnordeStrum::piano, "P BOSSA", "MV", "bossa latin jazz" },
        { PnordeStrum::piano, "P MTUNO", "MVF", "latin afro" },
        { PnordeStrum::piano, "P TUMBA", "MVF", "latin afro" },
        { PnordeStrum::piano, "P FUNK", "MVF", "funk soul disco" },
        { PnordeStrum::piano, "P DISCO", "MVF", "disco house funk pop ska" },
        { PnordeStrum::piano, "P HOUSE", "MV", "house disco techno trance" },
        { PnordeStrum::piano, "P 3-3-2", "MV", "trance pop house latin afro" },
        { PnordeStrum::piano, "P 12/8", "MVF", "gospel soul blues soft" },
        { PnordeStrum::piano, "P SHOUT", "MVF", "gospel blues soul ska" },
        { PnordeStrum::piano, "P SKA", "MV", "ska reggae" },
        { PnordeStrum::piano, "P MOTOR", "MVF", "punk rock techno trance pop" },
        { PnordeStrum::piano, "P SWIRL", "MVF", "psych soft film" },
        { PnordeStrum::piano, "P MATH7", "MVF", "math rock" },
        { PnordeStrum::piano, "P MATH5", "MVF", "math film" },
        { PnordeStrum::piano, "P NOCT", "MVF", "classic soft film psych" },
        { PnordeStrum::piano, "P OSTI", "MVF", "film trance math psych punk techno" },
        { PnordeStrum::piano, "P SPARS", "MV", "film soft beats trance" },
        { PnordeStrum::piano, "P LOOP", "MV", "beats soul soft trance" },
        { PnordeStrum::piano, "P NEO", "MV", "soul beats house jazz" },
        { PnordeStrum::piano, "P ARP", "MVF", "classic film math pop psych" },
        { PnordeStrum::piano, "P FLAM", "MVF", "flamenco latin" },
        { PnordeStrum::piano, "P HILIF", "MVF", "afro latin" },
        { PnordeStrum::piano, "P 3/4", "MV", "soft folk pop" },
        { PnordeStrum::piano, "P 6/8", "MVF", "soft folk pop" },
        { PnordeStrum::piano, "P 5/4", "MVF", "math jazz film" },
        { PnordeStrum::piano, "P 7/8", "MVF", "math arab" },
        { PnordeStrum::piano, "P 9/8", "MVF", "math arab" },
        { PnordeStrum::piano, "P INDIE", "MVF", "rock pop folk" },
        { PnordeStrum::piano, "P LOFI", "MVF", "beats soul soft jazz" },
        { PnordeStrum::piano, "P AMAPI", "MV", "house afro soul techno" },
        { PnordeStrum::piano, "P REGG", "MV", "reggae ska" },
        { PnordeStrum::piano, "P AFRO", "MV", "afro reggae latin house" },
        { PnordeStrum::piano, "P DEMBO", "MV", "latin reggae house" },
        { PnordeStrum::piano, "P AMB", "MV", "soft film psych" },
        { PnordeStrum::piano, "P PUSH", "MV", "pop soul trance rock soft house" },
        { PnordeStrum::piano, "P WALK", "MV", "jazz blues gospel country" },
        { PnordeStrum::piano, "P TRAP", "MV", "beats soft film" },
        { PnordeStrum::piano, "P DNB", "MV", "trance beats soul soft techno" },
        { PnordeStrum::piano, "P UKG", "MV", "house soul disco funk afro" },
        { PnordeStrum::piano, "P TECH", "MV", "techno trance house math latin" },
        { PnordeStrum::piano, "P FOLK", "MV", "folk country pop soft gospel" },
        { PnordeStrum::piano, "P CNTRY", "MV", "country folk blues pop" },
        { PnordeStrum::piano, "P TURN", "F", "gospel soul blues jazz funk disco country" },
        { PnordeStrum::piano, "P DRIFT", "MV", "soft psych film beats classic" },
        { PnordeStrum::piano, "P DRIVE", "MVF", "metal rock punk trance" },
        { PnordeStrum::piano, "P STOP", "F", "jazz funk soul rock blues ska punk metal disco pop latin country" },
        { PnordeStrum::piano, "P 3/4 B", "MVF", "classic soft folk film pop" },
        { PnordeStrum::piano, "P 6/8 B", "MVF", "soul rock gospel blues pop country" },
        { PnordeStrum::piano, "P FALL", "F", "soft beats reggae film classic ska psych folk" },
        // v0.25.0: odd time signatures
        { PnordeStrum::guitar, "5 RIFF", "MVF", "math folk rock" },
        { PnordeStrum::guitar, "5 DRIVE", "MVF", "math rock punk film" },
        { PnordeStrum::guitar, "5 TAP", "MVF", "math rock film" },
        { PnordeStrum::guitar, "7 RIFF", "MVF", "math folk rock" },
        { PnordeStrum::guitar, "7 OPEN", "MVF", "math rock pop folk" },
        { PnordeStrum::guitar, "7 CHUG", "MVF", "metal math rock punk" },
        { PnordeStrum::guitar, "9 RIFF", "MVF", "math rock arab" },
        { PnordeStrum::ukulele, "U5 PICK", "MVF", "math folk soft" },
        { PnordeStrum::ukulele, "U7 PUSH", "MVF", "math pop folk rock" },
        { PnordeStrum::banjo, "B5 CLAW", "MVF", "folk math country" },
        { PnordeStrum::banjo, "B7 ROLL", "MVF", "country math folk" },
        { PnordeStrum::mandolin, "M5 PICK", "MVF", "folk math country classic" },
        { PnordeStrum::mandolin, "M7 LILT", "MVF", "folk arab math" },
        { PnordeStrum::oud, "O 10/8", "MVF", "arab math" },
        { PnordeStrum::oud, "O 7/8", "MVF", "arab math folk" },
        { PnordeStrum::bowed, "S 5/4", "MVF", "film math classic pop" },
        { PnordeStrum::bowed, "S5 OSTI", "MVF", "film math trance metal" },
        { PnordeStrum::bowed, "S 7/8", "MVF", "folk film math arab" },
        { PnordeStrum::bowed, "S7 OSTI", "MVF", "film math trance metal" },
        { PnordeStrum::bowed, "S 9/8", "MVF", "classic film arab math" },
        { PnordeStrum::keys, "K5 EP", "MVF", "soul jazz math soft" },
        { PnordeStrum::keys, "K7 ORG", "MVF", "psych math rock gospel" },
        { PnordeStrum::keys, "K7 CLAV", "MVF", "funk math soul disco" },
        { PnordeStrum::piano, "P5 ROLL", "MVF", "math film classic soft" },
        { PnordeStrum::piano, "P5 JAZZ", "MVF", "jazz blues math soul" },
        { PnordeStrum::piano, "P7 ROLL", "MVF", "math film classic trance" },
        { PnordeStrum::piano, "P7 STAB", "MVF", "rock math punk metal" },
        { PnordeStrum::piano, "P9 ROLL", "MVF", "math film classic arab" },
        { PnordeStrum::arp, "ARP 5/4", "MVF", "techno math trance film" },
        { PnordeStrum::arp, "ARP FIV", "MVF", "math film trance techno" },
        { PnordeStrum::arp, "ARP 7/8", "MVF", "techno math trance film" },
        { PnordeStrum::arp, "ARP SEV", "MVF", "math film trance techno" },
        { PnordeStrum::arp, "ARP 9/8", "MVF", "math film trance techno" },
    };
    return table;
}

// The same, ready to look up by the number of the strum. (Only used by the window's thread.)
struct Note { int tags = 0; std::vector<int> moods; };
// What the guide says about this pattern.
inline const Note& noteOf(int pattern)
{
    static const std::map<int, Note> all = []
    {
        std::map<int, Note> made;
        for (const auto& row : rows())
        {
            const int i = PnordeStrum::findPattern(row.shortName, row.family);
            Note n;
            for (const char* c = row.tags; *c; ++c) n.tags |= *c == 'M' ? tagMain : *c == 'V' ? tagVariation : *c == 'F' ? tagFill : 0;
            n.moods = moodsOf(row.moods);
            made[i] = n;
        }
        return made;
    }();
    static const Note none {};
    const auto found = all.find(pattern);
    return found == all.end() ? none : found->second;
}
inline int tagsOf(int pattern) { return noteOf(pattern).tags; }

// Is a genre written in the words of a strum ("soul / R&B / gospel")? "Rock" is not in "math rock".
inline bool namesGenre(const char* style, const char* genre)
{
    if (style == nullptr || genre == nullptr || *genre == 0) return false;
    const auto lower = [](std::string s) { for (auto& c : s) c = static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c); return s; };
    const std::string text = lower(style) + " / ", wanted = lower(genre);
    for (size_t from = 0, to; (to = text.find(" / ", from)) != std::string::npos; from = to + 3)
    {
        const auto part = text.substr(from, to - from);
        if (part == wanted || part.rfind(wanted + " ", 0) == 0) return true;
        if (part.size() <= wanted.size() || part.compare(part.size() - wanted.size() - 1, std::string::npos, " " + wanted) != 0) continue;
        const auto before = part.substr(0, part.size() - wanted.size() - 1);
        bool other = false;
        for (const char* word : { "math", "psychedelic", "progressive", "indie", "dream", "post", "noise", "city" }) other = other || before == word;
        if (!other) return true;
    }
    return false;
}
// 0..3, see the top. `named` = the genre's own list has this strum.
inline int stars(int genre, int pattern, const char* genreName, bool named)
{
    if (named || namesGenre(PnordeStrum::pattern(pattern).style, genreName)) return 3;
    if (genre < 0 || genre >= static_cast<int>(genreMoods().size())) return 0;
    static const auto wanted = [] { std::vector<std::vector<int>> all; for (const char* text : genreMoods()) all.push_back(moodsOf(text)); return all; }();
    const auto& a = wanted[static_cast<size_t>(genre)];
    const auto& b = noteOf(pattern).moods;
    if (a.empty() || b.empty()) return 0;
    if (a[0] == b[0]) return 3;
    const auto has = [](const std::vector<int>& list, int mood) { for (int m : list) if (m == mood) return true; return false; };
    if (has(b, a[0]) || has(a, b[0])) return 2;
    for (int m : a) if (has(b, m)) return 1;
    return 0;
}
}
