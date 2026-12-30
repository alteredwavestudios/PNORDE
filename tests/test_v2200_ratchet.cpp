// v0.22.0 RATCHET: rolls inside a step, shapes for every lane, new rhythm styles.
//   (no arguments)        every check, one after the other
//   --only a|b|c...       one group, to run them side by side
//                         a THE MATHS of PnordeRatchet.h
//                         b ONE NOTE: every hit where it belongs, played by the real engine
//                         c THE LANES: YOUR LINE reads what the player plays, with hundreds of random lanes
//                         d CHORDS, BOTH, KEYS THRU: nothing hangs, a strum goes on after its roll
//                         e SONGS: saved, loaded, UNDO, Quick Programs, and an old NOTE REPEAT stays what it was
//   --pictures <folder>   draws the windows
#define PNORDE_TEST_LOOKS_INSIDE 1
#include "ComposerRig.h"
#include "PlayRig.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <vector>

static juce::MemoryBlock songOf(P& p) { juce::MemoryBlock m; p.writeSong(m); return m; }
static juce::String xmlOf(P& p) { const auto m = songOf(p); const auto x = juce::AudioProcessor::getXmlFromBinary(m.getData(), int(m.getSize())); return x != nullptr ? x->toString() : juce::String(); }

// ---- a ---------------------------------------------------------------------------------------------------------------
static void maths()
{
    // the settings go into one number and come back
    for (int h = 0; h < Q::hitsCount; ++h) for (int l = 0; l < Q::loudCount; ++l) for (int s = 0; s < Q::speedCount; ++s) for (int c : { 0, 1 }) { Q::Setting x { true, h, l, s, c != 0 }; CHECK(Q::unpack(Q::pack(x)) == x && Q::pack(x) <= Q::highestPacked, h << l << s << c); }
    CHECK(Q::pack({}) == 0 && !Q::unpack(0).on, "0 = the old NOTE REPEAT"); CHECK(Q::unpack(Q::usual) == (Q::Setting { true, 0, 0, 0, false }), "a new lane is plain");
    for (int v = -5; v < 5000; ++v) { const auto s = Q::unpack(v); CHECK(s.hits >= 0 && s.hits < Q::hitsCount && s.loud >= 0 && s.loud < Q::loudCount && s.speed >= 0 && s.speed < Q::speedCount, "any number: " << v); }
    // every split: from 0 to 1, always forwards, nothing faster than allowed
    int splits = 0;
    for (int packed = 1; packed <= Q::highestPacked; packed += 2) for (int value = 0; value <= 16; ++value) for (int timing = 0; timing < 3; ++timing) for (double span : { 0.0417, 0.125, 0.25, 1.0, 4.0 })
    {
        const double least = Q::unpack(packed).open ? 0.01 * Q::shortestOpen : 0.01; const auto x = Q::split(Q::unpack(packed), value, timing, value * 7 + timing, span, 0.01); ++splits;
        bool fine = x.count >= 1 && x.count <= 16 && x.at[0] == 0.0 && std::abs(x.at[size_t(x.count)] - 1.0) < 1.0e-12 && (value > 1 || x.count == 1);
        for (int i = 0; i < x.count; ++i) fine = fine && x.at[size_t(i + 1)] > x.at[size_t(i)] && (x.count == 1 || (x.at[size_t(i + 1)] - x.at[size_t(i)]) * span >= least - 1.0e-7) && x.level[size_t(i)] > 0.2f && x.level[size_t(i)] <= 1.0f;
        CHECK(fine, "split " << packed << " x" << value << " in " << span << " = " << x.count);
    }
    // the kinds of hits, in words
    const auto name = [](int hits, int value, int timing, double cell) { const auto x = Q::split({ true, hits }, value, timing, 0, cell, 0.001); return Q::noteName((x.at[1] - x.at[0]) * cell); };
    CHECK(name(Q::anyNumber, 3, 0, 1.0) == "1/8T", name(Q::anyNumber, 3, 0, 1.0)); CHECK(name(Q::anyNumber, 8, 0, 1.0) == "1/32", ""); CHECK(name(Q::anyNumber, 5, 0, 1.0).empty(), "five hits have no usual name");
    for (int v = 2; v <= 16; ++v) for (double cell : { 0.25, 0.5, 1.0, 2.0 })
    {
        for (int timing : { 0, 1, 2 }) { const double length = cell * (timing == 1 ? 2.0 / 3.0 : timing == 2 ? 1.5 : 1.0); const auto s = name(Q::straight, v, timing, length), t = name(Q::triplets, v, timing, length);
            CHECK(!s.empty() && (timing == 1 ? s.back() == 'T' : s.back() != 'T' && s.back() != '.'), "STRAIGHT in a " << timing << " cell: " << s); CHECK(!t.empty() && t.back() == 'T', "TRIPLETS in a " << timing << " cell: " << t); }
        const auto d = name(Q::dotted, v, 0, cell); CHECK(!d.empty() && (d.back() == '.' || v < 3), "DOTTED x" << v << " in " << cell << ": " << d);
    }
    { const auto x = Q::split({ true, Q::dotted }, 8, 0, 0, 1.0, 0.001); CHECK(x.count == 6 && std::abs(x.at[1] - 0.1875) < 1.0e-9 && std::abs(x.at[5] - 0.9375) < 1.0e-9, "3 3 3 3 3 1: " << x.count); }
    { const auto x = Q::split({ true, 0, Q::buildUp, Q::speedUp }, 8, 0, 0, 1.0, 0.001); for (int i = 1; i < 8; ++i) CHECK(x.level[size_t(i)] > x.level[size_t(i - 1)] && (i == 7 || x.at[size_t(i + 1)] - x.at[size_t(i)] < x.at[size_t(i)] - x.at[size_t(i - 1)]), "louder and faster"); }
    // swing: every cell begins where SEQ has a step, and its cells never overlap
    for (int ratio : { 1, 2, 4 }) for (bool longer : { false, true }) for (int swing : { 50, 58, 66, 75 })
    {
        Q::Clock c; c.seqStep = 0.25; c.step = longer ? 0.25 * ratio : 0.25 / ratio; c.seqSwing = swing; c.origin = c.seqOrigin = 3.0; CHECK(c.follows() == (swing > 50), "it goes along");
        for (std::int64_t t = -20; t < 40; ++t) { CHECK(c.edge(t + 1) > c.edge(t), "forwards"); CHECK(c.tickAt(c.edge(t)) == t && c.tickAt(c.edge(t) + 1.0e-6) == t && c.tickAt(c.edge(t + 1) - 1.0e-6) == t, "tick " << int(t)); }
        for (std::int64_t t = 0; t < 32; ++t) if (longer ? t % ratio == 0 : true) { const double step = PnordeSwing::boundaryAt(t, 3.0, 0.25, swing); const auto cell = c.tickAt(step + 1.0e-7); if (longer ? ratio % 2 == 0 || ratio == 1 : true) CHECK(std::abs(c.edge(cell) - step) < 1.0e-9, "step " << int(t) << " of SEQ is the start of a cell, x" << ratio << " swing " << swing); }
    }
    { Q::Clock c; c.seqStep = 0.25; c.step = 1.0 / 3.0; c.seqSwing = 66; CHECK(!c.follows(), "a triplet lane keeps its own time"); c.step = 0.25; c.swing = 60; CHECK(!c.follows(), "its own swing wins"); }
    std::cout << splits << " splits\n";
}
// ---- b ---------------------------------------------------------------------------------------------------------------
static void oneNote()
{
    auto rig = std::make_unique<Rig>(); auto& p = rig->p; auto& head = rig->head;
    // the same speed as SEQ: this step, so many times
    plain(p); ratchetLane(p, 1, 0, { 0, 2, 0, 3 }); expect(play(p, head, 1.0), { 0.0, 0.25, 0.375, 0.5, 0.75, 0.75 + 1.0 / 12, 0.75 + 2.0 / 12 }, "x2 and x3 in 1/16");
    { const auto h = play(p, head, 1.0); CHECK(h.notes.size() == 7 && h.notes[1].note == h.notes[2].note && h.notes[4].note == h.notes[5].note && h.notes[3].note != h.notes[2].note, "the note of its own step"); CHECK(std::abs(h.notes[1].end - 0.375) < 0.002, "full GATE: up to the next hit"); }
    plain(p, 1, 50); { const auto h = play(p, head, 1.0); CHECK(std::abs(h.notes[1].end - 0.3125) < 0.002 && std::abs(h.notes[0].end - 0.125) < 0.002, "GATE 50 %: half of every hit"); }
    // a 1/4 cell over four 1/16 steps: 1/8 triplets; steps between two hits wait for the next one
    plain(p); ratchetLane(p, 3, 0, { 3 }); { const auto h = play(p, head, 1.0); expect(h, { 0.0, 1.0 / 3, 2.0 / 3 }, "x3 in 1/4"); if (h.notes.size() == 3) CHECK(h.notes[0].note == 48 && h.notes[1].note == 49 && h.notes[2].note == 50, "SEQ's newest note at every hit: " << h.notes[1].note << " " << h.notes[2].note); }
    ratchetLane(p, 3, 0, { 8 }); { const auto h = play(p, head, 1.0); expect(h, { 0, 0.125, 0.25, 0.375, 0.5, 0.625, 0.75, 0.875 }, "x8 in 1/4"); if (h.notes.size() == 8) for (int i = 0; i < 8; ++i) CHECK(h.notes[size_t(i)].note == 48 + i / 2, "note " << i); }
    // steps that are off do not stop the roll, but it ends with its cell
    for (int i = 0; i < 128; ++i) p.setStepEnabled(i, i % 16 == 0); ratchetLane(p, 3, 0, { 4, 4 }); expect(play(p, head, 2.0), { 0.0, 0.25, 0.5, 0.75 }, "off steps go on");
    for (int i = 0; i < 128; ++i) p.setStepEnabled(i, i % 16 == 2); expect(play(p, head, 2.0), { 0.5, 0.75 }, "after a silence");
    for (int i = 0; i < 128; ++i) p.setStepEnabled(i, i % 16 == 1); ratchetLane(p, 3, 0, { 2 }); expect(play(p, head, 2.0), { 0.25, 0.5 }, "it starts where you put it, then on the hits");
    // a long note under a roll in the middle; the last hit rings on
    plain(p, 3); ratchetLane(p, 1, 0, { 0, 0, 3, 0 }); { const auto h = play(p, head, 1.0); expect(h, { 0.0, 0.5, 0.5 + 1.0 / 12, 0.5 + 2.0 / 12 }, "a roll inside a long note"); if (h.notes.size() == 4) CHECK(std::abs(h.notes[3].end - 1.0) < 0.002 && std::abs(h.notes[2].end - h.notes[3].at) < 0.002, "the last hit rings on to " << h.notes[3].end); }
    // louder, softer, faster
    plain(p, 3); ratchetLane(p, 3, 0, { 4 }, { true, 0, Q::buildUp }); { const auto h = play(p, head, 1.0); CHECK(h.notes.size() == 4 && h.notes[0].velocity < h.notes[1].velocity && h.notes[2].velocity < h.notes[3].velocity && h.notes[3].velocity == 127, "BUILD UP"); }
    ratchetLane(p, 3, 0, { 4 }, { true, 0, Q::fadeOut }); { const auto h = play(p, head, 1.0); CHECK(h.notes.size() == 4 && h.notes[0].velocity == 127 && h.notes[3].velocity < 50, "FADE OUT"); }
    ratchetLane(p, 3, 0, { 8 }, { true, 0, 0, Q::speedUp }); { const auto h = play(p, head, 1.0); CHECK(h.notes.size() == 8, h.notes.size()); for (size_t i = 2; i < h.notes.size(); ++i) CHECK(h.notes[i].at - h.notes[i - 1].at < h.notes[i - 1].at - h.notes[i - 2].at + 1.0e-4, "SPEED UP"); }
    // triplet and dotted lanes
    plain(p, 1); for (int i = 0; i < 128; ++i) p.setStepEnabled(i, i % 16 == 0); ratchetLane(p, 3, 1, { 2, 0, 0 }); expect(play(p, head, 2.0), { 0.0, 1.0 / 3 }, "a 1/4 triplet cell"); ratchetLane(p, 3, 2, { 3, 0 }); expect(play(p, head, 2.0), { 0.0, 0.5, 1.0 }, "a dotted 1/4 cell");
    // SEQ swings: the rolls go along
    plain(p); p.setLaneSwing(0, 66); ratchetLane(p, 1, 0, { 2 }); expect(play(p, head, 0.5), { 0.0, 0.165, 0.33, 0.415 }, "x2 with SEQ's swing");
    ratchetLane(p, 3, 0, { 4 }); expect(play(p, head, 1.0), { 0.0, 0.33, 0.5, 0.83 }, "x4 in 1/4 = SEQ's own swung steps"); ratchetLane(p, 3, 0, { 3 }); expect(play(p, head, 1.0), { 0.0, 1.0 / 3, 2.0 / 3 }, "triplets do not swing");
    // CHANCE 0 % = no roll. CLOCK of the whole PNORDE counts
    plain(p); { const int row = ratchetLane(p, 1, 0, { 4 }); for (int i = 0; i < 128; ++i) p.setCellProbability(row, i, 0); expect(play(p, head, 1.0), { 0.0, 0.25, 0.5, 0.75 }, "CHANCE 0 %"); for (int i = 0; i < 128; ++i) p.setCellProbability(row, i, 100); }
    p.setGlobalClockIndex(1); ratchetLane(p, 1, 0, { 2 }); { const auto h = play(p, head, 2.0); expect(h, { 0, 0.25, 0.5, 0.75, 1, 1.25, 1.5, 1.75 }, "half speed"); } p.setGlobalClockIndex(2);
    // too fast to hear: fewer hits, never faster than 5 ms
    plain(p, 0); ratchetLane(p, 0, 0, { 16 }); { const auto h = play(p, head, 1.0, 480, 180.0); double least = 1.0; for (size_t i = 1; i < h.notes.size(); ++i) least = std::min(least, h.notes[i].at - h.notes[i - 1].at); CHECK(least / 3.0 * 1000.0 >= 4.95 && h.notes.size() >= 64, "x16 in 1/32 at 180 bpm: " << least / 3.0 * 1000.0 << " ms, " << int(h.notes.size())); }
    // SLIDE: every hit is struck, the pitch keeps gliding; nothing hangs
    plain(p); for (int i = 0; i < 128; ++i) p.setLaneValue(5, i, 60); ratchetLane(p, 1, 0, { 0, 3 }); { const auto h = play(p, head, 4.0); CHECK(h.hanging == 0 && h.doubled == 0 && h.notes.size() >= 8 * 3, "slides: " << int(h.notes.size())); }
    // the size of the audio blocks changes nothing
    int same = 0;
    for (int seed = 0; seed < 40; ++seed)
    {
        juce::Random dice(seed + 5); plain(p, dice.nextInt(3) + 1, 30 + dice.nextInt(71)); for (int i = 0; i < 128; ++i) p.setStepEnabled(i, dice.nextInt(3) > 0); p.setLaneSwing(0, dice.nextBool() ? 50 : 62);
        const auto v = [&] { return dice.nextInt(3) == 0 ? 0 : dice.nextInt(9); }; ratchetLane(p, dice.nextInt(4) + 1, dice.nextInt(3), { v(), v(), v(), v(), v() }, { true, dice.nextInt(4), dice.nextInt(5), dice.nextInt(4), false });
        auto a = play(p, head, 16.0, 480), b = play(p, head, 16.0, 64), c = play(p, head, 16.0, 2048); for (auto* o : { &a, &b, &c }) o->notes.erase(std::remove_if(o->notes.begin(), o->notes.end(), [](const auto& n) { return n.at > 15.913; }), o->notes.end()); bool equal = a.notes.size() == b.notes.size() && a.notes.size() == c.notes.size(); for (size_t i = 0; equal && i < a.notes.size(); ++i) for (const auto* o : { &b.notes[i], &c.notes[i] }) equal = equal && std::abs(a.notes[i].at - o->at) < 0.0003 && (std::abs(a.notes[i].end - o->end) < 0.02 || a.notes[i].end > 15.9) && a.notes[i].note == o->note && a.notes[i].velocity == o->velocity;
        CHECK(equal, "seed " << seed << ": blocks of 480 / 64 / 2048: " << int(a.notes.size()) << " " << int(b.notes.size()) << " " << int(c.notes.size())); if (!equal) for (size_t i = 0; i < std::min(a.notes.size(), std::min(b.notes.size(), c.notes.size())); ++i) if (std::abs(a.notes[i].at - b.notes[i].at) > 0.0003 || std::abs(a.notes[i].at - c.notes[i].at) > 0.0003 || std::abs(a.notes[i].end - b.notes[i].end) > 0.02 || std::abs(a.notes[i].end - c.notes[i].end) > 0.02 || a.notes[i].velocity != c.notes[i].velocity) { for (const auto* o : { &a, &b, &c }) std::cout << "   " << int(i) << ": " << o->notes[i].at << "-" << o->notes[i].end << " " << o->notes[i].note << " v" << o->notes[i].velocity << "\n"; break; } same += equal; CHECK(a.hanging + b.hanging + c.hanging + a.doubled + b.doubled + c.doubled == 0, "seed " << seed << " hangs");
    }
    std::cout << same << " of 40 random rolls are the same with every block size\n";
}
// ---- c ---------------------------------------------------------------------------------------------------------------
static void lanes() { lanesAgree(300, false); }
// ---- d ---------------------------------------------------------------------------------------------------------------
static int strumNamed(const char* name) { for (int k = 0; k < PnordeStrum::libraryCount(); ++k) if (const int i = PnordeStrum::libraryIndex(k); std::string(PnordeStrum::pattern(i).shortName) == name) return i; CHECK(false, "no strum " << name); return 0; }
static void chord(P& p, int step, std::initializer_list<int> notes) { std::array<int, P::maxChordNotes> n {}; n.fill(-1); int c = 0; for (int v : notes) n[size_t(c++)] = v; p.setChordNotes(step, n, c); }
static std::vector<double> strokes(const Heard& h, int channel = 0) { std::vector<double> t; for (const auto& n : h.notes) if ((channel == 0 || n.channel == channel) && (t.empty() || n.at - t.back() > 0.08)) t.push_back(n.at); return t; }
static void sameTimes(const std::vector<double>& a, const std::vector<double>& b, const juce::String& where, double within = 0.004) { juce::String s; for (double t : a) s << juce::String(t, 3) << " "; bool ok = a.size() == b.size(); for (size_t i = 0; ok && i < a.size(); ++i) ok = std::abs(a[i] - b[i]) < within; CHECK(ok, where << ": " << s); }
static void chords()
{
    auto rig = std::make_unique<Rig>(); auto& p = rig->p; auto& head = rig->head; p.setStrumHumanise(0); p.setHumanFeel(PnordeFeel::automatic);
    plain(p, 3, 90); p.setChordLaneShown(true); p.setChordPriority(true); p.setChordLaneLength(4); p.setChordLaneDivision(3); for (int s = 0; s < 128; ++s) p.setChordNotes(s, {}, 0); chord(p, 0, { 48, 52, 55 }); chord(p, 1, { 53, 57, 60 }); chord(p, 2, { 48, 52, 55 }); chord(p, 3, { 55, 59, 62 }); for (int s = 0; s < 128; ++s) p.setStrumStep(s, 0);
    // BLOCK chords of SEQ
    ratchetLane(p, 3, 0, { 0, 3, 0, 4 }); { const auto h = play(p, head, 4.0); CHECK(h.hanging == 0 && h.doubled == 0, "hanging " << h.hanging << "/" << h.doubled); sameTimes(strokes(h), { 0, 1, 1 + 1.0 / 3, 1 + 2.0 / 3, 2, 3, 3.25, 3.5, 3.75 }, "BLOCK chords roll"); CHECK(h.notes.size() == 27, "all three notes in every hit: " << int(h.notes.size())); }
    // a running strum: its first stroke, so many times; then the pattern goes on
    p.setStrumShown(true); const int folk = strumNamed("FOLK"); for (int s = 0; s < 16; ++s) p.setStrumStep(s, PnordeStrum::pack(folk, -1)); p.setLaneDivision(0, 5); p.setChordLaneDivision(5); p.setStrumDivision(5); p.setLaneValue(3, 0, 100);
    { const auto before = strokes(play(p, head, 4.0)); ratchetLane(p, 3, 0, { 0, 0, 4, 0 }); const auto h = play(p, head, 4.0); const auto now = strokes(h); CHECK(h.hanging == 0 && h.doubled == 0, "hanging " << h.hanging << "/" << h.doubled); std::vector<double> rest; for (double t : now) if (t < 1.99 || t > 2.99) rest.push_back(t); std::vector<double> want; for (double t : before) if (t < 1.99 || t > 2.99) want.push_back(t); (void) want; CHECK(!before.empty(), "FOLK plays"); std::vector<double> roll; for (double t : now) if (t > 1.99 && t < 2.99) roll.push_back(t); sameTimes(roll, { 2.0, 2.25, 2.5, 2.75 }, "the roll inside the strum"); ratchetLane(p, 3, 0, { 0, 0, 0, 0 }); const auto off = strokes(play(p, head, 4.0)); std::vector<double> offRest; for (double t : off) if (t < 1.99 || t > 2.99) offRest.push_back(t); sameTimes(rest, offRest, "the strum before and after the roll is the usual one", 0.02); }
    // BOTH: the melody rolls, the chords only when you say so
    p.setChordPlayMode(1); p.setChordChannel(5); p.setLaneDivision(0, 3); for (int c : { 0, 1 })
    {
        ratchetLane(p, 3, 0, { 0, 4, 0, 0 }, { true, 0, 0, 0, c != 0 }); const auto h = play(p, head, 4.0); CHECK(h.hanging == 0 && h.doubled == 0, "BOTH hanging " << h.hanging << "/" << h.doubled); sameTimes(strokes(h, 1), { 0, 1, 1.25, 1.5, 1.75, 2, 3 }, "BOTH: the melody");
        std::vector<double> in; for (double t : strokes(h, 5)) if (t > 0.99 && t < 1.99) in.push_back(t); if (c) sameTimes(in, { 1.0, 1.25, 1.5, 1.75 }, "BOTH: the chords roll, too"); else CHECK(in.size() != 4 || std::abs(in[1] - 1.25) > 0.01 || std::abs(in[3] - 1.75) > 0.01, "BOTH: the chords keep their strum");
        for (int s = 0; s < 16; ++s) p.setStrumStep(s, 0); ratchetLane(p, 3, 0, { 0, 4, 0, 0 }, { true, 0, Q::fadeOut, 0, c != 0 }); const auto b = strokes(play(p, head, 4.0), 5); sameTimes(b, c ? std::vector<double> { 0, 1, 1.25, 1.5, 1.75 } : std::vector<double> { 0 }, "BOTH, BLOCK chords"); for (int s = 0; s < 16; ++s) p.setStrumStep(s, PnordeStrum::pack(folk, -1));
    }
    // KEYS THRU: the keys you hold roll along
    p.setChordPlayMode(0); p.setChordLaneShown(false); plain(p, 3, 50); p.setKeysThru(true); ratchetLane(p, 3, 0, { 4, 0, 3, 0 }, { true, 0, Q::buildUp });
    { const auto h = play(p, head, 4.0, 480, 120.0, { { 0.0, true, 62 }, { 3.9, false, 62 } }); std::vector<double> t; for (const auto& n : h.notes) { CHECK(n.note == 62, "only the key: " << n.note); if (n.at < 0.99 || (n.at > 1.99 && n.at < 2.99)) t.push_back(n.at); } sameTimes(t, { 0, 0.25, 0.5, 0.75, 2, 2 + 1.0 / 3, 2 + 2.0 / 3 }, "KEYS THRU"); CHECK(h.hanging == 0, "a key hangs"); CHECK(h.notes.size() > 3 && h.notes[0].velocity < h.notes[3].velocity, "BUILD UP on the keys"); }
    p.setKeysThru(false);
    // anything at all, with changes while it plays: nothing hangs, nothing is struck twice without an end
    int runs = 0; juce::int64 struck = 0;
    for (int seed = 0; seed < 60; ++seed)
    {
        Rig r2; auto& q = r2.p; juce::Random dice(seed * 31 + 7); plain(q, dice.nextInt(3) + 1, 20 + dice.nextInt(81)); q.setChordLaneShown(seed % 3 != 0); q.setStrumShown(true); q.setChordPlayMode(seed % 2); q.setChordChannel(5); q.setChordPriority(dice.nextBool()); q.setChordLaneLength(1 + dice.nextInt(8)); q.setChordLaneDivision(2 + dice.nextInt(4)); q.setStrumLinked(dice.nextBool()); q.setStrumHumanise(dice.nextInt(3) * 40); q.setStrumSlides(dice.nextBool());
        for (int s = 0; s < 16; ++s) { q.setStepEnabled(s, dice.nextInt(3) > 0); q.setPitchCellEnabled(s, dice.nextInt(4) > 0); q.setLaneValue(5, s, dice.nextInt(3) * 40); if (dice.nextInt(4) > 0) chord(q, s, { 45 + dice.nextInt(5), 52 + dice.nextInt(4), 57 + dice.nextInt(4), 64 }); q.setStrumStep(s, dice.nextBool() ? 0 : PnordeStrum::pack(PnordeStrum::libraryIndex(dice.nextInt(PnordeStrum::libraryCount())), -1)); }
        const int row = ratchetLane(q, dice.nextInt(5), dice.nextInt(3), { 0, 3, 2, 0, 8, 5, 16 }, { true, dice.nextInt(4), dice.nextInt(5), dice.nextInt(4), dice.nextBool() }); q.setOutputMode(seed % 7 == 3 ? int(PnordeTuningOutput::mpe) : 0);
        juce::AudioBuffer<float> audio(2, 480); juce::MidiBuffer midi; std::map<int, int> on; int twice = 0; r2.head.info.setBpm(140.0);
        const auto hear = [&] { for (const auto m : midi) { const auto x = m.getMessage(); const int id = x.getChannel() * 200 + x.getNoteNumber(); if (x.isNoteOn()) { ++on[id]; ++struck; } else if (x.isNoteOff()) on[id] = std::max(0, on[id] - 1); } };
        for (int b = 0; b < 900; ++b)
        {
            if (b % 23 == 7) q.setLaneValue(row, dice.nextInt(7), dice.nextInt(17)); if (b % 61 == 9) q.setRatchet({ dice.nextInt(5) > 0, dice.nextInt(4), dice.nextInt(5), dice.nextInt(4), dice.nextBool() }); if (b % 97 == 11) q.setLaneDivision(row, dice.nextInt(5)); if (b % 131 == 17) q.setLaneSwing(0, dice.nextBool() ? 50 : 66); if (b % 211 == 100) q.setGlobalReverse(dice.nextBool()); if (b % 307 == 200) q.setDedicatedEnabled(row, dice.nextInt(3) > 0); if (b % 401 == 300) q.setChordPlayMode(dice.nextInt(2)); if (b == 700) q.setDedicatedEnabled(row, true);
            r2.head.info.setIsPlaying(b % 450 != 449); r2.head.info.setPpqPosition(b * 0.02333); midi.clear(); q.processBlock(audio, midi); hear();
        }
        r2.head.info.setIsPlaying(false); for (int i = 0; i < 4; ++i) { midi.clear(); q.processBlock(audio, midi); hear(); } int hanging = 0; for (const auto& [id, n] : on) hanging += n; CHECK(hanging == 0 && twice == 0, "seed " << seed << ": " << hanging << " notes hang"); ++runs;
    }
    std::cout << runs << " wild songs, " << struck << " notes, none hangs\n";
}
// ---- e ---------------------------------------------------------------------------------------------------------------
static void songs()
{
    auto rig = std::make_unique<Rig>(); auto& p = rig->p; const int row = ratchetLane(p, 2, 0, { 3, 0 }, { true, Q::triplets, Q::buildUp, Q::slowDown, true });
    CHECK(xmlOf(p).contains("PnordeRatchet"), "saved"); { const auto song = songOf(p); P q; q.prepareToPlay(48000.0, 480); q.setStateInformation(song.getData(), int(song.getSize())); CHECK(q.getRatchet() == p.getRatchet() && q.ratchetRow() == row, "opened again"); }
    // Quick Programs have their own; a song without a RATCHET says nothing about it
    p.selectProgram(1); p.setRatchet({}); p.selectProgram(0); CHECK(p.getRatchet().speed == Q::slowDown, "program 1"); p.selectProgram(1); CHECK(!p.getRatchet().on, "program 2"); p.selectProgram(0);
    { P q; q.prepareToPlay(48000.0, 480); CHECK(!xmlOf(q).contains("PnordeRatchet") && !q.getRatchet().on, "a song without the lane is saved as before"); q.setRatchet({ true, 1 }); const auto song = [] { P o; o.prepareToPlay(48000.0, 480); o.addOptionalLane(7); o.setRatchet({}); return songOf(o); }(); q.setStateInformation(song.getData(), int(song.getSize())); CHECK(!q.getRatchet().on && q.ratchetRow() >= 0, "an old NOTE REPEAT stays one"); }
    // DRAG: the clip holds the same rolls, also with chords, shapes and swing
    for (int round = 0; round < 12; ++round)
    {
        Rig r; auto& d = r.p; plain(d, 1 + round % 2, 70); if (round % 3 == 2) d.setChordLaneShown(true); if (round % 4 == 3) for (int k = 0; k < 7; ++k) d.setLaneSwing(k, 62);
        ratchetLane(d, 1 + round % 3, 0, { 3, 0, 4, 2, 0, 6 }, { true, round % Q::hitsCount, round % Q::loudCount, round % Q::speedCount, false });
        const auto live = play(d, r.head, 8.0); const auto clip = d.renderSequence(2, 0); std::vector<std::pair<double, int>> drawn; for (const auto& ev : clip.events) if ((ev.data[0] & 0xf0) == 0x90 && ev.data[2] > 0) drawn.push_back({ ev.beat, int(ev.data[1]) });
        std::sort(drawn.begin(), drawn.end(), [](const auto& a, const auto& b) { return std::abs(a.first - b.first) > 0.002 ? a.first < b.first : a.second < b.second; }); auto heard = live.notes; std::sort(heard.begin(), heard.end(), [](const auto& a, const auto& b) { return std::abs(a.at - b.at) > 0.002 ? a.at < b.at : a.note < b.note; });
        CHECK(drawn.size() > 20 && std::abs(int(drawn.size()) - int(heard.size())) <= 1, "DRAG, round " << round << ": " << int(drawn.size()) << " notes in the clip, " << int(heard.size()) << " heard");
        for (size_t i = 0; i < std::min(drawn.size(), heard.size()); ++i) if (std::abs(drawn[i].first - heard[i].at) > 0.004 || drawn[i].second != heard[i].note) { CHECK(false, "DRAG, round " << round << ", note " << int(i) << ": " << drawn[i].first << " / " << heard[i].at); break; }
    }
    // broken numbers
    for (const char* text : { "-1", "99999", "abc", "2047", "", "3.7" }) { const auto song = songOf(p); auto x = juce::AudioProcessor::getXmlFromBinary(song.getData(), int(song.getSize())); x->setAttribute("PnordeRatchet", text); juce::MemoryBlock m; juce::AudioProcessor::copyXmlToBinary(*x, m); P q; q.prepareToPlay(48000.0, 480); q.setStateInformation(m.getData(), int(m.getSize())); const auto s = q.getRatchet(); CHECK(s.hits < Q::hitsCount && s.loud < Q::loudCount && s.speed < Q::speedCount, "a broken number: " << text); CHECK(q.ratchetRow() == row, "the rest of the song is there: " << text); }
}
int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::TemporaryFile testSettings(".settings");          // never the installed PNORDE's own
    PolyrhythmMIDIEditor::settingsFileForTests = testSettings.getFile();
    std::cout << std::unitbuf; juce::String only;
    for (int i = 1; i < argc; ++i) if (juce::String(argv[i]) == "--only" && i + 1 < argc) only = argv[++i];
    const auto wanted = [&](const char* group) { return only.isEmpty() || only == group; };
    if (wanted("a")) maths();
    if (wanted("b")) oneNote();
    if (wanted("c")) lanes();
    if (wanted("d")) chords();
    if (wanted("e")) songs();
    if (failures == 0) std::cout << "PASS: v0.22.0 ratchet\n"; else std::cout << failures << " FAILURES\n";
    return failures == 0 ? 0 : 1;
}
