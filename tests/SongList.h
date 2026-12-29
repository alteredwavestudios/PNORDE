// SongList.h - writes down what many songs of an older version are: their number, their chords, their melody, and what
// APPLY puts into the lanes. The same file is built with two versions of PNORDE; both must write the same list.
#pragma once
#include "ComposerRig.h"
#include <fstream>
#include <random>
static void songList(const char* path, int count)
{
    using W = PnordeComposerPanel; std::ofstream out(path);
    for (int i = 0; i < count; ++i)
    {
        std::mt19937 any(static_cast<unsigned>(i * 7 + 1)); const auto pick = [&](int low, int high) { return low + static_cast<int>(any() % static_cast<unsigned>(high - low + 1)); };
        juce::String m = "v=1\n"; const auto put = [&m](const char* k, int v) { m << k << "=" << v << "\n"; };
        put("seed", 11 + i * 13); put("genre", pick(1, 20)); put("performer", pick(1, 6)); put("mode", pick(1, 3)); put("key", pick(1, 12)); put("scale", pick(1, 8)); put("meter", pick(1, 4)); put("bars", pick(1, 4));
        put("swing", pick(0, 1) ? 50 : pick(50, 75)); put("complexity", pick(0, 100)); put("extensions", pick(0, 100)); put("human", pick(0, 60)); put("length", pick(20, 100)); put("strums", pick(0, 1));
        if (pick(0, 3) > 0) { put("tune", 1); put("tuneNotes", pick(50, 100)); put("tuneTension", pick(0, 100)); put("tuneBusy", pick(0, 100)); put("tuneAbove", pick(0, 2)); put("tuneShape", pick(0, 4)); put("tuneHeight", pick(-1, 1)); put("tuneStay", pick(0, 1)); m << "tuneSeed=" << pick(1, 9999) << "\n"; }
        if (pick(0, 2) > 0) { static const int roots[] { 0, 9, 5, 7, 2, 4 }; m << "blocks="; const int n = pick(1, 6); for (int k = 0; k < n; ++k) m << roots[pick(0, 5)] << "," << pick(0, 1) << ",0,0,-1," << (pick(0, 3) == 0 ? 2 : 4) << ",," << (k + 1 < n ? ";" : ""); m << "\n"; }
        Rig r; r.p.setCompositionMemory(m); r.editor->showBandPanel(); pump(3); auto* w = dynamic_cast<W*>(r.panelWith("APPLY")); if (w == nullptr) { out << i << " no window\n"; continue; }
        out << i << " number " << w->songNumber() << "\n" << w->memory() << "\nchords"; for (const auto& c : w->result.chords) { for (int n : c.notes) out << " " << n; out << " |"; }
        out << "\nmelody"; if (w->result.hasMelody) for (const auto& n : PnordeMidiExport::renderMelody(w->result)) out << " " << n.note << "@" << juce::String(n.start, 4) << "/" << juce::String(n.length, 4) << "v" << n.velocity;
        r.press("APPLY", "APPLY"); pump(3); out << "\nlanes"; for (int row = 0; row < 7; ++row) { out << " row" << row << " " << r.p.getLaneLength(row) << "/" << r.p.getLaneDivision(row) << "/" << r.p.getLaneSwing(row) << ":"; for (int s = 0; s < r.p.getLaneLength(row); ++s) out << " " << (row == 0 ? int(r.p.getStepEnabled(s)) : r.p.getLaneValue(row, s)); }
        out << "\n";
    }
}
