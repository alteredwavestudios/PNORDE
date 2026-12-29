// ============================================================================
// PnordeSafeCC.h - which controller numbers a CC MACRO may use
// ============================================================================
// WHAT IT DOES
//   Only numbers that the MIDI standard leaves free ("undefined"): 3, 9, 14, 15, 20 to 31, 85 to 87, 89, 90 and
//   102 to 119 (v0.23.0; before that only 20 to 31). All others already mean something: volume, pan, sustain, bank
//   select, the numbers that set up a synth (6, 38, 98 to 101), and 120 to 127, which silence or reset it.
//   The list: https://midi.org/midi-1-0-control-change-messages
// WHO USES IT
//   the engine, and the list of numbers in the header of a MACRO lane.
// HOW TO CHANGE IT
//   `numbers` is the list in the order the user sees it: the usual ones first.
// BE CAREFUL
//   v0.23.1: a NEW PNORDE starts at CC 102. Many synths come with their own links for 20 to 31, and Ableton Live 12.4.17
//   can crash when a clip moves the knobs of a plug-in through such a link while a set loads. A song keeps the numbers
//   it was saved with; one from before the numbers were saved gets those of that time (`older`).
//   A wrong number can silence or reset a synth. Never take a number away: songs may use it. An older PNORDE does not know
//   the new numbers and sends CC 20 instead.
//   The lanes MOD WHEEL, EXPRESSION, PAN ... have fixed numbers of their own (PnordeLane.h).
// ============================================================================
#pragma once

struct PnordeSafeCC final
{
    static constexpr int numbers[] { 102, 103, 104, 105, 106, 107, 108, 109, 110, 111, 112, 113, 114, 115, 116, 117, 118, 119,
        20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31,
        14, 15, 85, 86, 87, 89, 90, 3, 9 };
    static constexpr int first = 102;             // the MACRO lanes of a new PNORDE: 102, 103 ... 109
    static constexpr int older = 20;              // the same up to v0.23.0
    static constexpr int fallback = 20;           // instead of a number that is not allowed
    static constexpr bool allowed(int number) noexcept
    {
        for (int n : numbers) if (n == number) return true;
        return false;
    }
    static constexpr int sanitise(int number) noexcept { return allowed(number) ? number : fallback; }
};
