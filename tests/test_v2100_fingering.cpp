// v0.21.0: which string, which fret, which finger (PnordeFingering.h). No JUCE.
// 1. every note sounds as asked   2. a hand can really do it   3. the found way is the cheapest of ALL ways (short lines, compared with
// trying everything)   4. scales everybody knows   5. the TAB in letters   6. keys
#include "../Source/PnordeFingering.h"
#include "../Source/PnordeBassLines.h"
#include <functional>
#include <iostream>
#include <random>
#include <initializer_list>
#include <utility>
namespace F = PnordeFingering;
static int failures = 0;
#define CHECK(x, m) do { if (!(x)) { if (++failures < 40) std::cout << "FAIL line " << __LINE__ << ": " << m << "\n"; } } while (false)
static std::vector<F::Note> line(std::initializer_list<int> midi, double each = 0.5) { std::vector<F::Note> n; for (int m : midi) n.push_back({ n.size() * each, each * 0.9, m }); return n; }
static std::string show(const F::Result& r) { std::string s; for (const auto& p : r.spots) s += std::to_string(p.string) + ":" + std::to_string(p.fret) + "(" + std::to_string(p.finger) + ") "; return s; }
static void sane(const std::vector<F::Note>& n, const F::Board& b, const F::Result& r, const std::string& where)
{
    CHECK(r.spots.size() == n.size() && r.midi.size() == n.size(), where << ": one place per note");
    for (size_t i = 0; i < r.spots.size(); ++i)
    {
        const auto& p = r.spots[i];
        CHECK(p.string >= 0 && p.string < b.strings && p.fret >= 0 && p.fret <= b.frets, where << ": note " << n[i].midi << " has a place");
        if (p.string < 0) continue;
        CHECK(b.open[size_t(p.string)] + p.fret == r.midi[i] && (r.midi[i] - n[i].midi) % 12 == 0, where << ": the right note"); CHECK(p.string != b.drone || p.fret == 0, where << ": the short string is never fretted");
        CHECK((p.fret == 0) == (p.finger == 0) && p.finger <= 4, where << ": finger"); if (p.finger > 0) { bool st = false; CHECK(F::detail::fingerFor(b, p.fret, p.position, st) == p.finger, where << ": the finger reaches it"); }
        if (i > 0 && r.spots[i - 1].finger > 0 && p.finger > 0 && !b.wide && r.spots[i - 1].position == p.position) CHECK((p.finger - r.spots[i - 1].finger) * (p.fret - r.spots[i - 1].fret) >= 0 , where << ": fingers do not cross");
    }
}
// The cheapest sum by trying every way.
static double tryAll(const std::vector<F::Note>& n, const F::Board& b, int way, bool bass)
{
    using namespace F::detail; std::vector<std::vector<Place>> all;
    for (const auto& note : n) { all.push_back({}); for (int s = 0; s < b.strings; ++s) { const int f = note.midi - b.open[size_t(s)]; if (f < 0 || f > b.frets) continue; for (int p = 1; p <= b.frets - 3; ++p) { bool st = false; const int g = f == 0 ? 0 : fingerFor(b, f, p, st); if (f == 0 || g > 0) all.back().push_back({ s, f, p, g, stay(f, p, g, st, way, bass) }); } } }
    double best = 1.0e9; std::vector<size_t> at(n.size(), 0);
    std::function<void(size_t, double)> next = [&](size_t i, double sum) { if (sum >= best) return; if (i == n.size()) { best = sum; return; } for (size_t k = 0; k < all[i].size(); ++k) { at[i] = k; next(i + 1, sum + all[i][k].cost + (i == 0 ? 0.02 * all[i][k].position : go(all[i - 1][at[i - 1]], all[i][k], n[i].start - n[i - 1].start, way, bass))); } };
    next(0, 0.0); return best;
}
int main()
{
    std::mt19937 dice(7); int lines = 0, notes = 0, moves = 0, stays = 0;
    // every board, lines that walk about
    for (int instrument : { F::bassGuitar, 0, 2, 3, 4, 5 })
    {
        const int tunings = instrument == F::bassGuitar ? int(F::bassTunings().size()) : int(PnordeStringTunings::tunings(instrument).size());
        for (int t = 0; t < tunings; ++t) for (int capo : { 0, 3 }) for (int way = 0; way < F::wayCount; ++way) for (int k = 0; k < 20; ++k)
        {
            const auto b = F::board(instrument, instrument == F::bassGuitar ? t : PnordeStringTunings::pack(t, capo)); std::vector<F::Note> n; int m = (instrument == F::bassGuitar ? 33 : 60) + int(dice() % 12); double at = 0.0;
            for (int i = 0; i < 32; ++i) { const double l = (1 + dice() % 4) * 0.25; n.push_back({ at, l * 0.9, m }); at += l; m += int(dice() % 9) - 4; }
            const auto r = F::onStrings(n, b, way, instrument == F::bassGuitar); sane(n, b, r, "board " + std::to_string(instrument) + "/" + std::to_string(t)); ++lines; notes += 32;
            if (way != F::noOpenStrings && t == 0) for (size_t i = 1; i < r.spots.size(); ++i) (way == F::easy ? moves : stays) += r.spots[i].position != r.spots[i - 1].position;
            if (way == F::noOpenStrings && instrument == 0 && t == 0 && capo == 0) for (size_t i = 0; i < n.size(); ++i) CHECK(r.spots[i].fret > 0 || r.midi[i] < 41, "NO OPEN STRINGS: " << r.midi[i]);
        }
    }
    CHECK(stays < moves, "HAND STAYS PUT moves less: " << stays << " / " << moves);
    // the best of all ways
    for (int k = 0; k < 60; ++k) for (int instrument : { F::bassGuitar, 0 })
    { const auto b = F::board(instrument, 0); std::vector<F::Note> n; int m = instrument == 0 ? 62 : 35; for (int i = 0; i < 4; ++i) { n.push_back({ i * 0.5, 0.4, m }); m = std::clamp(m + int(dice() % 11) - 5, b.open[0], b.open[size_t(b.strings - 1)] + 9); } const auto r = F::onStrings(n, b, k % 3, instrument != 0); const double all = tryAll(n, b, k % 3, instrument != 0); CHECK(std::abs(r.cost - all) < 1.0e-6, "cost " << r.cost << ", trying everything " << all << "  " << show(r)); }
    // what everybody plays: C major on a guitar in the first position
    { const auto b = F::board(0, 0); const auto r = F::onStrings(line({ 48, 50, 52, 53, 55, 57, 59, 60 }), b); std::cout << "C major, guitar: " << show(r) << "\n"; const std::pair<int, int> known[] { { 1, 3 }, { 2, 0 }, { 2, 2 }, { 2, 3 }, { 3, 0 }, { 3, 2 }, { 4, 0 }, { 4, 1 } }; for (size_t i = 0; i < 8; ++i) CHECK(r.spots[i].string == known[i].first && r.spots[i].fret == known[i].second, "C major, note " << i << ": " << show(r)); }
    { const auto b = F::board(F::bassGuitar, 0); const auto r = F::onStrings(line({ 33, 33, 40, 45, 28, 28, 35, 40 }), b, F::easy, true); std::cout << "A and E with octaves, bass: " << show(r) << "\n"; CHECK(r.spots[0].fret == 0 && r.spots[4].fret == 0 && r.shift == 0, show(r)); CHECK(r.spots[0].strike == 'i' && r.spots[1].strike == 'm' && r.spots[2].strike == 'i', "two fingers take turns"); }
    { const auto b = F::board(F::bassGuitar, 0); CHECK(F::onStrings(line({ 24, 31, 24 }), b, 0, true).shift == 12, "too low for four strings: an octave higher"); CHECK(F::onStrings(line({ 24, 31, 24 }), F::board(F::bassGuitar, 1), 0, true).shift == 0, "five strings have it"); }
    { const auto r = F::onStrings(line({ 60, 62, 64, 65 }, 0.5), F::board(0, 0)); CHECK(r.spots[0].strike == 'v' && r.spots[1].strike == '^', "pick down and up"); }
    // the bass lines PNORDE writes stay near the nut
    { int high = 0, all = 0; for (int idea = 0; idea < PnordeBassLines::ideaCount; ++idea) for (int key = 0; key < 12; ++key) { PnordeBassLines::Song s; s.tonality = { key, 0xab5 }; for (int c = 0; c < 4; ++c) s.chords.push_back({ c * 4.0, 4.0, PnordeBass::harmonyOf((key + (c * 5)) % 12, 0, 0xfff) }); PnordeBassLines::Wish w; w.idea = idea; const auto made = PnordeBassLines::write(s, w); std::vector<F::Note> n;
        PnordeBass::listen(made.lane, s.tonality, 0.0, 16.0, [&](double at) { return s.at(at); }, [&](double at) { return s.after(at); }, [&](double a, double z, int m, int) { n.push_back({ a, z - a, m }); }); if (n.empty()) continue; const auto b = F::board(F::bassGuitar, 0); const auto r = F::onStrings(n, b, 0, true); sane(n, b, r, "idea " + std::to_string(idea)); CHECK(r.shift == 0 && r.folded == 0, "idea " << idea << " fits on four strings"); for (const auto& p : r.spots) { ++all; high += p.fret > 7; } }
      std::cout << "PNORDE's bass lines: " << all << " notes, " << high << " above the 7th fret\n"; CHECK(high * 20 < all, "most of a bass line is played low"); }
    // TAB
    { const auto b = F::board(F::bassGuitar, 0); const auto n = line({ 28, 35, 40, 43 }, 1.0); const auto r = F::onStrings(n, b, 0, true); const auto t = F::tabText(n, r.spots, b, 4.0, 4.0, "test"); std::cout << t; size_t width = 0; int rows = 0; std::string row; for (char c : t) { if (c != '\n') { row += c; continue; } if (row.size() > 1 && row[1] == '|') { ++rows; CHECK(width == 0 || row.size() == width, "every row is as long as the others"); width = row.size(); } row.clear(); } CHECK(rows == 4 && width == 2 + 32 + 1, rows << " rows of " << width); }
    // the thin string on top by its place, also where a thick place has a high string; triplets; two notes inside one sixteenth; six counts in 6/8
    { const auto names = [](int instrument, int setup) { const auto b = F::board(instrument, setup); std::string s; for (int i : F::fromTop(b)) s += b.name[size_t(i)] + " "; return s; };
      CHECK(names(PnordeStringTunings::ukulele, 0) == "A E C g ", "ukulele: " << names(PnordeStringTunings::ukulele, 0)); CHECK(names(PnordeStringTunings::banjo, 0) == "d B G D g ", "banjo: " << names(PnordeStringTunings::banjo, 0));
      CHECK(names(PnordeStringTunings::guitar, 0) == "e B G D A E ", "guitar: " << names(PnordeStringTunings::guitar, 0)); CHECK(names(F::bassGuitar, 1) == "G D A E B ", "bass: " << names(F::bassGuitar, 1)); }
    { const auto b = F::board(F::bassGuitar, 0); const auto tab = [&](std::vector<F::Note> n, double bar, double total, double count) { const auto r = F::onStrings(n, b, 0, true); return F::tabText(n, r.spots, b, bar, total, "t", count); };
      std::vector<F::Note> three, fast, swung; for (int i = 0; i < 6; ++i) three.push_back({ i / 3.0, 0.3, 40, i / 3.0 }); for (int i = 0; i < 8; ++i) fast.push_back({ i / 8.0, 0.1, 41, i / 8.0 }); for (int i = 0; i < 8; ++i) swung.push_back({ i * 0.25 + (i % 2 == 1 ? 0.125 : 0.0), 0.2, 40 });
      CHECK(F::gridOf(three) == 3 && F::gridOf(fast) == 8 && F::gridOf(swung) == 4, F::gridOf(three) << " " << F::gridOf(fast) << " " << F::gridOf(swung));
      const auto a = tab(three, 4.0, 4.0, 1.0), z = tab(fast, 4.0, 4.0, 1.0), six = tab({ { 0.0, 0.5, 40, 0.0 }, { 2.5, 0.5, 43, 2.5 } }, 3.0, 6.0, 0.5); std::cout << a << z << six;
      CHECK(a.find('&') == std::string::npos && a.find("1     2     3     4") != std::string::npos, "triplets: three places in a beat"); CHECK(std::count(z.begin(), z.end(), '3') == 8 + 1, "thirty-seconds: all eight notes are there: " << std::count(z.begin(), z.end(), '3')); CHECK(six.find("1   2   3   4   5   6") != std::string::npos, "six counts in a bar of 6/8"); }
    // keys
    { const auto up = F::onKeys(line({ 60, 62, 64, 65, 67, 69, 71, 72 }), false); std::string s; for (const auto& p : up.spots) s += std::to_string(p.finger); std::cout << "C major, right hand: " << s << "\n"; CHECK(s == "12312345", "C major as every school teaches it: " << s);
      const auto left = F::onKeys(line({ 48, 50, 52, 53, 55, 57, 59, 60 }), true); s.clear(); for (const auto& p : left.spots) s += std::to_string(p.finger); std::cout << "C major, left hand: " << s << "\n"; CHECK(s == "54321321", "left hand: " << s);
      for (int k = 0; k < 400; ++k) { std::vector<F::Note> n; int m = 64; for (int i = 0; i < 24; ++i) { n.push_back({ i * 0.5, 0.45, m }); m += int(dice() % 9) - 4; } const auto r = F::onKeys(n, k % 2 == 1); int thumbs = 0, blacks = 0; for (size_t i = 0; i < n.size(); ++i) { CHECK(r.spots[i].finger >= 1 && r.spots[i].finger <= 5 && r.midi[i] == n[i].midi, "keys"); if (F::black(n[i].midi)) { ++blacks; thumbs += r.spots[i].finger == 1; } } CHECK(thumbs * 3 <= std::max(3, blacks), "the thumb likes white keys: " << thumbs << " of " << blacks); } }
    std::cout << lines << " lines, " << notes << " notes; the hand moves " << moves << " times when EASY, " << stays << " times when it STAYS\n" << (failures == 0 ? "PASS: v0.21.0 fingering\n" : "FAILURES\n"); return failures == 0 ? 0 : 1;
}
