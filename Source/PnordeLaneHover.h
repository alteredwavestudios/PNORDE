// ============================================================================
// PnordeLaneHover.h - how a lane slowly lights up under the mouse
// ============================================================================
// WHAT IT DOES
//   advance() moves a number between 0 (dark) and 1 (lit) towards where the mouse is. ease() makes it start and stop softly.
// WHO USES IT
//   PluginEditor.cpp, for the lanes.
// HOW TO CHANGE IT
//   How fast: the times given to advance(). All other movement: PnordeMotion.h.
// ============================================================================
#pragma once
namespace PnordeLaneHover
{
constexpr float clamp01(float value) noexcept
{
    return value < 0.0f ? 0.0f : value > 1.0f ? 1.0f : value;
}

constexpr float ease(float progress) noexcept
{
    const float x = clamp01(progress);
    return x * x * (3.0f - 2.0f * x);
}

inline float advance(float progress, bool overLane, float elapsedSeconds) noexcept
{
    // Full fade takes 0.20 seconds; the function works in both directions.
    constexpr float fadeSeconds = 0.20f;
    const float delta = elapsedSeconds > 0.0f ? elapsedSeconds / fadeSeconds : 0.0f;
    return clamp01(progress + (overLane ? delta : -delta));
}
} // namespace PnordeLaneHover
