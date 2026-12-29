// ============================================================================
// PnordeCompositionApply.h - PITCH ONLY: new notes for an old lane
// ============================================================================
// WHAT IT DOES
//   pitchOnly() writes a new melody into the PITCH lane and leaves its length alone. A melody of 4 steps in a lane of 32 steps is
//   repeated eight times.
// WHO USES IT
//   APPLY in PluginEditor.cpp.
// BE CAREFUL
//   It gets nothing but the PITCH lane, so it cannot change another lane by mistake.
// ============================================================================
#pragma once
#include "PnordeCompositionEngine.h"
#include <algorithm>

namespace PnordeCompositionApply
{
// The callback receives (stepIndex, pitchInTenthsOfASemitone).
// This function does NOT change scale/key, rhythm/gates, OCTAVE, or timing.
template<class WritePitch>
void pitchOnly(const PnordeCompositionEngine::Phrase& phrase,
               int existingPitchLaneLength, WritePitch&& write)
{
    if (phrase.length <= 0 || existingPitchLaneLength <= 0) return;
    const int motifLength = std::min(PnordeCompositionEngine::maxSteps, phrase.length);
    const int destinationLength = std::min(PnordeCompositionEngine::maxSteps,
                                           existingPitchLaneLength);
    for (int step = 0; step < destinationLength; ++step)
        write(step, phrase.pitch[static_cast<std::size_t>(step % motifLength)]);
}
}
