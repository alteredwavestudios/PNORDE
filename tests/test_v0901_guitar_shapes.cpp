// v0.9.1 guitar chord shapes, in plain English:
//   * the open chords come out the way every guitarist plays them
//     (C = x32010, G = 320003, E = 022100, A = x02220, D = xx0232, F = 133211);
//   * extension chords are real guitar voicings: the extension is in, the
//     bass is the root, the 3rd and 7th stay (an 11 takes the place of a
//     major 3rd, which would clash);
//   * every result, for every root, quality and extension, is playable:
//     four fingers (a barre is one), a span of 4 frets, no unison doubles,
//     nothing outside the chord.
#include "PnordeGuitarShapes.h"
#include <iostream>
#include <string>
#include <algorithm>
#include <initializer_list>
using namespace PnordeGuitarShapes;
static int failures = 0;
#define CHECK(c) do { if (!(c)) { ++failures; std::cerr << "FAIL line " << __LINE__ << ": " #c "\n"; } } while (0)

static std::string tab(const Result& r)
{
    std::string s;
    for (int f : r.frets) s += f == X ? std::string("x") : f < 10 ? std::to_string(f) : "(" + std::to_string(f) + ")";
    return s;
}
static int mask(std::initializer_list<int> intervals)
{
    int m = 0;
    for (int i : intervals) m |= 1 << (i % 12);
    return m;
}
static bool has(const Result& r, int root, int interval)
{
    for (int i = 0; i < r.count; ++i) if (((r.notes[static_cast<size_t>(i)] - root) % 12 + 12) % 12 == interval) return true;
    return false;
}
static int bassInterval(const Result& r, int root) { return ((r.notes[0] - root) % 12 + 12) % 12; }

int main()
{
    const int C = 0, D = 2, E = 4, F = 5, G = 7, A = 9;
    // ---- Open and barre chords ------------------------------------------
    {
        const auto c = voice(C, Maj, mask({ 0, 4, 7 }), false);
        CHECK(c.valid && tab(c) == "x32010");
        const auto g = voice(G, Maj, mask({ 0, 4, 7 }), false);
        CHECK(g.valid && tab(g) == "320003");
        const auto e = voice(E, Maj, mask({ 0, 4, 7 }), false);
        CHECK(e.valid && tab(e) == "022100");
        const auto a = voice(A, Maj, mask({ 0, 4, 7 }), false);
        CHECK(a.valid && tab(a) == "x02220");
        const auto d = voice(D, Maj, mask({ 0, 4, 7 }), false);
        CHECK(d.valid && tab(d) == "xx0232");
        const auto f = voice(F, Maj, mask({ 0, 4, 7 }), false);
        CHECK(f.valid && tab(f) == "133211");
        const auto am = voice(A, Min, mask({ 0, 3, 7 }), false);
        CHECK(am.valid && tab(am) == "x02210");
        const auto em = voice(E, Min, mask({ 0, 3, 7 }), false);
        CHECK(em.valid && tab(em) == "022000");
        std::cout << "C " << tab(c) << "  G " << tab(g) << "  E " << tab(e) << "  A " << tab(a)
                  << "  D " << tab(d) << "  F " << tab(f) << "  Am " << tab(am) << "  Em " << tab(em) << '\n';
    }
    // ---- Sevenths and extensions -----------------------------------------
    {
        const auto c7 = voice(C, Dom7, mask({ 0, 4, 7, 10 }), false);
        CHECK(c7.valid && has(c7, C, 10) && has(c7, C, 4) && bassInterval(c7, C) == 0);
        CHECK(tab(c7) == "x32310");                                 // the open C7
        // Tensions above the 3rd: C7#9's D# is higher than its E.
        const auto above = [](const Result& r, int root, int tension, int guide)
        {
            int t = 999, g = 999;
            for (int i = 0; i < r.count; ++i)
            {
                const int n = r.notes[static_cast<size_t>(i)], iv = ((n - root) % 12 + 12) % 12;
                if (iv == tension) t = std::min(t, n);
                if (iv == guide) g = std::min(g, n);
            }
            return t != 999 && g != 999 && t > g;
        };
        const auto g13 = voice(G, Dom7, mask({ 0, 4, 7, 10, 2, 5, 9 }), false);
        CHECK(g13.valid && has(g13, G, 9) && has(g13, G, 4) && has(g13, G, 10) && bassInterval(g13, G) == 0);
        CHECK(!has(g13, G, 5));                                     // no 11 under a 13 with a major 3rd
        const auto c11 = voice(C, Dom7, mask({ 0, 4, 7, 10, 2, 5 }), false);
        CHECK(c11.valid && has(c11, C, 5) && !has(c11, C, 4) && has(c11, C, 10) && bassInterval(c11, C) == 0);
        CHECK(tab(c11) == "x3333x");                               // the classic C11 grip
        const auto c7s9 = voice(C, Dom7, mask({ 0, 4, 7, 10, 3 }), false);
        CHECK(c7s9.valid && has(c7s9, C, 3) && has(c7s9, C, 4) && has(c7s9, C, 10) && bassInterval(c7s9, C) == 0);
        CHECK(above(c7s9, C, 3, 4));
        const auto c9 = voice(C, Dom7, mask({ 0, 4, 7, 10, 2 }), false);
        CHECK(c9.valid && has(c9, C, 2) && has(c9, C, 4) && has(c9, C, 10) && bassInterval(c9, C) == 0);
        CHECK(above(c9, C, 2, 4) && above(c11, C, 2, 5));
        const auto am9 = voice(A, Min7, mask({ 0, 3, 7, 10, 2 }), false);
        CHECK(am9.valid && has(am9, A, 2) && has(am9, A, 3) && has(am9, A, 10));
        const auto fmaj9 = voice(F, Maj7, mask({ 0, 4, 7, 11, 2 }), false);
        CHECK(fmaj9.valid && has(fmaj9, F, 2) && has(fmaj9, F, 4) && has(fmaj9, F, 11));
        const auto e7b9 = voice(E, Dom7, mask({ 0, 4, 7, 10, 1 }), false);
        CHECK(e7b9.valid && has(e7b9, E, 1) && has(e7b9, E, 4) && has(e7b9, E, 10));
        const auto shell = voice(G, Dom7, mask({ 0, 4, 7, 10 }), true);
        CHECK(shell.valid && shell.count <= 4 && has(shell, G, 4) && has(shell, G, 10));
        std::cout << "C7 " << tab(c7) << "  G13 " << tab(g13) << "  C11 " << tab(c11) << "  C7#9 " << tab(c7s9)
                  << "  C9 " << tab(c9) << "  Am9 " << tab(am9) << "  Fmaj9 " << tab(fmaj9) << "  E7b9 " << tab(e7b9)
                  << "  G7 shell " << tab(shell) << '\n';
    }
    // ---- Every root x quality x extension: valid shapes are playable ----
    {
        static const int baseIntervals[QCount][4] {
            { 0, 4, 7, -1 }, { 0, 3, 7, -1 }, { 0, 4, 7, 10 }, { 0, 4, 7, 11 }, { 0, 3, 7, 10 }, { 0, 3, 7, 11 },
            { 0, 4, 7, 9 }, { 0, 3, 7, 9 }, { 0, 3, 6, -1 }, { 0, 3, 6, 9 }, { 0, 3, 6, 10 }, { 0, 4, 8, -1 },
            { 0, 2, 7, -1 }, { 0, 5, 7, -1 }, { 0, 5, 7, 10 } };
        const int extensionSets[][3] { { -1, -1, -1 }, { 2, -1, -1 }, { 2, 5, -1 }, { 2, 5, 9 }, { 1, -1, -1 },
                                       { 3, -1, -1 }, { 6, -1, -1 }, { 8, -1, -1 }, { 2, 9, -1 } };
        int tried = 0, valid = 0, plainValid = 0, plainTried = 0;
        for (int root = 0; root < 12; ++root)
            for (int q = 0; q < QCount; ++q)
                for (const auto& ext : extensionSets)
                    for (bool shellMode : { false, true })
                    {
                        int wanted = 0;
                        for (int v : baseIntervals[q]) if (v >= 0) wanted |= 1 << v;
                        bool plain = true;
                        for (int v : ext) if (v >= 0) { wanted |= 1 << v; plain = false; }
                        const auto r = voice(root, q, wanted, shellMode);
                        ++tried;
                        if (plain) ++plainTried;
                        if (!r.valid) continue;
                        ++valid;
                        if (plain) ++plainValid;
                        int span = 0;
                        CHECK(detail::playable(r.frets, span));
                        CHECK(r.count >= 3 && r.count <= 6);
                        for (int i = 0; i < r.count; ++i)
                        {
                            const int interval = ((r.notes[static_cast<size_t>(i)] - root) % 12 + 12) % 12;
                            CHECK((wanted >> interval) & 1);
                            if (i > 0) CHECK(r.notes[static_cast<size_t>(i)] > r.notes[static_cast<size_t>(i - 1)]);
                        }
                        int s = 0;
                        for (int k = 0; k < 6; ++k) if (r.frets[static_cast<size_t>(k)] != X) ++s;
                        CHECK(s == r.count);
                    }
        CHECK(plainValid == plainTried);          // every plain chord has a real shape
        CHECK(valid * 10 >= tried * 9);           // nearly every extension chord too
        std::cout << valid << " / " << tried << " chords voiced (" << plainValid << " / " << plainTried << " plain)\n";
    }
    if (failures) { std::cerr << failures << " guitar shape failures\n"; return 1; }
    std::cout << "PASS v0.9.1 guitar shapes: open chords, barre chords, 7ths, 9/11/13, altered, shells, all playable\n";
    return 0;
}
