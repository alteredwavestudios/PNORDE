// ============================================================================
// PnordeLane.h - the kinds of optional lanes
// ============================================================================
// WHAT IT DOES
//   CC MACRO, MOD WHEEL, EXPRESSION, VIBRATO, PAN, SUSTAIN, MIDI CHANNEL, REPEAT: their
//   numbers, names and the MIDI controller each one sends.
// WHO USES IT
//   the engine (what to send) and the editor (what to draw).
// HOW TO CHANGE IT
//   a new kind goes at the END of enum Type, then the functions below need one line each.
// BE CAREFUL
//   the numbers are stored in songs. Never reorder them.
// Words and the big picture: docs/SOURCE_GUIDE.md
// ============================================================================

#pragma once

// ============================================================================
// BEGINNER'S TOUR: WHAT IS A "LANE TYPE"?
// ============================================================================
// PNORDE has several optional rows underneath its main sequencing controls.
// An optional row can behave as a custom CC Macro, a modulation wheel, a
// sustain pedal, and so on. The Type enumeration below gives each behaviour
// a READABLE NAME instead of scattering mysterious numbers throughout C++.
//
// `enum class` is a group of named integer constants. For example,
// Type::modWheel is the name for the role whose saved integer value is 1.
// `static constexpr` means the answer is known at compile time and does not
// depend on an instance of PnordeLane existing at runtime.
// `noexcept` promises this little mapping function cannot throw an exception.
//
// IMPORTANT: The integer values, row positions, and MIDI controller numbers
// form part of PNORDE's EXISTING behaviour. Do not renumber these casually:
// older Ableton projects rely on being able to recover the same lane roles.
// All lookups below are allocation-free, appropriate for the audio thread.
// ============================================================================
struct PnordeLane final
{
    enum class Type : int
    {
        ccMacro = 0,
        modWheel = 1,
        expression = 2,
        vibrato = 3,
        pan = 4,
        sustain = 5,
        midiChannel = 6,
        // v0.22.0: a new lane of this kind is a RATCHET (PnordeRatchet.h). In songs from before it is still:
        // v0.9.0: NOTE REPEAT - each cell (0..16) is how many evenly spaced
        // hits the note / chord gets inside its SEQ step ("ratchets").
        // Never shorter than a 1/64 note. Not a MIDI CC.
        noteRepeat = 7,
        // v0.25.0: MUTATE (PnordeMutate.h) changes other lanes and sends nothing itself. A song never names it as the kind
        // of a row: an older PNORDE would refuse the whole song. It has an entry of its own, "PnordeMutateRow".
        mutate = 8
    };
    static constexpr int typeCount = 9;        // ccMacro .. mutate
    static constexpr int savedTypeCount = 8;   // what a song may say about a row: ccMacro .. noteRepeat
    // Lanes whose cells hold 0..16 instead of 0..100 / 0..127.
    static constexpr bool sixteenStep(int kind) noexcept { return kind == 6 || kind == 7; }
    // Lanes that move no controller, so they have no glide either.
    static constexpr bool sendsNothing(int kind) noexcept { return sixteenStep(kind) || kind == 8; }

    // Physical optional rows 7..20. These are not MIDI note numbers; they are
    // positions in PNORDE's internal lane array. Existing saves use them.
    static constexpr int firstRow = 7;
    static constexpr int rowCount = 14;
    // At most one lane can own most dedicated roles, whereas multiple generic
    // Macro rows can be assigned different user-selected CC numbers.
    static constexpr bool unique(Type kind) noexcept { return kind != Type::ccMacro; }

    // Standard MIDI Control Change messages have a controller number (0..127)
    // and a value (0..127). The number identifies WHICH control is adjusted;
    // the value tells the receiving instrument HOW FAR to move that control.
    //
    // This function is the single source of truth for dedicated controller
    // numbers. Both the on-screen tooltip and the MIDI sending code use it.
    // -1 means there is no fixed controller for this role (e.g. CC Macro has
    // its own user-selected number, and MIDI Channel Select is not a CC).
    static constexpr int cc(Type kind) noexcept
    {
        switch (kind)
        {
            case Type::modWheel: return 1;
            case Type::expression: return 11;
            case Type::vibrato: return 76; // horizontal depth axis uses CC77
            case Type::pan: return 10;
            case Type::sustain: return 64;
            default: return -1;
        }
    }
    // The vibrato lane controls TWO axes; its second axis uses CC77.
    // Centralise this too, instead of hiding another number in the processor.
    static constexpr int vibratoDepthCC = 77;

    // `defaultType` answers: "which role should optional row N begin as?"
    // This is a DEFAULT, not a restriction: optional rows can be reassigned.
    // The fall-through default (CC Macro) is deliberate for rows 7..14.
    static constexpr Type defaultType(int row) noexcept
    {
        switch (row)
        {
            case 15: return Type::modWheel;
            case 16: return Type::expression;
            case 17: return Type::vibrato;
            case 18: return Type::pan;
            case 19: return Type::sustain;
            case 20: return Type::midiChannel;
            default: return Type::ccMacro;
        }
    }
    // Short human-readable names for menus / tooltips. `const char*` is a
    // pointer to fixed text stored in the program; nothing is allocated here.
    static const char* label(Type kind) noexcept
    {
        switch (kind)
        {
            case Type::modWheel: return "MOD WHEEL";
            case Type::expression: return "EXPRESSION PEDAL";
            case Type::vibrato: return "VIBRATO";
            case Type::pan: return "PAN";
            case Type::sustain: return "SUSTAIN PEDAL";
            case Type::midiChannel: return "MIDI CHANNEL SELECT";
            case Type::noteRepeat: return "NOTE REPEAT";
            case Type::mutate: return "MUTATE";
            default: return "CC MACRO";
        }
    }
};

// These assertions are checked when the C++ compiler builds PNORDE. They are
// also a safeguard against an accidental change to the historical MIDI map.
// If one fails, compilation stops before a broken plugin can be installed.
static_assert(PnordeLane::cc(PnordeLane::Type::modWheel) == 1, "Mod wheel is CC1");
static_assert(PnordeLane::cc(PnordeLane::Type::expression) == 11, "Expression is CC11");
static_assert(PnordeLane::cc(PnordeLane::Type::vibrato) == 76, "Vibrato speed is CC76");
static_assert(PnordeLane::vibratoDepthCC == 77, "Vibrato depth is CC77");
static_assert(PnordeLane::cc(PnordeLane::Type::pan) == 10, "Pan is CC10");
static_assert(PnordeLane::cc(PnordeLane::Type::sustain) == 64, "Sustain is CC64");
static_assert(PnordeLane::cc(PnordeLane::Type::ccMacro) == -1, "Macros choose their CC");
static_assert(PnordeLane::cc(PnordeLane::Type::midiChannel) == -1, "Channels aren't CC");
