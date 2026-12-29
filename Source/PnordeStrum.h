// ============================================================================
// PnordeStrum.h - STRUM, ARPEGGIO and NOTE REPEAT engine (PNORDE v0.9.1)
// ============================================================================
// WHAT IT DOES
//   CHORD decides WHICH notes play. STRUM decides HOW they are played:
//   all at once (BLOCK, the old behaviour), strummed like a guitar, rolled
//   like a piano, picked like a banjo, or broken into an arpeggio.
//
//   v0.9.1: every pattern is written in REAL NOTE VALUES (1/8, 1/16, 1/8T
//   ...) at the song's tempo, like a player reading a strum chart. By default
//   the pattern is locked to the bar: a real strumming hand keeps moving
//   down-up through the bar and the chords change underneath it, so the
//   rhythm is always clear and in time, however long the CHORD steps are.
//   (Lane menu: "restart at every STRUM step" brings back step-restart.)
//
//   Each pattern is a tiny text "score": one word per slot of its grid.
//     .      keep ringing (nothing new)
//     -      stop: every note of the chord off
//     D d    downstroke, every string low to high (d = soft "ghost")
//     U u    upstroke, upper strings only, high to low (u = ghost)
//     W      upstroke over every string
//     H      treble downstroke (the "chick" of boom-chick)
//     S      short stab / chop - every string, cut off quickly
//     c      reggae / ska chop: upper strings, upstroke, very short
//     X x    muted chuck / scratch (x = ghost scratch, barely there)
//     M      palm-muted power chord: root + next string, short
//     A a    all notes together (a = soft)
//     P      every note except the bass, together (fingers pluck)
//     R r    slow roll up / down (piano, harp)
//     B b C  lowest / 2nd lowest / 3rd lowest note (bass, alternate bass)
//     T t    top / 2nd from top
//     ^1..^6 string counted from the TOP (^1 = highest)
//     1..9   string counted from the bottom (wraps up an octave past the top)
//     O      the bass note an octave lower (stride, harp)
//     L l    v0.10.0 PIANO: the whole LEFT HAND together (l = soft)
//     K k    the whole RIGHT HAND together (k = soft)
//     j i J  left hand, one finger at a time: bass, middle, top note
//            (which notes each hand takes: PnordeHands::splitHands; a chord
//            that fits one hand is played by the right, over a bass octave)
//     g      banjo 5th-string drone: the root, just above the top note
//     x+y    several in the same slot (B+^1 = a "pinch"); >word = accent
//   v0.9.4 (MY PATTERNS, written by the STRUM EDITOR):
//     s z    strum the slot's notes low -> high (s) or high -> low (z)
//     n:V:L  voice n (1..9, or O) at V % velocity (1..150), L hundredths
//            of a slot long (0 = the pattern's own rule): 3:80:150
//     n:V:L:O  v0.9.8: ... played O hundredths of a slot late (0..95)
//   Scores starting with '@' are generated and adapt to any chord size.
//
//   Instrument patterns only become AVAILABLE when the chord could really be
//   played that way (a guitar strum needs 3-6 notes in guitar range, or a
//   chord built with the Guitar voicings, and so on) - see available().
//
// Real-time safety: everything here is fixed-size, allocation-free and
// lock-free. Performer is used only from the audio thread; the rest is
// plain data that the editor reads too.
//
// HOW TO ADD A RHYTHM
//   1. Go to library() below and add ONE entry at the very END of the list:
//        { "Menu name", "SHORT", guitar, "genre words", g8, straight, 12.0f, true, false,
//          "D . d U . U d U" },
//      that is: menu name, name in the cell (7 letters at most, not used by another rhythm of
//      the same family), who plays it, where you hear it, what one word lasts (g8 = 1/8),
//      swing, milliseconds between strings, notes ring on, plays only once, the score.
//      v0.25.0: not in 4/4? Begin the genre words with the time signature ("7/8 / math rock").
//   2. Raise librarySize by one. Numbers end at 1023, so there is plenty of room.
//   3. Give it a line in PnordeStrumGuide.h: what it is good for and which music it suits. Then
//      COMPOSITION recommends it and NEW PERFORMANCE uses it. (A genre's very first choice
//      is in PnordeGenreBook.h / PnordeFlow.h.)
//   Never insert in the middle: songs remember rhythms by number.
//
// WHO USES IT
//   PluginProcessor.cpp plays with Performer. The windows read the list of patterns. PnordeMidiExport.h plays the same for clips.
// ============================================================================
#pragma once
#include "PnordeGroove.h"
#include "PnordeHands.h"
#include "PnordeFeel.h"
#include "PnordeMeter.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace PnordeStrum
{
constexpr int maxVoices = 12;

// ---- Families -------------------------------------------------------------
enum Family { block = 0, guitar, ukulele, banjo, mandolin, keys, harp, arp, oud, bowed, piano, familyCount };   // v0.9.8: + OUD, STRINGS (bowed); v0.10.0: + PIANO
inline const char* familyName(int f) noexcept
{
    static const char* names[] { "BLOCK", "GUITAR", "UKULELE", "BANJO", "MANDOLIN", "KEYS (ORGAN / EP / CLAV)", "HARP", "ARPEGGIO", "OUD", "STRINGS (BOWED)", "PIANO" };
    return names[std::clamp(f, 0, familyCount - 1)];
}

// ---- Note values ("grids") --------------------------------------------------
// One slot of a pattern lasts one of these, at the song's tempo.
enum Grid { gridOwn = 0, g4, g8, g8T, g16, g16T, g32, g8D, g16D, gridCount };
// How many beats one word of a score lasts.
inline double gridBeats(int g) noexcept
{
    static constexpr double beats[gridCount] { 0.0, 1.0, 0.5, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125, 0.75, 0.375 };
    return beats[std::clamp(g, 0, gridCount - 1)];
}
// The same as a note value.
inline const char* gridName(int g) noexcept
{
    static const char* names[gridCount] { "own", "1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32", "1/8.", "1/16." };
    return names[std::clamp(g, 0, gridCount - 1)];
}

// ---- Pattern library ------------------------------------------------------
struct Pattern
{
    const char* name;      // menu name
    const char* shortName; // cell text (7 characters at most)
    int family;
    const char* style;     // genre / where you hear it
    int grid;              // native note value of one slot (Grid)
    float swing;           // 0.5 straight, 0.67 triplet shuffle (pairs of slots)
    float strumMs;         // time between neighbouring strings in a strum
    bool letRing;          // notes ring until re-struck (guitar, harp ...)
    bool oneShot;          // plays once when the chord starts (no grid)
    const char* score;     // see the top of this file
};
constexpr float straight = 0.5f, shuffle = 0.67f;

// v0.9.8: the library grew past 100. Positions 0..99 keep their pattern
// numbers; position 100 on is numbered from 128 (100..127 are MY PATTERNS
// and THIS SONG), so every saved project keeps its patterns.
// v0.14.0: numbers go up to 1023 (see pack()). Positions from classicCount on are new: a song also
// saves an older strum in their place, so that older versions of PNORDE can open it (standIn()).
// A new pattern goes to the END of the list: saved projects remember the number.
constexpr int librarySize = 394;
inline const std::array<Pattern, librarySize>& library() noexcept
{
    static const std::array<Pattern, librarySize> patterns {{
        // 0: BLOCK - the classic PNORDE chord (every note together, held).
        { "Block chord", "BLOCK", block, "any", g4, straight, 0.0f, true, true, "A" },

        // ---- GUITAR: single strokes -----------------------------------------
        { "Strum down (once)", "DOWN", guitar, "any", g4, straight, 14.0f, true, true, "D" },
        { "Strum up (once)", "UP", guitar, "any", g4, straight, 12.0f, true, true, "W" },
        { "Slow strum (once)", "SLOWDN", guitar, "ballad / ending", g4, straight, 45.0f, true, true, "D" },
        // ---- GUITAR: strums ----------------------------------------------------
        { "Quarter downstrokes", "4 DOWN", guitar, "indie / rock verse", g4, straight, 13.0f, true, false, "D D D D" },
        { "Eighth downstrokes", "8 DOWN", guitar, "punk / driving rock", g8, straight, 9.0f, true, false, "D D D D D D D D" },
        { "Old faithful  D-DU-UDU", "FOLK", guitar, "folk / pop / campfire", g8, straight, 13.0f, true, false, "D . D U . U D U" },
        { "Pop  D-DU-DU-DU", "POP", guitar, "pop / singer-songwriter", g8, straight, 12.0f, true, false, "D . D U D U D U" },
        { "Eighths  D-U-D-U", "8THS", guitar, "pop / rock", g8, straight, 12.0f, true, false, ">D U D U >D U D U" },
        { "Ballad  D---D-DU", "BALLAD", guitar, "ballad", g8, straight, 16.0f, true, false, "D . . . D . D U" },
        { "Driving 16ths  D-DU", "DRIVE", guitar, "indie / pop-rock", g16, straight, 8.0f, true, false, "D . D U D . D U D . D U D . D U" },
        { "Shuffle strum (swung)", "SHUFFLE", guitar, "blues / swing / country", g8, shuffle, 11.0f, true, false, "D u >D u D u >D u" },
        { "Boom-chick", "BOOM", guitar, "country / folk", g8, straight, 9.0f, true, false, "B . H . b . H ." },
        { "Boom-chicka (Carter style)", "CARTER", guitar, "old-time country / bluegrass", g8, straight, 9.0f, true, false, "B . H U b . H U" },
        { "Waltz strum  D-DU-DU", "WALTZ", guitar, "3/4 waltz / folk", g8, straight, 12.0f, true, false, "D . D U D U" },
        { "Waltz bass-strum-strum", "WALTZ B", guitar, "3/4 waltz / country", g4, straight, 9.0f, true, false, "B H H" },
        { "6/8 strum  D-D-U-D-D-U", "6/8", guitar, "6/8 ballad / folk", g8, straight, 12.0f, true, false, "D D U D D U" },
        { "Reggae skank (one drop)", "SKANK", guitar, "reggae", g8, straight, 5.0f, false, false, ". . c . . . c ." },
        { "Reggae double skank", "2SKANK", guitar, "reggae / dub", g16, straight, 4.0f, false, false, ". . . . c c . . . . . . c c . ." },
        { "Ska upstrokes", "SKA", guitar, "ska / rocksteady", g8, straight, 5.0f, false, false, ". c . c . c . c" },
        { "Funk 16th scratch", "FUNK", guitar, "funk", g16, straight, 6.0f, false, false, ">D x u x d x >U x d x U x >D x u x" },
        { "Funk stabs on 2 & 4", "FUNK24", guitar, "funk / soul", g16, straight, 5.0f, false, false, "x x x x >S x x x x x x x >S x x x" },
        { "Tresillo chops (3+3+2)", "TRESIL", guitar, "funk / Latin / afro-pop", g16, straight, 5.0f, false, false, "S . . S . . S . S . . S . . S ." },
        { "Son clave strum (3-2)", "CLAVE", guitar, "Latin / salsa / son", g8, straight, 7.0f, false, false, "S . . S . . S . . . S . S . . ." },
        { "Bossa nova (2 bars)", "BOSSA", guitar, "bossa nova / jazz", g8, straight, 0.0f, true, false, "B+P . . P b . P . B . P . b P . ." },
        { "Samba batida (simplified)", "SAMBA", guitar, "samba", g16, straight, 0.0f, false, false, "B+P . P P b P . P B . P P b P . P" },
        { "Rumba flamenca", "RUMBA", guitar, "flamenco rumba / gypsy", g8, straight, 9.0f, true, false, "D . X U D U X U" },
        { "Rasgueado (4-finger)", "RASG", guitar, "flamenco", g16T, straight, 8.0f, true, false, ">D D D D W ." },
        { "Charleston comp", "CHARL", guitar, "jazz / swing", g8, shuffle, 4.0f, false, false, "S . . S . . . ." },
        { "Four-to-the-bar", "4 BAR", guitar, "big-band swing", g4, straight, 4.0f, false, false, "S >S S >S" },
        { "Power chord chug (8ths)", "CHUG", guitar, "rock / metal", g8, straight, 3.0f, false, false, "M M M M M M M M" },
        { "Metal gallop", "GALLOP", guitar, "metal", g16, straight, 3.0f, false, false, "M . M M M . M M M . M M M . M M" },
        { "Syncopated chug", "SYNCHUG", guitar, "metal / hard rock", g16, straight, 3.0f, false, false, "M M . M M . M . M M . M M . M ." },
        // ---- GUITAR: fingerstyle ----------------------------------------------
        { "Travis picking", "TRAVIS", guitar, "folk / country fingerstyle", g8, straight, 0.0f, true, false, "B+^1 ^3 b ^2 B ^3 b ^2" },
        { "Fingerpicking p-i-m-a", "PIMA", guitar, "ballad / folk", g8, straight, 0.0f, true, false, "B ^3 ^2 ^1 b ^3 ^2 ^1" },
        { "Fingerpicking p-i-m-a-m-i", "PIMAMI", guitar, "ballad / classical", g8T, straight, 0.0f, true, false, "B ^3 ^2 ^1 ^2 ^3" },
        { "6/8 arpeggio", "ARP 6/8", guitar, "6/8 ballad / folk", g8, straight, 0.0f, true, false, "B ^3 ^2 ^1 ^2 ^3" },

        // ---- UKULELE (G-C-E-A re-entrant) ---------------------------------
        { "Island strum  D-DU-UDU", "ISLAND", ukulele, "island / pop uke", g8, straight, 8.0f, true, false, "D . D U . U D U" },
        { "Uke chunk", "CHUNK", ukulele, "pop uke / reggae", g8, straight, 7.0f, true, false, "D U X U D U X U" },
        { "Uke triplet strum", "U TRIP", ukulele, "uke flourish", g8T, straight, 7.0f, true, false, ">D D U" },
        { "Swing uke", "U SWING", ukulele, "swing / jazz uke", g8, shuffle, 7.0f, true, false, "D u >D u D u >D u" },
        { "Uke off-beat chop", "U CHOP", ukulele, "reggae / ska uke", g8, straight, 4.0f, false, false, ". c . c . c . c" },
        { "Uke fingerpick 4-3-2-1", "U PICK", ukulele, "uke fingerstyle", g8, straight, 0.0f, true, false, "3 1 2 4 3 1 2 4" },

        // ---- BANJO (open-G 5-string style) --------------------------------
        { "Forward roll", "FWD", banjo, "bluegrass", g8, straight, 0.0f, true, false, "^3 ^2 ^1 ^3 ^2 ^1 ^3 ^1" },
        { "Alternating thumb roll", "ALT", banjo, "bluegrass / Scruggs", g8, straight, 0.0f, true, false, "^3 ^2 g ^1 B ^2 g ^1" },
        { "Forward-reverse roll", "FWD-REV", banjo, "bluegrass", g8, straight, 0.0f, true, false, "^3 ^2 ^1 g ^1 ^2 ^3 ^1" },
        { "Backward roll", "BACK", banjo, "bluegrass", g8, straight, 0.0f, true, false, "^1 ^2 g ^1 ^2 g ^2 ^1" },
        { "Clawhammer bum-ditty", "CLAW", banjo, "old-time", g8, straight, 9.0f, true, false, "^1 . D g ^1 . D g" },

        // ---- MANDOLIN -------------------------------------------------------
        { "Bluegrass chop (2 & 4)", "CHOP", mandolin, "bluegrass", g8, straight, 3.0f, false, false, ". . S . . . S ." },
        { "Mandolin tremolo", "TREMOLO", mandolin, "Italian / folk / ballad", g32, straight, 0.0f, false, false, ">T T T T" },
        { "Cross-picking", "CROSS", mandolin, "bluegrass / folk", g8, straight, 0.0f, true, false, "^3 ^2 ^1 ^3 ^2 ^1 ^3 ^2" },

        // ---- KEYS / PIANO -----------------------------------------------------
        { "Rolled chord", "ROLL", keys, "any", g4, straight, 28.0f, true, true, "R" },
        { "Block quarters", "BLOCK 4", keys, "pop / gospel", g4, straight, 0.0f, false, false, "A A A A" },
        { "Pop piano 8ths", "PULSE", keys, "pop / rock", g8, straight, 0.0f, false, false, ">A a A a >A a A a" },
        { "Off-beat house stabs", "HOUSE", keys, "house / garage / disco", g8, straight, 0.0f, false, false, ". S . S . S . S" },
        { "Alberti bass", "ALBERTI", keys, "classical", g16, straight, 0.0f, false, false, "B T b T" },
        { "Stride", "STRIDE", keys, "stride / ragtime", g4, straight, 0.0f, false, false, "O P b P" },
        { "Oom-pah (march / polka)", "OOMPAH", keys, "march / polka", g8, straight, 0.0f, false, false, "B . P . b . P ." },
        { "Waltz oom-pah-pah", "WALTZ", keys, "3/4 waltz", g4, straight, 0.0f, false, false, "B P P" },
        { "Ballad broken chord", "BALLAD", keys, "piano ballad", g8, straight, 0.0f, true, false, "B b t T B b t T" },
        { "Boogie-woogie bass", "BOOGIE", keys, "boogie / rock 'n' roll / blues", g8, shuffle, 0.0f, false, false, "@boogie" },
        { "Tremolo", "TREM", keys, "ballad / cinematic", g16, straight, 0.0f, false, false, "B+b T+t" },
        { "Charleston (piano)", "CHARL", keys, "jazz / swing", g8, shuffle, 0.0f, false, false, "S . . S . . . ." },

        // ---- HARP ---------------------------------------------------------------
        { "Harp gliss up", "GLISS", harp, "any", g4, straight, 38.0f, true, true, "R" },
        { "Harp gliss down", "CASCADE", harp, "any", g4, straight, 38.0f, true, true, "r" },
        { "Harp arpeggio", "HARP", harp, "any", g8, straight, 0.0f, true, false, "@up" },
        { "Harp up & down", "HARP UD", harp, "any", g8, straight, 0.0f, true, false, "@updown" },
        { "Harp bass & roll", "HARPBAS", harp, "film / ballad", g4, straight, 30.0f, true, false, "O+R . R ." },

        // ---- ARPEGGIO (any chord) -------------------------------------------
        { "Arp up", "ARP UP", arp, "any", g16, straight, 0.0f, false, false, "@up" },
        { "Arp down", "ARP DN", arp, "any", g16, straight, 0.0f, false, false, "@down" },
        { "Arp up-down", "ARP UD", arp, "any", g16, straight, 0.0f, false, false, "@updown" },
        { "Arp down-up", "ARP DU", arp, "any", g16, straight, 0.0f, false, false, "@downup" },
        { "Arp converge", "ARP IN", arp, "any", g16, straight, 0.0f, false, false, "@converge" },
        { "Arp diverge", "ARP OUT", arp, "any", g16, straight, 0.0f, false, false, "@diverge" },
        { "Arp pedal", "ARP PED", arp, "trance / classical", g16, straight, 0.0f, false, false, "@pedal" },
        { "Arp random", "ARP RND", arp, "any", g16, straight, 0.0f, false, false, "@random" },
        { "Arp up 2 octaves", "ARP 2OC", arp, "trance / synth", g16, straight, 0.0f, false, false, "@up2" },
        { "Arp up-down 2 octaves", "ARP UD2", arp, "synth", g16, straight, 0.0f, false, false, "@updown2" },

        // ---- v0.9.2 additions (appended: saved pattern numbers never move) ----
        { "Piano montuno", "MONTUNO", keys, "salsa / son / Afro-Cuban", g8, straight, 0.0f, false, false,
          "^1 S . S ^1 . S . ^1 . S ^1 . S . S" },
        { "Highlife picking", "HILIFE", guitar, "highlife / palm-wine / soukous", g16, straight, 0.0f, true, false,
          "^1 . ^2 ^1 . ^3 ^1 . ^2 . ^1 ^3 . ^2 ^1 ." },
        { "Math-rock 7 tap", "MATH7", guitar, "math rock / midwest emo", g16, straight, 0.0f, true, false,
          "B ^1 3 ^2 B ^1 2" },
        { "Math-rock 5 pick", "MATH5", guitar, "math rock / post-rock", g8, straight, 0.0f, true, false,
          "B ^1 ^2 3 ^1" },
        { "Dub chord stab", "DUB", keys, "dub techno / minimal", g16, straight, 0.0f, false, false,
          ". . . S . . S . . . . S . . S ." },
        // ---- v0.9.8 FLOW: bigger library (positions 83.., indices 83..99 then 128..) ----
        // GUITAR: more genres.
        { "La pompe (gypsy jazz)", "POMPE", guitar, "gypsy jazz / manouche", g8, straight, 4.0f, false, false,
          "D . >S . D . >S ." },
        { "Train beat", "TRAIN", guitar, "country / rockabilly", g16, straight, 6.0f, false, false,
          "B x H x b x H x B x H x b x H x" },
        { "Bluegrass boom-chuck", "B-CHUCK", guitar, "bluegrass / country", g8, straight, 4.0f, false, false,
          "B . >S . b . >S ." },
        { "Soukous seben pick", "SEBEN", guitar, "soukous / Congolese rumba", g16, straight, 0.0f, true, false,
          "^1 ^2 ^1 3 ^1 ^2 ^1 3 ^2 ^1 ^2 3 ^2 ^1 ^2 3" },
        { "Afrobeat chank", "AFROB", guitar, "afrobeat / afro-funk", g16, straight, 3.0f, false, false,
          "x . >S x . S . x S . x >S . . x ." },
        { "Emo arpeggio", "EMO", guitar, "midwest emo / math rock", g16, straight, 0.0f, true, false,
          "B ^1 ^2 ^1 3 ^1 ^2 ^1 B ^1 ^2 ^1 3 ^1 ^2 ^1" },
        { "J-pop cutting", "CUTTING", guitar, "J-pop / anime / city pop", g16, straight, 5.0f, false, false,
          ">D x U x D U x U >D x U x D U x U" },
        { "Half-time strum", "HALF", guitar, "indie / ballad chorus", g8, straight, 14.0f, true, false,
          "D . . . D . . U" },
        { "12/8 slow blues", "12/8", guitar, "12/8 slow blues / soul", g8T, straight, 10.0f, true, false,
          ">D u d D u d >D u d D u d" },
        { "12/8 arpeggio", "ARP12/8", guitar, "12/8 doo-wop / gospel / soul", g8T, straight, 0.0f, true, false,
          "B ^3 ^2 ^1 ^2 ^3 B ^3 ^2 ^1 ^2 ^3" },
        { "5/4 strum (3+2)", "5/4", guitar, "5/4 / prog / film", g8, straight, 11.0f, true, false,
          ">D . D U D U >D . D U" },
        { "7/8 strum (2+2+3)", "7/8", guitar, "7/8 / Balkan / prog", g8, straight, 10.0f, true, false,
          ">D U >D U >D U U" },
        { "9/8 aksak (2+2+2+3)", "9/8", guitar, "9/8 aksak / Turkish / Balkan", g8, straight, 10.0f, true, false,
          ">D U D U D U >D U U" },
        // UKULELE
        { "Uke waltz", "U 3/4", ukulele, "3/4 uke", g8, straight, 7.0f, true, false,
          "D . D U D U" },
        { "Uke 6/8 lilt", "U 6/8", ukulele, "6/8 uke / folk", g8, straight, 7.0f, true, false,
          ">D U U D U U" },
        { "Uke 5/4 (3+2)", "U 5/4", ukulele, "5/4 uke / folk", g8, straight, 7.0f, true, false,
          ">D . D U D U >D U D U" },
        { "Uke 7/8 (2+2+3)", "U 7/8", ukulele, "7/8 uke / Balkan", g8, straight, 6.0f, true, false,
          ">D U >D U >D U U" },
        { "Uke 9/8 (2+2+2+3)", "U 9/8", ukulele, "9/8 uke / aksak", g8, straight, 6.0f, true, false,
          ">D U D U D U >D U U" },
        { "Uke calypso", "U CALYP", ukulele, "calypso / island", g8, straight, 7.0f, true, false,
          "D . D U . U D ." },
        // BANJO
        { "Banjo waltz roll", "B 3/4", banjo, "3/4 bluegrass waltz", g8, straight, 0.0f, true, false,
          "^3 ^2 ^1 g ^2 ^1" },
        { "Banjo 6/8 roll", "B 6/8", banjo, "6/8 banjo / jig", g8, straight, 0.0f, true, false,
          "^3 ^1 g ^3 ^2 ^1" },
        { "Banjo 5/4 roll (3+2)", "B 5/4", banjo, "5/4 banjo", g8, straight, 0.0f, true, false,
          "^3 ^2 ^1 g ^3 ^1 ^3 ^2 ^1 g" },
        { "Banjo 7/8 roll (2+2+3)", "B 7/8", banjo, "7/8 banjo / Balkan", g8, straight, 0.0f, true, false,
          "^3 ^1 ^2 ^1 ^3 ^2 ^1" },
        { "Banjo 9/8 roll (2+2+2+3)", "B 9/8", banjo, "9/8 banjo / aksak", g8, straight, 0.0f, true, false,
          "^3 ^1 ^2 ^1 ^3 ^1 ^3 ^2 ^1" },
        // MANDOLIN
        { "Mandolin waltz chop", "M 3/4", mandolin, "3/4 bluegrass waltz", g4, straight, 3.0f, false, false,
          "B >S S" },
        { "Mandolin 6/8 chop", "M 6/8", mandolin, "6/8 mandolin / jig", g8, straight, 3.0f, false, false,
          "B . >S B . >S" },
        { "Mandolin 5/4 chop (3+2)", "M 5/4", mandolin, "5/4 mandolin", g4, straight, 3.0f, false, false,
          "B >S S B >S" },
        { "Mandolin 7/8 chop (2+2+3)", "M 7/8", mandolin, "7/8 mandolin / Balkan", g8, straight, 3.0f, false, false,
          "B >S B >S B . >S" },
        { "Mandolin 9/8 chop (2+2+2+3)", "M 9/8", mandolin, "9/8 mandolin / aksak", g8, straight, 3.0f, false, false,
          "B >S B >S B >S B . >S" },
        { "Mandolin 16th strum", "M 16", mandolin, "folk / Celtic / Italian", g16, straight, 3.0f, false, false,
          ">D u d u D u d u >D u d u D u d u" },
        // KEYS
        { "Gospel shout", "SHOUT", keys, "gospel / church", g8, shuffle, 0.0f, false, false,
          "B >P b P B >P b P" },
        { "Neo-soul comp", "NEOSOUL", keys, "neo-soul / lo-fi / R&B", g16, straight, 0.0f, true, false,
          ". . A . . a . . A . . . a . . ." },
        { "Organ bubble", "BUBBLE", keys, "reggae / dub", g16, straight, 0.0f, false, false,
          ". a A . . a A . . a A . . a A ." },
        { "Piano 16ths", "PIANO16", keys, "J-pop / pop / anime", g16, straight, 0.0f, true, false,
          "B T t T b T t T B T t T b T t T" },
        { "Piano 6/8 arpeggio", "K 6/8", keys, "6/8 ballad / nocturne", g8, straight, 0.0f, true, false,
          "B b T t T b" },
        { "Piano 12/8 ballad", "K 12/8", keys, "12/8 soul / gospel ballad", g8T, straight, 0.0f, true, false,
          "B P P b P P B P P b P P" },
        { "Piano 5/4 (3+2)", "K 5/4", keys, "5/4 / jazz / film", g8, straight, 0.0f, false, false,
          "B . P . P . b . P ." },
        { "Piano 7/8 (2+2+3)", "K 7/8", keys, "7/8 / Balkan / prog", g8, straight, 0.0f, false, false,
          "B P b P B P P" },
        // OUD (fretless, risha plectrum: thin voicings - root, 5th, octave)
        { "Maqsum (dum tek-tek dum tek)", "MAQSUM", oud, "Arabic / Middle Eastern 4/4", g8, straight, 0.0f, false, false,
          ">B T . T B . T ." },
        { "Baladi", "BALADI", oud, "Egyptian / baladi 4/4", g8, straight, 0.0f, false, false,
          ">B B . T B . T ." },
        { "Saidi", "SAIDI", oud, "Upper-Egyptian saidi 4/4", g8, straight, 0.0f, false, false,
          ">B T . B B . T ." },
        { "Malfuf (2/4)", "MALFUF", oud, "Arabic 2/4 / fast", g16, straight, 0.0f, false, false,
          ">B . . T . . T ." },
        { "Wahda (slow 4/4)", "WAHDA", oud, "Arabic slow 4/4 / taqsim", g8, straight, 0.0f, true, false,
          ">B . . . T . T ." },
        { "Risha tremolo", "RISHA", oud, "oud tremolo / sustain", g32, straight, 0.0f, false, false,
          ">T T T T" },
        { "Oud 16th pulse", "O PULSE", oud, "Arabic pop / Turkish", g16, straight, 0.0f, false, false,
          ">B t T t B t T t >B t T t B t T t" },
        { "Sama'i thaqil (10/8)", "SAMAI", oud, "Ottoman / Arabic 10/8", g8, straight, 0.0f, false, false,
          ">B . . T . B B T . ." },
        { "Dawr hindi (7/8)", "DAWR", oud, "Arabic / Turkish 7/8", g8, straight, 0.0f, false, false,
          ">B . T B . T ." },
        { "Aksak (9/8)", "AKSAK", oud, "Turkish 9/8", g8, straight, 0.0f, false, false,
          ">B T B T B T >B . T" },
        { "Taqsim drone", "DRONE", oud, "taqsim / free intro", g4, straight, 0.0f, true, false,
          "B+T . . ." },
        // BOWED STRINGS (sections: sustain, swells, tremolo, pizzicato, spiccato)
        { "Sustained (legato)", "SUSTAIN", bowed, "orchestral / cinematic / pads", g4, straight, 0.0f, true, false,
          "A . . ." },
        { "Half-note bows", "HALVES", bowed, "orchestral / ballad", g4, straight, 0.0f, true, false,
          "A . a ." },
        { "Swell", "SWELL", bowed, "cinematic / ambient", g4, straight, 0.0f, true, false,
          "a . . ." },
        { "String tremolo", "S TREM", bowed, "cinematic / suspense", g32, straight, 0.0f, false, false,
          ">A a a a" },
        { "Pizzicato", "PIZZ", bowed, "orchestral / playful / film", g8, straight, 0.0f, false, false,
          "B . P . b . P ." },
        { "Spiccato 8ths", "SPICC", bowed, "cinematic / pop strings", g8, straight, 0.0f, false, false,
          ">S S S S >S S S S" },
        { "Marcato hits", "MARC", bowed, "cinematic / epic", g4, straight, 0.0f, false, false,
          ">S . S ." },
        { "Ostinato 16ths", "OSTI", bowed, "cinematic / action / minimalism", g16, straight, 0.0f, false, false,
          ">B t T t B t T t >B t T t B t T t" },
        { "Strings waltz", "S 3/4", bowed, "3/4 waltz / orchestral", g4, straight, 0.0f, false, false,
          "B >P P" },
        { "Strings 6/8", "S 6/8", bowed, "6/8 orchestral / folk", g8, straight, 0.0f, true, false,
          ">A . a A . a" },
        // ---- v0.10.0: PIANO (two hands) and electric / organ KEYS ------------
        { "Piano ballad", "P BALL", piano, "ballad / pop / film", g8, straight, 0.0f, true, false,
          "j+K . J . j+k . J ." },
        { "Broken tenths (1-5-10)", "P 1510", piano, "ballad / R&B / neo-classical", g8, straight, 0.0f, true, false,
          "j i J K . k J i" },
        { "Pop piano, two hands", "P POP", piano, "pop / singer-songwriter", g8, straight, 0.0f, false, false,
          ">j+K k J+k k >j+K k J+k k" },
        { "Rock piano", "P ROCK", piano, "rock / hard rock / rock 'n' roll", g8, straight, 0.0f, false, false,
          ">L+K K L+K K >L+K K L+K K" },
        { "Quarter chords", "P QRTR", piano, "pop / gospel / soul", g4, straight, 0.0f, false, false,
          ">L+K K j+K K" },
        { "J-pop syncopation", "P JPOP", piano, "J-pop / anime", g16, straight, 0.0f, false, false,
          ">j+K . . K . . k . j+K . . k J+K . k ." },
        { "J-rock octaves", "P JROCK", piano, "J-rock / anime rock / metal", g16, straight, 0.0f, false, false,
          ">j+K J j J j+k J j J >j+K J j J j+k J j J" },
        { "Stride piano", "P STRID", piano, "jazz / stride / swing", g4, shuffle, 0.0f, false, false,
          "j K J K" },
        { "Ragtime", "P RAG", piano, "ragtime", g8, straight, 0.0f, false, false,
          "j ^1 K ^1 J+^1 . K ^1" },
        { "Jazz Charleston", "P CHARL", piano, "jazz / swing", g8, shuffle, 0.0f, true, false,
          "j . . K:100:50 . . . ." },
        { "Jazz comping (2 bars)", "P COMP", piano, "jazz / bebop", g8, shuffle, 0.0f, true, false,
          ". K:90:50 . . K:100:50 . . k . . . K:100:50 . . . k" },
        { "Bossa piano (2 bars)", "P BOSSA", piano, "bossa nova / samba jazz", g8, straight, 0.0f, true, false,
          "j+K . . J+K . j K J j K . J+K . K j J" },
        { "Montuno (2-3 clave)", "P MTUNO", piano, "salsa / son / Afro-Cuban", g8, straight, 0.0f, false, false,
          "^1+^4 . ^2+^3 ^1+^4 . ^2+^3 . ^1+^4 . ^2+^3 . ^1+^4 . ^2+^3 . ^1+^4" },
        { "Salsa tumbao + chords", "P TUMBA", piano, "salsa / Afro-Cuban / Latin", g8, straight, 0.0f, false, false,
          ". . K J+K . K j K . K . J+K . K j K" },
        { "Funk piano", "P FUNK", piano, "funk / soul", g16, straight, 0.0f, true, false,
          "j . . K:100:60 . k:90:50 . . j . K:100:60 . . K:100:60 . k:80:50" },
        { "Disco octaves", "P DISCO", piano, "disco / house", g8, straight, 0.0f, false, false,
          "j J+K:100:50 j J+K:100:50 j J+K:100:50 j J+K:100:50" },
        { "Chicago house stabs", "P HOUSE", piano, "house / garage / EDM", g16, straight, 0.0f, false, false,
          ">L+K:100:120 . . L+K:100:120 . . K:100:120 . . . L+K:100:120 . . K:100:120 . ." },
        { "Anthem 3-3-2", "P 3-3-2", piano, "EDM / dance-pop", g16, straight, 0.0f, false, false,
          ">L+K . . K . . K . >L+K . . K . . K ." },
        { "12/8 gospel ballad", "P 12/8", piano, "12/8 gospel / soul / doo-wop / blues", g8T, straight, 0.0f, false, false,
          ">j+K k k J+K k k >j+K k k J+K k k" },
        { "Shout piano", "P SHOUT", piano, "gospel / blues", g8, shuffle, 0.0f, false, false,
          "j >K J K j >K J K" },
        { "Ska piano", "P SKA", piano, "ska / rocksteady / reggae", g8, straight, 0.0f, false, false,
          "j >K:100:40 J >K:100:40 j >K:100:40 J >K:100:40" },
        { "Motor eighths", "P MOTOR", piano, "post-punk / new wave / indie", g8, straight, 0.0f, false, false,
          ">L+K k k k k k k k" },
        { "Psychedelic swirl", "P SWIRL", piano, "psychedelic rock / dream pop", g8, straight, 0.0f, true, false,
          "j+^1 ^2 ^3 ^2 ^1 ^2 J+^3 ^2" },
        { "Seven-note ostinato", "P MATH7", piano, "math rock / prog", g16, straight, 0.0f, true, false,
          "j ^3 ^2 ^1 J ^2 ^1" },
        { "Five-note ostinato", "P MATH5", piano, "math rock / prog / minimalism", g16, straight, 0.0f, true, false,
          "j+^1 ^2 J ^3 ^1" },
        { "Nocturne", "P NOCT", piano, "classical / romantic / 12/8", g8T, straight, 0.0f, true, false,
          "j i J ^3 ^2 ^1 ^2 ^3 J i J ^3" },
        { "Two-note ostinato", "P OSTI", piano, "cinematic / minimalism / film", g8, straight, 0.0f, true, false,
          "j+^1 ^2 ^1 ^2 ^1 ^2 ^1 ^2" },
        { "Wide and sparse", "P SPARS", piano, "cinematic / ambient / orchestral", g4, straight, 0.0f, true, false,
          "L+k . ^1 ." },
        { "Lo-fi loop", "P LOOP", piano, "hip hop / lo-fi", g8, straight, 0.0f, true, false,
          "R . . k . . k ." },
        { "Neo-soul piano", "P NEO", piano, "R&B / neo-soul", g16, straight, 0.0f, true, false,
          "L . . . K . . . . k . . J+K . . ." },
        { "Two-hand arpeggio", "P ARP", piano, "classical / J-pop / film", g16, straight, 0.0f, true, false,
          "1 2 3 4 5 6 5 4 3 2 3 4 5 4 3 2" },
        { "Flamenco piano", "P FLAM", piano, "flamenco", g8T, straight, 0.0f, false, false,
          ">j+K K K J . K" },
        { "Highlife piano", "P HILIF", piano, "highlife / afro-pop", g16, straight, 0.0f, false, false,
          "j ^1 ^2 . ^1 J ^3 ^1 . ^2 ^1 . J ^3 ^1 ." },
        { "Piano waltz", "P 3/4", piano, "3/4 waltz / ballad", g4, straight, 0.0f, true, false,
          "j K K" },
        { "Piano 6/8", "P 6/8", piano, "6/8 ballad / folk", g8, straight, 0.0f, true, false,
          "j J ^2 ^1 ^2 J" },
        { "Piano 5/4 (3+2)", "P 5/4", piano, "5/4 / jazz / film", g8, straight, 0.0f, false, false,
          "j . K . K . J . K ." },
        { "Piano 7/8 (2+2+3)", "P 7/8", piano, "7/8 / prog / Balkan", g8, straight, 0.0f, false, false,
          "j K J K j K K" },
        { "Piano 9/8 (2+2+2+3)", "P 9/8", piano, "9/8 / aksak / prog", g8, straight, 0.0f, false, false,
          "j K J K j K J K K" },
        { "Clavinet 16ths", "CLAV16", keys, "funk / disco", g16, straight, 0.0f, false, false,
          ">B:100:60 x T+t:90:50 x B:80:50 T+t:100:50 x T+t:80:40 >B:100:60 x T+t:90:50 B:80:50 x T+t:100:50 x T+t:80:40" },
        { "Organ hold", "ORGHOLD", keys, "organ / gospel / psychedelic rock / prog", g4, straight, 0.0f, true, false,
          "A . . ." },
        { "Organ off-beats", "ORGSTAB", keys, "ska / rocksteady / reggae", g8, straight, 0.0f, false, false,
          ". A:100:40 . A:100:40 . A:100:40 . A:100:40" },
        { "Electric piano ballad", "RHODES", keys, "R&B / soul / ballad / neo-soul", g8, straight, 0.0f, true, false,
          "A . . a . T a ." },
        { "Combo organ eighths", "COMBO", keys, "post-punk / new wave / garage", g8, straight, 0.0f, false, false,
          ">A:100:80 a:100:70 a:100:70 a:100:70 >A:100:80 a:100:70 a:100:70 a:100:70" },
        { "Keys 9/8 (2+2+2+3)", "K 9/8", keys, "9/8 / aksak / prog", g8, straight, 0.0f, false, false,
          "B P b P B P b P P" },
        // ---- v0.12.0: rhythms for the genres of PnordeGenreBook.h --------------------------
        // GUITAR
        { "Indie strum (pushed)", "INDIE", guitar, "indie rock / indie pop", g16, straight, 9.0f, true, false,
          ">D . D . . U D U . U >D . D . D U" },
        { "Jangle (picked and pinched)", "JANGLE", guitar, "indie pop / jangle / folk rock", g8, straight, 0.0f, true, false,
          "B ^1 ^2+^1 ^3 b ^1 ^2+^1 ^3" },
        { "Wall of 16ths", "WASH", guitar, "shoegaze / noise pop", g16, straight, 7.0f, true, false,
          ">D u d u D u d u >D u d u D u d u" },
        { "Slow roll and drops", "DREAM", guitar, "dream pop / ambient", g8, straight, 38.0f, true, false,
          "D . . ^1 . ^2 . ^3" },
        { "Twinkle picking", "TWINKLE", guitar, "midwest emo / math rock", g16, straight, 0.0f, true, false,
          "B ^1 . ^2 ^3 . ^1 ^2 b . ^1 ^3 . ^2 ^1 ." },
        { "Palm-muted verse", "PM VERS", guitar, "punk / pop-punk / synthwave", g8, straight, 4.0f, false, false,
          "M M M M M M M >S" },
        { "Loose strum with mutes", "GRUNGE", guitar, "grunge / alternative", g16, straight, 11.0f, true, false,
          ">D . x x D . U x x U >D . D U x x" },
        { "Chicken picking", "CHICKEN", guitar, "country / rockabilly", g16, straight, 0.0f, false, false,
          "B . ^2 x b . ^1 x B ^3 ^2 . b x ^1 ." },
        { "Thumb and pluck (sleepy)", "LOFI", guitar, "lo-fi / hip hop / neo-soul", g8, 0.57f, 0.0f, true, false,
          "B . P . . b P ." },
        { "Afrobeats guitar line", "AFRO GT", guitar, "afrobeats / amapiano", g16, straight, 0.0f, false, false,
          "^1 . ^2 ^3 . ^1 . ^2 . ^3 ^1 . ^2 . ^3 ." },
        { "Off-beat stabs (3+3+2)", "DEMBOW", guitar, "reggaeton / dancehall", g16, straight, 5.0f, false, false,
          ". . . S . . S . . . . S . . S ." },
        // UKULELE
        { "Indie uke", "U INDIE", ukulele, "indie pop / folk pop", g16, straight, 7.0f, true, false,
          "D . D U . U D U . U D U D . D U" },
        // KEYS
        { "Synth eighths (3+3+2)", "SYNWAVE", keys, "synthwave / synth-pop / new wave", g8, straight, 0.0f, false, false,
          ">A:100:88 a:100:78 a:100:78 >A:100:88 a:100:78 a:100:78 >A:100:88 a:100:78" },
        { "Pumping off-beats", "PUMP", keys, "house / synthwave / EDM", g8, straight, 0.0f, false, false,
          ". A:100:95 . A:100:95 . A:100:95 . A:100:95" },
        { "Every third sixteenth", "AMAPNO", keys, "amapiano / deep house", g16, straight, 0.0f, false, false,
          ". . A:95:80 . . a:100:60 . . A:95:80 . . a:100:60 . . a:90:60 ." },
        { "Two-step organ", "UKG", keys, "UK garage / 2-step", g16, 0.57f, 0.0f, false, false,
          "A:100:45 . . A:90:45 . . . A:90:45 . . A:100:45 . . a:100:40 . ." },
        { "Reggaeton keys", "K DEMBO", keys, "reggaeton / dancehall", g16, straight, 0.0f, false, false,
          "a:90:60 . . A:100:55 . . A:100:55 . a:90:60 . . A:100:55 . . A:100:55 ." },
        { "Bells with space", "K TRAP", keys, "trap / drill", g8, straight, 0.0f, true, false,
          "A . T . t . . T" },
        { "Sleepy electric piano", "LOFI EP", keys, "lo-fi / hip hop / neo-soul", g8, 0.58f, 0.0f, true, false,
          "A . . a . . a ." },
        { "City electric piano", "CITY EP", keys, "city pop / disco / K-pop", g16, straight, 0.0f, false, false,
          ">A:100:65 . . a:100:45 . . A:95:65 . . a:100:45 . . A:90:65 . a:90:45 ." },
        { "Afrobeats keys (3+3+4+2+4)", "AFRO EP", keys, "afrobeats / dancehall", g16, straight, 0.0f, false, false,
          "A:95:70 . . a:100:60 . . A:90:70 . . . a:100:60 . A:90:70 . . ." },
        { "Smoky half bar", "TRIPHOP", keys, "trip hop / downtempo", g8, 0.55f, 0.0f, true, false,
          "A . . a . . . a" },
        // ARPEGGIO (written out: numbers are strings / notes from the bottom)
        { "Night drive bass line", "ARP 80S", arp, "synthwave / synth-pop", g16, straight, 0.0f, false, false,
          ">1 1 2 1 3 1 2 1 >1 1 2 1 4 1 2 1" },
        { "Slow drops", "ARP SLO", arp, "ambient / trap / trip hop", g8, straight, 0.0f, true, false,
          "1 . 3 . 2 . 4 ." },
        // PIANO (two hands)
        { "Indie piano", "P INDIE", piano, "indie / singer-songwriter", g8, straight, 0.0f, false, false,
          ">j+K . K J . K J+k k" },
        { "Sleepy piano", "P LOFI", piano, "lo-fi / hip hop / neo-soul", g8, 0.58f, 0.0f, true, false,
          "j . K . . k J ." },
        { "Amapiano piano", "P AMAPI", piano, "amapiano / deep house", g16, straight, 0.0f, true, false,
          "L . K . . K . . k . . K . . k ." },
        { "One-drop piano", "P REGG", piano, "reggae / dub", g8, straight, 0.0f, false, false,
          "j . K:100:40 . J . K:100:40 ." },
        { "Afrobeats piano", "P AFRO", piano, "afrobeats / dancehall", g16, straight, 0.0f, false, false,
          "j . . K:95:70 . . K:90:70 . J . K:85:60 . K:95:70 . . ." },
        { "Reggaeton piano", "P DEMBO", piano, "reggaeton / dancehall", g16, straight, 0.0f, false, false,
          "j . . K:100:65 J . K:100:65 . j . . K:100:65 J . K:100:65 ." },
        { "Drifting piano (2 bars)", "P AMB", piano, "ambient / film", g4, straight, 0.0f, true, false,
          "L . k . ^1 . ^2 ." },
        // STRINGS
        { "Strings 3+3+2", "S 3-3-2", bowed, "synth-pop / disco / film", g8, straight, 0.0f, false, false,
          ">A:100:85 . . >A:95:85 . . A:90:85 ." },
        // ==== v0.14.0: more choice for every genre and player ================================
        // (position 218 on; which genre likes which one: PnordeStrumGuide.h)
        // GUITAR
        { "Pushed 16ths", "POP 16", guitar, "pop / K-pop / J-pop", g16, straight, 8.0f, true, false, "D . . D . U . U D . D . . U D U" },
        { "Bass note, then strum", "BASS FO", guitar, "folk / indie pop", g8, straight, 11.0f, true, false, "B . D U . U D U" },
        { "Disco chops", "DISCO", guitar, "disco / house / city pop", g16, straight, 4.0f, false, false, "x x >S x x S >S x x x >S x x S >S x" },
        { "Stabs on 2 and 4", "SOUL 24", guitar, "soul / R&B / reggae", g8, straight, 6.0f, false, false, ". . >S . . . >S ." },
        { "Double stops", "DBLSTOP", guitar, "R&B / neo-soul / soul", g16, straight, 0.0f, true, false, "^2+^1 . . . . . ^3+^2 . . . ^2+^1 . . . ^3 ." },
        { "Punk with pushes", "PUNK", guitar, "punk / pop-punk / grunge", g8, straight, 7.0f, false, false, ">D D D >D D D >D D" },
        { "Half-time chugs", "DJENT", guitar, "metal / prog", g16, straight, 3.0f, false, false, "M . . M . . M . M M . . M . . ." },
        { "Power chords, held", "POWER", guitar, "rock / metal / grunge", g8, straight, 12.0f, true, false, ">D . . . . . D D" },
        { "Blues stabs", "BLUSTAB", guitar, "blues / jazz", g8, shuffle, 5.0f, false, false, ". . S . . S . S" },
        { "Tangos strum", "TANGOS", guitar, "flamenco", g8, straight, 8.0f, false, false, "x . >D U D . >D ." },
        { "Bossa, second bar shifted", "BOSSA 2", guitar, "bossa nova", g8, straight, 0.0f, true, false, "B+P . P . b P . P B . P . b . P ." },
        { "Cha-cha chops", "CHACHA", guitar, "Latin / salsa / Afro-Cuban", g8, straight, 5.0f, false, false, "x . S . x . S S" },
        { "Two bars of waltz", "WALTZ 2", guitar, "3/4 waltz / folk", g8, straight, 10.0f, true, false, "B . D U D U b . D . D U" },
        { "Driving six", "6/8 DRV", guitar, "6/8 rock / folk", g16, straight, 8.0f, true, false, "D . x . D U D . x . D U" },
        { "Palm-wine picking", "PALM", guitar, "highlife / palm-wine", g16, straight, 0.0f, true, false, "B . ^2 ^1 . ^2 b . ^1 . ^2 ^1 b . ^2 ." },
        { "Dark plucks", "TRAP GT", guitar, "trap / hip hop / trip hop", g8, straight, 0.0f, true, false, "B . ^2 . ^1 . . ^3" },
        { "One slow strum a bar", "DRIFT", guitar, "ambient / shoegaze", g4, straight, 60.0f, true, false, "D . . ." },
        { "Stops and starts", "STOPTIM", guitar, "rock / funk / soul", g8, straight, 7.0f, false, false, ">D . . >S . >S >S ." },
        { "Falling picks", "FALL", guitar, "folk / math rock", g16, straight, 0.0f, true, false, "^1 ^2 ^3 B ^1 ^2 ^3 b ^1 ^2 ^3 B ^1 ^2 ^3 ^1" },
        { "Tresillo picks", "PICK332", guitar, "afrobeats / reggaeton", g16, straight, 0.0f, true, false, "B . ^1 ^2 . ^1 B . b . ^1 ^2 . ^1 b ." },
        { "Quick chops at the end", "UPTURN", guitar, "reggae / ska", g16, straight, 4.0f, false, false, ". . S . . S S . . . S . S S S ." },
        { "Late answer", "ANSWER", guitar, "lo-fi / trap", g8, straight, 0.0f, true, false, "B . ^2 ^1 . ^3 ^2 ^1" },
        { "Turnaround chops", "TURN", guitar, "jazz / bossa nova", g8, shuffle, 4.0f, false, false, "S . S S . S . S" },
        // UKULELE
        { "Ballad strum", "U BALL", ukulele, "ballad / soul", g8, straight, 11.0f, true, false, "D . . . D . D U" },
        { "Lazy off-beats", "U LAZY", ukulele, "reggae / reggaeton / Latin pop", g8, straight, 6.0f, false, false, ". . d u . . d ." },
        { "Four to the bar", "U 4", ukulele, "swing / pop", g4, straight, 8.0f, false, false, "D >D D >D" },
        { "Busy pop 16ths", "U 16", ukulele, "J-pop / K-pop / pop", g16, straight, 6.0f, true, false, "D . D U D U D U D . D U D U D U" },
        { "Funky muted 16ths", "U FUNK", ukulele, "funk / disco / soul", g16, straight, 4.0f, false, false, ">D u x u d x x U >D u x u d x x U" },
        { "Rolled chord notes", "U ROLL", ukulele, "ballad / folk / ambient", g8T, straight, 0.0f, true, false, "1 2 3 4 3 2" },
        { "Bossa uke", "U BOSSA", ukulele, "bossa nova / Latin", g8, straight, 4.0f, false, false, "S . . S . . S . . . S . . S . ." },
        { "Shuffle with a back-beat", "U BLUES", ukulele, "blues / country", g8, shuffle, 7.0f, true, false, "D . X u D . X u" },
        { "Driving downs", "U DRIVE", ukulele, "rock / punk / indie rock", g8, straight, 6.0f, true, false, ">D D D D >D D D U" },
        { "Stop-time", "U STOP", ukulele, "swing / funk", g8, straight, 5.0f, false, false, ">D . . >S . >S >S ." },
        { "Off-beat 16ths", "U SKIP", ukulele, "house / UK garage", g16, straight, 4.0f, false, false, ". . S . . S . . . . S . . S . ." },
        { "Metal uke chugs", "U CHUG", ukulele, "metal / post-punk", g8, straight, 3.0f, false, false, "M M M M M M M >S" },
        { "Bass, chord, chord", "U WALTZ", ukulele, "3/4 waltz / folk", g4, straight, 6.0f, false, false, "B P P" },
        { "Picked six", "U PCK68", ukulele, "6/8 ballad / folk", g8, straight, 0.0f, true, false, "1 2 3 4 3 2" },
        { "Slow long strum", "U LONG", ukulele, "ambient / ballad", g4, straight, 35.0f, true, false, "D . . ." },
        { "Rasgueado roll", "U RASG", ukulele, "flamenco", g16T, straight, 6.0f, true, false, ">D D D D W ." },
        // BANJO: the rolls are the standard ones of bluegrass picking (string numbers from the top, g = the short 5th string)
        { "Foggy roll", "FOGGY", banjo, "bluegrass / country", g8, straight, 0.0f, true, false, "^2 ^1 ^2 ^1 g ^2 ^1 g" },
        { "Middle-leading roll", "MIDDLE", banjo, "bluegrass", g8, straight, 0.0f, true, false, "^1 ^2 ^1 g ^1 ^2 ^1 g" },
        { "Lick roll", "LICK", banjo, "bluegrass / country", g8, straight, 0.0f, true, false, "^3 ^1 g ^3 ^1 ^3 g ^1" },
        { "Index-leading roll", "INDEX", banjo, "bluegrass / folk", g8, straight, 0.0f, true, false, "^2 ^3 ^2 ^1 ^2 ^3 ^2 ^1" },
        { "Bass and chop", "B VAMP", banjo, "bluegrass / country", g8, straight, 3.0f, false, false, "B . >S . b . >S ." },
        { "Off-beat chops", "B SKANK", banjo, "reggae / ska / house", g8, straight, 3.0f, false, false, ". S . S . S . S" },
        { "Slow pinches", "PINCH", banjo, "ballad / folk", g8, straight, 0.0f, true, false, "B+^1 . ^2 . B+^1 . ^2 g" },
        { "Strummed eighths", "B STRUM", banjo, "folk / indie pop / pop", g8, straight, 8.0f, true, false, "D . D U . U D U" },
        { "A few notes", "B SPARS", banjo, "lo-fi / trip hop / ambient", g4, straight, 0.0f, true, false, "B ^2 ^1 ^2" },
        { "Four to the bar", "B 4 BAR", banjo, "jazz / swing", g4, straight, 3.0f, false, false, "S >S S >S" },
        { "Rolling 16ths", "B 16", banjo, "bluegrass / EDM", g16, straight, 0.0f, false, false, "^3 ^2 ^1 ^3 ^2 ^1 ^3 ^2 ^1 ^3 ^2 ^1 ^3 ^1 ^2 ^1" },
        { "Tresillo pinches", "B 3-3-2", banjo, "Latin / afrobeats", g8, straight, 0.0f, true, false, "B+^1 . ^2 B+^1 . ^2 b+^1 ." },
        { "Clave chops", "B CLAVE", banjo, "Afro-Cuban / bossa nova", g8, straight, 3.0f, false, false, "S . . S . . S . . . S . S . . ." },
        { "Stop-time", "B STOP", banjo, "swing / country", g8, straight, 4.0f, false, false, ">S . . >S . >S >S ." },
        { "Bass, chop, chop", "B WALTZ", banjo, "3/4 waltz / country", g4, straight, 4.0f, false, false, "B >S S" },
        { "Jig roll", "B JIG", banjo, "6/8 jig / folk", g8, straight, 0.0f, true, false, "^3 ^2 ^1 ^3 ^2 g" },
        { "Roll down and out", "B FALL", banjo, "folk / classical", g16, straight, 0.0f, true, false, "^1 ^2 ^3 B ^1 ^2 ^3 B ^1 ^2 ^3 B ^1 ^2 ^3 g" },
        // MANDOLIN
        { "Ballad strum", "M BALL", mandolin, "ballad / folk", g8, straight, 10.0f, true, false, "D . . . D . D U" },
        { "Folk strum", "M FOLK", mandolin, "folk / pop / indie pop", g8, straight, 7.0f, true, false, "D . D U . U D U" },
        { "Eighths, down and up", "M 8", mandolin, "rock / pop / indie rock", g8, straight, 6.0f, true, false, ">D U D U >D U D U" },
        { "Off-beat chops", "M SKANK", mandolin, "reggae / ska / house", g8, straight, 3.0f, false, false, ". S . S . S . S" },
        { "Bass and chop", "M BOOM", mandolin, "country / swing", g8, straight, 3.0f, false, false, "B . >S . b . >S ." },
        { "Swing fours", "M SWING", mandolin, "jazz / swing", g4, straight, 3.0f, false, false, "S >S S >S" },
        { "Syncopated chops", "M FUNK", mandolin, "funk / newgrass", g16, straight, 3.0f, false, false, ">S . x x S x . S . S x . >S x x S" },
        { "Tresillo strum", "M 3-3-2", mandolin, "pop / Latin / Celtic", g8, straight, 7.0f, true, false, ">D . . >D . . D ." },
        { "Chord notes in triplets", "M ARP", mandolin, "ballad / classical", g8T, straight, 0.0f, true, false, "1 2 3 4 3 2" },
        { "Falling crosspick", "CROSS 2", mandolin, "bluegrass / folk", g8, straight, 0.0f, true, false, "^1 ^2 ^3 ^1 ^2 ^3 ^1 ^2" },
        { "One long strum a bar", "M HOLD", mandolin, "ambient / shoegaze", g4, straight, 40.0f, true, false, "D . . ." },
        { "Choro 16ths", "M CHORO", mandolin, "choro / samba / bossa nova", g16, straight, 3.0f, false, false, "S . S S . S S . S . S S . S S ." },
        { "Tremolo chords", "M TREM", mandolin, "Italian / cinematic", g32, straight, 0.0f, false, false, ">A a a a" },
        { "Few plucked notes", "M SPARS", mandolin, "lo-fi / hip hop / trip hop", g8, straight, 0.0f, true, false, "B . . ^2 . . ^1 ." },
        { "Stop-time", "M STOP", mandolin, "swing / country", g8, straight, 4.0f, false, false, ">S . . >S . >S >S ." },
        { "Metal gallop", "M GALOP", mandolin, "metal / punk", g16, straight, 3.0f, false, false, "M . M M M . M M M . M M M . M M" },
        { "Waltz strum", "M WALTZ", mandolin, "3/4 waltz / folk", g8, straight, 7.0f, true, false, "D . D U D U" },
        { "Jig, down-up-down", "M JIG", mandolin, "6/8 jig / Celtic", g8, straight, 5.0f, false, false, ">D u d >D u d" },
        { "Syncopated ending", "M TURN", mandolin, "reggae / Latin", g16, straight, 3.0f, false, false, "S . . S . . S . S . S S . S S ." },
        // OUD: the names are the Arabic / Turkish rhythms (iqa'at) they come from
        { "Masmudi (2 bars)", "MASMUDI", oud, "Arabic / Egyptian", g4, straight, 0.0f, false, false, ">B B . T >B . T T" },
        { "Ayyub", "AYYUB", oud, "Arabic / zar / dance", g16, straight, 0.0f, false, false, ">B . . t B . T ." },
        { "Karachi", "KARACHI", oud, "Arabic / North African", g16, straight, 0.0f, false, false, ">T . . t T . B ." },
        { "Fallahi", "FALLAHI", oud, "Egyptian / folk dance", g16, straight, 0.0f, false, false, ">B T . T B . T ." },
        { "Ciftetelli (2 bars)", "CIFTE", oud, "Turkish / Arabic", g8, straight, 0.0f, true, false, ">B . . T . T . . B . B . T . . ." },
        { "Tresillo chords", "O 3-3-2", oud, "Latin / flamenco", g8, straight, 8.0f, true, false, ">A . . A . . a ." },
        { "Strummed oud", "O STRUM", oud, "pop / folk", g8, straight, 9.0f, true, false, "D . D U . U D U" },
        { "Rolling notes", "O ARP", oud, "classical / ballad", g8, straight, 0.0f, true, false, "1 2 3 2 1 2 3 2" },
        { "Slow and wide", "O LONG", oud, "ballad / ambient", g4, straight, 0.0f, true, false, "B . T ." },
        { "Off-beat chords", "O OFF", oud, "reggae / dance", g8, straight, 5.0f, false, false, "B T . T . T . T" },
        { "Driving 16ths", "O DRIVE", oud, "rock / metal", g16, straight, 0.0f, false, false, ">B . t t B . t t >B . t t B . t t" },
        { "Late plucks", "O LAZY", oud, "lo-fi / hip hop / R&B", g8, 0.57f, 0.0f, true, false, "B . . T . . T ." },
        { "Swinging oud", "O SWING", oud, "jazz / blues", g8, shuffle, 0.0f, true, false, "B . T t B . T t" },
        { "Oud waltz", "O 3/4", oud, "3/4 waltz / sama'i darij", g8, straight, 0.0f, true, false, ">B . T . T ." },
        { "Yuruk semai", "YURUK", oud, "6/8 Turkish / Arabic", g8, straight, 0.0f, false, false, ">B T T B T ." },
        { "Falling notes", "O FALL", oud, "classical / taqsim", g16, straight, 0.0f, true, false, "T t T b T t B b T t T b T t B b" },
        // STRINGS
        { "Off-beat stabs", "S OFF", bowed, "disco / house / ska", g8, straight, 0.0f, false, false, ". S . S . S . S" },
        { "Disco runs", "S DISCO", bowed, "disco / funk / city pop", g16, straight, 0.0f, false, false, ">S . . S . . S . S . S . S . . ." },
        { "Soft pulse", "S PULSE", bowed, "pop / indie pop / film", g8, straight, 0.0f, false, false, ">A:100:85 a:100:80 a:100:80 a:100:80 A:100:85 a:100:80 a:100:80 a:100:80" },
        { "Broken chords", "S ARP", bowed, "classical / minimalism", g8, straight, 0.0f, true, false, "1 2 3 4 3 2 3 2" },
        { "Long, then two short", "S LIFT", bowed, "soul / pop / ballad", g8, straight, 0.0f, false, false, "A:100:560 . . . . . a:100:85 a:100:85" },
        { "Two stabs a bar", "S STAB", bowed, "hip hop / funk / R&B", g8, straight, 0.0f, false, false, ">S . . . . . . S" },
        { "Galloping bows", "GALLOPS", bowed, "metal / cinematic", g16, straight, 0.0f, false, false, ">S . S S S . S S >S . S S S . S S" },
        { "Slow plucks", "PIZZ 2", bowed, "Latin / lo-fi / playful", g8, straight, 0.0f, false, false, "B . . P . . P ." },
        { "Tango bows", "S TANGO", bowed, "tango / flamenco", g8, straight, 0.0f, false, false, ">S . . S S . S ." },
        { "Swing section", "S SWING", bowed, "jazz / swing / blues", g8, shuffle, 0.0f, false, false, "A:100:150 . a:95:60 A:100:180 . . a:95:60 ." },
        { "Long, breathing chords", "S PAD", bowed, "ambient / R&B / dream pop", g4, straight, 0.0f, true, false, "a . A ." },
        { "Slow waltz", "S 3/4 L", bowed, "3/4 waltz / ballad", g4, straight, 0.0f, true, false, "A . ." },
        { "Plucked six", "S 6/8 P", bowed, "6/8 orchestral / folk", g8, straight, 0.0f, false, false, "B P P b P P" },
        { "Swing stabs", "S KICK", bowed, "jazz / blues", g8, shuffle, 0.0f, false, false, ">S . . >S . S >S ." },
        { "Growing louder", "S RISE", bowed, "R&B / bossa nova", g8, straight, 0.0f, false, false, "a:60:90 a:70:90 a:80:90 a:90:90 A:95:90 A:100:90 A:105:90 A:110:90" },
        { "Latin accents", "S LATIN", bowed, "Latin / reggaeton", g8, straight, 0.0f, false, false, ">S . . >S . . >S S" },
        // KEYS
        { "Soul pushes", "K SOUL", keys, "soul / R&B / gospel", g8, straight, 0.0f, false, false, "A:100:120 . . A:95:70 . a:90:60 A:95:80 ." },
        { "Funky EP", "K FUNK", keys, "funk / disco / afrobeats", g16, straight, 0.0f, false, false, "A:100:55 . . A:90:45 . . A:100:55 . . . A:90:45 . A:95:55 . . ." },
        { "Eighths with a push", "WURLI", keys, "indie pop / rock / pop", g8, straight, 0.0f, false, false, ">A:100:80 a:95:70 . >A:100:80 a:95:70 . a:95:70 a:95:70" },
        { "Organ push", "ORG PSH", keys, "gospel / rock / psychedelic rock", g8, straight, 0.0f, true, false, "A . . . . . . A" },
        { "Jazz comping", "K COMP", keys, "jazz / neo-soul", g8, shuffle, 0.0f, false, false, "A:90:55 . . A:95:60 . . . a:90:60 . a:90:55 . . A:95:90 . . ." },
        { "Gated chords", "GATES", keys, "trance / EDM / techno", g16, straight, 0.0f, false, false, ">A:100:70 . a:95:60 a:95:60 . a:95:60 A:100:70 . >A:100:70 . a:95:60 a:95:60 . a:95:60 A:100:70 ." },
        { "Three against four", "STAB 3", keys, "techno / EDM", g16, straight, 0.0f, false, false, "S . . S . . S . . S . . S . . ." },
        { "Two long chords", "K DNB", keys, "drum & bass / ambient", g16, straight, 0.0f, true, false, "A . . . . . . . . . a . . . . ." },
        { "Bossa EP", "K BOSSA", keys, "bossa nova / Latin", g8, straight, 0.0f, false, false, "A:95:90 . . A:95:80 . . A:95:90 . . . A:95:90 . . A:95:80 . ." },
        { "Country shuffle", "K CNTRY", keys, "country / folk / blues", g8, shuffle, 0.0f, false, false, "B . >P b . . >P ." },
        { "Bass, soft chords", "K 3/4 L", keys, "3/4 ballad / folk", g4, straight, 0.0f, true, false, "A . a" },
        { "Rolling six", "K 6/8 P", keys, "6/8 pop / soul", g8, straight, 0.0f, false, false, "B P P b P P" },
        { "Stop-time chords", "K STOP", keys, "funk / soul / rock", g8, straight, 0.0f, false, false, ">S . . >S . >S >S ." },
        { "Rising notes", "K RISE", keys, "ballad / film", g8, straight, 0.0f, true, false, "1 2 3 4 5 4 T t" },
        { "Skipping answer", "K SKIP", keys, "reggae / flamenco", g16, straight, 0.0f, false, false, ". . A:100:60 . . A:100:60 . . . . A:100:60 . A:100:60 . A:100:60 ." },
        // PIANO
        { "Pushed pop chords", "P PUSH", piano, "pop / K-pop / indie pop", g8, straight, 0.0f, true, false, "L+K . . L+K . . K ." },
        { "Walking left hand", "P WALK", piano, "jazz / blues", g8, shuffle, 0.0f, false, false, "j . i K:95:55 J . i K:95:55" },
        { "Dark single notes", "P TRAP", piano, "trap / hip hop / trip hop", g8, straight, 0.0f, true, false, "j . ^1 . ^3 . . ^1" },
        { "Wide chords, late answer", "P DNB", piano, "drum & bass / R&B", g16, straight, 0.0f, true, false, "L+K . . . . . K . . . k . . . . ." },
        { "Skipping stabs", "P UKG", piano, "UK garage / house", g16, 0.57f, 0.0f, false, false, "L . . K:100:60 . . K:95:60 . . K:100:60 . . K:95:60 . . ." },
        { "Three against four", "P TECH", piano, "techno / EDM", g16, straight, 0.0f, false, false, ">L+K:100:80 . . K:100:80 . . K:100:80 . . . K:100:80 . . K:100:80 . ." },
        { "Folk piano", "P FOLK", piano, "folk / country / pop", g8, straight, 0.0f, true, false, "j . K . J K . k" },
        { "Country chime", "P CNTRY", piano, "country / folk", g8, straight, 0.0f, false, false, "j . K:95:70 ^1 J . K:95:70 ^1" },
        { "Gospel turn", "P TURN", piano, "gospel / soul", g8, shuffle, 0.0f, false, false, ">L . K K . K >J+K ." },
        { "Broken chord, long pedal", "P DRIFT", piano, "ambient / dream pop", g4, straight, 0.0f, true, false, "j ^3 ^2 ^1" },
        { "Low octave drive", "P DRIVE", piano, "rock / metal / punk", g8, straight, 0.0f, false, false, ">L+K L K L >L+K L K L" },
        { "Stop-time", "P STOP", piano, "rock / funk / jazz", g8, straight, 0.0f, false, false, ">L+K:100:60 . . >L+K:100:60 . >K:100:60 >L+K:100:60 ." },
        { "Flowing waltz", "P 3/4 B", piano, "3/4 waltz / classical", g8, straight, 0.0f, true, false, "j J ^3 ^2 ^1 ^2" },
        { "Rocking six", "P 6/8 B", piano, "6/8 rock / soul / blues", g8, straight, 0.0f, false, false, ">j+K k k >J+K k k" },
        { "Falling chord", "P FALL", piano, "ballad / reggae", g8, straight, 0.0f, true, false, "^1 ^2 ^3 ^4 J+^1 ^3 J i" },
        // SYNTH ARPEGGIOS
        { "Gated steps", "ARPGATE", arp, "EDM / techno", g16, straight, 0.0f, false, false, ">1 . 2 3 . 4 1 . >2 . 3 4 . 3 2 ." },
        { "Low note keeps coming back", "ARPACID", arp, "techno / house", g16, straight, 0.0f, false, false, ">1 1 3 1 2 1 4 1 >1 3 1 2 1 1 4 3" },
        { "Groups of three", "ARP 332", arp, "pop / reggaeton / afrobeats", g16, straight, 0.0f, false, false, ">1 2 3 >1 2 3 >1 2 >1 2 3 >1 2 3 >4 3" },
        { "Triplets up and down", "ARP TRI", arp, "ballad / soul", g8T, straight, 0.0f, true, false, "1 2 3 4 3 2" },
        { "Slow and late", "ARPLATE", arp, "lo-fi / R&B / hip hop", g8, 0.58f, 0.0f, true, false, "1 . 2 3 . 2 4 ." },
        { "Octave bounce", "ARP OCT", arp, "disco / funk / synthwave", g16, straight, 0.0f, false, false, ">1 . 1 3 1 . 2 1 >1 . 1 4 1 . 2 1" },
        // ---- v0.25.0: more strums for odd time signatures (math rock, prog, Balkan). Their words begin with the
        //      time signature: the TIME box in the list of strums finds them by it (PnordeFlow::timesOf).
        // GUITAR
        { "Math riff in five", "5 RIFF", guitar, "5/4 / math rock / midwest emo", g8, straight, 0.0f, true, false, "B ^1 ^2 b ^1 ^2 B ^1 b ^1" },
        { "Driving five", "5 DRIVE", guitar, "5/4 / math rock / rock / post-rock", g8, straight, 9.0f, true, false, ">D D U >D D U >D U >D U" },
        { "Tapped five", "5 TAP", guitar, "5/4 / math rock / prog", g16, straight, 0.0f, true, false, "B ^1 ^2 ^1 3 ^1 ^2 ^1 b ^1 ^3 ^1 B ^1 ^2 ^1 3 ^1 ^2 ^3" },
        { "Math riff in seven", "7 RIFF", guitar, "7/8 / math rock / midwest emo", g16, straight, 0.0f, true, false, "B ^1 ^2 ^1 b ^1 ^2 ^1 B ^1 ^2 b ^1 ^2" },
        { "Open seven (3+2+2)", "7 OPEN", guitar, "7/8 / math rock / indie rock", g8, straight, 11.0f, true, false, ">D . U >D U >D U" },
        { "Muted seven", "7 CHUG", guitar, "7/8 / metal / prog / math rock", g8, straight, 3.0f, false, false, ">M M >M M >D:100:160 . M" },
        { "Math riff in nine", "9 RIFF", guitar, "9/8 / math rock / prog", g8, straight, 0.0f, true, false, "B ^1 b ^1 B ^1 b ^2 ^1" },
        // UKULELE
        { "Picked five", "U5 PICK", ukulele, "5/4 uke / math rock / folk", g8, straight, 0.0f, true, false, "1 ^1 3 1 ^1 3 1 ^1 3 ^1" },
        { "Pushed seven (3+2+2)", "U7 PUSH", ukulele, "7/8 uke / math rock / indie pop", g8, straight, 8.0f, true, false, ">D U D >D U >D U" },
        // BANJO
        { "Clawhammer five", "B5 CLAW", banjo, "5/4 banjo / folk / math rock", g8, straight, 9.0f, true, false, "^1 . D g ^1 . D g D g" },
        { "Rolling seven", "B7 ROLL", banjo, "7/8 banjo / bluegrass / math rock", g16, straight, 0.0f, true, false, "^3 ^2 ^1 g ^3 ^1 g ^3 ^2 ^1 g ^2 ^1 g" },
        // MANDOLIN
        { "Crosspicked five", "M5 PICK", mandolin, "5/4 mandolin / folk / math rock", g8, straight, 0.0f, true, false, "^3 ^2 ^1 ^3 ^2 ^1 ^3 ^2 ^3 ^1" },
        { "Seven with a lilt", "M7 LILT", mandolin, "7/8 mandolin / Balkan / folk", g8, straight, 7.0f, true, false, ">D u >D u >D u d" },
        // OUD
        { "Ten, counted 3+2+2+3", "O 10/8", oud, "Arabic / Turkish 10/8", g8, straight, 0.0f, false, false, ">B . T B T >B T B . T" },
        { "Seven, counted 2+2+3", "O 7/8", oud, "7/8 / Balkan / Turkish", g8, straight, 0.0f, false, false, ">B T B T >B . T" },
        // STRINGS
        { "Long, then four short", "S 5/4", bowed, "5/4 / film / prog", g8, straight, 0.0f, false, false, "A:100:560 . . . . . a:100:85 a:100:85 a:100:85 a:100:85" },
        { "Action five (3+3+2+2)", "S5 OSTI", bowed, "5/4 / cinematic / math rock", g8, straight, 0.0f, false, false, ">S S S >S S S >S S >S S" },
        { "Bows in seven", "S 7/8", bowed, "7/8 / folk / Balkan / film", g8, straight, 0.0f, false, false, "A:100:190 . a:95:190 . A:100:285 . ." },
        { "Action seven (2+2+3)", "S7 OSTI", bowed, "7/8 / cinematic / math rock", g8, straight, 0.0f, false, false, ">S S >S S >S S S" },
        { "Plucked nine", "S 9/8", bowed, "9/8 / aksak / orchestral", g8, straight, 0.0f, false, false, "B P b P B P b P P" },
        // KEYS
        { "Electric piano in five", "K5 EP", keys, "5/4 / neo-soul / jazz", g8, straight, 0.0f, true, false, "A . . a . . A . a ." },
        { "Organ seven", "K7 ORG", keys, "7/8 / prog / psychedelic rock", g8, straight, 0.0f, false, false, ">A:100:80 a:100:60 >A:100:80 a:100:60 >A:100:80 a:100:60 a:100:60" },
        { "Clavinet seven", "K7 CLAV", keys, "7/8 / funk / math rock", g16, straight, 0.0f, false, false, ">B:100:60 x T+t:90:50 x >B:80:50 T+t:100:50 x T+t:80:40 >B:100:60 x T+t:90:50 B:80:50 x T+t:100:50" },
        // PIANO
        { "Rolling five", "P5 ROLL", piano, "5/4 / math rock / film", g8, straight, 0.0f, true, false, "j ^2 ^1 J ^2 ^1 j ^1 J ^1" },
        { "Late night five", "P5 JAZZ", piano, "5/4 / jazz / blues", g8, shuffle, 0.0f, false, false, "L:100:150 . K:95:60 . . K:100:120 l:100:150 . K:95:60 ." },
        { "Rolling seven", "P7 ROLL", piano, "7/8 / math rock / film", g16, straight, 0.0f, true, false, "j ^3 ^2 ^1 J ^3 ^2 ^1 j ^3 ^2 J ^2 ^1" },
        { "Seven in stabs (3+2+2)", "P7 STAB", piano, "7/8 / prog / rock", g8, straight, 0.0f, false, false, ">L+K:100:80 . K:95:60 >L:100:80 K:95:60 >L:100:80 K:95:60" },
        { "Rolling nine", "P9 ROLL", piano, "9/8 / prog / film", g8, straight, 0.0f, true, false, "j ^1 J ^1 j ^1 J ^2 ^1" },
        // SYNTH ARPEGGIOS
        { "Arpeggio in five", "ARP 5/4", arp, "5/4 / prog / techno", g16, straight, 0.0f, false, false, ">1 2 3 >1 2 3 >4 3 >2 3 >1 2 3 >1 2 3 >4 3 >4 2" },
        { "Five notes, round and round", "ARP FIV", arp, "5/4 / math rock / minimalism", g16, straight, 0.0f, false, false, ">1 2 3 4 2" },
        { "Arpeggio in seven", "ARP 7/8", arp, "7/8 / prog / techno", g16, straight, 0.0f, false, false, ">1 2 3 4 >1 2 3 4 >1 3 2 >4 3 2" },
        { "Seven notes, round and round", "ARP SEV", arp, "7/8 / math rock / minimalism", g16, straight, 0.0f, false, false, ">1 2 3 4 3 2 3" },
        { "Arpeggio in nine", "ARP 9/8", arp, "9/8 / prog / film", g16, straight, 0.0f, false, false, ">1 2 3 4 >1 2 3 4 >1 2 3 4 >3 4 3 2 1 2" },
    }};
    return patterns;
}
// Library position <-> pattern number (see librarySize).
constexpr int libraryLowCount = 100, libraryHighFirst = 128, patternIndexLimit = 1024;
constexpr int classicCount = 218;      // the rhythms that v0.12.0 .. v0.13.1 know
// How many built-in rhythms there are.
inline int libraryCount() noexcept { return librarySize; }
inline int libraryIndex(int position) noexcept
{
    position = std::clamp(position, 0, librarySize - 1);
    return position < libraryLowCount ? position : position - libraryLowCount + libraryHighFirst;
}
inline int libraryPosition(int index) noexcept
{
    if (index < 0) return -1;
    if (index < libraryLowCount) return index < librarySize ? index : -1;
    if (index < libraryHighFirst) return -1;
    const int position = index - libraryHighFirst + libraryLowCount;
    return position < librarySize ? position : -1;
}
inline bool isLibrary(int index) noexcept { return libraryPosition(index) >= 0; }

// ---- v0.9.4 MY PATTERNS: 16 user patterns, indices 100..115 -----------------
// Written by the STRUM EDITOR on the message thread, read by the audio thread.
// Double-buffered: the writer fills the idle copy and then publishes it, so
// a reader always sees a complete, NUL-terminated pattern.
constexpr int userFirst = 100, userCount = 16, userScoreSize = 2048;
inline bool isUser(int index) noexcept { return index >= userFirst && index < userFirst + userCount; }
// One rhythm made by the user.
struct UserSlot
{
    char name[32] {};
    char shortName[8] {};
    char score[userScoreSize] {};
    int family = 0;          // the preset family it came from (colour / menu only)
    int grid = 4;            // Grid index of one slot
    float swing = 0.5f;
    float strumMs = 14.0f;
    bool used = false;
};
// MY STRUMS: shared by all instances, safe to read while music plays.
class UserBank
{
public:
    explicit UserBank(const char* emptyName = "MY PATTERN", const char* shortLabel = "MY") noexcept
        : label(emptyName), shortText(shortLabel) { rebuild(0); rebuild(1); }
    const Pattern& view(int slot) const noexcept
    {
        return views[static_cast<size_t>(active.load(std::memory_order_acquire))][static_cast<size_t>(std::clamp(slot, 0, userCount - 1))];
    }
    UserSlot get(int slot) const noexcept
    {
        return slots[static_cast<size_t>(active.load(std::memory_order_acquire))][static_cast<size_t>(std::clamp(slot, 0, userCount - 1))];
    }
    // Window: changes one pattern. It writes into the copy that is not playing, then swaps the two, so the audio thread never waits.
    void set(int slot, const UserSlot& value) noexcept
    {
        const int now = active.load(std::memory_order_acquire), next = 1 - now;
        slots[static_cast<size_t>(next)] = slots[static_cast<size_t>(now)];
        auto& s = slots[static_cast<size_t>(next)][static_cast<size_t>(std::clamp(slot, 0, userCount - 1))];
        s = value;
        s.name[sizeof(s.name) - 1] = 0;
        s.shortName[sizeof(s.shortName) - 1] = 0;
        s.score[userScoreSize - 1] = 0;
        s.grid = std::clamp(s.grid, 1, static_cast<int>(gridCount) - 1);
        // v0.9.6: std::clamp lets NaN through - a damaged file or project must
        // never put NaN / infinity into the strum timing.
        if (!std::isfinite(s.swing)) s.swing = 0.5f;
        if (!std::isfinite(s.strumMs)) s.strumMs = 14.0f;
        s.swing = std::clamp(s.swing, 0.5f, 0.75f);
        s.strumMs = std::clamp(s.strumMs, 0.0f, 80.0f);
        s.family = std::clamp(s.family, 0, static_cast<int>(familyCount) - 1);
        rebuild(next);
        active.store(next, std::memory_order_release);
    }
    void clear(int slot) noexcept { set(slot, UserSlot {}); }
    // v0.9.6: two slots hold the same pattern (so a project can reuse a slot).
    static bool same(const UserSlot& a, const UserSlot& b) noexcept
    {
        return a.used == b.used && a.family == b.family && a.grid == b.grid && a.swing == b.swing && a.strumMs == b.strumMs
            && std::strcmp(a.name, b.name) == 0 && std::strcmp(a.score, b.score) == 0;
    }
    int usedCount() const noexcept
    {
        int n = 0;
        for (int i = 0; i < userCount; ++i) n += get(i).used ? 1 : 0;
        return n;
    }
private:
    std::array<std::array<UserSlot, userCount>, 2> slots {};
    std::array<std::array<Pattern, userCount>, 2> views {};
    std::atomic<int> active { 0 };
    const char* label = "MY PATTERN";
    const char* shortText = "MY";
    // Makes the list that is played from the slots.
    void rebuild(int b) noexcept
    {
        for (int i = 0; i < userCount; ++i)
        {
            auto& s = slots[static_cast<size_t>(b)][static_cast<size_t>(i)];
            if (!s.used || s.score[0] == 0)
            {
                std::snprintf(s.name, sizeof(s.name), "%s %d (empty)", label, i + 1);
                std::snprintf(s.shortName, sizeof(s.shortName), "%s %d", shortText, i + 1);
                std::snprintf(s.score, sizeof(s.score), "A");
            }
            views[static_cast<size_t>(b)][static_cast<size_t>(i)] = Pattern { s.name, s.shortName, s.family, "my pattern",
                s.grid, s.swing, s.strumMs, false, false, s.score };
        }
    }
};
// One bank per process: MY PATTERNS are a personal library shared by every
// PNORDE instance (each project also stores them; see the processor).
inline UserBank& userBank() noexcept
{
    static UserBank bank;
    return bank;
}

// ---- v0.9.7 THIS SONG patterns -------------------------------------------------
// Editing a preset makes a temporary copy that belongs to ONE PNORDE (saved in
// its project, never in MY PATTERNS). 12 slots (indices 116..127) are shared by
// every PNORDE in the process; each slot records which instance owns it.
constexpr int songFirst = 116, songCount = 12;
inline bool isSong(int index) noexcept { return index >= songFirst && index < songFirst + songCount; }
inline bool isEditable(int index) noexcept { return isUser(index) || isSong(index); }
// SONG STRUMS: rhythms that live in one song.
inline UserBank& songBank() noexcept
{
    static UserBank bank { "SONG PATTERN", "SONG" };
    return bank;
}
// Which instance owns which song rhythm, so two songs never overwrite each other.
class SongOwners
{
public:
    int claim(std::uintptr_t who) noexcept
    {
        for (int i = 0; i < songCount; ++i)
        {
            std::uintptr_t expected = 0;
            if (owners[static_cast<size_t>(i)].compare_exchange_strong(expected, who)) return i;
        }
        return -1;
    }
    bool owns(int slot, std::uintptr_t who) const noexcept
    { return slot >= 0 && slot < songCount && owners[static_cast<size_t>(slot)].load() == who; }
    void release(int slot, std::uintptr_t who) noexcept
    {
        if (slot < 0 || slot >= songCount) return;
        std::uintptr_t expected = who;
        owners[static_cast<size_t>(slot)].compare_exchange_strong(expected, 0);
    }
    int freeCount() const noexcept
    {
        int n = 0;
        for (const auto& o : owners) n += o.load() == 0 ? 1 : 0;
        return n;
    }
private:
    std::array<std::atomic<std::uintptr_t>, songCount> owners {};
};
inline SongOwners& songOwners() noexcept
{
    static SongOwners owners;
    return owners;
}
inline UserBank& bankFor(int index) noexcept { return isSong(index) ? songBank() : userBank(); }
inline int bankSlot(int index) noexcept { return isSong(index) ? index - songFirst : index - userFirst; }

// The rhythm with this number, built-in or the user's own.
inline const Pattern& pattern(int index) noexcept
{
    if (isUser(index)) return userBank().view(index - userFirst);
    if (isSong(index)) return songBank().view(index - songFirst);
    const int position = libraryPosition(index);
    return library()[static_cast<size_t>(position >= 0 ? position : 0)];
}
// Any known pattern number (a preset, MY PATTERNS or THIS SONG); anything else becomes BLOCK.
inline int validIndex(int index) noexcept { return isEditable(index) || isLibrary(index) ? index : 0; }
// Look up a rhythm by its short name.
inline int findPattern(const char* shortName, int family = -1) noexcept
{
    for (int k = 0; k < libraryCount(); ++k)
    {
        const auto& p = library()[static_cast<size_t>(k)];
        if (std::strcmp(p.shortName, shortName) == 0 && (family < 0 || p.family == family)) return libraryIndex(k);
    }
    return 0;
}

inline int scoreLength(const char* score, int count) noexcept;
// ---- One STRUM step is packed in an int: pattern + note value -------------
// bits 0..7 pattern index, bits 8..11 note value (Grid; 0 = the pattern's own),
// bits 12..13 the rest of the pattern index (v0.14.0: 256 and more; older songs have zeros there).
inline int pack(int patternIndex, int gridIndex) noexcept
{
    const int p = validIndex(patternIndex);
    const int g = gridIndex <= 0 ? 0 : std::clamp(gridIndex, 1, gridCount - 1);
    return (p & 255) | (g << 8) | ((p >> 8) << 12);
}
// A STRUM cell is one number. These functions take it apart: the rhythm as it is written there ...
inline int writtenPattern(int packed) noexcept { return (packed & 255) | (((packed >> 12) & 3) << 8); }
// ... the rhythm that plays (an unknown one is BLOCK) ...
inline int patternOf(int packed) noexcept
{
    return validIndex(writtenPattern(packed));
}
// ... whether the cell has a speed of its own ...
inline bool hasOwnGrid(int packed) noexcept { return ((packed >> 8) & 15) != 0; }
// ... and which.
inline int gridOf(int packed) noexcept
{
    const int g = (packed >> 8) & 15;
    return g == 0 ? pattern(patternOf(packed)).grid : std::clamp(g, 1, gridCount - 1);
}
// Is this a cell value that can exist?
inline bool validPacked(int packed) noexcept
{
    return packed >= 0 && (packed & ~0x3FFF) == 0 && (isLibrary(writtenPattern(packed)) || isEditable(writtenPattern(packed)))
        && ((packed >> 8) & 15) < gridCount;
}
// v0.14.0: what an older PNORDE should play instead of a new rhythm: the one of the same
// instrument that is most like it (as long, as many strokes). Older cells stay as they are.
inline int standIn(int packed) noexcept
{
    const int position = libraryPosition(patternOf(packed));
    if (position < classicCount) return packed;
    const auto& wanted = library()[static_cast<size_t>(position)];
    const auto strokes = [](const Pattern& p)
    {
        int n = 0; bool start = true;
        for (const char* c = p.score; *c; ++c) { if (start && *c != '.' && *c != '-' && *c != ' ') ++n; start = *c == ' '; }
        return n / std::max(1.0e-6, scoreLength(p.score, 4) * gridBeats(p.grid));
    };
    int best = 0; double bestCost = 1.0e9;
    for (int k = 1; k < classicCount; ++k)
    {
        const auto& p = library()[static_cast<size_t>(k)];
        if (p.family != wanted.family || p.oneShot || p.score[0] == '@') continue;
        const double length = scoreLength(p.score, 4) * gridBeats(p.grid), wantedLength = scoreLength(wanted.score, 4) * gridBeats(wanted.grid);
        const double cost = std::abs(strokes(p) - strokes(wanted)) + 0.5 * std::abs(std::log2(length / wantedLength)) + (p.grid == wanted.grid ? 0.0 : 0.3) + (p.letRing == wanted.letRing ? 0.0 : 0.3);
        if (cost < bestCost) { bestCost = cost; best = libraryIndex(k); }
    }
    return pack(best, 0);
}
// v0.9.0 projects stored the old 40-pattern numbering (and slots-per-step
// rates, which no longer exist). Map each old pattern to its new home.
inline int migrateV0900(int oldPacked) noexcept
{
    static const char* old[40] { "BLOCK", "DOWN", "UP", "4 DOWN", "FOLK", "8THS", "BALLAD", "SKANK", "FUNK", "BOOM",
        "TRAVIS", "PIMA", "CHUG", "RASG", "BOSSA", "ISLAND", "CHUNK", "ISLAND", "U TRIP", "FWD", "BACK", "FWD-REV",
        "CLAW", "ROLL", "ALBERTI", "STRIDE", "PULSE", "OOMPAH", "TREM", "GLISS", "HARP", "HARP UD", "ARP UP",
        "ARP DN", "ARP UD", "ARP DU", "ARP IN", "ARP OUT", "ARP RND", "ARP 2OC" };
    static const int family[40] { block, guitar, guitar, guitar, guitar, guitar, guitar, guitar, guitar, guitar,
        guitar, guitar, guitar, guitar, guitar, ukulele, ukulele, ukulele, ukulele, banjo, banjo, banjo, banjo,
        keys, keys, keys, keys, keys, keys, harp, harp, harp, arp, arp, arp, arp, arp, arp, arp, arp };
    const int index = oldPacked & 127;
    if (oldPacked < 0 || index >= 40) return 0;
    return pack(findPattern(old[index], family[index]), 0);
}

// ---- Timing ---------------------------------------------------------------
// Nothing shorter than a 1/64 note (a sixteenth of a beat).
constexpr double shortestBeats = 0.0625;
// Slots per step after the 1/64 limit (step and slot lengths in beats).
inline int limitedSlots(double stepBeats, int wantedSlots) noexcept
{
    if (!(stepBeats > 0.0)) return 1;
    int slots = std::max(1, wantedSlots);
    while (slots > 1 && stepBeats / slots < shortestBeats - 1.0e-9) --slots;
    return slots;
}
// "1/8", "1/16T", "1/4." ... for a length in beats (quarter notes).
inline void noteValueName(double beats, char* out, int size) noexcept
{
    if (size <= 0) return;
    out[0] = 0;
    if (!(beats > 0.0)) return;
    static constexpr int denominators[] { 1, 2, 4, 8, 16, 32, 64, 128 };
    for (int d : denominators)
    {
        const double plain = 4.0 / d;
        const struct { double factor; const char* suffix; } kinds[] { { 1.0, "" }, { 2.0 / 3.0, "T" }, { 1.5, "." } };
        for (const auto& k : kinds)
            if (std::abs(beats - plain * k.factor) < 1.0e-6 * std::max(1.0, beats))
            { std::snprintf(out, static_cast<size_t>(size), "1/%d%s", d, k.suffix); return; }
    }
    // Quintuplets and other odd splits: show it as a fraction of a whole note.
    const double whole = beats / 4.0;
    std::snprintf(out, static_cast<size_t>(size), "%.3g bar", whole);
}

// ---- Availability: could a real player play this chord this way? ----------
struct ChordShape
{
    int count = 0;
    int lowest = 0, highest = 0;
    int voicingKind = -1;   // PnordeAdvancedVoicings kind, -1 = recorded / unknown
};
// Voicing kinds from PnordeAdvancedVoicings (kept as numbers to stay JUCE- and
// dependency-free): GuitarComp = 17, GuitarShell = 18, Ukulele = 19.
constexpr int voicingGuitarComp = 17, voicingGuitarShell = 18, voicingUkulele = 19;

// Returns nullptr when the pattern suits the chord, otherwise a short reason.
inline const char* unavailableReason(int patternIndex, const ChordShape& c) noexcept
{
    if (isEditable(patternIndex)) return nullptr;   // your own pattern: your call
    const auto& p = pattern(patternIndex);
    if (p.family == block) return nullptr;
    if (c.count < 2) return "needs a chord of 2+ notes";
    switch (p.family)
    {
        case guitar:
            if (c.voicingKind == voicingGuitarComp || c.voicingKind == voicingGuitarShell) return nullptr;
            if (c.count < 3 || c.count > 6) return "guitar: needs 3-6 notes (try a Guitar voicing)";
            if (c.lowest < 40 || c.highest > 88) return "guitar: notes outside guitar range E2-E6";
            return nullptr;
        case ukulele:
            if (c.voicingKind == voicingUkulele) return nullptr;
            if (c.count < 3 || c.count > 4) return "ukulele: needs 3-4 notes (try the Ukulele voicing)";
            if (c.lowest < 60 || c.highest > 84) return "ukulele: notes outside ukulele range C4-C6";
            return nullptr;
        case banjo:
            if (c.count < 3 || c.count > 5) return "banjo: needs 3-5 notes";
            if (c.lowest < 48 || c.highest > 84) return "banjo: notes outside banjo range C3-C6";
            return nullptr;
        case mandolin:
            if (c.count > 4) return "mandolin: 4 courses - needs 2-4 notes";
            if (c.lowest < 55 || c.highest > 91) return "mandolin: notes outside mandolin range G3-G6";
            return nullptr;
        case keys:
            return c.count >= 3 || std::strcmp(p.score, "@boogie") == 0 ? nullptr : "needs 3+ notes";
        case piano:
            return c.count >= 3 ? nullptr : "needs 3+ notes";
        case harp:
            return c.count >= 3 ? nullptr : "needs 3+ notes";
        case oud:
            if (c.count > 4) return "oud: plays 2-4 note dyads / triads (try the Oud player)";
            if (c.lowest < 40 || c.highest > 84) return "oud: notes outside oud range E2-C6";
            return nullptr;
        case bowed:
            return nullptr;   // a string section can bow any chord
        default:
            return nullptr;
    }
}
// Could this chord really be played this way?
inline bool available(int patternIndex, const ChordShape& c) noexcept
{
    return unavailableReason(patternIndex, c) == nullptr;
}

// ---- Score reading (no allocation) ----------------------------------------
// Special voice numbers (normal voices count from the bottom, 0 = lowest;
// values >= count wrap round an octave higher).
constexpr int voiceOctaveBelow = -1;   // 'O'
constexpr int voiceDrone = 2000;       // 'g'
constexpr int voiceSemitone = 1000;    // 1000 + n = lowest note + n semitones

namespace detail
{
inline bool generatorIs(const char* score, const char* name) noexcept
{
    if (score == nullptr || score[0] != '@') return false;
    return std::strcmp(score + 1, name) == 0;
}
}

// Number of slots in a score for a chord of `count` notes.
inline int scoreLength(const char* score, int count) noexcept
{
    if (score == nullptr || score[0] == 0) return 1;
    const int n = std::max(1, count);
    if (score[0] == '@')
    {
        using detail::generatorIs;
        if (generatorIs(score, "updown") || generatorIs(score, "downup")) return std::max(1, 2 * n - 2);
        if (generatorIs(score, "up2")) return 2 * n;
        if (generatorIs(score, "updown2")) return std::max(1, 4 * n - 2);
        if (generatorIs(score, "pedal")) return std::max(1, 2 * (n - 1));
        if (generatorIs(score, "random")) return 16;
        if (generatorIs(score, "boogie")) return 8;
        return n;
    }
    int words = 0;
    bool inWord = false;
    for (const char* p = score; *p; ++p)
    {
        if (*p == ' ') inWord = false;
        else if (!inWord) { inWord = true; ++words; }
    }
    return std::max(1, words);
}

// What one slot does.
struct Hit
{
    enum Kind { none, stop, strike };
    Kind kind = none;
    std::array<int, maxVoices * 2> voices {};
    int voiceCount = 0;
    bool descending = false;  // strum high to low
    float spreadScale = 0.0f; // 0 = together, 1 = normal strum, 2.5 = slow roll
    float velocity = 1.0f;
    float lengthSlots = 0.0f; // 0 = ring (let-ring) / gate (otherwise)
    bool muted = false;       // v0.13.1: a muted scratch (X x), more noise than note
    // v0.9.4 per-voice values from "n:V:L" (0 = not set: use the hit's own)
    std::array<float, maxVoices * 2> voiceVelocity {};
    std::array<float, maxVoices * 2> voiceLength {};
    std::array<float, maxVoices * 2> voiceOffset {};   // v0.9.8: slots late (0..0.95)
    float offsetOf(int voice) const noexcept
    {
        for (int i = 0; i < voiceCount; ++i)
            if (voices[static_cast<size_t>(i)] == voice) return voiceOffset[static_cast<size_t>(i)];
        return 0.0f;
    }
    float velocityOf(int voice) const noexcept
    {
        for (int i = 0; i < voiceCount; ++i)
            if (voices[static_cast<size_t>(i)] == voice && voiceVelocity[static_cast<size_t>(i)] > 0.0f) return voiceVelocity[static_cast<size_t>(i)];
        return 1.0f;
    }
    float lengthOf(int voice) const noexcept
    {
        for (int i = 0; i < voiceCount; ++i)
            if (voices[static_cast<size_t>(i)] == voice) return voiceLength[static_cast<size_t>(i)];
        return 0.0f;
    }
};

namespace detail
{
inline void addVoice(Hit& h, int v) noexcept
{
    for (int i = 0; i < h.voiceCount; ++i) if (h.voices[static_cast<size_t>(i)] == v) return;
    if (h.voiceCount < static_cast<int>(h.voices.size())) h.voices[static_cast<size_t>(h.voiceCount++)] = v;
}
inline std::uint32_t hash(std::uint32_t x) noexcept
{
    x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16; return x;
}
inline void shorten(Hit& h, float slots) noexcept
{
    h.lengthSlots = h.lengthSlots > 0.0f ? std::min(h.lengthSlots, slots) : slots;
}
// One word (between '+' signs): adds its voices / style to the hit.
inline void applyWord(Hit& h, const char* w, int len, int count, int left) noexcept
{
    if (len <= 0) return;
    if (w[0] == '>') { h.velocity *= 1.2f; ++w; --len; if (len <= 0) return; }
    const char c = w[0];
    // An upstroke catches the top strings only: top 2 of 3, top 3 of 4-5, top 4 of 6.
    const int upperFrom = count - std::min(count, std::max(2, (count * 2 + 1) / 3));
    switch (c)
    {
        case '.': return;
        case '-': h.kind = Hit::stop; return;
        case 's': h.spreadScale = std::max(h.spreadScale, 1.0f); return;                     // v0.9.4
        case 'z': h.spreadScale = std::max(h.spreadScale, 1.0f); h.descending = true; return; // v0.9.4
        case 'D': case 'd':
            for (int v = 0; v < count; ++v) addVoice(h, v);
            h.spreadScale = std::max(h.spreadScale, 1.0f);
            if (c == 'd') h.velocity *= 0.55f;
            break;
        case 'U': case 'u':
            for (int v = upperFrom; v < count; ++v) addVoice(h, v);
            h.descending = true; h.spreadScale = std::max(h.spreadScale, 1.0f);
            h.velocity *= c == 'u' ? 0.5f : 0.85f;
            break;
        case 'W':
            for (int v = 0; v < count; ++v) addVoice(h, v);
            h.descending = true; h.spreadScale = std::max(h.spreadScale, 1.0f);
            h.velocity *= 0.9f;
            break;
        case 'H':
            for (int v = upperFrom; v < count; ++v) addVoice(h, v);
            h.spreadScale = std::max(h.spreadScale, 0.8f);
            h.velocity *= 0.85f;
            break;
        case 'S':
            for (int v = 0; v < count; ++v) addVoice(h, v);
            h.spreadScale = std::max(h.spreadScale, 0.3f);
            shorten(h, 0.45f);
            break;
        case 'c':
            for (int v = upperFrom; v < count; ++v) addVoice(h, v);
            h.descending = true; h.spreadScale = std::max(h.spreadScale, 0.5f);
            h.velocity *= 0.85f; shorten(h, 0.35f);
            break;
        case 'X':
            for (int v = 0; v < count; ++v) addVoice(h, v);
            h.spreadScale = std::max(h.spreadScale, 0.4f);
            h.velocity *= 0.42f; shorten(h, 0.12f); h.muted = true;
            break;
        case 'x':
            for (int v = 0; v < count; ++v) addVoice(h, v);
            h.spreadScale = std::max(h.spreadScale, 0.3f);
            h.velocity *= 0.22f; shorten(h, 0.08f); h.muted = true;
            break;
        case 'M':
            addVoice(h, 0); if (count > 1) addVoice(h, 1);
            h.spreadScale = std::max(h.spreadScale, 0.2f);
            h.velocity *= 0.75f; shorten(h, 0.5f);
            break;
        case 'A': case 'a':
            for (int v = 0; v < count; ++v) addVoice(h, v);
            if (c == 'a') h.velocity *= 0.62f;
            break;
        case 'P':
            for (int v = count > 1 ? 1 : 0; v < count; ++v) addVoice(h, v);
            h.velocity *= 0.85f;
            break;
        case 'R': case 'r':
            for (int v = 0; v < count; ++v) addVoice(h, v);
            h.spreadScale = std::max(h.spreadScale, 2.5f);
            if (c == 'r') h.descending = true;
            break;
        case 'B': addVoice(h, 0); break;
        case 'b': addVoice(h, count > 1 ? 1 : 0); break;
        case 'C': addVoice(h, count > 2 ? 2 : count - 1); break;
        case 'T': addVoice(h, count - 1); break;
        case 't': addVoice(h, count > 1 ? count - 2 : 0); break;
        case 'O': addVoice(h, voiceOctaveBelow); break;
        // v0.10.0 two hands: `left` lowest voices are the left hand's.
        case 'L': case 'l':
            if (left == 0) addVoice(h, voiceOctaveBelow);
            for (int v = 0; v < left; ++v) addVoice(h, v);
            if (c == 'l') h.velocity *= 0.62f;
            break;
        case 'K': case 'k':
            for (int v = left < count ? left : 0; v < count; ++v) addVoice(h, v);
            if (c == 'k') h.velocity *= 0.65f;
            break;
        case 'j': addVoice(h, left == 0 ? voiceOctaveBelow : 0); break;
        case 'i': addVoice(h, left >= 3 ? 1 : std::max(0, left - 1)); break;
        case 'J': addVoice(h, std::max(0, left - 1)); break;
        case 'g': addVoice(h, voiceDrone); break;
        case '^':
            if (len >= 2 && w[1] >= '1' && w[1] <= '9') addVoice(h, std::max(0, count - (w[1] - '0')));
            else return;
            break;
        default:
            if (c >= '1' && c <= '9') addVoice(h, c - '1');
            else return;
    }
    if (h.kind != Hit::stop) h.kind = Hit::strike;
}
}

// The hit in pattern position `slot`. `sorted` (optional) is the chord, low
// to high - needed by the two-hand PIANO words and by @boogie.
inline Hit hitAt(const char* score, std::int64_t slot, int count, const int* sorted = nullptr) noexcept
{
    Hit h;
    const int n = std::max(1, std::min(count, maxVoices));
    const std::int64_t length = scoreLength(score, n);
    const int s = static_cast<int>(((slot % length) + length) % length);
    if (score == nullptr) return h;
    const int left = sorted != nullptr ? PnordeHands::splitHands(sorted, n) : n >= 6 ? 2 : n >= 4 ? 1 : 0;
    if (score[0] == '@')
    {
        using detail::generatorIs;
        int v = 0;
        if (generatorIs(score, "up") || generatorIs(score, "up2")) v = s;   // up2: s >= n wraps an octave up
        else if (generatorIs(score, "down")) v = n - 1 - s;
        else if (generatorIs(score, "updown")) v = n == 1 ? 0 : (s < n ? s : 2 * n - 2 - s);
        else if (generatorIs(score, "downup")) v = n == 1 ? 0 : (s < n ? n - 1 - s : s - n + 2);
        else if (generatorIs(score, "updown2")) v = s < 2 * n ? s : 4 * n - 2 - s;
        else if (generatorIs(score, "converge")) v = (s % 2 == 0) ? s / 2 : n - 1 - s / 2;
        else if (generatorIs(score, "diverge"))
        {
            const int mid = (n - 1) / 2;
            const int step = (s + 1) / 2;
            v = std::clamp((s % 2 == 1) ? mid + step : mid - step, 0, n - 1);
        }
        else if (generatorIs(score, "pedal")) v = n == 1 ? 0 : (s % 2 == 0 ? 0 : 1 + s / 2);
        else if (generatorIs(score, "random")) v = static_cast<int>(detail::hash(static_cast<std::uint32_t>(s * 7919 + n)) % static_cast<std::uint32_t>(n));
        else if (generatorIs(score, "boogie"))
        {
            // 1-3-5-6-b7-6-5-3 from the bass note; minor third if the chord has one.
            bool minor = false;
            if (sorted != nullptr)
            {
                bool m3 = false, M3 = false;
                for (int i = 1; i < n; ++i)
                {
                    const int interval = (sorted[i] - sorted[0]) % 12;
                    m3 |= interval == 3; M3 |= interval == 4;
                }
                minor = m3 && !M3;
            }
            const int third = minor ? 3 : 4;
            const int walk[8] { 0, third, 7, 9, 10, 9, 7, third };
            v = voiceSemitone + walk[s % 8];
        }
        detail::addVoice(h, v);
        h.kind = Hit::strike;
        return h;
    }
    // Find word number s.
    const char* p = score;
    int word = 0;
    while (*p)
    {
        while (*p == ' ') ++p;
        if (!*p) break;
        const char* begin = p;
        while (*p && *p != ' ') ++p;
        if (word == s)
        {
            const char* part = begin;
            for (const char* q = begin; ; ++q)
            {
                if (q == p || *q == '+')
                {
                    // v0.9.4 "n:V:L" - per-voice velocity % and length (1/100 slot).
                    const char* colon = part;
                    while (colon < q && *colon != ':') ++colon;
                    const int before = h.voiceCount;
                    detail::applyWord(h, part, static_cast<int>(colon - part), n, left);
                    if (colon < q)
                    {
                        int values[3] { 0, 0, 0 }, which = 0;
                        for (const char* c = colon + 1; c < q && which < 3; ++c)
                        {
                            if (*c == ':') { ++which; continue; }
                            if (*c >= '0' && *c <= '9') values[which] = std::min(100000, values[which] * 10 + (*c - '0'));
                        }
                        for (int i = before; i < h.voiceCount; ++i)
                        {
                            h.voiceVelocity[static_cast<size_t>(i)] = std::clamp(values[0], 0, 150) / 100.0f;
                            h.voiceLength[static_cast<size_t>(i)] = std::clamp(values[1], 0, 6400) / 100.0f;
                            h.voiceOffset[static_cast<size_t>(i)] = std::clamp(values[2], 0, 95) / 100.0f;
                        }
                    }
                    if (q == p) break;
                    part = q + 1;
                }
            }
            return h;
        }
        ++word;
    }
    return h;
}

// The MIDI note for voice index v of a sorted chord (see the special voices).
inline int noteFor(const int* sortedNotes, int count, int v) noexcept
{
    if (count <= 0) return -1;
    int note = -1;
    if (v == voiceOctaveBelow) note = sortedNotes[0] - 12;
    else if (v >= voiceDrone)
    {
        const int top = sortedNotes[count - 1];
        const int pc = ((sortedNotes[0] % 12) + 12) % 12;
        int up = (pc - top % 12 + 12) % 12;
        if (up == 0) up = 12;
        note = top + up;
    }
    else if (v >= voiceSemitone) note = sortedNotes[0] + (v - voiceSemitone);
    else if (v >= 0) note = sortedNotes[v % count] + 12 * (v / count);
    return note >= 0 && note <= 127 ? note : -1;
}

// ---- Slot clock -------------------------------------------------------------
// Slot k starts at origin + k * grid, except that with swing the second slot
// of every pair is pushed late (0.67 = triplet shuffle feel).
inline double slotTime(double origin, double grid, double swing, std::int64_t k) noexcept
{
    const std::int64_t pair = k >= 0 ? k / 2 : -((-k + 1) / 2);
    const bool odd = (k - pair * 2) != 0;
    return origin + static_cast<double>(pair) * 2.0 * grid + (odd ? 2.0 * grid * swing : 0.0);
}
// The slot that contains time t.
inline std::int64_t slotAt(double origin, double grid, double swing, double t) noexcept
{
    const double pairLength = 2.0 * grid;
    const double pairs = std::floor((t - origin) / pairLength + 1.0e-9);
    const auto pair = static_cast<std::int64_t>(pairs);
    const double within = t - origin - pairs * pairLength;
    return pair * 2 + (within >= pairLength * swing - 1.0e-9 ? 1 : 0);
}

// ===========================================================================
// NOTE LENGTH (v0.13.1): how long short strokes sound
// ===========================================================================
// WHAT IT DOES
//   Many strokes are written very short: a stab (S) lasts 0.45 of its step, a muted scratch
//   not even that. On a real guitar this sounds right. On many synths it sounds chopped.
//   NOTE LENGTH makes such strokes longer:
//     0    as written: exactly what PNORDE played before v0.13.1 (older songs keep this)
//     50   natural: about a third of a beat, but always with a gap before the next stroke
//     100  joined: every stroke sounds until the next one
//   Notes that ring anyway stay as they are. Muted scratches (X x) are still short at 50,
//   they only stop being a click; above 50 they grow like the others. Strums you drew
//   yourself always sound as you drew them.
// WHO USES IT
//   the Performer below. The value comes from the song (STRUM lane, menu NOTE LENGTH) or
//   from the COMPOSITION window (LENGTH on the page STRUM).
// HOW TO CHANGE IT
//   what "natural" means: the four numbers in strokeBeats().
constexpr int lengthAsWritten = 0, lengthNatural = 50, lengthJoined = 100;

// The length of a stroke in beats. written = as the pattern says, toNext = until the next stroke.
inline double strokeBeats(double written, double toNext, bool muted, int amount) noexcept
{
    if (amount <= 0 || written >= toNext) return written;
    const double natural = muted ? std::min(0.09, 0.4 * toNext) : std::min(1.0 / 3.0, 0.6 * toNext);
    double length = std::max(written, natural * std::min(1.0, amount / static_cast<double>(lengthNatural)));
    if (amount > lengthNatural)
        length += (toNext - length) * std::min(1.0, (amount - lengthNatural) / static_cast<double>(lengthJoined - lengthNatural));
    return length;
}
// How many slots until the pattern does something again (a stroke or a stop), counted from `slot`.
inline int slotsToNext(const char* score, std::int64_t slot, int count) noexcept
{
    if (score == nullptr || score[0] == '@') return 1;       // these play on every slot
    const std::int64_t length = scoreLength(score, std::max(1, count));
    const int from = static_cast<int>(((slot % length) + length) % length);
    int word = 0, first = -1;
    for (const char* p = score; *p; )
    {
        while (*p == ' ') ++p;
        if (!*p) break;
        if (*p != '.')
        {
            if (word > from) return word - from;
            if (first < 0) first = word;
        }
        while (*p && *p != ' ') ++p;
        ++word;
    }
    return first < 0 ? static_cast<int>(length) : first + static_cast<int>(length) - from;   // in the next round
}
// The same when the pattern is played backwards: how far back is the stroke before this place?
inline int slotsBack(const char* score, std::int64_t slot, int count) noexcept
{
    if (score == nullptr || score[0] == '@') return 1;
    const int length = static_cast<int>(scoreLength(score, std::max(1, count)));
    const int from = static_cast<int>(((slot % length) + length) % length);
    int word = 0, before = -1, last = -1;
    for (const char* p = score; *p; )
    {
        while (*p == ' ') ++p;
        if (!*p) break;
        if (*p != '.') { last = word; if (word < from) before = word; }
        while (*p && *p != ' ') ++p;
        ++word;
    }
    return before >= 0 ? from - before : last >= 0 ? from + length - last : length;
}

// ===========================================================================
// Performer: plays one chord through a pattern, on the audio thread.
// ===========================================================================
// The processor tells it about chords (begin / extend / stop) and asks it
// for its next event time; at that time it calls fire(), which emits
// note-ons / note-offs through the callback emit(ppq, isOn, note, velocity).
class Performer
{
public:
    struct Setup
    {
        const int* notes = nullptr;  // chord notes, any order (sorted inside)
        int count = 0;
        int velocity = 100;          // 1..127 from the VELOCITY lane
        int patternIndex = 0;
        double grid = 0.5;           // one slot (beats) - the note value
        double swing = 0.5;          // 0.5 straight .. 0.75
        double origin = 0.0;         // where slot 0 of the pattern falls (beats)
        double stepEnd = 1.0e300;    // end of the STRUM step: no slot at or after it
        double strumBeatsPerMs = 0.0;// tempo conversion for strum spacing
        float strumSpeed = 1.0f;     // FEEL: 0.25 = tight .. 3 = lazy
        double start = 0.0;          // when the chord was triggered (beats)
        double end = 0.0;            // when the chord's gate ends (beats)
        float gate = 1.0f;           // gate fraction for non-ringing notes
        bool eachHitGated = false;   // NOTE REPEAT: every hit lasts slot x gate
        bool repeatFirstHit = false; // NOTE REPEAT: every slot plays the pattern's first hit
        // v0.9.3 HUMANISE (0 = machine-exact, the old behaviour) ...........
        int humanise = 0;            // 0..100
        std::uint32_t seed = 0;      // same seed + same song = same performance
        int slideRange = 0;          // pitch-bend range (semitones); 0 = no slides
        bool polyPressure = false;   // poly aftertouch swell on each ringing note
        // v0.9.5 GROOVE / DRIFT / VOICE BALANCE (0 = the old behaviour) ......
        int groove = 0;              // PnordeGroove template
        int grooveDepth = 0;         // 0..100
        int balance = 0;             // 0..100: top voice up, inner voices down
        std::uint32_t driftSeed = 0; // song-wide: drift is continuous across chords
        // v0.9.7 HUMAN FEEL: each -1 = follows HUMAN (see PnordeFeel.h).
        PnordeFeel::Values feel = PnordeFeel::automatic;
        int meter = 0;               // v0.9.8 PnordeMeter: accents follow the bar's grouping
        // v0.12.0 ROPES: how far away (semitones) each note starts before it slides
        // into place, in the order of `notes`; nullptr = none.
        const int* slideFrom = nullptr;
        int bendRange = 0;           // semitones of the one channel bend (0 = there is none)
        bool noteBends = false;      // true (MPE): every note bends by itself. false: quick notes on the way
        int noteLength = lengthAsWritten;   // v0.13.1 NOTE LENGTH, 0..100 (see above); 0 = the old behaviour
        bool backwards = false;      // v0.14.0: read the pattern from its end. Its first stroke stays first, then
                                     // come the last one, the one before that ... so the strong beat stays strong
    };
    // Extra events handed to emit(at, on, code, value) besides notes 0..127:
    static constexpr int polyPressureCode = 256;   // code = 256 + note, value = 0..127
    static constexpr int pitchBendCode = 512;      // value = 0..16383 (8192 = centre)
    static constexpr int noteSlideCode = 1024;     // code = 1024 + note, value = 8192 + 1/64 semitones (MPE only)

    bool active() const noexcept { return isActive; }
    double endTime() const noexcept { return endPpq; }
    bool sameChord(const int* notes, int count) const noexcept
    {
        if (!isActive || count != chordCount) return false;
        std::array<int, maxVoices> sorted {};
        const int n = std::min(count, maxVoices);
        for (int i = 0; i < n; ++i) sorted[static_cast<size_t>(i)] = notes[i];
        std::sort(sorted.begin(), sorted.begin() + n);
        for (int i = 0; i < n; ++i) if (sorted[static_cast<size_t>(i)] != chord[static_cast<size_t>(i)]) return false;
        return true;
    }

    // Start a new chord at s.start.
    void begin(const Setup& s) noexcept
    {
        clearQueue();
        chordCount = std::clamp(s.count, 0, maxVoices);
        for (int i = 0; i < chordCount; ++i) chord[static_cast<size_t>(i)] = s.notes[i];
        std::sort(chord.begin(), chord.begin() + chordCount);
        baseVelocity = std::clamp(s.velocity, 1, 127);
        endPpq = s.end;
        gate = std::clamp(s.gate, 0.05f, 1.0f);
        strumBeatsPerMs = s.strumBeatsPerMs;
        strumSpeed = std::clamp(s.strumSpeed, 0.1f, 4.0f);
        eachHitGated = s.eachHitGated;
        repeatFirst = s.repeatFirstHit;
        isActive = chordCount > 0 && s.end > s.start;
        humanise = std::clamp(s.humanise, 0, 100);
        polyPressure = s.polyPressure;
        groove = std::clamp(s.groove, 0, PnordeGroove::templateCount - 1);
        grooveDepth = std::clamp(s.grooveDepth, 0, 100);
        balance = std::clamp(s.balance, 0, 100);
        noteLength = std::clamp(s.noteLength, 0, 100);
        backwards = s.backwards;
        driftSeed = s.driftSeed;
        feel = PnordeFeel::clampValues(s.feel);
        meter = PnordeMeter::clampIndex(s.meter);
        std::uint32_t h = s.seed * 2654435761u + 0x9e3779b9u;
        for (int i = 0; i < chordCount; ++i) h = (h ^ static_cast<std::uint32_t>(chord[static_cast<size_t>(i)])) * 16777619u;
        rng = h ? h : 1u;
        retarget(s.patternIndex, s.grid, s.swing, s.origin, s.stepEnd, s.start);
        // v0.12.0 ROPES of the COMPOSITION window. The first chord after a stop has
        // nothing to come from. If ALL notes move together and the synth has only one
        // bend for all, the whole chord bends; otherwise each note slides by itself.
        rope.fill(0);
        bool roped = false;
        noteBends = s.noteBends;
        if (s.slideFrom != nullptr && lastCount > 0)
            for (int i = 0; i < chordCount; ++i)
                for (int k = 0; k < chordCount; ++k)
                    if (chord[static_cast<size_t>(k)] == s.notes[i] && s.slideFrom[i] != 0)
                    { rope[static_cast<size_t>(k)] = std::clamp(s.slideFrom[i], -12, 12); roped = true; }
        if (roped && !noteBends && isActive && s.bendRange >= std::abs(rope[0]) && rope[0] != 0
            && std::all_of(rope.begin(), rope.begin() + chordCount, [this](int r) { return r == rope[0]; }))
        {
            const double length = slideMs(rope[0]) * s.strumBeatsPerMs;
            for (int k = 0; k <= 8; ++k)
                push({ s.start + length * k / 8.0, false, pitchBendCode,
                       std::clamp(8192 + static_cast<int>(std::lround(rope[0] * (1.0 - k / 8.0) * 8192.0 / s.bendRange)), 0, 16383), 0 });
            bent = true;
            rope.fill(0);
        }
        // GUITAR SLIDE: the same shape moved 1-2 frets (a barre / power chord
        // sliding along the neck) is played as a slide: the new chord starts
        // bent to the old pitch and glides up/down to its own in ~80 ms.
        if (!roped && s.slideRange > 0 && isActive && lastCount == chordCount && chordCount > 0)
        {
            const int shift = chord[0] - lastChord[0];
            bool sameShape = shift != 0 && std::abs(shift) <= 2 && std::abs(shift) <= s.slideRange;
            for (int i = 1; sameShape && i < chordCount; ++i)
                sameShape = chord[static_cast<size_t>(i)] - lastChord[static_cast<size_t>(i)] == shift;
            if (sameShape && chance(70))
            {
                const double slideBeats = 80.0 * std::max(1.0e-6, s.strumBeatsPerMs);
                for (int k = 0; k <= 6; ++k)
                {
                    const double fraction = 1.0 - k / 6.0;    // -shift .. 0
                    const int bend = std::clamp(8192 + static_cast<int>(std::lround(-shift * fraction * 8192.0 / s.slideRange)), 0, 16383);
                    push({ s.start + slideBeats * k / 6.0, false, pitchBendCode, bend, 0 });
                }
                bent = true;
            }
        }
        lastCount = chordCount;
        for (int i = 0; i < chordCount; ++i) lastChord[static_cast<size_t>(i)] = chord[static_cast<size_t>(i)];
    }
    // A new STRUM step (or a new pattern) while the chord keeps sounding.
    // If `now` falls on (or just after) one of the new pattern's slots and
    // strikeNow is true, that slot plays at `now`; otherwise the pattern
    // carries on from its next slot. strikeNow = false: a held chord moves
    // into a one-shot step (BLOCK ...) and simply keeps ringing.
    void retarget(int patternIndex, double gridBeats, double swingAmount, double originPpq,
                  double stepEnd, double now, bool strikeNow = true) noexcept
    {
        patternNow = validIndex(patternIndex);   // v0.9.8 fix: THIS SONG patterns played as the last preset
        slot = std::max(shortestBeats, gridBeats);
        swing = std::clamp(swingAmount, 0.5, 0.75);
        origin = originPpq;
        stepLimit = stepEnd;
        oneShot = pattern(patternNow).oneShot && !repeatFirst;
        finished = false;
        if (oneShot)
        {
            slotIndex = 0;
            nextSlotPpq = now;
            finished = !strikeNow;
            return;
        }
        const std::int64_t k = slotAt(origin, slot, swing, now);
        const double t0 = slotTime(origin, slot, swing, k);
        const double tolerance = std::min(0.25 * slot, 0.0625);
        if (strikeNow && now - t0 <= tolerance)
        {
            slotIndex = k;
            nextSlotPpq = now;
        }
        else
        {
            slotIndex = k + 1;
            nextSlotPpq = slotTime(origin, slot, swing, slotIndex);
        }
    }
    // v0.14.0: from now on the pattern is read backwards (or forwards again). Before retarget().
    void readBackwards(bool on) noexcept { backwards = on; }
    // The same chord goes on: the next CHORD step holds the same notes.
    // v0.13.1 NOTE LENGTH: a stroke that was cut short only because the chord seemed to end here
    // rings on to its own end. (With "as written" nothing is moved: old songs stay as they are.)
    void extend(double newEnd) noexcept
    {
        endPpq = std::max(endPpq, newEnd);
        for (int i = 0; i < queued; ++i)
        {
            auto e = queue[static_cast<size_t>(i)];
            const double to = std::min(endPpq, e.rings);
            if (e.on || e.note > 127 || to <= e.ppq + 1.0e-9) continue;
            for (int k = i + 1; k < queued; ++k) queue[static_cast<size_t>(k - 1)] = queue[static_cast<size_t>(k)];
            --queued;
            e.ppq = to;
            push(e);
            --i;                // another event stands at this place now
        }
    }

    // The next time something must happen (a queued note or a slot).
    double nextTime() const noexcept
    {
        if (!isActive && queued == 0) return 1.0e300;
        double t = queued > 0 ? queue[0].ppq : 1.0e300;
        if (slotDue()) t = std::min(t, nextSlotPpq);
        return t;
    }

    // v0.25.0 KEYS: MOVE asks about a note that sounds: when does it end, and when is this very note struck again?
    double endOf(int note) const noexcept
    {
        for (int i = 0; i < queued; ++i)
            if (const auto& e = queue[static_cast<size_t>(i)]; !e.on && e.note == note && e.generation == noteGeneration[static_cast<size_t>(note & 127)]) return std::min(e.ppq, endPpq);
        return endPpq;
    }
    double strikesAgain(int note) const noexcept      // at the earliest: the next stroke of the pattern may leave this string out
    {
        for (int i = 0; i < queued; ++i) if (const auto& e = queue[static_cast<size_t>(i)]; e.on && e.note == note) return e.ppq;
        return slotDue() ? nextSlotPpq : 1.0e300;
    }

    // Do everything due at time `now`.
    template <typename Emit>
    void fire(double now, Emit&& emit) noexcept
    {
        // Queued note events first (offs before ons at the same time).
        while (queued > 0 && queue[0].ppq <= now + 1.0e-9)
        {
            const auto e = queue[0];
            popFront();
            if (e.note >= 128)
            {
                if (e.note >= polyPressureCode && e.note < polyPressureCode + 128
                    && !isSounding(e.note - polyPressureCode)) continue;   // already released
                if (e.note == pitchBendCode && e.velocity == 8192) bent = false;
                emit(e.ppq, true, e.note, e.velocity);
                continue;
            }
            if (e.on)
            {
                if (isSounding(e.note)) { emit(e.ppq, false, e.note, 0); setSounding(e.note, false); }
                emit(e.ppq, true, e.note, e.velocity);
                setSounding(e.note, true);
            }
            else if (isSounding(e.note) && e.generation == noteGeneration[static_cast<size_t>(e.note)])
            { emit(e.ppq, false, e.note, 0); setSounding(e.note, false); }
        }
        if (slotDue() && nextSlotPpq <= now + 1.0e-9)
        {
            playSlot(nextSlotPpq, emit);
            if (oneShot) { finished = true; return; }
            ++slotIndex;
            nextSlotPpq = slotTime(origin, slot, swing, slotIndex);
            // Never schedule a slot in the past (e.g. after a catch-up).
            while (nextSlotPpq <= now + 1.0e-9) nextSlotPpq = slotTime(origin, slot, swing, ++slotIndex);
        }
    }

    // Chord over: everything off now, forget pending notes.
    template <typename Emit>
    void stop(double now, Emit&& emit) noexcept
    {
        clearQueue();
        for (int n = 0; n < 128; ++n)
            if (isSounding(n)) { emit(now, false, n, 0); setSounding(n, false); }
        if (bent) { emit(now, true, pitchBendCode, 8192); bent = false; }
        isActive = false;
    }
    // Forget the previous chord (no slide into the next one), e.g. on transport stop.
    void forgetLastChord() noexcept { lastCount = 0; }
    // v0.12.0: a chord that was played without this engine (a plain block chord).
    void rememberChord(const int* notes, int count) noexcept
    {
        lastCount = std::clamp(count, 0, maxVoices);
        for (int i = 0; i < lastCount; ++i) lastChord[static_cast<size_t>(i)] = notes[i];
        std::sort(lastChord.begin(), lastChord.begin() + lastCount);
    }
    bool anythingSounding() const noexcept
    {
        for (auto w : sounding) if (w) return true;
        return false;
    }

private:
    // rings: only for the end of a note, and only with NOTE LENGTH. When it would end if the chord went on.
    struct Event { double ppq; bool on; int note; int velocity; std::uint32_t generation; double rings = 0.0; };
    static constexpr int queueSize = 192;
    std::array<Event, queueSize> queue {};
    int queued = 0;
    std::array<int, maxVoices> chord {};
    int chordCount = 0, baseVelocity = 100, patternNow = 0;
    double endPpq = 0.0, origin = 0.0, slot = 0.5, swing = 0.5, nextSlotPpq = 0.0, strumBeatsPerMs = 0.0;
    float gate = 1.0f, strumSpeed = 1.0f;
    double stepLimit = 1.0e300;
    std::int64_t slotIndex = 0;
    bool isActive = false, eachHitGated = false, repeatFirst = false, oneShot = false, finished = false, backwards = false;
    // v0.9.3 humanise state
    int humanise = 0, lastCount = 0;
    int groove = 0, grooveDepth = 0, balance = 0, meter = 0, noteLength = 0;
    std::uint32_t driftSeed = 0;
    PnordeFeel::Values feel = PnordeFeel::automatic;
    double feelOf(int f, double a) const noexcept
    { const int v = feel[static_cast<size_t>(f)]; return v < 0 ? a : v / 100.0; }
    bool polyPressure = false, bent = false;
    std::array<int, maxVoices> lastChord {};
    std::array<int, maxVoices> rope {};       // v0.12.0: slides still to be played, by place in `chord`
    bool noteBends = false;
    // A small slide is quick, a big one takes a little longer.
    static double slideMs(int semitones) noexcept { return 60.0 + 12.0 * std::abs(semitones); }
    std::uint32_t rng = 1u;
    std::uint32_t nextRandom() noexcept { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }
    double unit() noexcept { return static_cast<double>(nextRandom() & 0xffffu) / 65535.0; }   // 0..1
    double signedUnit() noexcept { return unit() * 2.0 - 1.0; }                                   // -1..1
    bool chance(int percent) noexcept { return static_cast<int>(nextRandom() % 100u) < percent; }
    bool slotDue() const noexcept
    { return isActive && !finished && nextSlotPpq < endPpq - 1.0e-9 && nextSlotPpq < stepLimit - 1.0e-9; }
    std::array<std::uint64_t, 2> sounding {};
    std::array<std::uint32_t, 128> noteGeneration {};

    bool isSounding(int n) const noexcept { return (sounding[static_cast<size_t>(n >> 6)] >> (n & 63)) & 1u; }
    void setSounding(int n, bool on) noexcept
    {
        auto& w = sounding[static_cast<size_t>(n >> 6)];
        const std::uint64_t bit = std::uint64_t(1) << (n & 63);
        w = on ? (w | bit) : (w & ~bit);
    }
    void clearQueue() noexcept { queued = 0; }
    void popFront() noexcept
    {
        for (int i = 1; i < queued; ++i) queue[static_cast<size_t>(i - 1)] = queue[static_cast<size_t>(i)];
        --queued;
    }
    bool push(const Event& e) noexcept
    {
        if (queued >= queueSize) return false;
        int i = queued++;
        // Keep time order; at equal times offs go before ons.
        while (i > 0)
        {
            const auto& prev = queue[static_cast<size_t>(i - 1)];
            const bool after = prev.ppq < e.ppq - 1.0e-12 || (std::abs(prev.ppq - e.ppq) <= 1.0e-12 && (!prev.on || e.on));
            if (after) break;
            queue[static_cast<size_t>(i)] = prev;
            --i;
        }
        queue[static_cast<size_t>(i)] = e;
        return true;
    }

    // One stroke: which notes, in which order, how far apart and how loud.
    template <typename Emit>
    void playSlot(double at, Emit&& emit) noexcept
    {
        const auto& p = pattern(patternNow);
        const auto h = hitAt(p.score, repeatFirst || oneShot ? 0 : backwards ? -slotIndex : slotIndex, chordCount, chord.data());
        if (h.kind == Hit::none) return;
        if (h.kind == Hit::stop)
        {
            clearQueue();
            for (int n = 0; n < 128; ++n) if (isSounding(n)) { emit(at, false, n, 0); setSounding(n, false); }
            if (bent) { emit(at, true, pitchBendCode, 8192); bent = false; }
            return;
        }
        // Order the voices (low to high, or high to low for upstrokes).
        std::array<int, maxVoices * 2> order {};
        const int count = h.voiceCount;
        for (int i = 0; i < count; ++i) order[static_cast<size_t>(i)] = h.voices[static_cast<size_t>(i)];
        std::sort(order.begin(), order.begin() + count);
        if (h.descending) std::reverse(order.begin(), order.begin() + count);
        const double a = humanise / 100.0;
        // v0.9.7 FEEL: timing / velocity follow HUMAN unless set on their own.
        const double aT = feelOf(PnordeFeel::timing, a), aV = feelOf(PnordeFeel::velocity, a);
        const bool strummed = h.spreadScale > 0.0f;
        int voices = count;
        // Upstrokes catch the treble strings; the low strings are often missed.
        if (feel[PnordeFeel::catchStrings] >= 0)
        {
            if (strummed && h.descending && count >= 4)
            {
                const double c = feel[PnordeFeel::catchStrings] / 100.0;
                const int missed = static_cast<int>(std::lround(c * (count - 3)));
                voices -= std::max(0, missed - (missed > 0 && chance(35) ? 1 : 0));
            }
        }
        else if (a > 0.0 && strummed && h.descending && count >= 5)
            voices -= (count >= 6 && chance(50)) ? 2 : 1;
        // Where the hit falls in the bar shapes how hard it is played.
        double accent = 1.0;
        if (aV > 0.0)
        {
            const double inBeat = at - std::floor(at + 1.0e-6);
            const double inBar = std::fmod(std::max(0.0, at - origin) + 1.0e-6, PnordeMeter::barBeats(meter));
            if (meter == PnordeMeter::m44)
            {
                if (inBar < 0.02) accent += 0.12 * aV;                       // the one
                else if (inBeat < 0.02 || inBeat > 0.98) accent += 0.06 * aV; // on a beat
                else if (std::abs(inBeat - 0.5) > 0.2) accent -= 0.10 * aV;  // off 16ths: lighter
            }
            else
            {   // v0.9.8: the bar's own grouping (7/8: ONE-two THREE-four FIVE-six-seven)
                const int w = PnordeMeter::weight(meter, inBar);
                accent += w == 2 ? 0.14 * aV : w == 1 ? 0.08 * aV : w == 0 ? 0.0 : -0.10 * aV;
            }
            if (h.descending) accent -= 0.08 * aV;                        // upstrokes softer
            // The player's arm: v0.9.5 mostly slow DRIFT (loudness wanders over beats and bars), a little white noise.
            accent *= 1.0 + aV * (0.05 * PnordeGroove::drift(at * 0.5 + 64.0, driftSeed + 7u) + 0.02 * signedUnit());
        }
        // GROOVE accent by position in the bar (deterministic; works with HUMAN 0 too).
        const double inBarGroove = std::fmod(std::fmod(std::max(0.0, at - origin) + 1.0e-9, PnordeMeter::barBeats(meter)), 4.0);
        accent *= PnordeGroove::velocityScale(groove, inBarGroove, grooveDepth);
        // Laid-back start: humans land a few ms behind the grid, never ahead.
        // v0.9.5: 0..7 ms of correlated DRIFT (ahead for a bar, then settling) + 0..2.5 ms of jitter.
        const double handDelay = (aT > 0.0
            ? aT * strumBeatsPerMs * (3.5 * (1.0 + PnordeGroove::drift(at, driftSeed)) + 2.5 * unit())
            : 0.0) + std::max(0, feel[PnordeFeel::layBack]) * strumBeatsPerMs;
        const double grooveDelay = PnordeGroove::offsetBeats(groove, inBarGroove, grooveDepth, strumBeatsPerMs);
        const double room = oneShot ? 0.5 : slot;   // a one-shot roll may take up to half a beat
        // v0.9.7 ROLL: every stroke has its own speed (+-50% at 100).
        const double rollScale = feel[PnordeFeel::roll] >= 0 && h.spreadScale > 0.0f
            ? 1.0 + 0.5 * (feel[PnordeFeel::roll] / 100.0) * signedUnit() : 1.0;
        const double gap = h.spreadScale > 0.0f
            ? std::min(room * 0.9 / std::max(1, count), p.strumMs * h.spreadScale * strumSpeed * strumBeatsPerMs * rollScale)
            : 0.0;
        const float lengthSlots = eachHitGated ? std::min(gate, h.lengthSlots > 0.0f ? h.lengthSlots : gate)
            : h.lengthSlots > 0.0f ? h.lengthSlots : (p.letRing ? 0.0f : gate * 0.92f);
        // v0.13.1 NOTE LENGTH: when does the next stroke come? (Not for NOTE REPEAT: there GATE decides.)
        const bool longer = noteLength > 0 && !eachHitGated && !oneShot && isLibrary(patternNow);
        const double nextStroke = longer ? slotTime(origin, slot, swing, slotIndex + (backwards ? slotsBack(p.score, -slotIndex, chordCount) : slotsToNext(p.score, slotIndex, chordCount))) : 0.0;
        double spread = 0.0;
        for (int i = 0; i < voices; ++i)
        {
            const int note = noteFor(chord.data(), chordCount, order[static_cast<size_t>(i)]);
            if (note < 0) continue;
            // Strings are not evenly spaced by a real hand; block chords get a
            // tiny bottom-up roll (fingers never land exactly together).
            if (i > 0) spread += aT > 0.0 ? gap * (1.0 + 0.3 * aT * signedUnit())
                                          + (strummed ? 0.0 : unit() * aT * 4.0 * strumBeatsPerMs) : gap;
            const double arrives = at + handDelay + grooveDelay + spread + h.offsetOf(order[static_cast<size_t>(i)]) * slot;   // v0.9.8 hand offset
            if (arrives >= endPpq - 1.0e-9) break;
            bool pushedOn = false;
            float taper = h.spreadScale > 0.0f ? 1.0f - 0.025f * static_cast<float>(i) : 1.0f;
            // v0.9.7 STROKE SHAPE: the first strings struck land hardest, the end of the stroke thins out.
            if (feel[PnordeFeel::shape] >= 0 && strummed)
            {
                const float sh = static_cast<float>(feel[PnordeFeel::shape]) / 100.0f;
                const float along = voices > 1 ? static_cast<float>(i) / static_cast<float>(voices - 1) : 0.0f;
                taper = (1.0f + 0.14f * sh) - 0.30f * sh * along;
                if (h.descending) taper *= 1.0f - 0.06f * sh;
            }
            const double each = aV > 0.0 ? accent * (1.0 + 0.09 * aV * signedUnit()) : accent;   // v0.9.7 fix: GROOVE accents also at HUMAN 0
            const int voice = order[static_cast<size_t>(i)];
            // VOICE BALANCE: where this note sits in the chord (bass / inner / top).
            int rank = 0;
            for (int k = 0; k < chordCount; ++k) if (chord[static_cast<size_t>(k)] < note) ++rank;
            const double balanced = PnordeGroove::voiceBalance(note >= chord[static_cast<size_t>(chordCount - 1)] ? chordCount - 1 : rank, chordCount, balance);
            const int velocity = std::clamp(static_cast<int>(std::lround(baseVelocity * h.velocity * h.velocityOf(voice) * taper * each * balanced)), 1, 127);
            const float ownLength = h.lengthOf(voice);
            const float thisLength = ownLength > 0.0f ? (eachHitGated ? std::min(gate, ownLength) : ownLength) : lengthSlots;
            std::uint32_t generation = ++noteGeneration[static_cast<size_t>(note)];
            // v0.12.0 ROPE: the first time this note is struck it arrives from its old place.
            double t = arrives;
            if (const int from = rank < chordCount && chord[static_cast<size_t>(rank)] == note ? rope[static_cast<size_t>(rank)] : 0; from != 0)
            {
                rope[static_cast<size_t>(rank)] = 0;
                const double length = std::min(slideMs(from) * strumBeatsPerMs, 0.5 * (endPpq - arrives));
                if (noteBends)
                {
                    push({ arrives, false, noteSlideCode + note, 8192 + from * 64, 0 });
                    for (int k = 1; k <= 8; ++k)
                        push({ arrives + length * k / 8.0, false, noteSlideCode + note, 8192 + static_cast<int>(std::lround(from * 64 * (1.0 - k / 8.0))), 0 });
                    push({ t, true, note, velocity, generation });
                    pushedOn = true;
                }
                else
                {   // One bend for the whole channel cannot move a single note: play up to four notes on the way.
                    const int ways = std::min(4, std::abs(from));
                    const double each1 = std::min(length, 110.0 * strumBeatsPerMs) / ways;
                    for (int k = 0; k < ways; ++k)
                    {
                        const int way = note + static_cast<int>(std::lround(from * (1.0 - static_cast<double>(k) / ways)));
                        bool taken = way < 0 || way > 127;
                        for (int c = 0; c < chordCount; ++c) taken |= chord[static_cast<size_t>(c)] == way;
                        if (taken) continue;          // another voice of the chord sounds there
                        const std::uint32_t g = ++noteGeneration[static_cast<size_t>(way)];
                        push({ arrives + each1 * k, true, way, std::clamp(static_cast<int>(std::lround(velocity * (0.6 + 0.08 * k))), 1, 127), g });
                        push({ arrives + each1 * (k + 1), false, way, 0, g });
                    }
                    t = arrives + each1 * ways;
                }
            }
            if (pushedOn) {}
            else if (gap <= 0.0 && t <= at && handDelay <= 0.0 && grooveDelay <= 0.0)
            {   // immediate
                if (isSounding(note)) { emit(t, false, note, 0); setSounding(note, false); }
                emit(t, true, note, velocity);
                setSounding(note, true);
            }
            else push({ t, true, note, velocity, generation });
            if (thisLength > 0.0f)
            {
                // Staccato varies a little hit to hit; up-strokes are shorter.
                const double vary = aT > 0.0 ? (1.0 + 0.15 * aT * signedUnit()) * (h.descending ? 1.0 - 0.12 * aT : 1.0) : 1.0;
                const double written = slot * thisLength;
                double length = written * vary;
                if (longer)
                {   // never shorter than written, and never into the next stroke
                    const double toNext = nextStroke - t;
                    length = std::max(length, std::min(toNext, strokeBeats(written, toNext, h.muted, noteLength) * vary));
                }
                const double rings = t + std::max(shortestBeats * 0.5, length), off = std::min(endPpq, rings);
                push({ off, false, note, 0, generation, longer ? rings : 0.0 });
            }
            // Poly aftertouch: the note swells after the attack (keys / pads).
            if (polyPressure && (thisLength <= 0.0f || thisLength >= 1.0f))
            {
                const int pressure = std::clamp(static_cast<int>(std::lround(velocity * (0.45 + 0.25 * unit()))), 1, 127);
                const double at2 = t + slot * (0.3 + 0.2 * unit());
                if (at2 < endPpq - 1.0e-9) push({ at2, false, polyPressureCode + note, pressure, generation });
            }
        }
    }
};

// ===========================================================================
// NOTE REPEAT ("ratchets"): N even hits inside one SEQ step.
// ===========================================================================
// value: the lane's 0..16 cell value; 0 or 1 = a single hit.
// Returns how many hits really fit, so no hit is shorter than a 1/64 note.
inline int repeatHits(int value, double stepBeats) noexcept
{
    const int wanted = std::clamp(value, 1, 16);
    return limitedSlots(stepBeats, wanted);
}
}
