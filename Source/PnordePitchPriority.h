// ============================================================================
// PnordePitchPriority.h - who plays when a step of PITCH is switched off (v0.7.3)
// ============================================================================
// WHAT IT DOES
//   SEQ says "play". But when PITCH is off on this step, which note?
//     1. the chord of the CHORD lane, if there is one
//     2. else the last note that played
//     3. else nothing
// WHO USES IT
//   PluginProcessor.cpp, for every step.
// BE CAREFUL
//   It never changes a chord. Runs on the audio thread: no memory, no locks, no files.
// ============================================================================
#pragma once
namespace PnordePitchPriority
{
enum class Trigger { pitch, chord, repeat, silence };
constexpr Trigger choose(bool pitchEnabled, bool chordAvailable,
                         bool chordPriority, bool previousPitchAvailable) noexcept
{
    if (chordAvailable && (chordPriority || !pitchEnabled)) return Trigger::chord;
    if (pitchEnabled) return Trigger::pitch;
    return previousPitchAvailable ? Trigger::repeat : Trigger::silence;
}
}
