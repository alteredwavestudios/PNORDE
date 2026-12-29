// ============================================================================
// PnordeUIViewport.h - how many steps are shown at once
// ============================================================================
// WHAT IT DOES
//   The < Q 16 > control in the footer: 4 to 32 columns, and which page is shown after an undo.
// WHO USES IT
//   PluginEditor.cpp.
// HOW TO CHANGE IT
//   minimumColumns, maximumColumns and columnIncrement.
// BE CAREFUL
//   this only changes the view, never the length of a lane.
// Words and the big picture: docs/SOURCE_GUIDE.md
// ============================================================================

#pragma once
// Pure (JUCE-free) view-position rules for restoring an editor after Undo.
// A "page" is the group of step cells currently visible in a lane.
// Musical note values are never modified by these helpers.
#include <cmath>

namespace PnordeUIViewport
{
// A VIEWPORT changes how many steps are shown/edited, not how many steps
// exist in memory or how quickly Ableton plays them. The arrows choose in
// groups of four, allowing 4, 8, 12, 16, 20, 24, 28 or 32 columns.
constexpr int minimumColumns = 4;
constexpr int maximumColumns = 32;
constexpr int columnIncrement = 4;

constexpr int clampedColumns(int requested) noexcept
{
    const int bounded = requested < minimumColumns ? minimumColumns
        : (requested > maximumColumns ? maximumColumns : requested);
    return (bounded / columnIncrement) * columnIncrement;
}
constexpr int changedColumns(int current, int direction) noexcept
{
    return clampedColumns(current + (direction > 0 ? columnIncrement
        : direction < 0 ? -columnIncrement : 0));
}
constexpr int pageForFirstStep(int firstStep, int length, int columns) noexcept
{
    if (length < 1 || columns < 1) return 0;
    const int lastPage = (length - 1) / columns;
    const int desired = firstStep < 0 ? 0 : firstStep / columns;
    return desired > lastPage ? lastPage : desired;
}
constexpr int clampedPage(int requestedPage, int length, int columns) noexcept
{
    if (length < 1 || columns < 1) return 0; // Defensive against bad inputs.
    const int lastPage = (length - 1) / columns;
    return requestedPage < 0 ? 0 : (requestedPage > lastPage ? lastPage : requestedPage);
}

inline float clampedScroll(float requestedPixels, float maxPixels) noexcept
{
    // Avoid sending NaN/Infinity into JUCE's integer pixel positioning.
    if (!std::isfinite(requestedPixels) || !std::isfinite(maxPixels) || maxPixels <= 0.0f)
        return 0.0f;
    return requestedPixels < 0.0f ? 0.0f
        : (requestedPixels > maxPixels ? maxPixels : requestedPixels);
}
}
