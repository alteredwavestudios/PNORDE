// v0.7.8: header/footer/lane layout rules at every supported window size.
#include "PnordeLayoutGeometry.h"
#include "PnordeFooterGeometry.h"
#include <cstdlib>
#include <iostream>
#include <vector>
#include <cmath>

using PnordeLayout::Rect;

static int failures = 0;
static void fail(const char* what, int w, int h, int a = -1, int b = -1)
{
    if (++failures < 20)
        std::cerr << "FAIL " << what << " at " << w << "x" << h
                  << " (" << a << "," << b << ")\n";
}

int main()
{
    int checked = 0;
    for (int w = PnordeLayout::minWidth; w <= PnordeLayout::maxWidth; w += 20)
    for (int h : {760, 800, 900, 1080, 1300, 1620})
    {
        ++checked;
        const int M = PnordeLayout::margin(w);
        const auto H = PnordeLayout::header(w, h);
        std::vector<Rect> items { H.identity, H.rev, H.undo, H.redo };
        for (auto r : H.programs) items.push_back(r);
        items.push_back(H.drag);   // v0.9.9
        if (H.drag.w < 80) fail("drag handle too narrow", w, h);
        for (int i = 0; i < 4; ++i)
        {
            items.push_back(H.globals[i]);
            if (!H.globalCaptions[i].empty()) items.push_back(H.globalCaptions[i]);
            items.push_back(H.utility[i]);
            if (!H.utilityCaptions[i].empty()) items.push_back(H.utilityCaptions[i]);
        }
        const int headerBottom = static_cast<int>(h * 0.105f);
        for (std::size_t i = 0; i < items.size(); ++i)
        {
            const auto& r = items[i];
            if (r.x < M || r.right() > w - M) fail("header outside margin", w, h, int(i));
            if (r.y < 0 || r.bottom() > headerBottom) fail("header outside band", w, h, int(i));
            for (std::size_t j = i + 1; j < items.size(); ++j)
                if (r.intersects(items[j])) fail("header overlap", w, h, int(i), int(j));
        }
        // Status sits inside the identity block and clear of the cluster.
        if (H.status.x < H.identity.x || H.status.right() > H.identity.right() ||
            H.status.bottom() > H.identity.bottom() + 2) fail("status", w, h);
        // Captions: inline (compact) captions sit LEFT of their control on the
        // same row; stacked captions sit ABOVE it with the same x and width.
        for (int i = 0; i < 4; ++i)
        {
            const auto& c = H.globalCaptions[i];
            const auto& g = H.globals[i];
            if (H.compact ? (c.right() > g.x || c.y != g.y)
                          : (c.x != g.x || c.bottom() > g.y)) fail("global caption", w, h, i);
        }
        // Lanes: panel centred and inside the margin for every column count.
        for (int steps : {8, 12, 16, 24, 32})
        {
            const float left = PnordeLayout::workLeft(w, steps) + 15.0f;
            const float right = PnordeLayout::workLeft(w, steps)
                              + PnordeLayout::workWidth(w, steps) - 5.0f;
            if (PnordeLayout::stepStride(w, steps) > PnordeLayout::minStride &&
                (left < M - 0.5f || right > w - M + 0.5f)) fail("lane margin", w, h, steps);
            if (std::abs((left) - (w - right)) > 1.0f && left > M + 0.5f)
                fail("lane centring", w, h, steps);
        }
        // Footer: no overlaps, inside margins, magnifier attached to settings.
        for (bool hppd : { false, true }) for (bool cable : { false, true }) {      // v0.24.0: HPPD has a place only when it is shown, and so has the channel of the cable
        const auto F = PnordeFooterGeometry::compute(w, h, hppd, cable);
        if (cable ? F.channel.w < 44 || F.channel.x < F.midi.right() || F.channel.right() > F.refresh.x || F.channel.y != F.midi.y || F.midi.w < 88 : F.channel.w != 0) fail("channel beside MIDI OUT", w, h);
        const PnordeFooterGeometry::Rect f[] { F.midi, F.refresh, F.save, F.load, F.folder,
            F.generate, F.pause, F.reset, F.zoom, F.settings, F.credit, F.dim, F.theme, F.output, F.express, F.keys, F.withDaw, F.holdKey, F.stop, F.help, F.hppd };
        const int n = int(sizeof(f) / sizeof(f[0])) - (hppd ? 0 : 1);
        for (int i = 0; i < n; ++i)
        {
            if (f[i].w == 0 && F.stacked) continue;          // v0.25.1: no place in a narrow window
            if (f[i].x < M || f[i].right() > w - M || f[i].bottom() > h)
                fail("footer outside", w, h, i);
            for (int j = i + 1; j < n; ++j)
                if (f[i].x < f[j].right() && f[j].x < f[i].right() &&
                    f[i].y < f[j].bottom() && f[j].y < f[i].bottom())
                    fail("footer overlap", w, h, i, j);
        }
        if (F.zoom.right() + 5 != F.settings.x) fail("zoom/settings", w, h);
        // v0.7.9 grid: meter under MIDI OUT + R (same edges), the theme (and HPPD) under zoom + settings,
        // the 2-row stack centred in the footer band.
        if (F.dim.x != F.midi.x || F.dim.right() != F.refresh.right() || F.dim.y <= F.midi.y)
            fail("dim under midi", w, h);
        if (F.theme.right() != F.settings.right() || F.theme.y != F.dim.y || F.theme.x != (hppd ? F.settings.x : F.zoom.x))
            fail("theme under zoom + settings", w, h);
        if (hppd ? (F.hppd.x != F.zoom.x || F.hppd.right() != F.zoom.right() || F.hppd.y != F.dim.y) : F.hppd.w != 0)
            fail("hppd under zoom", w, h);
        if (F.credit.y != F.midi.y || F.credit.bottom() != F.dim.bottom()) fail("credit lockup", w, h);
        // v0.25.1: groups. KEYS over EXPRESS, playing in two rows, GENERATE, files over OUT.
        if (F.save.y != F.midi.y || F.output.y != F.dim.y || F.output.x != F.save.x || F.generate.y != F.midi.y || F.generate.bottom() != F.dim.bottom()
            || F.keys.y != F.midi.y || F.express.bottom() != F.dim.bottom() || F.keys.x != F.express.x || F.keys.right() != F.express.right())
            fail("the groups", w, h);
        if (!F.stacked && (F.withDaw.y != F.pause.y || F.holdKey.y != F.dim.y || F.stop.right() != F.withDaw.right() || F.holdKey.x != F.pause.x || F.folder.right() != F.output.right()))
            fail("playing", w, h);
        {   // the action + utility cluster is centred between the edge groups (+-1 px)
            const int left = F.keys.x - (F.refresh.right() + F.groupGap);
            const int right = (F.credit.x - F.groupGap) - (F.stacked ? F.settings : F.help).right();
            if (left > 0 && std::abs(left - right) > 1) fail("cluster centring", w, h);
        }
        if (F.credit.right() != w - M) fail("credit alignment", w, h);
        }
        if (!H.compact && H.utility[3].right() != w - M) fail("header right edge", w, h);
    }
    if (failures) { std::cerr << failures << " layout failures\n"; return 1; }
    std::cout << "PASS v0.7.8 layout: header, lanes and footer at " << checked
              << " window sizes (no overlaps, shared margins)\n";
    return 0;
}
