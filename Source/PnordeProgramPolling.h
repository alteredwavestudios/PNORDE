// ============================================================================
// PnordeProgramPolling.h - how often waiting program changes are looked for
// ============================================================================
// WHAT IT DOES
//   The audio thread may not load a program itself. It leaves a note, and a timer looks for
//   that note this many times per second.
// WHO USES IT
//   the timer of PluginProcessor.cpp.
// HOW TO CHANGE IT
//   rateHz. Higher is not automatically better: every look costs a little.
// Words and the big picture: docs/SOURCE_GUIDE.md
// ============================================================================

#pragma once

// PNORDE v0.6.26: EXPERIMENTAL faster checking of queued PROGRAM requests.
// This constant is used ONLY by the processor's JUCE message-thread timer.
//
// IMPORTANT DIFFERENCE:
// - PROGRAM lane and host automation: put a pending request in a mailbox;
//   this timer checks for it. 120 Hz = nominal 8.33 ms between checks.
// - Manual selection in PNORDE's interface: normally switches immediately
//   on the message thread, so this rate does NOT make manual clicks faster.
// - MIDI scheduling / Macro CC output / HPPD frame rate: unchanged.
//
// JUCE timers are *not* real-time clocks. When Ableton's UI is busy, a timer
// callback may arrive late. A faster timer also means more checks per second.
// We therefore TEST responsiveness and CPU usage rather than assuming it helps.
namespace PnordeProgramPolling
{
    constexpr int rateHz = 120; // Stage 5 used 60 Hz.
    static_assert(rateHz > 0 && rateHz <= 120,
                  "Do not raise the message-thread polling rate without profiling");
}
