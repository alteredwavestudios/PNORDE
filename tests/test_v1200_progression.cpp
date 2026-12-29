// v0.12.0 PROGRESSION, the maths: Euclidean rings, chord theory, voice leading,
// progressions. No JUCE, no window: this program runs in about a second.
#include "../Source/PnordeEuclidLanes.h"
#include "../Source/PnordeVoiceLeading.h"
#include <chrono>
#include <iostream>
#include <set>
#include <string>

static int failures = 0;
#define CHECK(c, text) do { if (!(c)) { ++failures; std::cout << "FAIL line " << __LINE__ << ": " << #c << "  " << text << "\n"; } } while (0)

static void rings()
{
    using namespace PnordeEuclidLanes;
    // Every famous rhythm is an even spread and is drawn exactly as written.
    for (const auto& f : famous())
    {
        Ring r;
        CHECK(fromPicture(f.picture, r), f.name << " is not Euclidean");
        CHECK(picture(r) == f.picture, f.name << " became " << picture(r));
        CHECK(!nameOf(r).empty(), f.name);
    }
    Ring odd;
    CHECK(!fromPicture("xx......", odd), "two hits side by side in 8 are not an even spread");
    // Hits stay evenly spread: gaps differ by one step at most, for every ring.
    for (int n = 1; n <= 40; ++n)
        for (int k = 1; k <= n; ++k)
            for (int turn : { 0, 1, n / 2 })
            {
                Ring r; r.steps = n; r.hits = k; r.rotate = turn;
                int count = 0, last = -1, first = -1, small = 999, big = 0;
                for (int i = 0; i < n; ++i) if (hitAt(r, i)) { ++count; if (last >= 0) { small = std::min(small, i - last); big = std::max(big, i - last); } else first = i; last = i; }
                small = std::min(small, first + n - last); big = std::max(big, first + n - last);
                CHECK(count == k && big - small <= 1, n << "/" << k << " turn " << turn);
            }
    // Lanes.
    Lane velocity; velocity.row = 2; velocity.role = PnordeRhythm::roleVelocity; velocity.low = 1; velocity.high = 100; velocity.length = 16;
    for (int i = 0; i < 128; ++i) velocity.values[size_t(i)] = 50;
    Ring r; r.on = true; r.steps = 8; r.hits = 3; r.high = 90; r.low = 20;
    auto out = apply(r, velocity, 1);
    CHECK(out.values[0] == 90 && out.values[1] == 20 && out.values[3] == 90 && out.values[8] == 90 && out.length == 16, "the ring repeats inside the lane");
    CHECK(out.values[20] == 50, "steps after the lane's end are left alone");
    r.mode = hitsOnly; out = apply(r, velocity, 1);
    CHECK(out.values[0] == 90 && out.values[1] == 50, "only the hits");
    r.mode = mixIn; r.mix = 0; out = apply(r, velocity, 1);
    CHECK(out.values == velocity.values, "MIX 0 changes nothing");
    r.mix = 50; out = apply(r, velocity, 1); CHECK(out.values[0] == 70 && out.values[1] == 35, "half way");
    r.mode = replaceAll; r.laneLength = true; r.steps = 5; out = apply(r, velocity, 1); CHECK(out.length == 5, "as long as the ring");
    r.laneLength = false; r.steps = 23; out = apply(r, velocity, 1); CHECK(out.length == 23 && out.values[22] != 50, "a longer ring stretches its lane");
    r.on = false; CHECK(apply(r, velocity, 1).values == velocity.values, "off = untouched");
    Lane seq; seq.length = 16;
    Ring s; s.on = true; s.steps = 16; s.hits = 4;
    CHECK(apply(s, seq, 1).gates[4] && !apply(s, seq, 1).gates[5], "SEQ");
    s.flip = true; CHECK(!apply(s, seq, 1).gates[4] && apply(s, seq, 1).gates[5], "flipped");
    // PITCH stays in the scale, moves on hits, waits in gaps.
    Lane pitch; pitch.row = 1; pitch.role = PnordeRhythm::rolePitch; pitch.low = -120; pitch.high = 120; pitch.length = 16;
    for (int line = 0; line < lineCount; ++line)
    {
        Ring p; p.on = true; p.steps = 16; p.hits = 7; p.line = line; p.span = 5;
        const auto made = apply(p, pitch, 1);
        const std::set<int> major { 0, 20, 40, 50, 70, 90, 110 };
        for (int i = 0; i < 16; ++i)
        {
            const int v = ((made.values[size_t(i)] % 120) + 120) % 120;
            CHECK(major.count(v) == 1, "line " << line << " step " << i << " = " << made.values[size_t(i)]);
            if (i > 0 && !hitAt(p, i)) CHECK(made.values[size_t(i)] == made.values[size_t(i - 1)], "gaps hold");
        }
    }
    // Memory: everything comes back; rubbish is refused.
    Ring a; a.on = true; a.steps = 13; a.hits = 6; a.rotate = 4; a.flip = true; a.laneLength = true; a.mode = 2; a.mix = 33; a.high = 77; a.low = -4; a.line = 3; a.start = -5; a.span = 8;
    int row = -1; Ring b;
    CHECK(unpack(pack(12, a), row, b) && row == 12 && pack(12, b) == pack(12, a), "memory");
    for (const char* bad : { "", "1", "1:2:3", "a:b", "1:1:16:5:0:0:0:0:50:95:35:0:0", "1:1:16:5:0:0:0:0:50:95:35:0:0:5x" }) CHECK(!unpack(bad, row, b), "took '" << bad << "'");
}

static std::string show(const PnordeVoiceLeading::Voicing& v)
{
    std::string s;
    if (v.strings) { for (int i = 0; i < v.board.neck.strings; ++i) { const int f = v.board.fret[size_t(i)]; s += f < 0 ? std::string("x") : f > 9 ? "(" + std::to_string(f) + ")" : std::to_string(f); } return s; }
    for (int i = 0; i < v.count; ++i) s += (i ? "-" : "") + std::to_string(v.notes[size_t(i)]);
    return s;
}
static void theory()
{
    using namespace PnordeTheory;
    std::set<std::string> names;
    for (const auto& k : kinds())
        for (int root = 0; root < 12; ++root)
        {
            const auto c = chordOf(k, root);
            CHECK(valid(c), k.label);
            CHECK(notesOf(c) >> root & 1, "the root is in " << symbol(c));
            CHECK(names.insert(symbol(c)).second, "two chords called " << symbol(c));
            CHECK(kindOf(c) == &k, k.label);
            CHECK(inKey(c, 3, 0) && inKey(c, 3, 13), "CHROMATIC and FREE never grey anything out");
            // Roman numerals survive the trip through text.
            for (int key : { 0, 5, 11 })
            {
                const auto t = PnordeBand::parseToken(romanText(c, key));
                CHECK(t.ok && fromToken(t, key) == c, romanText(c, key) << " in key " << key);
            }
        }
    // C major: its own chords are in, others are out.
    const auto own = diatonic(0, 1), own7 = diatonic(0, 1, true);
    const char* triadsWanted[] { "I", "ii", "iii", "IV", "V", "vi" };
    CHECK(own.size() == 7 && own7.size() == 7, "seven chords");
    for (size_t i = 0; i < 6; ++i) CHECK(romanText(own[i], 0) == triadsWanted[i], romanText(own[i], 0));
    const char* seventhsWanted[] { "Imaj7", "ii7", "iii7", "IVmaj7", "V7", "vi7", "viih7" };
    for (size_t i = 0; i < 7; ++i) CHECK(romanText(own7[i], 0) == seventhsWanted[i], romanText(own7[i], 0));
    for (int key = 0; key < 12; ++key)
        for (int scale : { 1, 2, 3, 4, 9, 12, 22 })
        {
            for (bool seven : { false, true })
                for (const auto& c : diatonic(key, scale, seven)) CHECK(inKey(c, key, scale), symbol(c) << " in key " << key << " scale " << scale);
            for (const auto& c : diatonic(key, scale)) for (const auto& next : whereNext(c, key, scale)) CHECK(valid(next.chord) && next.chord != c, "next");
        }
    CHECK(!inKey({ 5, int(Q::Minor), 0, false, -1 }, 0, 1), "Fm is not in C major");
    CHECK(outsideNotes({ 5, int(Q::Minor), 0, false, -1 }, 0, 1) == 1 << 8, "because of its Ab");
    CHECK(whereNext({ 7, int(Q::Dominant7), 0, false, -1 }, 0, 1).front().chord.root == 0, "G7 goes home to C");
    CHECK(whereNext({ 2, int(Q::Minor7), 0, false, -1 }, 0, 1).front().chord.root == 7, "Dm7 goes to G");
    CHECK(roleOf({ 0, 0, 0, false, -1 }, 0, 1) == home && roleOf({ 5, 0, 0, false, -1 }, 0, 1) == away && roleOf({ 7, 0, 0, false, -1 }, 0, 1) == tension, "roles");
    CHECK(roleOf({ 9, int(Q::Dominant7), 0, false, -1 }, 0, 1) == tension && pullsTo({ 9, int(Q::Dominant7), 0, false, -1 }) == 2, "A7 in C pulls to D");
}
static PnordeTheory::Chord own(const char* roman) { return PnordeTheory::fromToken(PnordeBand::parseToken(roman), 0); }
static void teaching()
{
    using namespace PnordeTheory;
    std::set<std::string> names;
    int perTopic[topicCount] {};
    for (const auto& l : lessons())
    {
        CHECK(names.insert(l.name).second, "two lessons called " << l.name);
        CHECK(std::string(l.idea).size() <= 72, l.name << ": the idea is too long to read at a glance");
        ++perTopic[l.topic];
        const auto tokens = PnordeBand::parseProgression(l.romans);
        if (std::string(l.romans).size() > 1) for (const auto& t : tokens) CHECK(t.ok, l.name << " does not parse: " << l.romans);
        for (int key : { 0, 7 })
        {
            const auto chords = lessonChords(l, key, 1);
            if (std::string(l.romans) == "*") { CHECK(chords.empty(), l.name); continue; }
            CHECK(chords.size() >= 2 && chords.size() <= 12, l.name << " " << chords.size());
            for (const auto& c : chords) CHECK(valid(c), l.name);
        }
    }
    for (int n : perTopic) CHECK(n >= 5, "every topic has something to show");
    // Richer adds only notes of the key and always ends; plainer always gets back to a triad.
    using Q = PnordeChordBuilder::Quality;
    CHECK(recipe({ 0, int(Q::Minor7), plus(E::Nine), false, -1 }) == "1 b3 5 b7 9", recipe({ 0, int(Q::Minor7), plus(E::Nine), false, -1 }));
    CHECK(recipe({ 7, int(Q::Dominant7), plus(E::Sharp9), false, -1 }) == "1 3 5 b7 #9", "7#9");
    CHECK(symbol(richer(own("V"), 0, 1)) == symbol(own("V7")) && symbol(richer(own("I"), 0, 1)) == symbol(own("Imaj7")), "own sevenths");
    for (int scale : { 1, 2, 3, 9 })
        for (const auto& start : diatonic(4, scale))
        {
            auto c = start;
            for (int step = 0; step < 6; ++step) { c = richer(c, 4, scale); CHECK(valid(c) && inKey(c, 4, scale), symbol(start) << " -> " << symbol(c)); }
            for (int step = 0; step < 6; ++step) c = plainer(c);
            CHECK(c == start, symbol(start) << " came back as " << symbol(c));
        }
    for (const auto& k : kinds()) { auto c = chordOf(k, 3); for (int step = 0; step < 6; ++step) { c = plainer(c); CHECK(valid(c), k.label); } CHECK(c.tensions == 0 && !seventh(c.quality), k.label); }
    int changedOnes = 0;
    for (unsigned seed = 1; seed < 60; ++seed)
    {
        auto p = PnordeProgression::Progression::fromRoman("I vi IV V", 1, 2, 4);
        const auto before = p.names(4);
        p.reharmonise(2, 4, 60, seed);
        CHECK(p.beats() == 16 && p.blocks[0].chord == fromToken(PnordeBand::parseToken("I"), 2), "same length, same first chord");
        for (const auto& b : p.blocks) CHECK(valid(b.chord) && b.beats >= 1, "good chords");
        changedOnes += p.names(4) != before;
    }
    CHECK(changedOnes > 45, "reharmonise does something: " << changedOnes);
    // Facts the ideas claim.
    const auto V7 = lessonChords({ 0, "", "", "", 1, "V7" }, 0, 1)[0], sub = lessonChords({ 0, "", "", "", 1, "bII7" }, 0, 1)[0];
    CHECK((notesOf(V7) & notesOf(sub)) == ((1 << 5) | (1 << 11)), "tritone substitute shares F and B");
    CHECK((notesOf(own("I")) | notesOf(own("IV")) | notesOf(own("V"))) == 0xab5, "I IV V hold every note of the key");
}
static void blocks()
{
    using namespace PnordeProgression;
    auto p = Progression::fromRoman("I vi IV V7", 1, 0, 4);
    CHECK(p.size() == 4 && p.beats() == 16 && p.names(4) == "C | Am | F | G7", p.names(4));
    p.join(0, 1, 1); p.join(0, 2, 2); p.join(3, 0, 0);
    CHECK(p.blocks[0].joins.size() == 2 && p.blocks[3].joins.size() == 1, "ropes, also from the last chord to the first");
    p.join(0, 1, 2);
    CHECK(p.blocks[0].joins.size() == 1, "one rope per voice at each end");
    auto q = Progression::decode(p.encode());
    CHECK(q.encode() == p.encode() && q.blocks[3].joins.size() == 1, q.encode());
    // Move, copy, stretch.
    CHECK(p.move(0, 3) == 2 && p.names(4) == "Am | F | C | G7" && p.blocks[2].joins.empty(), p.names(4));
    CHECK(p.move(3, 0) == 0 && p.names(4) == "G7 | Am | F | C", p.names(4));
    CHECK(p.move(1, 2) == 1 && p.names(4) == "G7 | Am | F | C", "putting it back where it was");
    CHECK(p.copyOnto(0, 3) == 3 && p.names(4) == "G7 | Am | F | G7", p.names(4));
    CHECK(p.copyBefore(1, 4, 4) == 4 && p.size() == 5 && p.names(4) == "G7 | Am | F | G7 | Am", p.names(4));
    p.setBeats(0, 2, 4); p.setBeats(1, 2, 4);
    CHECK(p.names(4) == "G7 Am | F | G7 | Am" && p.startOf(2) == 4 && p.blockAtBeat(3) == 1, p.names(4));
    CHECK(p.split(2) == 3 && p.blocks[2].beats == 2, "split");
    p.transpose(5); CHECK(p.blocks[0].chord.root == 0, "transpose");
    CHECK(p.repeat(4) && p.beats() == 32 && !p.repeat(8 / 2) == false, "repeat");
    p.changeBar(4, 3); CHECK(p.beats() % 1 == 0 && p.size() > 0, "3/4");
    // Never more than 16 bars.
    Progression full;
    for (int i = 0; i < 40; ++i) full.add({ i % 12, 0, 0, false, -1 }, 4, 4);
    CHECK(full.beats() == 64 && full.add({ 0, 0, 0, false, -1 }, 1, 4) == -1, full.beats());
    full.setBeats(3, 99, 4); CHECK(full.beats() == 64, "no room to stretch");
    // The old typed text (projects from v0.9.5 - v0.11.0).
    const auto old = Progression::fromText("Dm7 G7 | Cmaj7 | - | F#m7b5", 0, 4);
    CHECK(old.size() == 4 && old.beats() == 16 && old.blocks[0].beats == 2 && old.blocks[2].beats == 8, old.names(4));
    for (const char* bad : { "", ";;;", "1,2", "99,0,0,0,-1,4", "0,99,0,0,-1,4", "0,0,99999,0,-1,4", "x,y,z,a,b,c,d,e", "0,0,0,0,-1,4,60-50,9>99" })
    { const auto b = Progression::decode(bad); CHECK(b.size() <= 1 && b.encode().size() < 40, bad << " -> " << b.encode()); }
}
static void leading(bool print)
{
    using namespace PnordeVoiceLeading;
    double slowest = 0.0;
    int tested = 0;
    const char* rows[] { "I V vi IV", "ii7 V7(13) Imaj7(9) VI7(b9)", "i bVI bIII bVII", "I5 bVI5 bVII5 I5", "Imaj7(9) IVmaj7(#11) vi7(9) V7sus4(9)", "I/III IV iv Isus2" };
    for (int performer = PnordeBand::guitar; performer < PnordeBand::performerCount; ++performer)
        for (int genre : { int(PnordeBand::Pop), int(PnordeBand::Jazz), int(PnordeBand::Metal), int(PnordeBand::Funk), int(PnordeBand::Classical) })
            for (const char* row : rows)
            {
                const auto p = PnordeProgression::Progression::fromRoman(row, 1, 2, 4);
                Player who; who.performer = performer; who.genre = genre;
                const auto begin = std::chrono::steady_clock::now();
                const auto list = variations(p, who);
                // A pianist's left hand plays the whole song or none of it.
                if (who.performer == PnordeBand::piano)
                    for (const auto& v : list)
                    {
                        const auto left = std::count_if(v.chords.begin(), v.chords.end(), [](const Voicing& c) { return c.left > 0; });
                        CHECK(left == 0 || left == static_cast<long long>(v.chords.size()), v.name << ": the left hand comes and goes");
                    }
                slowest = std::max(slowest, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count());
                ++tested;
                CHECK(list.size() >= 3, PnordeBand::performerName(performer) << " / " << PnordeBand::genreName(genre) << " / " << row << ": only " << list.size());
                for (const auto& v : list)
                {
                    CHECK(v.canPlay && v.chords.size() == 4 && v.changes.size() == 4, PnordeBand::performerName(performer) << " " << v.name);
                    for (size_t i = 0; i < v.chords.size(); ++i)
                    {
                        const auto& c = v.chords[i];
                        int has = 0;
                        for (int k = 0; k < c.count; ++k) { has |= 1 << pc(c.notes[size_t(k)]); CHECK(k == 0 || c.notes[size_t(k)] > c.notes[size_t(k - 1)], "sorted"); }
                        CHECK((has & ~PnordeTheory::notesOf(p.blocks[i].chord)) == 0, PnordeBand::performerName(performer) << " " << v.name << " " << PnordeTheory::symbol(p.blocks[i].chord) << " has a foreign note: " << show(c));
                        if (c.strings) for (int s = 0; s < c.board.neck.strings; ++s) if (c.board.note(s) >= 0) CHECK(std::find(c.notes.begin(), c.notes.begin() + c.count, c.board.note(s)) != c.notes.begin() + c.count, "grip = notes");
                    }
                }
                // The list goes from smooth to jumpy, and the ends really differ.
                for (size_t i = 1; i < list.size(); ++i) CHECK(list[i].smooth <= list[i - 1].smooth, "order");
                for (const auto& v : list) if (v.name == "SMOOTHEST") for (const auto& other : list) CHECK(other.smooth <= v.smooth, other.name << " beats SMOOTHEST");
                if (print && genre == PnordeBand::Pop)
                {
                    std::cout << PnordeBand::performerName(performer) << "  " << row << "\n";
                    for (const auto& v : list) { std::cout << "   " << v.smooth << "%  hard " << v.hardest << "  " << v.name << ": "; for (const auto& c : v.chords) std::cout << show(c) << "  "; std::cout << "\n"; }
                }
            }
    // Pairs never cross and connect every voice of the smaller chord.
    Voicing a, b;
    a.count = 3; a.notes = { 60, 64, 67 }; b.count = 4; b.notes = { 57, 60, 65, 69 };
    const auto lines = pairs(a, b);
    CHECK(lines.size() == 3, lines.size());
    for (size_t i = 1; i < lines.size(); ++i) CHECK(lines[i].first > lines[i - 1].first && lines[i].second > lines[i - 1].second, "crossing");
    const auto s = slides(a, b, { { 1, 2 }, { 2, 3 }, { 9, 1 } });
    CHECK(s[2] == -1 && s[3] == -2 && s[0] == 0 && s[1] == 0, "ropes become slides");
    // Notes changed by hand stay exactly as they are in every variation.
    auto p = PnordeProgression::Progression::fromRoman("I vi IV V", 1, 0, 4);
    p.blocks[1].count = 3; p.blocks[1].notes = { 45, 52, 60 };
    for (const auto& v : variations(p, {})) CHECK(v.chords[1].count == 3 && v.chords[1].notes[0] == 45 && v.chords[1].notes[2] == 60, v.name);
    PnordeProgression::Progression big;
    for (int i = 0; i < 64; ++i) big.add({ (i * 5) % 12, i % 15, 0, false, -1 }, 1, 4);
    const auto begin = std::chrono::steady_clock::now();
    Player guitarist; guitarist.performer = PnordeBand::guitar;
    CHECK(!variations(big, guitarist).empty(), "64 different chords");
    std::cout << "voice leading: " << tested << " progressions, slowest " << slowest << " ms; 64 different chords on guitar "
              << std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count() << " ms\n";
}

// Blocks -> the generator -> lane data.
static void engine()
{
    using namespace PnordeBand;
    using PnordeProgression::Progression;
    int made = 0;
    for (int genre = 0; genre < genreCount; ++genre)
        for (int performer = performerAuto; performer < performerCount; ++performer)
            for (int meter : { int(PnordeMeter::m44), int(PnordeMeter::m34), int(PnordeMeter::m78) })
            {
                const int bar = beatsPerBar(meter);
                auto p = Progression::fromRoman("I vi7 IVmaj7(9) V7 bVII I5", 1, 2, bar);
                if ((genre + performer) % 2) { p.setBeats(1, 1, bar); p.setBeats(2, bar - 1, bar); }
                Options o; o.genre = genre; o.performer = performer; o.meter = meter; o.key = 2; o.blocks = p.forGenerator(); o.seed = unsigned(genre * 7 + performer);
                const auto r = generate(o);
                CHECK(r.valid, genreName(genre) << " / " << performerName(performer));
                if (!r.valid) continue;
                ++made;
                CHECK(r.bars * bar == ((p.beats() + bar - 1) / bar) * bar, r.bars);
                CHECK(int(r.chords.size()) == r.bars * r.perBar && r.slotVelocity.size() == r.chords.size(), "size");
                const auto back = Progression::fromResult(r);
                CHECK(back.names(bar) == p.names(bar), back.names(bar) << " / " << p.names(bar));
                CHECK(r.chords.size() * size_t(r.stepsPerSlot) <= 128, "lane");
                for (size_t s = 1; s < r.chords.size(); ++s)
                    if (r.chords[s].held)
                    {
                        CHECK(r.chords[s].notes == r.chords[s - 1].notes, "a held chord keeps its notes");
                        if (int(s) % r.perBar != 0) CHECK(r.chords[s].strumPacked == r.chords[s - 1].strumPacked, "one pattern per chord inside a bar");
                    }
            }
    // Exact voicings and ropes arrive untouched.
    auto p = Progression::fromRoman("I vi IV V", 1, 0, 4);
    PnordeVoiceLeading::Player who; who.performer = guitar;
    for (const auto& v : PnordeVoiceLeading::variations(p, who))
    {
        Options o; o.performer = guitar; o.blocks = p.forGenerator();
        for (size_t i = 0; i < 4; ++i) { o.blocks[i].notes = v.chords[i].notes; o.blocks[i].count = v.chords[i].count; }
        o.blocks[2].slideFrom[1] = -3; o.blocks[2].beats = 2;
        const auto r = generate(o);
        CHECK(r.valid && r.bars == 4 && r.perBar == 2 && r.chords.size() == 8, r.chords.size());
        const size_t at[] { 0, 2, 4, 5 };
        for (size_t i = 0; i < 4; ++i)
            for (int k = 0; k < v.chords[i].count; ++k) CHECK(r.chords[at[i]].count == v.chords[i].count && r.chords[at[i]].notes[size_t(k)] == v.chords[i].notes[size_t(k)], v.name);
        CHECK(r.chords[4].slideFrom[1] == -3 && r.chords[0].slideFrom[1] == 0 && r.chords[3].slideFrom[1] == 0, "rope");
        CHECK(r.chords[2].symbol == "Am" && r.chords[2].recipe != 0, r.chords[2].symbol);
    }
    // A long one with a melody: sixteen bars, one eighth-note lane.
    Progression longOne;
    for (int i = 0; i < 16; ++i) longOne.add({ (i * 7) % 12, i % 2, 0, false, -1 }, 4, 4);
    for (int mode : { int(melodyOnly), int(chordsAndMelody) })
        for (int scale : { 1, 34 })
        {
            Options o; o.blocks = longOne.forGenerator(); o.mode = mode; o.scale = scale;
            const auto r = generate(o);
            CHECK(r.valid && r.hasMelody && r.melody.length == 128 && r.melodyDivision == 2 && r.bars == 16, r.melody.length);
            int notes = 0; for (int i = 64; i < 128; ++i) notes += r.melody.gates[size_t(i)];
            CHECK(notes > 10, "the second half sings too: " << notes);
        }
    CHECK(mostBars(PnordeMeter::m44) == 16 && mostBars(PnordeMeter::m128) == 10 && mostBars(PnordeMeter::m54) == 12, "bars per meter");
    std::cout << "engine: " << made << " compositions from blocks\n";
}

// ENDING ...: every cadence replaces the last chords and keeps the length of the song.
static void cadences()
{
    using PnordeProgression::Progression;
    int tested = 0;
    for (const auto& l : PnordeTheory::lessons())
    {
        if (l.topic != PnordeTheory::endings) continue;
        const auto chords = PnordeTheory::lessonChords(l, 2, l.mode);
        auto p = Progression::fromRoman("I V vi IV I V vi IV", 2, 2, 4);
        CHECK(p.endWith(chords, 4, 4), l.name);
        CHECK(p.size() == 8 && p.beats() == 16, l.name << " keeps the length");
        for (size_t i = 0; i < chords.size(); ++i) CHECK(p.blocks[8 - chords.size() + i].chord == chords[i], l.name);
        CHECK(p.blocks[0].chord.root == 2 && p.blocks[1].chord.root == 9, "the beginning stays");
        Progression empty;
        CHECK(empty.endWith(chords, 4, 4) && empty.size() == static_cast<int>(chords.size()), "an empty strip becomes the cadence");
        ++tested;
    }
    CHECK(tested >= 14, tested);
}
int main(int argc, char**)
{
    rings();
    theory(); teaching(); cadences(); blocks(); leading(argc > 1); engine();
    if (failures == 0) std::cout << "PASS: v0.12.0 PROGRESSION maths\n";
    else std::cout << failures << " FAILURES\n";
    return failures == 0 ? 0 : 1;
}
