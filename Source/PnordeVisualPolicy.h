// ============================================================================
// PnordeVisualPolicy.h - shared lane contrast policy (no JUCE dependency)
// ============================================================================
// WHAT IT DOES
// All lanes, including PROGRAM and CHORD, use the SAME brightness decision.
// A light theme with HPPD/DARKNESS enabled IS a dark display surface even
// though its unmodified paper colour is light. Never base foreground contrast
// on the paper colour alone.
//
// WHO USES IT
//   Everything in PluginEditor.cpp that chooses between light and dark letters on a lane.
// ============================================================================
#pragma once
#include <algorithm>

namespace PnordeVisualPolicy
{
inline float darkness(float amount, bool enabled) noexcept
{
    return enabled ? std::clamp(amount / 100.0f, 0.0f, 1.0f) : 0.0f;
}
inline float emission(float paperBrightness, float darknessFraction) noexcept
{
    const float intrinsic = paperBrightness < 0.5f ? 1.0f : 0.0f;
    return std::max(intrinsic, std::clamp(darknessFraction / 0.55f, 0.0f, 1.0f));
}
inline bool highContrastLightText(float paperBrightness, float darknessFraction) noexcept
{
    return emission(paperBrightness, darknessFraction) > 0.35f;
}
inline float relightOpacity(float darknessFraction) noexcept
{
    // The more an HPPD dimmer hides the base grid, the more we restore in the
    // shared emission pass. No effect when experimental darkness is disabled.
    return std::clamp(darknessFraction * 0.85f, 0.0f, 0.85f);
}
}
