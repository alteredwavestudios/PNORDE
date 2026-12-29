// v0.15.0 MELODY, the maths. Thousands of melodies over random chords in random scales and meters.
// Every rule of PnordeMelody.h is checked again here, with code of its own: what a passing note, a
// suspension and all the others must do, no note that rubs without a solution, no jump over an octave,
// nothing sounding on over a chord it does not fit. Then the way of a melody into the lanes, PLAY and
// DRAG MELODY. No JUCE, no window. About ten seconds.
//   (no arguments)   everything        --many <n>   n random melodies instead of 3000
#include "../Source/PnordeMidiExport.h"
#include <cstdlib>
#include <iostream>
#include <map>
#include <string>
#include <vector>

static int failures = 0;
#define CHECK(c, text) do { if (!(c)) { ++failures; std::cout << "FAIL line " << __LINE__ << ": " << #c << "  " << text << "\n"; } } while (0)
using namespace PnordeMelody;

// The checker's own idea of "belongs to the chord": the same note name, quarter tones count for the near one.
static bool inside(int pitch, const ChordIn& c)
{
    for (int pc = 0; pc < 12; ++pc)
        if (c.notes >> pc & 1) { int e = ((pitch - pc * 10) % 120 + 120) % 120; if (e > 60) e = 120 - e; if (e <= 5) return true; }
    return false;
}
static bool sameChord(const ChordIn& a, const ChordIn& b) { return a.notes == b.notes && a.root == b.root; }

static void randomMelodies(int many)
{
    static const std::vector<std::vector<int>> kinds { {0,4,7},{0,3,7},{0,4,7,10},{0,4,7,11},{0,3,7,10},{0,3,7,10,2},{0,4,7,11,2},{0,5,7,10},{0,3,6,10},{0,4,8},{0,3,6,9},{0,4,7,9},{0,4,7,10,1},{0,4,7,10,9} };
    static const std::vector<std::vector<int>> scales { {0,20,40,50,70,90,110},{0,20,30,50,70,80,100},{0,20,30,50,70,90,100},{0,20,30,50,70,80,110},{0,30,50,70,100},{0,20,35,50,70,90,105},{0,20,40,60,70,90,110} };
    std::map<std::string, int> bad;
    std::map<int, std::pair<double, int>> miss;
    std::array<int, jobCount> jobs {};
    double steps = 0, moves = 0, back = 0, leaps = 0, sixths = 0, strongs = 0, hangs = 0, hangTunes = 0;
    detail::Dice d(99);
    for (int t = 0; t < many; ++t)
    {
        Wishes w;
        w.key = d.below(12); w.scale = scales[size_t(d.below(int(scales.size())))]; w.seed = std::uint32_t(t + 1);
        w.chordNotes = 60 + 8 * d.below(6); w.tension = d.below(5) * 25; w.busy = d.below(5) * 25; w.above = d.below(3); w.shape = d.below(4);
        w.grid = 1 + d.below(2); w.height = d.below(3) - 1; w.borrow = !d.chance(25);
        const int meter = d.below(5);
        if (meter == 1) { w.barSteps = 12; w.beats = { 4, 4, 4 }; }
        if (meter == 2) { w.barSteps = 12; w.beats = { 6, 6 }; }
        if (meter == 3) { w.barSteps = 14; w.beats = { 4, 4, 6 }; }
        int bars = 1 << d.below(4);
        if (bars * w.barSteps > 128 * w.grid) bars = 4;
        w.length = bars * w.barSteps;
        std::vector<ChordIn> chords;
        for (int at = 0; at < w.length;)
        {
            ChordIn c; c.start = at; c.length = d.chance(60) ? w.barSteps : std::max(2, w.barSteps / 4 * 2); c.root = d.below(12);
            for (int i : kinds[size_t(d.below(int(kinds.size())))]) c.notes |= 1 << ((c.root + i) % 12);
            c.top = 64 + d.below(13); chords.push_back(c); at += c.length;
        }
        const auto line = make(chords, w);
        // Without borrowed notes a random chord may have no note at all in the scale: then there is no melody.
        if (line.empty()) { if (w.borrow) ++bad["empty"]; continue; }
        auto again = line.notes; jobsOf(again, chords, w);
        auto& [sum, number] = miss[w.chordNotes]; sum += std::abs(line.share() - w.chordNotes); ++number;
        const bool wide = w.scale.size() < 7; const int step = wide ? 30 : 20;
        const auto chordOf = [&](int at) { const ChordIn* r = &chords[0]; for (const auto& c : chords) if (c.start <= at) r = &c; return r; };
        const auto fits = [&](int pitch, const ChordIn& c)
        {
            if (w.borrow) return inside(pitch, c);
            // "stay in the scale": chord notes that the scale has. Fewer than two: also the scale's notes that are no half step from a chord note.
            const auto rubs = [&](int at) { for (int pc = 0; pc < 12; ++pc) if (c.notes >> pc & 1) { int e = ((at - pc * 10) % 120 + 120) % 120; if (e > 60) e = 120 - e; if (e <= 15) return true; } return false; };
            int both = 0, calm = 0; bool own = false;
            for (int s : w.scale) { const int at = (w.key * 10 + s) % 120; both += inside(at, c); calm += !rubs(at); own = own || at == pitch % 120; }
            return own && (inside(pitch, c) || (both < 2 && !rubs(pitch)) || both + calm == 0);
        };
        int end = 0, tuneHangs = 0;
        for (size_t i = 0; i < line.notes.size(); ++i)
        {
            const auto& n = line.notes[i]; ++jobs[size_t(n.job)];
            if (n.start < end) ++bad["two notes at once"];
            end = n.end(); if (end > w.length) ++bad["longer than the piece"];
            if (n.start % w.grid) ++bad["off the grid"];
            if (n.pitch < line.low || n.pitch > line.high) ++bad["out of range"];
            if (n.job == unexplained) ++bad["a note without a job"];
            if (again[i].job != n.job) ++bad[std::string("jobsOf says ") + jobName(again[i].job) + ", make says " + jobName(n.job)];
            if (!w.borrow) { bool own = false; for (int s : w.scale) own = own || (w.key * 10 + s) % 120 == n.pitch % 120; if (!own) ++bad["left the scale"]; }
            const auto& C = *chordOf(n.start);
            const Note* p = i ? &line.notes[i - 1] : nullptr; const Note* q = i + 1 < line.notes.size() ? &line.notes[i + 1] : nullptr;
            const ChordIn* P = p ? chordOf(p->start) : nullptr; const ChordIn* Q = q ? chordOf(q->start) : nullptr;
            if (n.job == chordNote && !fits(n.pitch, C)) ++bad["a chord note outside the chord"];
            if (n.job != chordNote && n.job != unexplained)
            {
                if (!p || !q) { ++bad["rubs at the edge"]; continue; }
                if (q->start != n.end()) ++bad["a rest where the solution should be"];
                const int in = n.pitch - p->pitch, out = q->pitch - n.pitch, IN = std::abs(in), OUT = std::abs(out);
                const bool lands = fits(q->pitch, *Q);
                switch (n.job)
                {
                    case suspension: ++tuneHangs; if (in != 0 || out >= 0 || OUT > step || !lands || Q != &C || P == &C || !fits(p->pitch, *P) || n.start != C.start) ++bad["suspension"]; break;
                    case retardation: if (in != 0 || out <= 0 || OUT > step || !lands || Q != &C || P == &C || !fits(p->pitch, *P) || n.start != C.start) ++bad["retardation"]; break;
                    case passing: if (in == 0 || out == 0 || (in > 0) != (out > 0) || IN > step || OUT > step) ++bad["passing"]; break;
                    case neighbour: if (in == 0 || out == 0 || (in > 0) == (out > 0) || IN > step || OUT > step || !lands) ++bad["neighbour"]; break;
                    case leaning: if (IN <= step || (in > 0) == (out > 0) || OUT > step || out == 0 || !lands) ++bad["leaning"]; break;
                    case escaping: if (IN > step || in == 0 || OUT <= step || (in > 0) == (out > 0) || !lands) ++bad["escape"]; break;
                    case early: if (out != 0 || Q == &C || !lands) ++bad["early"]; break;
                    default: break;
                }
                if (p->job != chordNote && q->job != chordNote) ++bad["three rubs in a row"];
            }
            if (p)
            {
                const int j = std::abs(n.pitch - p->pitch); ++moves; steps += j <= 20;
                if (j > 120) ++bad["over an octave"];
                if (n.held && (n.pitch != p->pitch || p->end() != n.start)) ++bad["held, but another note"];
            }
            if (p && q) { const int a = n.pitch - p->pitch, b = q->pitch - n.pitch; if (std::abs(a) >= 50) { ++leaps; back += b == 0 || (a > 0) != (b > 0); } }
            for (const auto& c : chords) if (c.start > n.start && c.start < n.end() && !sameChord(c, C)) ++bad["sounds on over a change"];
            if (w.above == aboveSixths && n.job == chordNote && detail::weightOf(w, n.start % w.barSteps) >= 1) { ++strongs; const int o = ((n.pitch / 10 - C.top) % 12 + 12) % 12; sixths += o == 8 || o == 9; }
        }
        if (!fits(line.notes.back().pitch, chords.back())) ++bad["the last note is outside its chord"];
        if (w.tension == 0 && tuneHangs > 0) ++bad["TENSION 0 and still a suspension"];
        if (w.tension == 100 && w.chordNotes < 90)      // is there a change that could hold one at all?
        {
            bool can = false;
            for (size_t c = 1; c < chords.size(); ++c) can = can || (!sameChord(chords[c - 1], chords[c]) && chords[c].length >= 4 * w.grid && detail::canHang(chords[c - 1], chords[c], w));
            if (can) { ++hangTunes; hangs += tuneHangs > 0; }
        }
        // Into the lanes and back: the same notes with the same lengths.
        const auto cells = toSteps(line, w.length, w.grid);
        std::vector<std::array<int, 3>> heard, wanted;
        for (size_t i = 0; i < cells.size(); ++i)
        {
            if (!cells[i].on) continue;
            if (i > 0 && !heard.empty() && carriesOn(cells[i - 1].on, cells[i - 1].pitch, cells[i - 1].gate, cells[i].on, cells[i].pitch, cells[i].slide)) heard.back()[1] = int(i) + 1;
            else heard.push_back({ int(i), int(i) + 1, cells[i].pitch });
        }
        for (const auto& n : line.notes)
            if (n.held && !wanted.empty()) wanted.back()[1] = (n.end() + w.grid - 1) / w.grid;
            else wanted.push_back({ n.start / w.grid, (n.end() + w.grid - 1) / w.grid, n.pitch });
        if (heard != wanted) ++bad["the lanes play something else"];
        if (t % 50 == 0) { const auto twice = make(chords, w); CHECK(twice.notes.size() == line.notes.size(), "the same seed, the same melody"); for (size_t i = 0; i < std::min(twice.notes.size(), line.notes.size()); ++i) CHECK(twice.notes[i].pitch == line.notes[i].pitch && twice.notes[i].start == line.notes[i].start, "note " << i); }
    }
    for (const auto& [what, times] : bad) CHECK(false, what << ": " << times << " times in " << many << " melodies");
    std::cout << many << " melodies:";
    for (const auto& [wish, m] : miss) { std::cout << "  " << wish << " % wished: off by " << int(m.first / m.second + 0.5); CHECK(m.first / m.second < 9.0, wish << " % chord notes: off by " << m.first / m.second); }
    std::cout << "\n ";
    for (int j = 0; j < jobCount; ++j) { std::cout << " " << jobName(j) << " " << jobs[size_t(j)]; if (j != unexplained && j != colourNote) CHECK(jobs[size_t(j)] > 0, jobName(j) << " never happens"); }
    std::cout << "\n  steps " << int(100 * steps / moves) << " %, jumps turned round " << int(100 * back / leaps) << " %, sixths " << int(100 * sixths / strongs) << " %, a suspension with TENSION 100 in " << int(100 * hangs / hangTunes) << " %\n";
    CHECK(steps / moves > 0.7, "a melody moves in steps"); CHECK(back / leaps > 0.85, "after a jump it turns round");
    CHECK(sixths / strongs > 0.3, "SIXTHS are heard"); CHECK(hangs / hangTunes > 0.75, "TENSION is heard");
}

// Textbook examples: the job every note must get.
static void textbook()
{
    Wishes w; w.length = 32;
    const auto chord = [](int start, int root, std::vector<int> up) { ChordIn c; c.start = start; c.length = 16; c.root = root; for (int i : up) c.notes |= 1 << ((root + i) % 12); return c; };
    const std::vector<ChordIn> fc { chord(0, 5, { 0, 4, 7 }), chord(16, 0, { 0, 4, 7 }) };      // F, C
    const auto job = [&](std::vector<std::array<int, 3>> notes, size_t which, const std::vector<ChordIn>& chords)
    { std::vector<Note> n; for (const auto& a : notes) { Note k; k.start = a[0]; k.length = a[1]; k.pitch = a[2] * 10; n.push_back(k); } jobsOf(n, chords, w); return n[which].job; };
    CHECK(job({ { 8, 8, 77 }, { 16, 8, 77 }, { 24, 8, 76 } }, 1, fc) == suspension, "F over C, down to E: the 4-3 suspension");
    CHECK(job({ { 8, 8, 77 }, { 16, 8, 77 }, { 24, 8, 79 } }, 1, fc) == retardation, "F over C, up to G");
    CHECK(job({ { 0, 4, 77 }, { 4, 4, 79 }, { 8, 8, 81 } }, 1, fc) == passing, "F G A over F");
    CHECK(job({ { 0, 4, 77 }, { 4, 4, 76 }, { 8, 8, 77 } }, 1, fc) == neighbour, "F E F over F");
    CHECK(job({ { 0, 8, 72 }, { 8, 4, 79 }, { 12, 4, 77 } }, 1, fc) == leaning, "C up to G, down to F over F");
    CHECK(job({ { 0, 6, 81 }, { 6, 2, 83 }, { 8, 8, 77 } }, 1, fc) == escaping, "A B, down to F over F");
    CHECK(job({ { 0, 14, 77 }, { 14, 2, 76 }, { 16, 16, 76 } }, 1, fc) == early, "E comes before the C chord");
    CHECK(job({ { 0, 8, 77 }, { 8, 8, 83 }, { 16, 16, 72 } }, 1, fc) == unexplained, "a B that jumps in and jumps on");
    CHECK(job({ { 0, 16, 77 }, { 16, 16, 79 } }, 1, fc) == chordNote, "G over C");
}

int main(int argc, char** argv)
{
    int many = 3000;
    for (int i = 1; i + 1 < argc; ++i) if (std::string(argv[i]) == "--many") many = std::atoi(argv[i + 1]);
    textbook(); randomMelodies(many);
    if (failures == 0) std::cout << "PASS: v0.15.0 MELODY maths\n"; else std::cout << failures << " FAILURES\n";
    return failures == 0 ? 0 : 1;
}
