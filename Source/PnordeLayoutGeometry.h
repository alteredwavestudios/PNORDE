// ============================================================================
// PnordeLayoutGeometry.h - where the parts of the header and the lanes sit (v0.7.8)
// ============================================================================
// WHAT IT DOES
// PNORDE v0.7.8: one JUCE-free layout system for the editor chrome.
//
// Design rules (checked by tests/test_v0708_layout.cpp at every supported size):
//   * One outer margin M for header, lane panels and footer. Nothing touches
//     the window edge.
//   * Spacing comes from a 4 px scale: 4 (inside a control group), 8/12
//     (between controls), 16/24 (between clusters).
//   * Controls never overlap. When the single-row header does not fit, the
//     header switches to a two-row COMPACT layout whose captions sit inline
//     (left of their control) instead of being squeezed above it.
//   * Both header rows and the footer's right-hand items share one right edge
//     (w - M), so the chrome lines up.
//
// WHO USES IT
//   PluginEditor.cpp: painting, the mouse and resized() all ask here, so they always agree. The bottom row: PnordeFooterGeometry.h.
// HOW TO CHANGE IT
//   Change the numbers in header(), then run PnordeV0708LayoutTests. It tries every size of the window.
// ============================================================================
#pragma once
#include <algorithm>
#include <cmath>

namespace PnordeLayout {

struct Rect
{
    int x = 0, y = 0, w = 0, h = 0;
    constexpr int right() const noexcept { return x + w; }
    constexpr int bottom() const noexcept { return y + h; }
    constexpr bool intersects(const Rect& o) const noexcept
    { return x < o.right() && o.x < right() && y < o.bottom() && o.y < bottom(); }
    constexpr bool empty() const noexcept { return w <= 0 || h <= 0; }
};

inline int px(float v) noexcept { return static_cast<int>(std::lround(v)); }

// Supported editor size. v0.7.8 raises the minimum width from 800 to 960:
// below that the header and a 16-step grid cannot both be legible.
constexpr int minWidth = 960, minHeight = 760, maxWidth = 2800, maxHeight = 1620;

// Outer margin: ~2% of the width, 20..40 px.
inline int margin(int w) noexcept { return std::clamp(px(w * 0.02f), 20, 40); }

constexpr int clusterGap = 24;   // between header clusters
constexpr int controlGap = 8;    // between neighbouring controls
constexpr int tightGap   = 4;    // inside one control group / caption to control

// ---- Lane work area -------------------------------------------------------
// The lane grid reserves 454 px for labels, page buttons and the clock /
// timing dials (see PolyrhythmMIDIEditor::stepStride). The lane PANEL spans
// [workLeft + 15, workLeft + workWidth - 5]; it is centred and kept >= M from
// both window edges.
constexpr float laneChrome = 454.0f;
constexpr float minStride = 9.0f, maxStride = 60.0f;

inline float stepStride(int w, int visibleSteps) noexcept
{
    const float available = static_cast<float>(w) + 20.0f
                          - 2.0f * static_cast<float>(margin(w)) - laneChrome;
    return std::clamp(std::max(0.0f, available) / static_cast<float>(std::max(1, visibleSteps)),
                      minStride, maxStride);
}
inline float workWidth(int w, int visibleSteps) noexcept
{ return laneChrome + stepStride(w, visibleSteps) * static_cast<float>(visibleSteps); }
inline float workLeft(int w, int visibleSteps) noexcept
{
    // Centre the visible PANEL (which is inset 15 px left, 5 px right).
    return std::max(static_cast<float>(margin(w)) - 15.0f,
                    (static_cast<float>(w) - workWidth(w, visibleSteps) - 10.0f) * 0.5f);
}

// ---- Header ---------------------------------------------------------------
struct Header
{
    bool compact = false;
    Rect identity, status;
    Rect rev, undo, redo;
    Rect programs[4];
    Rect drag;                            // v0.9.9 DRAG SEQUENCE (row B, under UNDO / REDO)
    Rect globals[4], globalCaptions[4];   // octave, key, scale, clock
    Rect utility[4], utilityCaptions[4];  // bend, manual, bpm, add lane
};

inline Header header(int w, int h) noexcept
{
    Header o;
    const int M = margin(w);
    o.identity = {M, px(h * 0.010f), 222, px(h * 0.087f)};
    // Host status lives inside the identity block (bottom right), so it can
    // never collide with header captions at any width.
    o.status = {o.identity.right() - 96, px(h * 0.083f), 88, std::max(10, px(h * 0.014f))};

    // Session cluster: REV + history on row A, quick programs on row B.
    const int sx = o.identity.right() + 16;
    const int rowAH = std::max(21, px(h * 0.026f));
    o.rev  = {sx, px(h * 0.019f), 93, rowAH};
    o.undo = {o.rev.right() + 6, o.rev.y, 43, rowAH};
    o.redo = {o.undo.right() + tightGap, o.rev.y, 43, rowAH};
    for (int i = 0; i < 4; ++i)
        o.programs[i] = {sx + i * 25, px(h * 0.055f), 23, std::max(19, px(h * 0.027f))};
    const int sessionRight = o.redo.right();
    o.drag = {o.programs[3].right() + 6, o.programs[0].y, sessionRight - (o.programs[3].right() + 6), o.programs[0].h};

    // ---- Single-row layout (captions above controls) ----
    static constexpr int utilW[4] {83, 65, 70, 105};
    const int utilY = px(h * 0.055f), utilH = px(h * 0.034f);
    const int capH = px(h * 0.020f);
    int x = w - M;
    for (int i = 3; i >= 0; --i)
    {
        x -= utilW[i];
        o.utility[i] = {x, utilY, utilW[i], utilH};
        o.utilityCaptions[i] = {x, utilY - capH - 2, utilW[i], capH};
        x -= controlGap;
    }
    static constexpr int globW[4] {112, 82, 145, 105};
    static constexpr int globGap = 10;
    int need = 3 * globGap;
    for (int v : globW) need += v;
    const int regionL = sessionRight + clusterGap;
    const int regionR = o.utility[0].x - clusterGap;
    if (regionR - regionL >= need)
    {
        // Spread up to 18% on wide screens; centre on the window when the
        // region allows it, otherwise centre inside the free region.
        const float spread = std::min(1.18f, static_cast<float>(regionR - regionL) / need);
        const int total = px(need * spread);
        const int extra = px((spread - 1.0f) * 40.0f);
        const int left = std::clamp((w - total) / 2, regionL, regionR - total);
        const int gy = px(h * 0.043f), gh = px(h * 0.057f);
        int gx = left;
        for (int i = 0; i < 4; ++i)
        {
            const int gw = std::min(globW[i] + extra, px(globW[i] * spread));
            o.globals[i] = {gx, gy, gw, gh};
            o.globalCaptions[i] = {gx, gy - capH - px(h * 0.006f), gw, capH};
            gx += px((globW[i] + globGap) * spread);
        }
        return o;
    }

    // ---- Compact two-row layout (inline captions) ----
    o.compact = true;
    const int rowH = std::max(22, px(h * 0.030f));
    const int row1 = px(h * 0.014f);
    // Row 1: [BEND][combo] [MANUAL] [BPM][input] [+ ADD LANE], right aligned.
    struct Item { int caption, control; };
    static constexpr Item util[4] {{34, 70}, {0, 76}, {28, 58}, {0, 96}};
    x = w - M;
    for (int i = 3; i >= 0; --i)
    {
        x -= util[i].control;
        o.utility[i] = {x, row1, util[i].control, rowH};
        if (util[i].caption > 0)
        {
            x -= tightGap + util[i].caption;
            o.utilityCaptions[i] = {x, row1, util[i].caption, rowH};
        }
        else o.utilityCaptions[i] = {};
        x -= 12;
    }
    // Row 2: [OCT][dial] [KEY][dial] [SCALE][dial] [CLOCK][dial], right aligned.
    const int row2H = std::max(26, px(h * 0.040f));
    const int row2 = std::max(row1 + rowH + 6, px(h * 0.097f) - row2H);
    static constexpr Item glob[4] {{26, 60}, {26, 58}, {38, 110}, {40, 66}};
    x = w - M;
    for (int i = 3; i >= 0; --i)
    {
        x -= glob[i].control;
        o.globals[i] = {x, row2, glob[i].control, row2H};
        x -= tightGap + glob[i].caption;
        o.globalCaptions[i] = {x, row2, glob[i].caption, row2H};
        x -= 12;
    }
    return o;
}

} // namespace PnordeLayout
