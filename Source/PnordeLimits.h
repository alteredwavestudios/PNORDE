// ============================================================================
// PnordeLimits.h - v0.17.0 every value a song can hold, and how far it may go
// ============================================================================
// WHAT IT DOES
//   PNORDE trusts nothing it reads. A song, a preset or a Quick Program can be damaged, or made by somebody
//   who means harm. This file is the one list of everything that is saved: what kind of value it is, the
//   lowest and the highest one, and what to take when it cannot be read at all.
//
// WHO USES IT
//   PnordeSongGate.h     goes through a loaded song with this list, before anything is taken over
//   PluginProcessor      every set...() function keeps its value inside the same range
//   PluginEditor         the settings of this computer (PNORDE.settings)
//   tests/test_v1700_safety.cpp   opens songs with wrong values for every line of this list
//
// HOW TO CHANGE IT
//   A value may go further than today?  Raise `highest`. That is all: the set...() function, the loader and
//     the tests read it from here.
//   How far can it be raised?  Up to `room`. The song file has space for that (the test works it out), so
//     nothing has to be rebuilt. Only for more than `room` you have to look at PnordeStateLimits.h first.
//   A new saved value?  One line in rules(). Forget it, and the test names the missing one.
//
// BE CAREFUL
//   Never lower `highest` and never raise `lowest`: songs that use those values would change.
//   A list with numbered meanings (scales, genres, strums ...) only ever grows at the end.
// Words and the big picture: docs/SOURCE_GUIDE.md, "Safety".
// ============================================================================
#pragma once
#include <array>
#include <cstddef>

namespace PnordeLimits
{
// One range. `normal` is what a new song has, and what an unreadable value becomes.
struct Range
{
    int lowest, highest, normal, room;
    constexpr int keep(int v) const noexcept { return v < lowest ? lowest : v > highest ? highest : v; }
    constexpr bool holds(int v) const noexcept { return v >= lowest && v <= highest; }
};

// ---- how many ------------------------------------------------------------------
constexpr int steps = 128;                 // cells of a lane (PolyrhythmMIDIProcessor::maxSteps)
constexpr int stepsRoom = 1024;
constexpr int rows = 21;                   // lanes with a number of their own
constexpr int optionalRows = 14;           // the ones you add with + ADD LANE

// ---- ranges ----------------------------------------------------------------------
//                                             lowest highest normal  room
inline constexpr Range onOff                     {   0,    1,     0,     1 };
inline constexpr Range laneLength                {   1,  steps,  16, stepsRoom };
inline constexpr Range laneStart                 {   0,  steps - 1, 0, stepsRoom - 1 };   // also never behind the end of its lane
inline constexpr Range division                  {   0,   10,     2,    31 };             // 1/32 ... 32 bars
inline constexpr Range timing                    {   0,    2,     0,    15 };             // straight, triplet, dotted
inline constexpr Range swing                     {  50,   75,    50,   100 };             // 50 = straight
inline constexpr Range direction                 {   0,    3,     0,    15 };             // forward, backward, ping-pong, random
inline constexpr Range percent                   {   0,  100,     0,  1000 };
inline constexpr Range laneValue                 { -120, 128,     0, 16383 };             // 128: RATCHET hits (v0.23.0). every kind of lane narrows this down (setLaneValue)
inline constexpr Range pressureGlide             {  -1,  201,    -1,  1000 };
inline constexpr Range channel                   {   1,   16,     1,    16 };             // MIDI has no more
inline constexpr Range channelOrSame             {   0,   16,     0,    16 };             // 0 = the channel of the notes
inline constexpr Range velocity                  {   1,  127,    96,   127 };
inline constexpr Range chordVolume               {   0,  150,   100,  1000 };   // v0.20.0: PnordeChordVolume::highest
inline constexpr Range key                       {   0,   11,     0,    11 };
inline constexpr Range octave                    {  -3,    3,     0,     8 };
inline constexpr Range clock                     {   0,    4,     2,    15 };
inline constexpr Range bendRange                 {   0,    3,     2,    15 };
inline constexpr Range customLanes               {   0,    8,     0,    64 };
inline constexpr Range controller                {   0,  127,    20,   127 };             // PnordeSafeCC takes the dangerous ones out
inline constexpr Range macroType                 {   0,    6,     0,    31 };
inline constexpr Range cellRounds                {   0, 2302,     0, 65535 };   // PnordeRounds: how many rounds * 256 + one bit for each
inline constexpr Range stepNudge                 { -45,   45,     0,   100 };   // PnordeNudge: % of the way to the neighbour
inline constexpr Range laneKind                  {   0,    7,     0,    63 };
inline constexpr Range mutateRow                 {   0, rows - 1, 0,   255 };             // v0.25.0 the row of the MUTATE lane, 0 = there is none
inline constexpr Range mutateCell                {   0,  101,     0,  1000 };             // PnordeMutate: 0 to 100 %, 101 = RESTORE
inline constexpr Range mutateLanes               {   0, 0xDFFFFF, 3, 0x7FFFFFFF };        // one bit for each lane it changes
inline constexpr Range mutateSeed                {   1, 999999,   1, 99999999 };
inline constexpr Range ratchet                   {   0, 4095,     0, 0x7FFFFF };          // v0.22.0: PnordeRatchet::pack, 0 = the old NOTE REPEAT. v0.23.0: one bit more (UNLOCK)
inline constexpr Range program                   {   0,    3,     0,    15 };             // Quick Programs
inline constexpr Range programCell               {   0,    4,     0,    16 };             // 0 = nothing
inline constexpr Range dataVersion               {   1,   16,    13,   255 };
// chords and strums
inline constexpr Range chordSemitones            { -24,   24,     0,   127 };
inline constexpr Range chordOctaves              {  -4,    4,     0,    10 };
inline constexpr Range chordOptions              {   0,    3,     0,   255 };
inline constexpr Range chordFrom                 {   0, 0x1fff,   0, 65535 };             // v0.25.1 PnordeChordFollow: the scale it was written in
inline constexpr Range chordReverse              {   0,    2,     0,     7 };
inline constexpr Range strumFeel                 {  25,  300,   100,  1000 };
inline constexpr Range strumSwing                {   0,   75,     0,   100 };             // 0 = the pattern's own, else 50..75
inline constexpr Range strumLibrary              {   1,    2,     1,     9 };
inline constexpr Range strumCell                 {   0, 0x3FFF,   0, 0x7FFFFF };
inline constexpr Range playMode                  {   0,    1,     0,     7 };
inline constexpr Range bassCell                  {   0, 0x3FFFFFF, 0, 0x3FFFFFFF };       // PnordeBass::Cell, packed
inline constexpr Range bassLowest                {  12,   60,    28,   127 };             // the lowest note of the bass
inline constexpr Range bassPart                  {   0,    2,     0,     7 };             // everything, only the bass, all but the bass
inline constexpr Range renderLength              {   0, 1 << 20, 256, 1 << 24 };          // bars * 64 + beats
// how it looks
inline constexpr Range theme                     {   0,   15,     0,   255 };
inline constexpr Range darkness                  {   0,   75,     0,   100 };
inline constexpr Range vibesMode                 {   0,    8,     4,    63 };
inline constexpr Range vibesBleed                {   0,   50,    25,   100 };
inline constexpr Range vibesAmount               {   0,   40,    20,   100 };
inline constexpr Range picturesPerSecond         {   1,   60,    12,   240 };
inline constexpr Range columns                   {   4,   32,    16,   256 };
inline constexpr Range windowWidth               { 800, 2800,  1500, 32767 };
inline constexpr Range windowHeight              { 760, 1620,  1000, 32767 };
// The preferences on this computer (the PNORDE.settings file, not part of a song).
inline constexpr Range preferredWindow           {   1,    3,     1,    15 };
inline constexpr Range preferredTheme            {   1,   17,     1,   256 };             // 1 = PNORDE's own choice, then theme + 2
inline constexpr Range preferredVibes            {   1,    9,     5,    64 };             // vibesMode + 1
inline constexpr Range preferredCableChannel     {   0,   16,     0,    31 };             // PNORDE MIDI CABLE: 0 = the next free one
inline constexpr Range preferredMacroWay         {   1,    2,     1,     3 };             // a new MACRO lane goes to: 1 the synth, 2 the cable
inline constexpr Range preferredInstrument       {   0,    5,     0,    31 };
inline constexpr Range openedTools               {   0, 0xFFFF,   0, 0x7FFFFF };          // one bit per page of COMPOSITION
inline constexpr Range strumCardView             {   0,    3,     0,     7 };                 // v0.18.0: what the cards of the STRUM page show
inline constexpr Range interfaceSize             {   0,  150,     0,   400 };             // v0.19.0: percent, 0 = AUTO (PnordeInterfaceSize.h)
inline constexpr int mostFavouritesText = 1 << 18;                                        // letters in a list of favourites
inline constexpr Range outputMode                {   0,    2,     0,     7 };
inline constexpr Range bpm                       {  20,  300,   120,   999 };

// ---- the list ----------------------------------------------------------------------
enum Kind
{
    whole = 0,      // one whole number
    list,           // `most` whole numbers with commas between them
    text,           // letters, at most `most` of them
    letters,        // exactly `most` letters 0 or 1
    program_        // a whole Quick Program, written as letters
};
// '#' in a name stands for a number: 0 .. count-1, or first .. first+count-1.
struct Rule
{
    const char* name;
    Kind kind;
    Range range;
    int most, mostRoom;             // entries or letters: today, and the space there is
    int first = 0, count = 0;       // for names with '#'
};
constexpr Range none { 0, 0, 0, 0 };

inline const auto& rules()
{
    static constexpr std::array table {
        // what the song says about itself
        Rule { "PnordeStateSchema", whole, { 1, 9999, 1, 999999 }, 1, 1 },
        Rule { "PnordeSavedBuild", whole, { 1, 999999, 1, 99999999 }, 1, 1 },
        Rule { "PnordeSavedPluginVersion", text, none, 24, 64 },
        Rule { "NovaLaneDataVersion", whole, dataVersion, 1, 1 },
        // SEQ
        Rule { "NovaPattern", letters, onOff, 256, 2048 },
        Rule { "NovaSequenceLength", whole, laneLength, 1, 1 },
        Rule { "NovaClockDivision", whole, division, 1, 1 },
        Rule { "NovaLane0Direction", whole, direction, 1, 1 },
        Rule { "PnordePitchCellEnabled", letters, onOff, steps, stepsRoom },
        Rule { "PnordePitchAnchorLow", whole, onOff, 1, 1 },
        // every lane
        Rule { "NovaLane#Length", whole, laneLength, 1, 1, 1, rows - 1 },
        Rule { "NovaLane#Division", whole, division, 1, 1, 1, rows - 1 },
        Rule { "NovaLane#Timing", whole, timing, 1, 1, 1, rows - 1 },
        Rule { "NovaLane#Direction", whole, direction, 1, 1, 1, rows - 1 },
        Rule { "NovaLane#Values", list, laneValue, steps, stepsRoom, 1, rows - 1 },
        Rule { "PnordeLaneName#", text, none, 64, 256, 0, rows },
        Rule { "PnordeLaneStart#", whole, laneStart, 1, 1, 0, rows },
        Rule { "PnordeLaneRotation#", whole, laneStart, 1, 1, 0, rows },
        Rule { "PnordeProbability#", list, { 0, 100, 100, 1000 }, steps, stepsRoom, 0, rows + 3 },         // v0.25.2: the last two are CHORD and STRUM
        Rule { "PnordeRounds#", list, cellRounds, steps, stepsRoom, 0, rows + 3 },
        Rule { "PnordeStepNudge", list, stepNudge, steps, stepsRoom },
        Rule { "PnordeAftertouchGlide", list, pressureGlide, steps, stepsRoom },
        Rule { "PnordeAftertouchGlideUnits", whole, { 0, 1, 1, 7 }, 1, 1 },
        Rule { "PnordeVibratoDepth", list, percent, steps, stepsRoom },
        // the lanes you add
        Rule { "NovaCustomCCCount", whole, customLanes, 1, 1 },
        Rule { "PnordeChannelLaneEnabled", whole, onOff, 1, 1 },
        Rule { "PnordeDedicated#", whole, onOff, 1, 1, 15, 5 },
        Rule { "PnordeOptionalType#", whole, laneKind, 1, 1, 0, optionalRows },
        Rule { "NovaCustomCC#", whole, controller, 1, 1, 0, optionalRows },
        Rule { "NovaCustomCCLabel#", text, none, 64, 256, 0, optionalRows },
        Rule { "PnordeMacroType#", whole, macroType, 1, 1, 0, optionalRows },
        Rule { "PnordeMacroChannel#", whole, channelOrSame, 1, 1, 0, optionalRows },
        Rule { "NovaCCGlidePercent#", list, percent, steps, stepsRoom, 0, optionalRows },
        Rule { "NovaCCTransition#", list, { 0, 125, 0, 1000 }, steps, stepsRoom, 0, optionalRows },     // before v0.5.5
        Rule { "PnordeOptionalGlide#", list, percent, steps, stepsRoom, 0, optionalRows },
        Rule { "PnordeRatchet", whole, ratchet, 1, 1 },
        Rule { "PnordeRatchetCells", text, none, 4096, 32768 },
        Rule { "PnordeLaneBegins", list, laneStart, rows + 2, 256 },
        Rule { "PnordeMutateRow", whole, mutateRow, 1, 1 },
        Rule { "PnordeMutateCells", list, mutateCell, steps, stepsRoom },
        Rule { "PnordeMutateLanes", whole, mutateLanes, 1, 1 },
        Rule { "PnordeMutateSeed", whole, mutateSeed, 1, 1 },
        Rule { "PnordeMutateNow", text, none, 40000, 65536 },
        // PROGRAM lane and Quick Programs
        Rule { "PnordeProgramLaneEnabled", whole, onOff, 1, 1 },
        Rule { "PnordeProgramLaneAutoArmed", whole, onOff, 1, 1 },
        Rule { "PnordeProgramLaneLength", whole, laneLength, 1, 1 },
        Rule { "PnordeProgramLaneDivision", whole, division, 1, 1 },
        Rule { "PnordeProgramLaneTiming", whole, timing, 1, 1 },
        Rule { "PnordeProgramLaneStart", whole, laneStart, 1, 1 },
        Rule { "PnordeProgramLaneRotation", whole, laneStart, 1, 1 },
        Rule { "PnordeProgramLaneValues", list, programCell, steps, stepsRoom },
        Rule { "PnordeProgramSelected", whole, program, 1, 1 },
        Rule { "PnordeProgramSlot#", program_, none, 0, 0, 0, 4 },
        Rule { "pn_program_slot", whole, program, 1, 1 },
        // CHORD lane
        Rule { "PnordeChordLaneShown", whole, { 0, 1, 1, 1 }, 1, 1 },
        Rule { "PnordeChordNotes", text, none, 65536, 65536 },
        Rule { "PnordeChordLaneLength", whole, laneLength, 1, 1 },
        Rule { "PnordeChordLaneDivision", whole, division, 1, 1 },
        Rule { "PnordeChordLaneTiming", whole, timing, 1, 1 },
        Rule { "PnordeChordLaneStart", whole, laneStart, 1, 1 },
        Rule { "PnordeChordPriority", whole, { 0, 1, 1, 7 }, 1, 1 },
        Rule { "PnordeChordSemitones", list, chordSemitones, steps, stepsRoom },
        Rule { "PnordeChordOctaves", list, chordOctaves, steps, stepsRoom },
        Rule { "PnordeChordOptions", list, chordOptions, steps, stepsRoom },
        Rule { "PnordeChordMoveOctave", list, onOff, steps, stepsRoom },
        Rule { "PnordeChordRecordedKeys", list, key, steps, stepsRoom },
        Rule { "PnordeChordMatch", whole, onOff, 1, 1 },                                                // v0.25.1: PnordeChordFollow.h
        Rule { "PnordeChordExceptions", list, onOff, steps, stepsRoom },
        Rule { "PnordeChordFrom", list, chordFrom, steps, stepsRoom },
        Rule { "PnordeChordMatchFrom", list, chordFrom, steps, stepsRoom },
        Rule { "PnordeChordBuilderRecipes", list, { 0, 999999999, 0, 999999999 }, steps, stepsRoom },
        Rule { "PnordeChordSlides", text, none, 8192, 32768 },
        Rule { "PnordeChordDirection", whole, direction, 1, 1 },
        Rule { "PnordeChordReverse", whole, chordReverse, 1, 1 },
        Rule { "PnordeChordPlay", whole, playMode, 1, 1 },
        Rule { "PnordeChordChannel", whole, channelOrSame, 1, 1 },
        Rule { "PnordeChordVelocity", whole, velocity, 1, 1 },
        Rule { "PnordeChordVolume", whole, chordVolume, 1, 1 },
        Rule { "PnordeChordMonitor", whole, { 0, 1, 1, 1 }, 1, 1 },
        // STRUM lane
        Rule { "PnordeStrumShown", whole, onOff, 1, 1 },
        Rule { "PnordeStrumLinked", whole, { 0, 1, 1, 1 }, 1, 1 },
        Rule { "PnordeStrumLength", whole, laneLength, 1, 1 },
        Rule { "PnordeStrumDivision", whole, division, 1, 1 },
        Rule { "PnordeStrumTiming", whole, timing, 1, 1 },
        Rule { "PnordeStrumStart", whole, laneStart, 1, 1 },
        Rule { "PnordeStrumDirection", whole, direction, 1, 1 },
        Rule { "PnordeStrumBackwards", whole, { 0, 2, 0, 7 }, 1, 1 },
        Rule { "PnordeStrumFeel", whole, strumFeel, 1, 1 },
        Rule { "PnordeStrumLibrary", whole, strumLibrary, 1, 1 },
        Rule { "PnordeStrumLock", whole, onOff, 1, 1 },
        Rule { "PnordeStrumSwing", whole, strumSwing, 1, 1 },
        Rule { "PnordeStrumHumanise", whole, percent, 1, 1 },
        Rule { "PnordeStrumNoteLength", whole, percent, 1, 1 },
        Rule { "PnordeStrumGroove", whole, { 0, 255, 0, 255 }, 1, 1 },                                 // the loader knows how many there are
        Rule { "PnordeStrumGrooveDepth", whole, { 0, 100, 70, 1000 }, 1, 1 },
        Rule { "PnordeStrumMeter", whole, { 0, 63, 0, 255 }, 1, 1 },                                   // PnordeMeter::clampIndex
        Rule { "PnordeStrumSlides", whole, onOff, 1, 1 },
        Rule { "PnordeStrumSteps", list, strumCell, steps, stepsRoom },
        Rule { "PnordeStrumStepsNew", list, strumCell, steps, stepsRoom },
        Rule { "PnordeVoiceBalance", whole, percent, 1, 1 },
        Rule { "PnordeHumanFeel", text, none, 200, 1000 },
        Rule { "PnordeStringSetup", text, none, 200, 1000 },
        Rule { "PnordeMyStrums", text, none, 65536, 65536 },
        Rule { "PnordeSongStrums", text, none, 65536, 65536 },
        // BASS (v0.17.0)
        Rule { "PnordeBassOn", whole, onOff, 1, 1 },
        Rule { "PnordeBassCells", list, bassCell, steps, stepsRoom },
        Rule { "PnordeBassLength", whole, laneLength, 1, 1 },
        Rule { "PnordeBassDivision", whole, division, 1, 1 },
        Rule { "PnordeBassTiming", whole, timing, 1, 1 },
        Rule { "PnordeBassSwing", whole, swing, 1, 1 },
        Rule { "PnordeBassChannel", whole, channelOrSame, 1, 1 },
        Rule { "PnordeBassLowest", whole, bassLowest, 1, 1 },
        Rule { "PnordeBassMemory", text, none, 4096, 16384 },
        Rule { "PnordeBassPart", whole, bassPart, 1, 1 },
        // the windows remember
        Rule { "PnordeCompositionMemory", text, none, 16384, 65536 },
        Rule { "PnordeRhythmMemory", text, none, 16384, 65536 },
        Rule { "PnordeRenderLength", whole, renderLength, 1, 1 },
        // the whole instrument
        Rule { "NovaKey", whole, key, 1, 1 },
        Rule { "NovaScale", whole, { 0, 999, 1, 9999 }, 1, 1 },                                        // PnordeTunings knows how many there are
        Rule { "NovaGlobalClock", whole, clock, 1, 1 },
        Rule { "NovaBendRange", whole, bendRange, 1, 1 },
        Rule { "PnordeGlobalOctave", whole, octave, 1, 1 },
        Rule { "PnordeOctaveV2Used", whole, onOff, 1, 1 },
        Rule { "PnordeDefaultMidiChannel", whole, channel, 1, 1 },
        Rule { "PnordeMicroMode", whole, outputMode, 1, 1 },
        Rule { "PnordePolyPressure", whole, onOff, 1, 1 },
        Rule { "PnordeKeysThru", whole, onOff, 1, 1 },
        Rule { "PnordeKeysStrum", whole, onOff, 1, 1 },
        Rule { "PnordeKeysMove", whole, { 0, 15, 0, 255 }, 1, 1 },                                    // v0.25.0: PnordeKeysMove::Settings::packed()
        Rule { "PnordeKeysChords", whole, onOff, 1, 1 },                                              // v0.25.1: THE CHORDS of KEYS: MOVE
        Rule { "PnordeResetOnStop", whole, { 0, 1, 1, 1 }, 1, 1 },
        Rule { "PnordePlayback", whole, { 0, 3, 0, 255 }, 1, 1 },                                     // v0.25.1: PnordeTransport::Switch
        // how it looks
        Rule { "PnordeTheme", whole, theme, 1, 1 },
        Rule { "PnordeDarknessPercent", whole, darkness, 1, 1 },
        Rule { "PnordeAnimations", whole, { 0, 1, 1, 1 }, 1, 1 },
        Rule { "PnordeScrollFades", whole, { 0, 1, 1, 1 }, 1, 1 },
        Rule { "PnordeTooltips", whole, { 0, 1, 1, 1 }, 1, 1 },
        Rule { "PnordeExperimentalLights", whole, { 0, 1, 1, 1 }, 1, 1 },
        Rule { "PnordeExperimentalReorder", whole, onOff, 1, 1 },
        Rule { "PnordeVisualGlowEnabled", whole, { 0, 1, 1, 1 }, 1, 1 },
        Rule { "PnordePsychedelicEnabled", whole, onOff, 1, 1 },
        Rule { "PnordePsychedelicIntensity", whole, vibesAmount, 1, 1 },
        Rule { "PnordeVibesBleed", whole, vibesBleed, 1, 1 },
        Rule { "PnordeVibesMode", whole, vibesMode, 1, 1 },
        Rule { "PnordeHypnosis", whole, { 0, 100, 100, 1000 }, 1, 1 },
        Rule { "PnordeHppdFps", whole, picturesPerSecond, 1, 1 },
        Rule { "PnordeHppdConfig", text, none, 4096, 16384 },
        Rule { "PnordeVisualOrder", text, none, 256, 4096 },
        Rule { "PnordeFullVisualOrder", text, none, 256, 4096 },
        Rule { "PnordeStripPlaces", list, { 0, rows + 1, 0, 9999 }, 3, 16 },                        // v0.25.2: STRUM below, BASS below, BASS first
        Rule { "PnordeVisibleColumns", whole, columns, 1, 1 },
        Rule { "NovaEditorWidth", whole, windowWidth, 1, 1 },
        Rule { "NovaEditorHeight", whole, windowHeight, 1, 1 },
    };
    return table;
}

// Which rule belongs to this name? nullptr = PNORDE does not know it (a later version may have written it).
inline const Rule* ruleFor(const char* name) noexcept
{
    for (const auto& r : rules())
    {
        const char* a = r.name;
        const char* b = name;
        while (*a != 0 && *a != '#' && *a == *b) { ++a; ++b; }
        if (*a == 0 && *b == 0) return &r;
        if (*a != '#' || *b < '0' || *b > '9') continue;
        int number = 0, digits = 0;
        const bool zeroFirst = *b == '0';
        while (*b >= '0' && *b <= '9' && ++digits < 4) number = number * 10 + (*b++ - '0');
        if ((zeroFirst && digits > 1) || number < r.first || number >= r.first + r.count) continue;
        ++a;
        while (*a != 0 && *a == *b) { ++a; ++b; }
        if (*a == 0 && *b == 0) return &r;
    }
    return nullptr;
}
}
