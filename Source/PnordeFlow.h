// ============================================================================
// PnordeFlow.h - v0.9.8 FLOW: who plays what, and how a part moves (JUCE-free)
// ============================================================================
// WHAT IT DOES
//   * Each player only uses its own instrument's patterns (a guitar strums
//     guitar patterns, an oud plays oud rhythms, strings bow).
//   * Each genre lists, per player, the main groove, a variation and a fill
//     (the genre instrumentation data below).
//   * A variation or fill must sound like the same player: it comes from the
//     same LINK group (patterns players really move between) and stays close
//     in DENSITY (strikes per beat): variation within x1.5, fill up to x2.
//     No more jumping from quarter notes to 16th arpeggios and back.
//   * In other time signatures only patterns that fit the bar are used.
//
// HOW TO CHANGE IT
//   * which rhythms may follow each other: links(). One line = a family and its short names.
//   * what a genre plays: instrumentation(), or the page of the genre in PnordeGenreBook.h.
//   The tests stop with a message when a short name does not exist.
//
// WHO USES IT
//   PnordeBand.h, and the list of strums in COMPOSITION (stars, NEW PERFORMANCE).
// ============================================================================
#pragma once
#include "PnordeMeter.h"
#include "PnordeStrum.h"
#include "PnordeStrumGuide.h"
#include "PnordeGenreBook.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <utility>

namespace PnordeFlow
{
// Players (same numbers as PnordeBand::Performer).
enum Player { autoPlayer = 0, guitarPlayer, keysPlayer, synthPlayer, stringsPlayer,
              ukulelePlayer, banjoPlayer, mandolinPlayer, oudPlayer, pianoPlayer, playerCount };
constexpr int tableGenres = 29;                                             // written out below
constexpr int genreCount = PnordeGenreBook::first + PnordeGenreBook::count;   // v0.12.0: the rest is in PnordeGenreBook.h
constexpr double variationRatio = 1.5, fillRatio = 2.0;

// The strum families a player may use in COMPOSITION.
inline bool playerUses(int player, int family) noexcept
{
    using namespace PnordeStrum;
    switch (player)
    {
        case guitarPlayer: return family == guitar;
        case keysPlayer: return family == keys;
        case synthPlayer: return family == arp || family == keys;
        case stringsPlayer: return family == bowed || family == harp;
        case ukulelePlayer: return family == ukulele;
        case banjoPlayer: return family == banjo;
        case mandolinPlayer: return family == mandolin;
        case oudPlayer: return family == oud;
        case pianoPlayer: return family == piano || family == keys;   // boogie, stride and Alberti are piano parts too
        default: return true;
    }
}

// ---- pattern measures ---------------------------------------------------------
// Strikes per beat (a word that is not '.' or '-' strikes). One-shots count as
// one strike a bar; generated arpeggios strike every slot.
inline double density(int index, int chordSize = 4) noexcept
{
    const auto& p = PnordeStrum::pattern(index);
    const double slot = PnordeStrum::gridBeats(p.grid);
    if (p.oneShot) return 0.25;
    if (p.score == nullptr || slot <= 0.0) return 1.0;
    if (p.score[0] == '@') return 1.0 / slot;
    int words = 0, strikes = 0;
    bool inWord = false;
    for (const char* c = p.score; *c; ++c)
    {
        if (*c == ' ') { inWord = false; continue; }
        if (inWord) continue;
        inWord = true;
        ++words;
        if (!(c[0] == '.' && (c[1] == ' ' || c[1] == 0)) && !(c[0] == '-' && (c[1] == ' ' || c[1] == 0))) ++strikes;
    }
    (void) chordSize;
    return words > 0 ? strikes / (words * slot) : 0.0;
}
inline double lengthBeats(int index, int chordSize = 4) noexcept
{
    const auto& p = PnordeStrum::pattern(index);
    return PnordeStrum::scoreLength(p.score, chordSize) * PnordeStrum::gridBeats(p.grid);
}
inline bool fitsMeter(int index, int meter) noexcept
{
    const auto& p = PnordeStrum::pattern(index);
    if (p.oneShot || (p.score != nullptr && p.score[0] == '@')) return true;
    return PnordeMeter::fits(meter, lengthBeats(index));
}
// v0.13.0 May this player play this rhythm in this bar? Your own patterns always may.
inline bool usable(int index, int player, int meter) noexcept
{ return PnordeStrum::isEditable(index) || (playerUses(player, PnordeStrum::pattern(index).family) && fitsMeter(index, meter)); }
// Is moving from density a to b smooth enough?
inline bool smooth(double a, double b, double limit) noexcept
{
    if (a <= 0.0 || b <= 0.0) return true;
    const double r = a > b ? a / b : b / a;
    return r <= limit + 1.0e-9;
}

// ---- LINK groups: patterns a player really moves between ---------------------
struct Link { int family; const char* names; };
// These patterns go well after one another. One line = one group.
inline const std::vector<Link>& links()
{
    using namespace PnordeStrum;
    static const std::vector<Link> table {
        { guitar, "DOWN|4 DOWN|SLOWDN|HALF|BALLAD" },
        { guitar, "8 DOWN|8THS|POP|FOLK|DRIVE|CUTTING|HALF" },
        { guitar, "SHUFFLE|12/8|ARP12/8|BOOM" },
        { guitar, "BOOM|CARTER|TRAIN|B-CHUCK" },
        { guitar, "WALTZ|WALTZ B|6/8|ARP 6/8" },
        { guitar, "SKANK|2SKANK|SKA" },
        { guitar, "FUNK|FUNK24|TRESIL|AFROB|HILIFE|SEBEN" },
        { guitar, "CLAVE|BOSSA|SAMBA|TRESIL" },
        { guitar, "RUMBA|RASG" },
        { guitar, "CHARL|4 BAR|POMPE" },
        { guitar, "CHUG|GALLOP|SYNCHUG|8 DOWN" },
        { guitar, "TRAVIS|PIMA|PIMAMI|EMO|MATH7|MATH5" },
        { ukulele, "ISLAND|CHUNK|U CALYP|U TRIP" },
        { ukulele, "U SWING|CHUNK" },
        { ukulele, "U CHOP|CHUNK" },
        { ukulele, "U PICK|ISLAND" },
        { ukulele, "U 3/4|U 6/8" },
        { banjo, "FWD|ALT|FWD-REV|BACK|CLAW|B 3/4" },
        { mandolin, "CHOP|M 3/4|M 16" },
        { mandolin, "TREMOLO|CROSS|M 16" },
        { keys, "ROLL|BLOCK 4|PULSE|PIANO16|BALLAD" },
        { keys, "HOUSE|DUB|BUBBLE|NEOSOUL|PULSE" },
        { keys, "ALBERTI|BALLAD|TREM|PIANO16" },
        { keys, "STRIDE|OOMPAH|BOOGIE|SHOUT|CHARL" },
        { keys, "WALTZ|K 6/8|K 12/8|SHOUT" },
        { keys, "MONTUNO|PULSE|BUBBLE" },
        { keys, "CLAV16|HOUSE|PULSE|NEOSOUL" },
        { keys, "ORGHOLD|BLOCK 4|ROLL|RHODES|BALLAD" },
        { keys, "ORGSTAB|BUBBLE|HOUSE|COMBO" },
        { keys, "COMBO|PULSE|BLOCK 4|TREM" },
        { keys, "K 5/4|K 7/8|K 9/8|K 6/8" },
        { piano, "P BALL|P 1510|P NOCT|P ARP|P SPARS|P LOOP|P NEO|P OSTI" },
        { piano, "P POP|P ROCK|P QRTR|P MOTOR|P JPOP|P JROCK|P BALL" },
        { piano, "P STRID|P RAG|P CHARL|P COMP|P SHOUT" },
        { piano, "P BOSSA|P MTUNO|P TUMBA|P COMP" },
        { piano, "P FUNK|P DISCO|P HOUSE|P 3-3-2|P SKA" },
        { piano, "P SWIRL|P MATH7|P MATH5|P OSTI|P ARP|P MOTOR" },
        { piano, "P 12/8|P SHOUT|P QRTR|P NOCT|P FLAM" },
        { piano, "P HILIF|P ARP|P MTUNO|P DISCO" },
        { piano, "P 3/4|P 6/8|P 5/4|P 7/8|P 9/8" },
        { harp, "GLISS|CASCADE|HARP|HARP UD|HARPBAS" },
        { arp, "ARP UP|ARP DN|ARP UD|ARP DU|ARP IN|ARP OUT|ARP PED|ARP RND|ARP 2OC|ARP UD2" },
        { oud, "MAQSUM|BALADI|SAIDI|WAHDA|O PULSE|RISHA|DRONE" },
        { oud, "MALFUF|O PULSE|RISHA" },
        { bowed, "SUSTAIN|HALVES|SWELL|S TREM" },
        { bowed, "PIZZ|SPICC|MARC|OSTI" },
        { bowed, "S 3/4|S 6/8|HALVES|PIZZ" },
        // v0.12.0
        { guitar, "INDIE|8THS|DRIVE|POP|GRUNGE|WASH" },
        { guitar, "JANGLE|POP|FOLK|TRAVIS|TWINKLE" },
        { guitar, "TWINKLE|EMO|PIMAMI|MATH7" },
        { guitar, "DREAM|PIMA|HALF|SLOWDN|LOFI|BALLAD" },
        { guitar, "PM VERS|CHUG|8 DOWN|8THS" },
        { guitar, "CHICKEN|TRAIN|BOOM|CARTER" },
        { guitar, "AFRO GT|HILIFE|SEBEN|AFROB|FUNK24" },
        { guitar, "DEMBOW|TRESIL|CLAVE|FUNK24" },
        { ukulele, "U INDIE|ISLAND|CHUNK|U CALYP" },
        { keys, "SYNWAVE|PULSE|COMBO|PUMP|BLOCK 4" },
        { keys, "PUMP|HOUSE|ORGSTAB|BUBBLE" },
        { keys, "AMAPNO|HOUSE|NEOSOUL|UKG|BUBBLE" },
        { keys, "K DEMBO|HOUSE|PULSE|AFRO EP" },
        { keys, "LOFI EP|RHODES|TRIPHOP|NEOSOUL|K TRAP|ROLL|BALLAD" },
        { keys, "CITY EP|CLAV16|HOUSE|PULSE|AFRO EP" },
        { arp, "ARP 80S|ARP 2OC|ARP UD2|ARP PED|ARP UP" },
        { arp, "ARP SLO|ARP UD|ARP DU|ARP PED" },
        { piano, "P INDIE|P MOTOR|P POP|P QRTR|P ROCK" },
        { piano, "P LOFI|P LOOP|P NEO|P 1510|P SPARS|P AMB|P BALL" },
        { piano, "P AMAPI|P HOUSE|P NEO|P 3-3-2|P AFRO" },
        { piano, "P REGG|P SKA|P QRTR" },
        { piano, "P AFRO|P HILIF|P 3-3-2|P DEMBO|P MTUNO" },
        { bowed, "S 3-3-2|SPICC|MARC|PIZZ" },
    };
    return table;
}
inline bool nameIn(const char* list, const char* name) noexcept
{
    const size_t n = std::strlen(name);
    for (const char* p = list; *p; )
    {
        const char* bar = std::strchr(p, '|');
        const size_t len = bar ? static_cast<size_t>(bar - p) : std::strlen(p);
        if (len == n && std::strncmp(p, name, n) == 0) return true;
        if (!bar) break;
        p = bar + 1;
    }
    return false;
}
// Do two library patterns share a LINK group?
inline bool linked(int a, int b)
{
    const auto& pa = PnordeStrum::pattern(a);
    const auto& pb = PnordeStrum::pattern(b);
    if (pa.family != pb.family) return false;
    for (const auto& l : links())
        if (l.family == pa.family && nameIn(l.names, pa.shortName) && nameIn(l.names, pb.shortName)) return true;
    return false;
}

// ---- genre instrumentation data -------------------------------------------------
// Per genre: how it uses its instruments, and per player "main|variation|fill".
struct Instrumentation
{
    const char* ensemble;
    std::array<const char*, playerCount - 1> picks;   // guitar keys synth strings ukulele banjo mandolin oud piano
};
// Who plays in this genre, and what.
inline const Instrumentation& instrumentation(int genre) noexcept
{
    static_assert(tableGenres == PnordeGenreBook::first, "the genre book starts where this table ends");
    if (PnordeGenreBook::has(genre))
    {
        static const auto book = []
        {
            std::array<Instrumentation, PnordeGenreBook::count> all {};
            for (size_t i = 0; i < all.size(); ++i) all[i] = { PnordeGenreBook::pages()[i].say, PnordeGenreBook::pages()[i].picks };
            return all;
        }();
        return book[static_cast<size_t>(genre - PnordeGenreBook::first)];
    }
    static const std::array<Instrumentation, tableGenres> table {{
        { "Funk: scratch guitar and clav/Rhodes lock with the drums; horns and strings stab.",
          {{ "FUNK|FUNK24|AFROB", "CLAV16|HOUSE|NEOSOUL", "ARP UD|ARP DU|ARP PED", "SPICC|PIZZ|MARC",
             "CHUNK|U CHOP|U TRIP", "ALT|FWD|BACK", "M 16|CHOP|CROSS", "O PULSE|MAQSUM|RISHA", "P FUNK|P DISCO|P HOUSE" }} },
        { "J-Pop: bright 16th cutting guitar and busy piano, strings and synth arps on top.",
          {{ "CUTTING|POP|DRIVE", "PULSE|PIANO16|RHODES", "ARP UP|ARP UD2|ARP 2OC", "SPICC|OSTI|S TREM",
             "ISLAND|CHUNK|U TRIP", "FWD|FWD-REV|ALT", "M 16|CROSS|TREMOLO", "O PULSE|MAQSUM|RISHA", "P JPOP|P POP|P ARP" }} },
        { "Metal: palm-muted power chords; keys and strings double or add drama.",
          {{ "CHUG|GALLOP|SYNCHUG", "BLOCK 4|PULSE|TREM", "ARP UP|ARP 2OC|ARP UD2", "OSTI|SPICC|S TREM",
             "CHUNK|U CHOP|U TRIP", "FWD|BACK|FWD-REV", "M 16|TREMOLO|CROSS", "O PULSE|SAIDI|RISHA", "P ROCK|P JROCK|P MOTOR" }} },
        { "Hip Hop: sampled-sounding loops - picked guitar, Rhodes and lush pads with space.",
          {{ "PIMA|TRAVIS|EMO", "RHODES|NEOSOUL|ROLL", "ARP PED|ARP UD|ARP RND", "SUSTAIN|PIZZ|SWELL",
             "U PICK|ISLAND|CHUNK", "BACK|FWD|ALT", "CROSS|TREMOLO|CHOP", "WAHDA|MAQSUM|RISHA", "P LOOP|P NEO|P BALL" }} },
        { "Jazz: guitar comps four-to-the-bar or Charleston, piano comps rootless voicings.",
          {{ "4 BAR|CHARL|POMPE", "CHARL|RHODES|NEOSOUL", "ARP UD|ARP IN|ARP OUT", "HALVES|PIZZ|SWELL",
             "U SWING|CHUNK|U TRIP", "ALT|FWD|BACK", "CHOP|CROSS|TREMOLO", "WAHDA|MAQSUM|RISHA", "P COMP|P CHARL|P STRID" }} },
        { "EDM: supersaw arps and piano house chords drive; strings for the breakdown.",
          {{ "8THS|DRIVE|CUTTING", "PULSE|HOUSE|PIANO16", "ARP 2OC|ARP UD2|ARP UP", "SPICC|OSTI|S TREM",
             "CHUNK|ISLAND|U TRIP", "FWD|FWD-REV|BACK", "M 16|TREMOLO|CROSS", "O PULSE|MAQSUM|RISHA", "P 3-3-2|P HOUSE|P POP" }} },
        { "Techno: one dub chord stab, hypnotic; anything else is texture.",
          {{ "SKANK|2SKANK|SKA", "DUB|HOUSE|BUBBLE", "ARP PED|ARP RND|ARP UD", "S TREM|OSTI|SWELL",
             "U CHOP|CHUNK|U TRIP", "BACK|FWD|ALT", "TREMOLO|CHOP|M 16", "DRONE|WAHDA|RISHA", "P MOTOR|P HOUSE|P OSTI" }} },
        { "House: off-beat piano/organ stabs; disco guitar chops on 2 and 4.",
          {{ "FUNK24|FUNK|SKA", "HOUSE|PULSE|NEOSOUL", "ARP UP|ARP UD|ARP 2OC", "SPICC|SWELL|OSTI",
             "U CHOP|CHUNK|U TRIP", "FWD|ALT|BACK", "CHOP|M 16|TREMOLO", "MAQSUM|O PULSE|RISHA", "P HOUSE|P DISCO|P 3-3-2" }} },
        { "Math rock: tapped and picked guitar figures in odd groupings over the bar.",
          {{ "MATH7|EMO|MATH5", "PIANO16|ALBERTI|TREM", "ARP UD|ARP DU|ARP RND", "OSTI|SPICC|S TREM",
             "U PICK|CHUNK|U TRIP", "FWD-REV|FWD|BACK", "CROSS|M 16|TREMOLO", "O PULSE|AKSAK|RISHA", "P MATH7|P MATH5|P ARP" }} },
        { "Classical: Alberti and broken chords at the piano, sustained strings, arpeggiated guitar.",
          {{ "PIMA|PIMAMI|TRAVIS", "ALBERTI|BALLAD|ROLL", "ARP UP|ARP UD|ARP DN", "HALVES|SUSTAIN|S TREM",
             "U PICK|ISLAND|U TRIP", "FWD|FWD-REV|BACK", "TREMOLO|CROSS|CHOP", "WAHDA|DRONE|RISHA", "ALBERTI|P ARP|P NOCT" }} },
        { "Pop: acoustic strum or piano 8ths carry it; strings lift the chorus.",
          {{ "POP|FOLK|8THS", "RHODES|PULSE|BLOCK 4", "ARP UP|ARP UD|ARP 2OC", "SPICC|HALVES|OSTI",
             "ISLAND|CHUNK|U TRIP", "FWD|ALT|FWD-REV", "M 16|CHOP|TREMOLO", "MAQSUM|O PULSE|RISHA", "P POP|P QRTR|P BALL" }} },
        { "R&B: Rhodes and clean guitar leave room for the voice; pads glue it.",
          {{ "BALLAD|HALF|PIMA", "RHODES|NEOSOUL|BALLAD", "ARP UD|ARP DU|ARP IN", "SUSTAIN|SWELL|PIZZ",
             "ISLAND|U PICK|CHUNK", "ALT|FWD|BACK", "CROSS|TREMOLO|CHOP", "WAHDA|MAQSUM|RISHA", "P NEO|P LOOP|P 1510" }} },
        { "Rock: driving 8th strums and power chords; piano pounds quarters or 8ths.",
          {{ "8THS|8 DOWN|DRIVE", "ORGHOLD|PULSE|BLOCK 4", "ARP UP|ARP 2OC|ARP UD", "SPICC|MARC|OSTI",
             "CHUNK|ISLAND|U TRIP", "FWD|FWD-REV|BACK", "M 16|CHOP|TREMOLO", "O PULSE|SAIDI|RISHA", "P ROCK|P QRTR|P POP" }} },
        { "Soul: guitar stabs on 2 and 4, gospel piano, warm string pads.",
          {{ "FUNK24|8THS|FUNK", "RHODES|BLOCK 4|SHOUT", "ARP UD|ARP DU|ARP IN", "HALVES|SUSTAIN|SWELL",
             "CHUNK|ISLAND|U TRIP", "ALT|FWD|BACK", "CHOP|CROSS|M 16", "MAQSUM|BALADI|RISHA", "P SHOUT|P QRTR|P 12/8" }} },
        { "Bossa nova: nylon guitar batida carries everything; soft piano and strings.",
          {{ "BOSSA|SAMBA|CLAVE", "NEOSOUL|ROLL|BALLAD", "ARP UD|ARP DU|ARP IN", "SUSTAIN|PIZZ|SWELL",
             "U CALYP|ISLAND|U PICK", "ALT|FWD|BACK", "CROSS|TREMOLO|CHOP", "WAHDA|MAQSUM|RISHA", "P BOSSA|P COMP|P BALL" }} },
        { "Flamenco: the guitar is the band - rumba strums and rasgueado bursts.",
          {{ "RUMBA|RASG|RASG", "ROLL|BLOCK 4|TREM", "ARP UD|ARP DU|ARP RND", "SPICC|PIZZ|MARC",
             "U TRIP|CHUNK|U CHOP", "FWD|BACK|ALT", "TREMOLO|CROSS|M 16", "SAIDI|MAQSUM|RISHA", "P FLAM|P ARP|P RAG" }} },
        { "Afro-Cuban: piano montuno and tres over the clave; guitar chops the son rhythm.",
          {{ "CLAVE|TRESIL|SAMBA", "MONTUNO|PULSE|BUBBLE", "ARP UD|ARP DU|ARP UP", "PIZZ|SPICC|MARC",
             "U CALYP|CHUNK|U CHOP", "ALT|FWD|BACK", "CHOP|M 16|CROSS", "MAQSUM|MALFUF|RISHA", "P MTUNO|P TUMBA|P HILIF" }} },
        { "Highlife / palm-wine: interlocking bright guitars; keys and horns answer.",
          {{ "HILIFE|SEBEN|AFROB", "PULSE|BUBBLE|MONTUNO", "ARP UP|ARP UD|ARP DU", "PIZZ|SPICC|OSTI",
             "U CALYP|ISLAND|CHUNK", "FWD|ALT|FWD-REV", "M 16|CROSS|CHOP", "MAQSUM|MALFUF|O PULSE", "P HILIF|P DISCO|P MTUNO" }} },
        { "Orchestral: sustained and tremolo strings, harp and piano colours.",
          {{ "PIMAMI|PIMA|TRAVIS", "ALBERTI|ROLL|TREM", "ARP UP|ARP UD|ARP DN", "SUSTAIN|HALVES|S TREM",
             "U PICK|ISLAND|U TRIP", "FWD|FWD-REV|BACK", "TREMOLO|CROSS|CHOP", "WAHDA|DRONE|RISHA", "P NOCT|P ARP|P SPARS" }} },
        { "Cinematic: string ostinati and swells, pulsing piano, huge pads.",
          {{ "EMO|PIMA|DRIVE", "TREM|ROLL|PIANO16", "ARP PED|ARP UD2|ARP 2OC", "OSTI|SPICC|S TREM",
             "U PICK|ISLAND|U TRIP", "FWD-REV|FWD|BACK", "TREMOLO|M 16|CROSS", "DRONE|WAHDA|RISHA", "P OSTI|P 1510|P SWIRL" }} },
        { "Blues: shuffle guitar and boogie piano; the 12/8 slow blues for ballads.",
          {{ "SHUFFLE|12/8|BOOM", "BOOGIE|SHOUT|STRIDE", "ARP UD|ARP DU|ARP IN", "HALVES|PIZZ|SWELL",
             "U SWING|CHUNK|U TRIP", "CLAW|ALT|BACK", "CHOP|CROSS|TREMOLO", "MAQSUM|BALADI|RISHA", "BOOGIE|P SHOUT|P STRID" }} },
        { "Gospel: shout piano and organ lead; guitar picks 12/8 triplets.",
          {{ "12/8|ARP12/8|SHUFFLE", "ORGHOLD|SHOUT|BLOCK 4", "ARP UD|ARP DU|ARP UP", "SUSTAIN|HALVES|SWELL",
             "ISLAND|U SWING|U TRIP", "ALT|FWD|BACK", "CHOP|CROSS|TREMOLO", "MAQSUM|BALADI|RISHA", "P 12/8|P SHOUT|P QRTR" }} },
        { "J-Rock: overdriven cutting guitar, fast 16th piano runs and synth leads over anime-rock changes.",
          {{ "CUTTING|DRIVE|8THS", "PIANO16|PULSE|ROLL", "ARP UP|ARP UD2|ARP 2OC", "SPICC|OSTI|S TREM",
             "CHUNK|ISLAND|U TRIP", "FWD|FWD-REV|BACK", "M 16|TREMOLO|CROSS", "O PULSE|MAQSUM|RISHA", "P JROCK|P JPOP|P ROCK" }} },
        { "Disco: 16th chicken-scratch guitar, off-beat piano and octave synth; string sweeps lift the chorus.",
          {{ "FUNK|FUNK24|8THS", "CLAV16|HOUSE|PULSE", "ARP 2OC|ARP UP|ARP UD", "SPICC|SWELL|OSTI",
             "U CHOP|CHUNK|U TRIP", "FWD|ALT|BACK", "CHOP|M 16|TREMOLO", "MAQSUM|O PULSE|RISHA", "P DISCO|P HOUSE|P POP" }} },
        { "Progressive rock: odd-grouped guitar figures, organ and mellotron strings, synth arps; long builds.",
          {{ "MATH7|MATH5|EMO", "ORGHOLD|BLOCK 4|TREM", "ARP UD2|ARP 2OC|ARP RND", "OSTI|S TREM|SUSTAIN",
             "U PICK|CHUNK|U TRIP", "FWD-REV|FWD|BACK", "CROSS|M 16|TREMOLO", "AKSAK|O PULSE|RISHA", "P ARP|P MATH7|P SWIRL" }} },
        { "Ballad: piano carries it; picked guitar, soft electric piano and long strings around the voice.",
          {{ "PIMA|BALLAD|HALF", "RHODES|BALLAD|ROLL", "ARP UD|ARP DU|ARP UP", "SUSTAIN|HALVES|SWELL",
             "U PICK|ISLAND|CHUNK", "ALT|FWD|BACK", "CROSS|TREMOLO|M 16", "WAHDA|DRONE|RISHA", "P BALL|P 1510|P POP" }} },
        { "Post-punk: insistent downstrokes, combo organ, sequenced arps; piano hammers one chord.",
          {{ "8 DOWN|8THS|DRIVE", "COMBO|PULSE|BLOCK 4", "ARP PED|ARP UP|ARP UD", "OSTI|SPICC|S TREM",
             "CHUNK|U CHOP|U TRIP", "FWD|BACK|FWD-REV", "M 16|TREMOLO|CROSS", "O PULSE|SAIDI|RISHA", "P MOTOR|P POP|P OSTI" }} },
        { "Ska: guitar and organ on every off-beat, piano adds the beat underneath.",
          {{ "SKA|SKANK|2SKANK", "ORGSTAB|HOUSE|BUBBLE", "ARP UP|ARP UD|ARP DN", "PIZZ|SPICC|MARC",
             "U CHOP|CHUNK|U TRIP", "BACK|FWD|ALT", "CHOP|M 16|CROSS", "MALFUF|MAQSUM|O PULSE", "P SKA|P DISCO|P SHOUT" }} },
        { "Psychedelic rock: held organ, circling piano, drones and slow string swells.",
          {{ "8THS|HALF|DRIVE", "ORGHOLD|BLOCK 4|TREM", "ARP UD2|ARP RND|ARP UD", "SWELL|SUSTAIN|S TREM",
             "ISLAND|CHUNK|U TRIP", "FWD-REV|FWD|BACK", "TREMOLO|CROSS|M 16", "DRONE|WAHDA|RISHA", "P SWIRL|P OSTI|P ARP" }} },
    }};
    return table[static_cast<size_t>(std::clamp(genre, 0, tableGenres - 1))];
}
// The n-th name (0 main, 1 variation, 2 fill) of a "a|b|c" list.
inline std::string pickName(const char* list, int n)
{
    if (list == nullptr) return {};
    std::string s(list);
    size_t start = 0;
    for (int i = 0; i < n; ++i)
    {
        const size_t bar = s.find('|', start);
        if (bar == std::string::npos) return {};
        start = bar + 1;
    }
    const size_t end = s.find('|', start);
    return s.substr(start, end == std::string::npos ? std::string::npos : end - start);
}
// A library pattern of one of the player's families by name (-1 none).
inline int findFor(int player, const std::string& name)
{
    if (name.empty()) return -1;
    for (int k = 0; k < PnordeStrum::libraryCount(); ++k)
    {
        const int i = PnordeStrum::libraryIndex(k);
        const auto& p = PnordeStrum::pattern(i);
        if (name == p.shortName && playerUses(player, p.family)) return i;
    }
    return -1;
}
inline bool styleMatches(const char* style, const char* genreName)
{
    if (style == nullptr || genreName == nullptr) return false;
    std::string a(style), b(genreName);
    for (auto& c : a) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    for (auto& c : b) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return a.find(b) != std::string::npos;
}

// v0.25.0 THE TIME SIGNATURES A STRUM IS WRITTEN IN, one bit each: 1 << PnordeMeter::m78 is 7/8.
// 0 = none of its own, it fits every bar: a single stroke, a tremolo, an arpeggio as long as the chord.
//   * Its words say it ("7/8 / math rock", "3/4 waltz", "6/8 jig"; 10/8 is two bars of five).
//   * No words? Then its length: 3 beats = 3/4 or 6/8, five beats or half of it = 5/4, and so on.
//   * A slow "12/8" in triplets is counted in 12/8 and fits into 4/4, so it has both bits.
// The TIME box in the list of strums and "BY TIME SIGNATURE" in the menus ask this.
inline int timesOf(int index)
{
    using namespace PnordeMeter;
    const auto& p = PnordeStrum::pattern(index);
    const double beats = lengthBeats(index);
    if (p.oneShot || p.score == nullptr || p.score[0] == '@' || beats < 0.51) return 0;
    const auto bit = [](int meter) noexcept { return 1 << meter; };
    const std::string words = std::string(p.name) + " " + p.style;
    const auto says = [&words](const char* word) { return styleMatches(words.c_str(), word); };
    const bool four = fits(m44, beats);
    int times = 0;
    if (says("3/4") || (says("waltz") && !four)) times |= bit(m34);
    if (says("6/8") || (says("jig") && !four)) times |= bit(m68);
    if (says("5/4") || says("10/8")) times |= bit(m54);
    if (says("7/8")) times |= bit(m78);
    if (says("9/8")) times |= bit(m98);
    if (says("12/8")) times |= bit(m128);
    if (times == 0 && !four)
    {
        if (beats == 3.0 || beats == 1.5) times = bit(m34) | bit(m68);
        else for (int meter : { m54, m78, m98, m128 }) if (times == 0 && fits(meter, beats)) times = bit(meter);
    }
    return four ? times | bit(m44) : times;
}
// The bar a strum would like to have (a PnordeMeter::Index). 4/4 when it fits there, or everywhere.
inline int barOf(int index)
{
    const int times = timesOf(index);
    for (int meter = 0; meter < PnordeMeter::count; ++meter) if ((times >> meter & 1) != 0 && fitsMeter(index, meter)) return meter;
    return PnordeMeter::m44;
}
// The bar in which a strum is heard, drawn and practised ALONE: the one of the song. A strum in another time signature has its
// own one, so it comes round whole (7/8: after seven eighths, not after seven bars of 4/4).
// lock = LOCK TO STEP: it begins again on every CHORD step, so it follows the bars of the song after all.
// PnordeMidiExport::patternLoop() and LEARN (PnordeComposerMyStrum.inl) both ask this, so that you see what you hear.
inline int barAlone(int index, int songMeter, bool lock)
{ return !lock && !fitsMeter(index, songMeter) && timesOf(index) != 0 ? barOf(index) : songMeter; }

struct Choice { int main = 0, variation = 0, fill = 0; };

// Main / variation / fill for a genre's player in a meter. Deterministic for a seed.
// v0.12.0: `wanted` = a rhythm you picked yourself; variation and fill then follow it.
// v0.14.0: it only looks at the rhythms from before v0.14.0 (classicCount), so that old
// compositions keep the strums they have. The newer ones come in through NEW PERFORMANCE
// (perform() below) and the list of strums.
inline Choice choose(int genre, int player, int meter, std::uint32_t seed, const char* genreName = nullptr, int wanted = -1)
{
    Choice c;
    player = std::clamp(player, 1, playerCount - 1);
    if (wanted >= 0 && !usable(wanted, player, meter)) wanted = -1;      // v0.13.0: another meter or player: it waits until it fits again
    const char* picks = instrumentation(genre).picks[static_cast<size_t>(player - 1)];
    const bool odd = meter != PnordeMeter::m44;
    const auto& meterName = PnordeMeter::get(meter);
    char meterTag[8] {};
    std::snprintf(meterTag, sizeof meterTag, "%d/%d", meterName.numerator, meterName.denominator);
    // Main: the genre's pick if it fits the bar, else the closest pattern of the family that does.
    int main = wanted >= 0 ? wanted : findFor(player, pickName(picks, 0));
    const double target = main >= 0 ? density(main) : 2.0;
    if (wanted < 0 && (main < 0 || !fitsMeter(main, meter) || (odd && PnordeStrum::pattern(main).oneShot)))
    {
        double best = 1.0e9;
        int bestIndex = -1;
        for (int k = 0; k < PnordeStrum::classicCount; ++k)
        {
            const int i = PnordeStrum::libraryIndex(k);
            const auto& p = PnordeStrum::pattern(i);
            if (!playerUses(player, p.family) || p.oneShot || !fitsMeter(i, meter)) continue;
            double cost = std::abs(std::log(std::max(0.05, density(i)) / std::max(0.05, target)));
            if (odd && styleMatches(p.style, meterTag)) cost -= 3.0;            // written for this meter
            if (odd && p.score != nullptr && p.score[0] == '@') cost += 1.0;    // arps fit anything: a fallback
            if (styleMatches(p.style, genreName)) cost -= 0.6;
            if (main >= 0 && linked(i, main)) cost -= 0.4;
            cost += ((seed >> (k % 24)) & 1u) * 0.01;                            // ties: the seed decides
            if (cost < best) { best = cost; bestIndex = i; }
        }
        main = bestIndex >= 0 ? bestIndex : 0;
    }
    c.main = main;
    const double d = density(main);
    // Variation / fill: the genre's pick when it is smooth, else the best linked neighbour.
    const auto pickNear = [&](int which, double limit, bool busierOrEqual) {
        int named = findFor(player, pickName(picks, which));
        const auto ok = [&](int i) {
            if (i < 0 || !fitsMeter(i, meter)) return false;
            const auto& p = PnordeStrum::pattern(i);
            if (p.oneShot && !PnordeStrum::pattern(main).oneShot) return false;
            return smooth(d, density(i), limit);
        };
        if (ok(named)) return named;
        int best = -1;
        double bestCost = 1.0e9;
        for (int k = 0; k < PnordeStrum::classicCount; ++k)
        {
            const int i = PnordeStrum::libraryIndex(k);
            if (!playerUses(player, PnordeStrum::pattern(i).family) || !ok(i)) continue;
            double cost = std::abs(std::log(std::max(0.05, density(i)) / std::max(0.05, d)));
            if (linked(i, main)) cost -= 1.0;
            if (i == main) cost += 0.8;                         // prefer a real change
            if (busierOrEqual && density(i) < d * 0.9) cost += 0.5;   // fills usually lift
            if (named >= 0 && linked(i, named)) cost -= 0.3;
            cost += ((seed >> ((k + which * 7) % 24)) & 1u) * 0.05;
            if (cost < bestCost) { bestCost = cost; best = i; }
        }
        return best >= 0 ? best : main;
    };
    c.variation = pickNear(1, variationRatio, false);
    c.fill = pickNear(2, fillRatio, true);
    return c;
}

// ---- v0.14.0 STARS and NEW PERFORMANCE -------------------------------------------
// How well a rhythm suits a genre's player: 0..3 (see PnordeStrumGuide.h).
inline int stars(int genre, int player, int pattern, const char* genreName)
{
    if (!PnordeStrum::isLibrary(pattern)) return 0;
    const auto& p = PnordeStrum::pattern(pattern);
    player = std::clamp(player, 1, playerCount - 1);
    const bool named = playerUses(player, p.family) && nameIn(instrumentation(genre).picks[static_cast<size_t>(player - 1)], p.shortName);
    // A waltz or a 7/8 is for the bar, not for one genre: in its own bar it always works.
    return std::max(PnordeStrumGuide::stars(genre, pattern, genreName, named), fitsMeter(pattern, PnordeMeter::m44) ? 0 : 1);
}
using Trio = std::array<int, 3>;                          // main, variation, fill
// What NEW PERFORMANCE has to know.
struct Request
{
    int genre = 0, player = 1, meter = 0;
    std::uint32_t seed = 1;
    const char* genreName = "";
    Trio now { -1, -1, -1 };                              // what plays now
    Trio yours { -1, -1, -1 };                            // chosen by you: stays (-1 = free)
    Trio uses { 1, 1, 1 };                                // how many chords play it (0 = nobody would hear a change)
    std::vector<Trio> before;                             // the last performances, the newest at the end
};
struct Performance { Trio pick { -1, -1, -1 }; bool changed = false; };
// The strums of a new performance. Better suited ones (more stars) come more often, the ones you
// just heard hardly ever. Every one that is free changes, when the player has another one to offer.
inline Performance perform(const Request& q)
{
    Performance made;
    std::uint32_t state = q.seed * 2654435761u + 0x9e3779b9u;
    const auto dice = [&state] { state ^= state << 13; state ^= state >> 17; state ^= state << 5; return static_cast<double>(state % 1000003u) / 1000003.0; };
    for (int i = 0; i < 4; ++i) dice();
    const bool odd = q.meter != PnordeMeter::m44;
    Trio playing = q.yours;
    for (int which = 0; which < 3; ++which)
    {
        const auto at = static_cast<size_t>(which);
        if (q.yours[at] >= 0) continue;
        // Variation and fill stay close to the main strum: no sudden double speed. When nothing
        // fits that closely, the net gets wider, step by step (`wide`).
        const double d = which > 0 && playing[0] >= 0 ? density(playing[0]) : 0.0;
        std::vector<std::pair<int, double>> pool;
        for (int wide = 0; wide < 6 && pool.empty(); ++wide)
            for (int k = 1; k < PnordeStrum::libraryCount(); ++k)
            {
                const int i = PnordeStrum::libraryIndex(k);
                const auto& p = PnordeStrum::pattern(i);
                if (!playerUses(q.player, p.family) || !fitsMeter(i, q.meter) || i == q.now[at]) continue;
                if (q.player == synthPlayer && p.family != PnordeStrum::arp) continue;           // a synth stays with its arpeggios
                if (odd && (p.oneShot || (p.score[0] == '@' && q.player != synthPlayer && q.player != stringsPlayer))) continue;
                if (which > 0 && (i == playing[0] || (which == 2 && i == playing[1]))) continue;
                if (which > 0 && p.oneShot && playing[0] >= 0 && !PnordeStrum::pattern(playing[0]).oneShot) continue;
                const int liked = stars(q.genre, q.player, i, q.genreName);
                const int tag = which == 0 ? PnordeStrumGuide::tagMain : which == 1 ? PnordeStrumGuide::tagVariation : PnordeStrumGuide::tagFill;
                // First what is made for this job in this kind of music and moves like the main strum, then
                // what moves a little differently. Another kind of music only when this one has nothing at all.
                if (wide < 5 && (wide & 1) == 0 && (PnordeStrumGuide::tagsOf(i) & tag) == 0) continue;
                if (wide < 4 && liked == 0) continue;
                if (d > 0.0 && wide < 5 && !smooth(d, density(i), (which == 1 ? variationRatio : fillRatio) * (wide < 2 ? 1.0 : wide == 2 ? 1.35 : 2.0))) continue;
                double weight = liked == 3 ? 8.0 : liked == 2 ? 3.0 : liked == 1 ? 0.8 : 0.3;
                if (which > 0 && playing[0] >= 0 && linked(i, playing[0])) weight *= 2.0;
                if (which == 2 && d > 0.0 && density(i) < d * 0.9) weight *= 0.6;                   // fills usually lift
                for (size_t b = 0; b < q.before.size(); ++b)                                        // heard a moment ago
                    if (q.before[b][at] == i) weight *= q.before.size() - b <= 3 ? 0.04 : 0.35;
                pool.push_back({ i, weight });
            }
        if (pool.empty()) { playing[at] = q.now[at] >= 0 ? q.now[at] : playing[0]; made.pick[at] = q.now[at]; continue; }
        double sum = 0.0;
        for (const auto& [i, w] : pool) sum += w;
        double ticket = dice() * sum;
        int got = pool.back().first;
        for (const auto& [i, w] : pool) { ticket -= w; if (ticket <= 0.0) { got = i; break; } }
        made.pick[at] = playing[at] = got;
        made.changed = made.changed || q.uses[at] > 0;
    }
    return made;
}
}
