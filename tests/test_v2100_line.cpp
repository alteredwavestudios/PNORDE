// v0.21.0 LINE: melody colours, bass lines in SEQ + PITCH, your line on a neck, PRACTICE, clips that start on time.
//   (no arguments)        every check, one after the other
//   --only a|b|c...       one group, to run them side by side
//                         a MIDI CLIPS: read as strictly as a DAW does
//                         b NAMES and TIMELINE: G sharp or A flat, BAR 1 2 3 4
//                         c COLOURS: sweet, open, strong, dreamy, floating, free; steps and leaps; your own rhythm
//                         d BASS LINES as ordinary SEQ + PITCH notes
//                         e the MELODY | BASS LINE page: APPLY = what is drawn, KEEP MY MELODY, memory, arrows
//                         f RHYTHM: PITCH PLAYS A melody or a bass line
//                         g an old BASS lane moves into SEQ + PITCH and sounds the same
//                         h LEARN, YOUR LINE: picture = tape = lanes, practice, nothing overlaps
//                         i THE LANES: what the lesson reads is what the player plays, with hundreds of random lanes
//                         j LEARN while it plays: switches, other chords, PLAY, capo, left-handed, chords of the CHORD lane
//   --pictures <folder>   draws the windows
#define PNORDE_TEST_LOOKS_INSIDE 1
#include "ComposerRig.h"
#include "SongList.h"
#include "StrictMidi.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <vector>

using P = PolyrhythmMIDIProcessor;
using W = PnordeComposerPanel;
namespace X = PnordeMidiExport;

// ---- a: clips -----------------------------------------------------------------------------------------------------
// Every genre and mode, several meters and seeds: the file is right, starts on time and is as long as its bars.
static void clips()
{
    int files = 0, pressed = 0; double latest = 0.0;
    for (int genre = 0; genre < PnordeBand::genreCount; ++genre) for (int mode : { int(PnordeBand::chordsOnly), int(PnordeBand::melodyOnly), int(PnordeBand::chordsAndMelody) }) for (int seed : { 1, 7, 90 }) for (int tune : { 0, 1 }) for (int meter : { -1, int(PnordeMeter::m44), 1, 3 })
    {
        PnordeBand::Options o; o.genre = genre; o.mode = mode; o.seed = std::uint32_t(seed); o.tuneOn = tune != 0; if (meter >= 0) o.meter = meter;
        const auto r = PnordeBand::generate(o); if (!r.valid) continue;
        for (int part : { 0, 1 })
        {
            std::vector<X::Control> controls;
            const auto notes = part == 1 ? X::renderMelody(r) : X::renderChords(r, 120.0, PnordeFeel::automatic, &controls);
            if (notes.empty()) continue;
            const double beats = r.bars * r.barSteps / 4.0;
            const auto c = StrictMidi::read(X::writeFile(notes, 120.0, "clip", 0, controls, r.meter, beats));
            const juce::String where = juce::String(PnordeBand::genreName(genre)) + " mode " + juce::String(mode) + " seed " + juce::String(seed) + (part == 1 ? " melody" : " chords");
            CHECK(c.wrong.empty(), where << ": " << c.wrong); if (!c.wrong.empty()) continue;
            CHECK(c.notes.size() == notes.size(), where << ": " << c.notes.size() << " notes of " << notes.size());
            CHECK(std::abs(c.beats - beats) < 0.02, where << ": " << c.beats << " beats, " << beats << " expected");
            double first = 1.0e9, asked = 1.0e9; for (const auto& n : c.notes) first = std::min(first, n.start); for (const auto& n : notes) asked = std::min(asked, n.start);
            CHECK(std::abs(first - asked) < 0.002, where << ": starts at " << first << ", asked " << asked);
            if (part == 0) latest = std::max(latest, first);
            ++files; pressed += c.controls > 0 ? 1 : 0;
        }
    }
    CHECK(files > 400 && pressed > 100, files << " clips, " << pressed << " with pressure, bends or a pedal"); CHECK(latest < 2.0, "the latest first chord: beat " << latest);      // off-beat strums begin after the beat on purpose
    std::cout << files << " clips (" << pressed << " with controls); the latest first stroke of a chord clip is at beat " << latest << "\n";
    // a program change and a pressure have one data byte; and the reader itself notices the old mistake
    const auto good = X::writeFile({ { 0, 1, 60, 100 } }, 120.0, "x", 0, { { 0.0, 0xD0, 64, 0 } }); CHECK(StrictMidi::read(good).wrong.empty(), StrictMidi::read(good).wrong);
    auto old = good; for (size_t i = 22; i + 1 < old.size(); ++i) if (old[i] == 0xD0 && old[i + 1] == 64) { old.insert(old.begin() + long(i) + 2, std::uint8_t(0)); old[21] = std::uint8_t(old[21] + 1); break; }
    const auto seen = StrictMidi::read(old); CHECK(!seen.wrong.empty() || seen.notes.empty() || seen.notes.front().start > 1.0, "the reader sees the mistake of v0.20.0");
    // The clips that are really dragged: the files on the disk.
    {
        Composer c(pianoPop); auto& w = c.panel();
        for (int part : { 0, 1 }) if (const auto file = w.writeMidi(part); file.existsAsFile())
        { juce::MemoryBlock m; file.loadFileAsData(m); const auto* d = static_cast<const std::uint8_t*>(m.getData()); const auto r = StrictMidi::read({ d, d + m.getSize() }); CHECK(r.wrong.empty(), r.wrong); CHECK(!r.notes.empty() && r.notes.front().start < 0.2, "the file starts at once"); }
    }
}

// ---- b: names -----------------------------------------------------------------------------------------------------
static juce::String typed(const std::string& s)      // the real signs as # and b
{ std::string t; for (size_t i = 0; i < s.size(); ++i) if (s.compare(i, 3, "\xe2\x99\xaf") == 0) { t += '#'; i += 2; } else if (s.compare(i, 3, "\xe2\x99\xad") == 0) { t += 'b'; i += 2; } else t += s[i]; return juce::String::fromUTF8(t.c_str()); }
static void spelling()
{
    constexpr int major = 0xAB5, minor = 0x5AD;
    const auto row = [](int key, int steps) { const PnordeSpelling::Names n(key, steps); juce::String s; for (int i = 0; i < 12; ++i) if (steps >> i & 1) s << (s.isEmpty() ? "" : " ") << typed(n.of(key + i)); return s; };
    // The scales as every theory book writes them (E sharp, C flat ... stay plain on purpose).
    for (const auto& [key, steps, text] : std::initializer_list<std::tuple<int, int, const char*>> {
        { 0, major, "C D E F G A B" }, { 7, major, "G A B C D E F#" }, { 2, major, "D E F# G A B C#" }, { 9, major, "A B C# D E F# G#" }, { 4, major, "E F# G# A B C# D#" }, { 11, major, "B C# D# E F# G# A#" },
        { 5, major, "F G A Bb C D E" }, { 10, major, "Bb C D Eb F G A" }, { 3, major, "Eb F G Ab Bb C D" }, { 8, major, "Ab Bb C Db Eb F G" }, { 1, major, "Db Eb F Gb Ab Bb C" }, { 6, major, "F# G# A# B C# D# F" },
        { 9, minor, "A B C D E F G" }, { 4, minor, "E F# G A B C D" }, { 11, minor, "B C# D E F# G A" }, { 6, minor, "F# G# A B C# D E" }, { 1, minor, "C# D# E F# G# A B" }, { 8, minor, "G# A# B C# D# E F#" },
        { 2, minor, "D E F G A Bb C" }, { 7, minor, "G A Bb C D Eb F" }, { 0, minor, "C D Eb F G Ab Bb" }, { 5, minor, "F G Ab Bb C Db Eb" }, { 10, minor, "Bb C Db Eb F Gb Ab" }, { 3, minor, "Eb F Gb Ab Bb B Db" } })
        CHECK(row(key, steps) == text, "key " << key << ": " << row(key, steps) << ", expected " << text);
    const auto flat = [](const char* s) { std::string t; for (; *s != 0; ++s) t += *s == 'b' ? std::string("\xe2\x99\xad") : std::string(1, *s); return t; };
    CHECK(typed(PnordeSpelling::respell(flat("Abm11"), { 11, major })) == "G#m11", "the chord of the first complaint");
    CHECK(typed(PnordeSpelling::respell(flat("Abmaj7/Eb"), { 3, major })) == "Abmaj7/Eb", "Ab in Eb major"); CHECK(typed(PnordeSpelling::respell(flat("Eb6/9"), { 4, major })) == "D#6/9", "6/9 is not a bass note");
    CHECK(typed(PnordeSpelling::respell(flat("Bb7"), { 0, major })) == "Bb7", "borrowed chords stay flat"); CHECK(typed(PnordeSpelling::respell(flat("Db") + "\xc2\xb0" "7", { 0, major })).startsWith("C#"), "a diminished chord leads up");
    for (const char* odd : { "", "5N", "OFF", "MIC", "hello" }) CHECK(PnordeSpelling::respell(odd, { 11, major }) == odd, "left alone: " << odd);
    for (int key = 0; key < 12; ++key) for (int steps = 1; steps < 4096; steps += 2)
    { const PnordeSpelling::Names n(key, steps); for (int i = 0; i < 12; ++i) for (const auto* t : { &n.of(i), &n.root(i, true) }) { size_t used = 0; CHECK(PnordeSpelling::read(*t, 0, used) == i && used == t->size(), "key " << key << " scale " << steps << ": " << typed(*t) << " is not note " << i); } }
    // in the window, and in the CHORD lane after APPLY
    {
        Composer c("v=1\nseed=5\ngenre=11\nperformer=10\nkey=12\nscale=3\nblocks=8,1,0,0,-1,4,,;11,0,0,0,-1,4,,;4,0,0,0,-1,2,,;6,0,0,0,-1,6,,"); auto& w = c.panel();
        CHECK(typed(w.nameOf(w.chordAt(0)).toStdString()) == "G#m", w.nameOf(w.chordAt(0))); CHECK(w.spelled(w.chordAt(1), 63).startsWith("D"), w.spelled(w.chordAt(1), 63));
        c.press("APPLY"); pump(20); CHECK(typed(c.r.editor->chordLabelForStep(0)).startsWith("G#m"), typed(c.r.editor->chordLabelForStep(0)));
        c.r.p.setScale(0); CHECK(typed(c.r.editor->chordLabelForStep(0)).startsWith("G#m"), "CHROMATIC: the chords tell the key, " << typed(c.r.editor->chordLabelForStep(0)));
        CHECK(w.lengthName(4) == "1 BAR" && w.lengthName(8) == "2 BARS" && w.lengthName(2) == "HALF A BAR" && w.lengthName(1) == "1 BEAT" && w.lengthName(6) == "6 BEATS", "lengths in words");
    }
}

// ---- c: melody colours ----------------------------------------------------------------------------------------------
namespace M = PnordeMelody;
static std::vector<M::ChordIn> someChords(juce::Random& dice, int bars)
{
    // sevenths, triads, sus and minor chords on every step of C major
    static const int shapes[][5] { { 0, 4, 7, -1, 0 }, { 0, 3, 7, -1, 0 }, { 0, 4, 7, 11, 0 }, { 0, 3, 7, 10, 0 }, { 0, 4, 7, 10, 0 }, { 0, 5, 7, -1, 0 }, { 0, 3, 6, 10, 0 } };
    static const int roots[] { 0, 2, 4, 5, 7, 9, 11 };
    std::vector<M::ChordIn> out;
    for (int b = 0; b < bars; ++b)
    {
        M::ChordIn c; c.start = b * 16; c.length = 16; c.root = roots[dice.nextInt(7)]; const auto& s = shapes[dice.nextInt(7)];
        for (int i = 0; i < 4; ++i) if (s[i] >= 0) c.notes |= 1 << ((c.root + s[i]) % 12);
        c.top = 64 + dice.nextInt(8); out.push_back(c);
    }
    return out;
}
static void colours()
{
    juce::Random dice(77);
    std::array<double, M::colourCount> hit {}, all {}, first {};
    std::array<double, M::movesCount> far {}, moves {};
    int free = 0, tunes = 0, rubs = 0;
    for (int t = 0; t < 420; ++t)
    {
        const auto chords = someChords(dice, 4 + 4 * (t % 2));
        M::Wishes w; w.length = int(chords.size()) * 16; w.seed = std::uint32_t(dice.nextInt()) | 1u; w.chordNotes = 65 + dice.nextInt(36); w.tension = dice.nextInt(101); w.busy = dice.nextInt(101); w.shape = dice.nextInt(M::shapeCount);
        w.colour = t % M::colourCount; w.moves = t / M::colourCount % M::movesCount; w.reach = t % 5 == 0 ? dice.nextInt(101) : 50; w.repeats = t % 7 == 0 ? dice.nextInt(101) : 50;
        const auto line = M::make(chords, w); CHECK(!line.empty(), "a melody"); ++tunes;
        for (size_t i = 0; i < line.notes.size(); ++i)
        {
            const auto& n = line.notes[i]; const auto& c = chords[size_t(n.chord)]; const int up = ((n.pitch / 10 - c.root) % 12 + 12) % 12; const bool in = (c.notes >> (n.pitch / 10 % 12) & 1) != 0;
            CHECK(n.pitch >= line.low && n.pitch <= line.high, "in its range"); CHECK((0xAB5 >> (n.pitch / 10 % 12) & 1) || line.borrowed, "in the key");
            if (n.job == M::unexplained) ++free;
            if (n.job == M::colourNote) { CHECK(!in && w.colour != M::sweet, "a colour note is not in the chord"); if (c.notes >> ((n.pitch / 10 + 11) % 12) & 1) ++rubs; }
            if (n.job == M::chordNote) CHECK(in, "a chord note is in the chord");
            const bool strong = n.start % 8 == 0 && n.length >= 3;
            if (strong) for (int colour = 0; colour < M::colourCount; ++colour) if (colour == w.colour) { all[size_t(colour)] += 1; hit[size_t(colour)] += M::detail::likes(colour, up) > 0.5; }
            if (strong) first[size_t(w.colour)] += M::detail::likes(M::dreamy, up) > 0.5;
            if (i > 0) { far[size_t(w.moves)] += std::abs(n.pitch - line.notes[i - 1].pitch) / 10.0; moves[size_t(w.moves)] += 1; }
        }
        auto again = line.notes; M::jobsOf(again, chords, w); int other = 0; for (size_t i = 0; i < again.size(); ++i) other += again[i].job != line.notes[i].job; CHECK(other == 0, other << " jobs read differently, colour " << w.colour);
        // an octave down: the same melody
        auto low = w; low.height = -2; const auto down = M::make(chords, low); bool same = down.notes.size() == line.notes.size(); for (size_t i = 0; same && i < line.notes.size(); ++i) same = down.notes[i].pitch == line.notes[i].pitch - 120 && down.notes[i].start == line.notes[i].start; CHECK(same, "ONE OCTAVE DOWN is the same melody");
        // a rhythm of your own
        auto mine = w; std::set<int> starts; for (int k = 0; k < 9; ++k) starts.insert(dice.nextInt(w.length)); starts.insert(0); for (int s : starts) mine.given.push_back({ s, 1 + dice.nextInt(6) });
        const auto own = M::make(chords, mine); bool fits = own.notes.size() == starts.size(); size_t k = 0; for (int s : starts) if (fits && own.notes[k++].start != s) fits = false; CHECK(fits, "one note for every hit: " << own.notes.size() << " of " << starts.size());
    }
    CHECK(free == 0, free << " notes without a job"); CHECK(rubs == 0, rubs << " colour notes rub against the chord");
    std::cout << tunes << " melodies. Strong notes that have the colour:"; for (int c = 1; c < M::freeColour; ++c) { const double share = 100.0 * hit[size_t(c)] / std::max(1.0, all[size_t(c)]); std::cout << "  " << M::colourName(c) << " " << int(share) << " %"; CHECK(share > 55.0, M::colourName(c) << " is heard: " << share << " %"); }
    const double sweet = 100.0 * first[0] / std::max(1.0, all[0]), dreamy = 100.0 * first[M::dreamy] / std::max(1.0, all[M::dreamy]); std::cout << "  (7ths and 9ths in SWEET: " << int(sweet) << " %)\n"; CHECK(dreamy > sweet + 25.0, "DREAMY differs from SWEET");
    const auto step = [&](int m) { return far[size_t(m)] / std::max(1.0, moves[size_t(m)]); }; std::cout << "half steps from note to note: STEPS " << step(M::inSteps) << ", A MIX " << step(M::aMix) << ", BIG LEAPS " << step(M::bigLeaps) << "\n";
    CHECK(step(M::inSteps) + 0.3 < step(M::aMix) && step(M::aMix) + 1.0 < step(M::bigLeaps), "STEPS < A MIX < BIG LEAPS");
}

// ---- d: bass lines ----------------------------------------------------------------------------------------------------
namespace B = PnordeBassLines;
static void bassLines()
{
    int lines = 0, notes = 0, roots = 0, changes = 0, led[3] {}, ends[3] {}; std::set<std::string> different;
    for (int genre = 0; genre < PnordeBand::genreCount; genre += 3) for (int idea = 0; idea < B::ideaCount; ++idea) for (int meter : { 0, 1, 4 }) for (int k = 0; k < 2; ++k)
    {
        PnordeBand::Options o; o.genre = genre; o.mode = k == 0 ? PnordeBand::chordsAndMelody : PnordeBand::melodyOnly; o.seed = std::uint32_t(genre * 31 + idea + 1); o.meter = meter; o.key = (genre + idea) % 12; o.strums = idea % 2 == 0; o.bars = k == 0 ? 4 : 8;
        o.tuneOn = true; o.lineKind = PnordeBand::bassLine; o.bass.idea = idea; o.bass.seed = k == 0 ? 0u : std::uint32_t(idea * 7 + 1); o.bass.lowest = k == 0 ? 28 : idea % 2 == 0 ? 23 : 24; o.tune.borrow = idea % 3 != 0;
        const auto r = PnordeBand::generate(o); if (!r.valid) continue; ++lines;
        const juce::String where = juce::String(PnordeBand::genreName(genre)) + " " + B::idea(idea).name + " meter " + juce::String(meter) + " " + juce::String(k);
        CHECK(r.hasMelody && r.lineKind == PnordeBand::bassLine, where << ": a line"); if (!r.hasMelody) continue;
        // 1. The lanes hold the picture, and the clip holds the lanes.
        const auto clip = X::renderMelody(r); CHECK(clip.size() == r.line.notes.size(), where << ": " << clip.size() << " notes in the clip, " << r.line.notes.size() << " in the picture");
        for (size_t i = 0; i < std::min(clip.size(), r.line.notes.size()); ++i)
        {
            const auto& n = r.line.notes[i]; CHECK(clip[i].note * 10 == n.pitch, where << ": note " << i << " is " << clip[i].note << ", drawn " << n.pitch); CHECK(clip[i].note >= o.bass.lowest && clip[i].note <= o.bass.lowest + 38, where << ": " << clip[i].note);
            CHECK(std::abs(clip[i].start - n.start / 4.0) < 0.26, where << ": starts at " << clip[i].start << ", drawn " << n.start / 4.0); ++notes;
        }
        const auto file = StrictMidi::read(X::writeFile(clip, 100.0, "bass", 0, {}, r.meter, r.bars * r.barSteps / 4.0)); CHECK(file.wrong.empty(), where << ": " << file.wrong);
        // 2. A new chord starts on its root, when the idea says so.
        if (B::idea(idea).roots && r.melodyDivision == 1)
            for (const auto& c : r.under) for (const auto& n : r.line.notes) if (n.start == c.start) { ++changes; const int slot = c.start / std::max(1, r.barSteps / r.perBar); const auto& s = r.chords[size_t(slot) % r.chords.size()]; roots += (n.pitch / 10) % 12 == c.root || (s.bass >= 0 && (n.pitch / 10) % 12 == s.bass % 12); }
        // 3. Only notes of the scale, when you want that.
        if (!o.tune.borrow && !r.microMelody && r.scale != 0) { int out = 0; for (const auto& n : r.line.notes) out += std::find(r.asked.scale.begin(), r.asked.scale.end(), (((n.pitch / 10 - r.key) % 12 + 12) % 12) * 10) == r.asked.scale.end(); if (r.asked.scale.size() == 7) CHECK(out == 0, where << ": " << out << " notes outside the scale"); }
        if (genre == 9) { std::string s; for (const auto& n : r.line.notes) s += std::to_string(n.start) + ":" + std::to_string(n.pitch - r.key * 10) + " "; different.insert(std::to_string(meter) + std::to_string(k) + s); }
    }
    CHECK(lines > 1500, lines << " lines"); CHECK(changes > 1000 && roots * 100 >= changes * 97, roots << " of " << changes << " new chords start on their root"); CHECK(different.size() > 100, different.size() << " different lines");
    std::cout << lines << " bass lines, " << notes << " notes; " << 100 * roots / std::max(1, changes) << " % of the new chords start on their root\n";
    // LEAD INTO CHORDS is heard
    for (int which = 0; which < 3; ++which) for (int seed = 1; seed < 60; ++seed) for (int idea : { int(B::eighths), int(B::rootFive), int(B::onTheBeat), int(B::longNotes) })
    {
        PnordeBand::Options o; o.genre = PnordeBand::Pop; o.mode = PnordeBand::melodyOnly; o.seed = std::uint32_t(seed); o.tuneOn = true; o.lineKind = PnordeBand::bassLine; o.bass.idea = idea; o.bass.seed = std::uint32_t(seed); o.bass.lead = which * 50;
        const auto r = PnordeBand::generate(o); const auto& n = r.line.notes;
        for (size_t c = 1; c < r.under.size(); ++c) for (size_t i = 1; i < n.size(); ++i) if (n[i].start == r.under[c].start) { ++ends[which]; const int by = std::abs(n[i].pitch - n[i - 1].pitch) / 10; led[which] += by == 1 || by == 2; }
    }
    const auto part = [&](int i) { return 100 * led[i] / std::max(1, ends[i]); }; std::cout << "LEAD INTO CHORDS: " << part(0) << " / " << part(1) << " / " << part(2) << " % of the chords are reached by a step\n"; CHECK(part(0) < part(1) && part(1) + 20 < part(2), "never, as meant, always");
}

// ---- pictures ---------------------------------------------------------------------------------------------------------
// ---- e f g: the windows ---------------------------------------------------------------------------------------------
using R = PnordeRhythmPanel;
static juce::MemoryBlock songOf(P& p) { juce::MemoryBlock m; p.writeSong(m); return m; }
// What is different between two songs, in words (for a failure).
// PNORDE counts how often its sequence was started again (pn_reset_counter); that is no part of the music.
static juce::String difference(const juce::MemoryBlock& a, const juce::MemoryBlock& b)
{
    const auto x = juce::AudioProcessor::getXmlFromBinary(a.getData(), int(a.getSize())), y = juce::AudioProcessor::getXmlFromBinary(b.getData(), int(b.getSize())); if (x == nullptr || y == nullptr) return "unreadable";
    for (auto* z : { x.get(), y.get() }) { z->removeAttribute("PnordeRhythmMemory"); for (const char* id : { "pn_reset_counter", "pn_program_slot" }) if (auto* c = z->getChildByAttribute("id", id)) z->removeChildElement(c, true); z->removeAttribute("PnordeProgramSlot0"); z->removeAttribute("pn_program_slot"); }
    juce::String s; for (int i = 0; i < x->getNumAttributes(); ++i) if (const auto n = x->getAttributeName(i); y->getStringAttribute(n) != x->getAttributeValue(i)) s << n << ": " << x->getAttributeValue(i).substring(0, 50) << " / " << y->getStringAttribute(n).substring(0, 50) << "; ";
    for (int i = 0; i < y->getNumAttributes(); ++i) if (!x->hasAttribute(y->getAttributeName(i))) s << "+" << y->getAttributeName(i) << "; ";
    for (auto* c : x->getChildIterator()) if (auto* d = y->getChildByAttribute("id", c->getStringAttribute("id")); d == nullptr || !d->isEquivalentTo(c, true)) s << c->getStringAttribute("id") << " " << c->getStringAttribute("value") << " / " << (d == nullptr ? juce::String("-") : d->getStringAttribute("value")) << "; "; return s.substring(0, 700);
}
static bool alike(P& p, const juce::MemoryBlock& before) { const auto d = difference(before, songOf(p)); if (d.isNotEmpty()) std::cout << "   different: " << d.substring(0, 300) << "\n"; return d.isEmpty(); }
struct Sound { double at, end; int note, velocity; };
// What the plug-in plays from bar 1 on, notes joined on and off.
static std::vector<Sound> sounding(Rig& r, double beats)
{
    r.p.requestSequenceReset(); std::vector<Sound> out; std::map<int, Sound> open;
    for (const auto& [at, m] : r.listen(beats))
    {
        if (!m.isNoteOnOrOff()) continue;
        const int id = m.getChannel() * 200 + m.getNoteNumber();
        if (const auto it = open.find(id); it != open.end()) { it->second.end = at; out.push_back(it->second); open.erase(it); }
        if (m.isNoteOn()) open[id] = { at, 0.0, m.getNoteNumber(), m.getVelocity() };
    }
    for (auto& [id, s] : open) { s.end = beats; out.push_back(s); }
    std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.at != b.at ? a.at < b.at : a.note < b.note; });
    return out;
}
// Is every note of the drawn line heard at its time?
static int missing(const PnordeBand::Result& r, const std::vector<Sound>& heard, juce::String& first, int up)
{
    int lost = 0;
    const PnordeMelody::Note* last = nullptr;
    for (const auto& n : r.line.notes)
    {
        // the same note twice in a row is tied: it does not start again
        const bool tied = last != nullptr && last->pitch == n.pitch && last->start + last->length >= n.start; last = &n; if (tied) continue;
        const bool there = std::any_of(heard.begin(), heard.end(), [&](const Sound& s) { return s.note == n.pitch / 10 + up && std::abs(s.at - n.start * 0.25) < 0.20; });
        if (!there && ++lost == 1) first = "note " + juce::String(n.pitch / 10) + " at step " + juce::String(n.start);
    }
    return lost;
}
static void linePage()
{
    int lines = 0, notes = 0;
    for (int genre : { 0, 3, 7, 11, 16, 21 }) for (int setting : { 0, 1, 2 })
    {
        const juce::String where = "genre " + juce::String(genre) + ", setting " + juce::String(setting) + ": ";
        Composer c("v=1\nseed=" + juce::String(genre + 3) + "\ngenre=" + juce::String(genre + 1) + "\nperformer=10\nkey=" + juce::String(1 + genre % 12) + "\nscale=" + juce::String(2 + genre % 2) + "\nblocks=0,0,0,0,-1,4,,;9,1,0,0,-1,4,,;5,0,0,0,-1,4,,;7,0,0,0,-1,4,,");
        auto& p = c.r.p; if (setting == 1) p.setGlobalOctave(-1); if (setting == 2) p.lowPitchAnchor = false;
        c.press("4  MELODY"); c.panel().setMoreTools(0); c.press("BOTH"); const auto melody = c.panel().result.line.notes; const auto plain = c.panel().songNumber();
        c.press("BASS LINE"); auto& w = c.panel(); CHECK(w.result.lineKind == PnordeBand::bassLine && w.result.line.high < 640 && w.result.line.low >= 280, where << "it is low: " << w.result.line.low << " to " << w.result.line.high);
        c.press("MELODY"); CHECK(w.songNumber() == plain && w.result.line.notes.size() == melody.size(), where << "back to MELODY: the same melody"); c.press("BASS LINE");
        for (int kind : { 1, 0 })
        {
            c.press(kind == 1 ? "BASS LINE" : "MELODY"); if (kind == 0 && setting != 0) continue;        // a melody goes with GLOBAL OCTAVE, as it always did
            c.press("APPLY"); pump(10); CHECK(!w.askBox.open(), where << "nothing of yours was in the lanes: no question"); CHECK(c.r.editor->lanesHoldLine(w.result), where << "the lanes hold the line");
            const auto heard = sounding(c.r, 16.0); juce::String lost; const int gone = missing(w.result, heard, lost, kind == 1 ? 0 : p.getLowPitchAnchor() ? -12 : 0); if (gone > 0 && genre == 0) { for (const auto& n : w.result.line.notes) if (n.start > 40 && n.start < 54) std::cout << "   drawn " << n.start * 0.25 << " " << n.length * 0.25 << " " << n.pitch / 10 << "\n"; for (const auto& s : heard) if (s.at > 10.9 && s.at < 13.0) std::cout << "   heard " << s.at << " " << s.end << " " << s.note << "\n"; } CHECK(gone == 0, where << (kind ? "bass: " : "melody: ") << gone << " of " << int(w.result.line.notes.size()) << " drawn notes are not heard, " << lost);
            ++lines; notes += int(w.result.line.notes.size());
        }
        // closed and opened again: the same line, and an arrow takes it along
        c.press("BASS LINE"); c.press("APPLY"); pump(5); const auto number = w.songNumber(); const auto memory = p.getCompositionMemory(); c.r.editor->dismissContainedPanel(); pump(10); c.r.editor->showBandPanel(); pump(20);
        auto& again = c.panel(); CHECK(again.songNumber() == number && again.result.lineKind == PnordeBand::bassLine, where << "opened again: the same line"); CHECK(c.r.editor->lanesHoldLine(again.result), where << "and it is the one in the lanes");
        const auto before = songOf(p); again.shiftSong(0, 1); const bool moved = again.songNumber() != number; pump(5); CHECK(moved && songOf(p) != before && c.r.editor->lanesHoldLine(again.result), where << "WHOLE SONG up: the bass goes along");
        again.shiftSong(0, -1); pump(5); CHECK(c.r.editor->lanesHoldLine(again.result) && again.songNumber() == number, where << "and back");
    }
    // KEEP MY MELODY
    {
        Composer c(pianoPop); auto& p = c.r.p; auto& w = c.panel(); c.press("4  MELODY"); w.setMoreTools(0); c.press("BOTH"); c.press("APPLY"); pump(10);
        for (int i = 0; i < 8; ++i) p.setLaneValue(1, i, i * 10);
        c.press("NEW MELODY"); const auto mine = songOf(p); c.press("APPLY"); pump(5); CHECK(w.askBox.open() && alike(p, mine), "your own notes: it asks, and nothing is written before you answer");
        w.askBox.choose(2); pump(5); CHECK(alike(p, mine) && !w.live.getToggleState(), "CANCEL changes nothing");
        c.press("APPLY"); pump(5); w.askBox.choose(1); pump(5); bool kept = true; for (int i = 0; i < 8; ++i) kept = kept && p.getLaneValue(1, i) == i * 10; CHECK(kept && p.getChordLaneShown(), "KEEP MY MELODY keeps it");
        c.press("APPLY"); pump(5); CHECK(!w.askBox.open(), "it asks once");
        c.press("NEW MELODY"); c.press("APPLY"); pump(5); CHECK(w.askBox.open(), "another melody: it asks again"); w.askBox.choose(0); pump(5); CHECK(c.r.editor->lanesHoldLine(w.result), "REPLACE IT writes the new one");
        c.r.editor->undoEdit(); kept = true; for (int i = 0; i < 8; ++i) kept = kept && p.getLaneValue(1, i) == i * 10; CHECK(kept, "UNDO brings your melody back");
    }
    // the GENERATE menu opens this page
    { Rig r; const auto empty = songOf(r.p); r.editor->showBassLine(); pump(20); auto* w = dynamic_cast<W*>(r.panelWith("APPLY")); CHECK(w != nullptr && w->page == W::melodyPage && w->tune.kind == PnordeBand::bassLine, "BASS LINE... opens page 4: page " << (w != nullptr ? w->page : -1) << ", kind " << (w != nullptr ? w->result.lineKind : -1) << ", tune " << (w != nullptr ? w->tune.kind : -1)); juce::ignoreUnused(empty); CHECK(!r.p.getBassOn() && r.p.getLaneLength(0) == 16, "and writes nothing"); }
    std::cout << lines << " lines applied, " << notes << " notes: all heard as drawn; KEEP, REPLACE, CANCEL, UNDO\n";
}
static void rhythmLine()
{
    int tried = 0, onRoot = 0, starts = 0;
    for (int genre : { 0, 3, 8, 11, 17 }) for (int length : { 16, 32 }) for (int kind : { 0, 1 })
    {
        Composer c("v=1\nseed=5\ngenre=" + juce::String(genre + 1) + "\nperformer=1\nkey=" + juce::String(1 + genre % 12) + "\nscale=" + juce::String(2 + genre % 2) + "\nblocks=0,0,0,0,-1,4,,;9,1,0,0,-1,4,,;5,0,0,0,-1,4,,;7,0,0,0,-1,4,,"); auto& p = c.r.p; auto& e = *c.r.editor;
        c.press("APPLY"); pump(5); e.dismissContainedPanel(); pump(5); if (genre == 3) p.setGlobalOctave(1);
        const auto untouched = songOf(p); e.showRhythmPanel(); pump(10); auto& w = *dynamic_cast<R*>(c.r.panelWith("REROLL")); w.stopTimer();
        CHECK(!w.basslineTab.isVisible() && !w.lineMelody.isVisible(), "a new song has no BASS tab; without PITCH there is no choice");
        for (auto& l : w.lanes) if (l.lane.row == 1 || l.lane.row == 4) l.ticked = true; for (auto& l : w.lanes) if (l.lane.row == 0) l.lane.length = length; w.changed(); CHECK(w.lineMelody.isVisible() && w.lineColour.isVisible() && !w.lineIdea.isVisible(), "PITCH ticked: MELODY | BASS LINE");
        const auto usual = w.output; w.lineColour.setSelectedId(3, juce::sendNotificationSync); w.lineColour.setSelectedId(1, juce::sendNotificationSync);
        bool same = usual.size() == w.output.size(); for (size_t i = 0; same && i < usual.size(); ++i) same = usual[i].values == w.output[i].values && usual[i].length == w.output[i].length; CHECK(same, "LIKE THE STYLE is what RHYTHM has always written");
        if (kind == 1) c.r.press("BASS LINE", "REROLL"); else w.lineColour.setSelectedId(5, juce::sendNotificationSync);
        for (int idea : { 0, 1, 5 })
        {
            if (kind == 1) w.lineIdea.setSelectedId(idea + 1, juce::sendNotificationSync); else c.r.press("REROLL", "REROLL");
            CHECK(w.writesLine(), "a line was made"); w.write(); pump(5);
            const int mask = PnordeTheory::scaleNotes(p.getKey(), p.getScale()), steps = p.getLaneLength(0), notes = p.getLaneLength(1); CHECK(notes == p.getLaneLength(4) && notes % steps == 0, "PITCH and OCTAVE turn with SEQ: " << notes << " / " << steps);
            const auto song = e.bassSongNow(nullptr); const double each = w.output.front().stepBeats; double last = -1.0;
            for (int i = 0; i < notes; ++i) if (p.getStepEnabled(i % steps))
            {
                const int note = (p.getLowPitchAnchor() ? 48 : 60) + p.getKey() + (p.getGlobalOctave() + p.getLaneValue(4, i)) * 12 + juce::roundToInt(p.getLaneValue(1, i) / 10.0); ++tried;
                CHECK(mask >> (note % 12) & 1, "genre " << genre << ": note " << note << " is outside the SCALE");
                if (kind == 1) { CHECK(note >= 28 && note < 64, "genre " << genre << ": bass note " << note); const double at = i * each; double begins = 0.0; for (const auto& ch : song.chords) if (ch.start <= at + 1.0e-6) begins = ch.start; if (begins != last) { const auto h = song.at(at); const int root = h.bass >= 0 ? h.bass : h.root; if (mask >> root & 1) { ++starts; onRoot += root == note % 12; } } last = begins; }
            }
        }
        const auto memory = w.memory(); { Rig other; other.p.setRhythmMemory(memory); other.editor->showRhythmPanel(); pump(5); auto& o = *dynamic_cast<R*>(other.panelWith("REROLL")); CHECK(o.line.kind == w.line.kind && o.line.colour == w.line.colour && o.line.idea == w.line.idea, "remembered"); }
        CHECK(memory.contains("line") == true, "saved"); e.dismissContainedPanel(); pump(5); e.undoEdit(); CHECK(alike(p, untouched), "UNDO brings everything back");
    }
    CHECK(onRoot >= starts * 9 / 10, onRoot << " of " << starts << " chords start on their root");
    { Rig r; r.editor->showRhythmPanel(); pump(5); auto& w = *dynamic_cast<R*>(r.panelWith("REROLL")); CHECK(!w.memory().contains("line"), "nothing chosen: nothing new is saved"); }
    std::cout << tried << " notes on the hits of RHYTHM, all in the SCALE; " << onRoot << " of " << starts << " chords start on their root\n";
}
static void moveOldBass()
{
    int moved = 0, stayed = 0, all = 0;
    for (int genre : { 0, 2, 5, 9, 11, 14, 18, 22 }) for (int idea = 0; idea < PnordeBassLines::ideaCount; ++idea)
    {
        const juce::String where = "genre " + juce::String(genre) + ", idea " + juce::String(idea) + ": ";
        Composer c("v=1\nseed=" + juce::String(genre + 7) + "\ngenre=" + juce::String(genre + 1) + "\nperformer=1\nmode=1\nkey=" + juce::String(1 + genre % 12) + "\nscale=" + juce::String(2 + genre % 3) + "\nstrums=1\nblocks=0,0,0,0,-1,4,,;9,1,0,0,-1,4,,;5,0,0,0,-1,4,,;7,0,0,0,-1,4,,"); auto& p = c.r.p; auto& e = *c.r.editor;
        c.press("APPLY"); pump(3); e.dismissContainedPanel(); pump(3);
        PnordeBassLines::Wish wish; wish.idea = idea; const auto line = PnordeBassLines::write(e.bassAroundNow().song, wish);
        PnordeBassLines::Setting s; s.cells = line.lane.cells; s.length = line.lane.length; s.division = line.division; s.timing = line.timing; s.swing = line.lane.swing; s.lowest = line.lane.lowest; s.on = s.chordLane = true; e.writeBass(s); CHECK(e.bassStripVisible(), where << "an old song shows its lane");
        for (int i = 0; i < 128; ++i) p.setStepEnabled(i, false);        // SEQ holds no notes of its own: they would be replaced
        const auto before = songOf(p); const auto old = sounding(c.r, 16.0);
        e.showRhythmPanel(2); pump(3); auto* w = dynamic_cast<R*>(c.r.panelWith("REROLL")); CHECK(w != nullptr && w->basslineTab.isVisible() && w->bassInto.isVisible(), where << "and has its tab"); e.dismissContainedPanel(); pump(3); CHECK(alike(p, before), where << "looking changes nothing");
        e.askToMoveBass(); if (!e.askBox.open()) { ++stayed; e.notice.reset(); CHECK(alike(p, before), where << "nothing changed"); continue; }
        e.askBox.choose(1); CHECK(alike(p, before), where << "NOT NOW changes nothing"); e.askToMoveBass(); e.askBox.choose(0); pump(3); ++moved; CHECK(!e.bassStripVisible() && !p.getBassOn(), where << "its lane is gone");
        const auto now = sounding(c.r, 16.0); int lost = 0; juce::String first; for (const auto& o : old) if (!std::any_of(now.begin(), now.end(), [&](const Sound& n) { return n.note == o.note && std::abs(n.at - o.at) < 0.03; })) if (++lost == 1) first = "note " + juce::String(o.note) + " at " + juce::String(o.at, 2);
        if (lost > 0 && moved == 1) { for (const auto& o : old) if (o.at < 1.3) std::cout << "   old " << o.at << " " << o.end << " " << o.note << " " << o.velocity << "\n"; for (const auto& o : now) if (o.at < 1.3) std::cout << "   now " << o.at << " " << o.end << " " << o.note << " " << o.velocity << "\n"; }
        int fresh = 0; juce::String extra; for (const auto& n : now) if (!std::any_of(old.begin(), old.end(), [&](const Sound& o) { return n.note == o.note && std::abs(n.at - o.at) < 0.03; })) if (++fresh == 1) extra = "note " + juce::String(n.note) + " at " + juce::String(n.at, 2);
        all += int(old.size()); CHECK(lost == 0 && fresh == 0, where << lost << " of " << int(old.size()) << " notes are missing (" << first << "), " << fresh << " are new (" << extra << ")");
        e.undoEdit(); CHECK(alike(p, before), where << "UNDO brings the lane back");
    }
    std::cout << moved << " old bass lanes moved, " << stayed << " stayed where they are; " << all << " notes compared\n"; CHECK(moved > stayed * 4, "most of them can move");
}

// Every part has words, lies inside, and its note is readable: inside too, and not over the part unless there is no other room.
static void checkGuide(PnordeGuide& g, const juce::String& where)
{
    CHECK(g.isVisible() && g.all().size() >= 5, where << ": only " << g.all().size() << " parts");
    const auto room = g.getLocalBounds();
    for (int i = 0; i < static_cast<int>(g.all().size()); ++i)
    {
        g.show(i);
        const auto& s = g.all()[size_t(i)];
        CHECK(g.now() == i && s.title.isNotEmpty() && s.text.length() > 30, where << " " << i + 1);
        CHECK(room.contains(s.area), where << ", " << s.title << ": the part is outside: " << s.area.toString());
        CHECK(room.contains(g.noteBounds()), where << ", " << s.title << ": the note is outside: " << g.noteBounds().toString());
        const auto shared = g.noteBounds().getIntersection(s.area);
        CHECK(shared.isEmpty(), where << ", " << s.title << ": the note hides its part, " << s.area.toString() << " / " << g.noteBounds().toString());
        CHECK(g.laid.getHeight() + 46 + 50 <= g.noteBounds().getHeight() + 1, where << ", " << s.title << ": the text does not fit");
        for (auto* b : { &g.next, &g.done }) CHECK(g.noteBounds().contains(b->getBounds()), where << ": a button outside the note");
        for (const char c : s.text.toStdString() + s.title.toStdString() + s.tryIt.toStdString()) CHECK(static_cast<unsigned char>(c) < 128, where << ", " << s.title << ": a sign nobody can read");
    }
    g.show(0);
}
// ---- h: LEARN, YOUR LINE -------------------------------------------------------------------------------------------
static void tidy(W& w, const juce::String& where)
{
    std::vector<juce::Component*> seen; for (auto* c : w.getChildren()) if (c->isVisible() && c != &w.askBox) seen.push_back(c);
    for (size_t i = 0; i < seen.size(); ++i) { CHECK(w.getLocalBounds().contains(seen[i]->getBounds()), where << ": outside the window"); for (size_t k = i + 1; k < seen.size(); ++k) { const auto o = seen[i]->getBounds().getIntersection(seen[k]->getBounds()); const auto text = [](juce::Component* c) { auto* b = dynamic_cast<juce::TextButton*>(c); return b != nullptr ? b->getButtonText() : c->getName() + c->getBounds().toString(); }; CHECK(o.isEmpty(), where << ": " << text(seen[i]) << " lies over " << text(seen[k])); } }
}
static void lesson()
{
    int lines = 0, compared = 0; std::cout << std::unitbuf;
    for (int genre : { 0, 7, 11, 16 }) for (int kind : { 0, 1 }) for (int swing : { 50, 66 })
    {
        const juce::String where = "genre " + juce::String(genre) + ", kind " + juce::String(kind) + ", swing " + juce::String(swing) + ": ";
        Composer c("v=1\nseed=" + juce::String(genre + 3) + "\ngenre=" + juce::String(genre + 1) + "\nperformer=1\nmode=1\nkey=" + juce::String(1 + genre % 12) + "\nscale=" + juce::String(2 + genre % 2) + "\nswing=" + juce::String(swing) + "\ntuneKind=" + juce::String(kind) + "\nblocks=0,0,0,0,-1,4,,;9,1,0,0,-1,4,,;5,0,0,0,-1,4,,;7,0,0,0,-1,4,,"); auto& p = c.r.p; auto& w = c.panel();
        w.setPage(W::melodyPage); const auto number = w.songNumber(); c.press("LEARN TO PLAY IT"); pump(5); CHECK(w.page == W::learnPage && w.myLine() && w.lineHear.isVisible() && w.lineOn.isVisible() && !w.learnOn.isVisible() && !w.lessonPlay.isVisible(), where << "the lesson is open: page " << w.page << w.myLine() << w.lineHear.isVisible() << w.lineOn.isVisible() << w.learnOn.isVisible() << w.lessonPlay.isVisible() << " valid " << w.result.valid << w.result.hasMelody << " mode " << w.result.mode << " kind " << w.result.lineKind); CHECK(w.songNumber() == number, where << "looking changes nothing"); tidy(w, where);
        std::cout << "step 0\n";
        const auto& s = w.shownLine; const auto drawn = PnordeMidiExport::renderMelody(w.result); CHECK(s.size() == int(drawn.size()) && s.low == (kind == 1), where << s.size() << " notes of " << int(drawn.size())); CHECK((s.instrument == PnordeFingering::bassGuitar) == (kind == 1), where << "the usual instrument");
        // the tape strikes exactly the notes of the picture, and nothing hangs
        for (int part : { 2, 0, 1 }) for (double speed : { 1.0, 0.5 })
        {
            w.linePart = part; w.lineChosen = s.size() / 2; double from = 0.0, to = 0.0; w.lineRange(from, to); CHECK(to - from > 0.9 && to - from <= s.total + 1.0e-6 && (part == 2 || to - from <= s.bar + 1.0e-6), where << "piece " << from << " to " << to);
            auto tape = w.lineTape(from, to, speed); tape.tidy(); int struck = 0, wanted = 0; std::map<int, int> on;
            for (const auto& e : tape.events) { CHECK(e.beat >= -1.0e-6 && e.beat <= tape.length + 1.0e-6, where << "inside the tape"); if (e.code < 128) on[e.part * 1000 + e.code] = e.on ? 1 : 0; if (e.on && e.part != PnordeHearLoop::chordPart && e.code < 128) { ++struck; bool there = false; for (int i = 0; i < s.size(); ++i) there = there || (s.midi(i) == e.code && std::abs((s.notes[size_t(i)].start - from) / speed - e.beat) < 1.0e-6); CHECK(there, where << "a note that is not in the picture"); } }
            for (const auto& n : s.notes) wanted += n.start >= from - 1.0e-6 && n.start < to - 0.01; CHECK(struck == wanted, where << struck << " struck, " << wanted << " drawn"); for (const auto& [code, still] : on) CHECK(still == 0, where << "part " << code / 1000 << " note " << code % 1000 << " hangs at the end of the piece");
        }
        std::cout << "step 1\n";
        // now and next follow the music
        w.linePart = 2; w.sounding = W::aLine; w.linePieceFrom = 0.0; w.linePieceTo = s.total;
        for (int i = 0; i < s.size(); ++i) { w.followLine(s.notes[size_t(i)].start + 0.02); const auto m = w.lineMoment(); CHECK(m.now == i && m.next == (i + 1 < s.size() ? i + 1 : 0), where << "note " << i << ": now " << m.now << ", next " << m.next); }
        w.sounding = W::nothing; w.lineStopped();
        std::cout << "step 2\n";
        // what the lanes play is what the lesson shows, also with GLOBAL OCTAVE
        if (kind == 1) p.setGlobalOctave(-1); w.setMode(PnordeBand::melodyOnly); w.applyNow(); pump(5); const auto line = w.laneNotes(); const auto heard = sounding(c.r, juce::jmin(16.0, line.length)); int lost = 0; for (const auto& n : line.notes) lost += n.start < 15.9 && !std::any_of(heard.begin(), heard.end(), [&](const Sound& h) { return h.note == n.note && std::abs(h.at - n.start) < 0.05; }) ? 1 : 0; CHECK(lost == 0 && !line.notes.empty(), where << lost << " of " << int(line.notes.size()) << " notes of SEQ + PITCH are read wrongly"); compared += int(line.notes.size()); ++lines;
        std::cout << "step 3\n";
        CHECK(!w.lanesOffer(), where << "the lanes hold this line: no choice"); if (kind == 1) CHECK(std::abs(line.notes.front().note - drawn.front().note) == 0, where << "the bass sounds where it is drawn");
        p.setLaneValue(1, 0, p.getLaneValue(1, 0) + 20); w.openLineLesson(true); CHECK(w.shownLine.lanes, where << "your own notes are shown"); tidy(w, where + "own notes, ");
        std::cout << "step 4\n";
        // remembered, and the song is the same
        w.lineOn.setSelectedId(4, juce::sendNotificationSync); w.lineWay = 1; w.lineChanged(true); const auto memory = p.getCompositionMemory(); { Rig o; o.p.setCompositionMemory(memory); o.editor->showBandPanel(); pump(5); auto& v = *dynamic_cast<W*>(o.panelWith("APPLY")); CHECK(v.myLine() && v.lineWay == 1 && v.songNumber() == w.songNumber() && (kind == 1 ? v.lineBassOn : v.lineMelodyOn) == 4, where << "remembered"); }
        std::cout << "step 5\n";
        for (const char* tab : { "YOUR SONG", "YOUR STRUM", "ENDINGS", "YOUR LINE", "1  CHORDS", "4  MELODY", "5  LEARN" }) { if (juce::String(tab).startsWith("4")) w.setPage(W::melodyPage); else c.press(tab); tidy(w, where + tab); const bool line_ = juce::String(tab) == "YOUR LINE" || juce::String(tab) == "5  LEARN"; CHECK(w.lineHear.isVisible() == line_ && w.lineTab.isVisible() == (w.page == W::learnPage), where << tab); }
    }
    // PRACTICE: counts, six rounds, each faster; STEADY SPEED; WHOLE SONG
    {
        Composer c("v=1\nseed=5\ngenre=11\nperformer=1\nmode=1\nkey=1\nscale=2\ntuneKind=1\nblocks=0,0,0,0,-1,4,,;9,1,0,0,-1,4,,;5,0,0,0,-1,4,,;7,0,0,0,-1,4,,"); auto& w = c.panel(); w.setPage(W::melodyPage); c.press("LEARN TO PLAY IT"); c.press("PRACTICE"); pump(5);
        CHECK(w.sounding == W::aLine && w.linePractising && w.linePlan.rounds.size() == 6, "PRACTICE plays"); double before = 0.0; for (const auto& r : w.linePlan.rounds) { CHECK(r.speed > before && std::abs(r.length * r.speed - 16.0) < 1.0e-6, "a round: " << r.length * r.speed << " beats at " << r.speed); before = r.speed; }
        w.followLine(0.5); CHECK(w.linePlace.counting == 1 && w.lineBeat < 0.0, "it counts first"); w.followLine(w.linePlan.rounds[2].start + 1.0 / 0.7); CHECK(w.linePlace.round == 2 && std::abs(w.lineBeat - 1.0) < 1.0e-6, "round 3, beat 2: " << w.lineBeat);
        c.press("STEADY SPEED"); { const auto& t = w.machine->loop; CHECK(std::abs(t.loopStart - w.linePlan.rounds[2].start) < 1.0e-9 && std::abs(t.length - t.loopStart - w.linePlan.rounds[2].length) < 1.0e-9, "it stays in round 3"); std::map<int, int> on; for (const auto& e : t.events) if (e.code < 128) on[e.part * 1000 + e.code] = e.on; for (const auto& [code, still] : on) CHECK(still == 0, "nothing hangs: " << code); }
        c.press("STEADY SPEED"); CHECK(w.machine->loop.length > w.linePlan.rounds[4].start, "and goes on"); c.press("90 %"); CHECK(w.lineRound() == 4 && w.linePractising && w.linePlace.counting == 1 && w.linePlan.rounds.size() == 2 && std::abs(w.linePlan.count * 0.9 - 4.0) < 1.0e-6 && std::abs(w.linePlan.rounds[0].speed - 0.9) < 1.0e-9, "90 % counts in at 90 %, then 90 and 100"); c.press("STOP"); CHECK(w.sounding == W::nothing && w.lineBeat < 0.0, "STOP");
        c.press("YOUR STRUM"); c.press("WHOLE SONG"); c.press("PRACTICE"); pump(5); CHECK(w.wholePractice() && w.practice.rounds.size() == 6 && std::abs(w.practice.rounds[0].length * w.practice.rounds[0].speed - 16.0) < 1.0e-6, "the whole song as a practice"); std::set<int> blocks; for (double b = 0.1; b < 15.9; b += 0.5) { w.followStrum(w.practice.rounds[1].start + b / w.practice.rounds[1].speed); blocks.insert(w.shownStrum.block); CHECK(w.shownStrum.block == int(b / 4.0), "beat " << b << ": chord " << w.shownStrum.block); } CHECK(blocks.size() == 4, "every chord is shown"); c.press("STOP"); CHECK(w.sounding == W::nothing, "STOP");
        // RHYTHM opens it, too
        c.press("APPLY"); c.r.editor->dismissContainedPanel(); pump(5); c.r.p.setLaneValue(1, 2, 50); c.r.editor->showLaneLine(); pump(10); auto* v = dynamic_cast<W*>(c.r.panelWith("APPLY")); CHECK(v != nullptr && v->myLine() && v->shownLine.lanes && v->shownLine.size() > 0, "from RHYTHM: the notes in the lanes");
        const auto tab = v->lineTab_(); CHECK(tab.contains("G|") && tab.contains("E|") && tab.contains("Your"), "COPY TAB"); std::cout << tab.substring(0, 420) << "\n";
        v->lineOn.setSelectedId(3, juce::sendNotificationSync); CHECK(!v->lineCopy.isVisible() && v->shownLine.keys(), "keys have no TAB");
    }
    {   // the GUIDE of page 4 and of YOUR LINE
        Composer c("v=1\nseed=5\ngenre=11\nperformer=1\nmode=1\nkey=1\nscale=2\nblocks=0,0,0,0,-1,4,,;9,1,0,0,-1,4,,;5,0,0,0,-1,4,,;7,0,0,0,-1,4,,"); auto& w = c.panel();
        const auto look = [&](const juce::String& where) { w.showGuide(); checkGuide(*w.guide, where); w.guide->finish(); };
        for (int kind : { 0, 1 }) for (int tools : { 0, -1 }) { w.setPage(W::melodyPage); w.setKind(kind); w.setMoreTools(tools); const juce::String where = "kind " + juce::String(kind) + (tools != 0 ? " advanced" : ""); look("page 4, " + where); w.openLineLesson(); for (int on : { 1, 2, 3 }) { w.lineOn.setSelectedId(on, juce::sendNotificationSync); look("YOUR LINE, " + where + ", instrument " + juce::String(on)); } }
        c.press("YOUR STRUM"); look("YOUR STRUM");
    }
    {   // CHORDS ONLY: page 4 offers a line, and you can learn it before it is in your song
        Composer c("v=1\nseed=5\ngenre=11\nperformer=1\nmode=2\nkey=1\nscale=2\nblocks=0,0,0,0,-1,4,,;9,1,0,0,-1,4,,;5,0,0,0,-1,4,,;7,0,0,0,-1,4,,"); auto& w = c.panel(); w.setPage(W::melodyPage); const auto n = w.songNumber(); c.press("LEARN TO PLAY IT"); CHECK(w.shownLine.size() > 0 && w.songNumber() == n && !w.result.hasMelody, "the offered line: " << w.shownLine.size() << " notes"); tidy(w, "offered line");
    }
    { Rig r; r.editor->showBandPanel(); pump(5); auto& w = *dynamic_cast<W*>(r.panelWith("APPLY")); w.openLineLesson(); CHECK(w.shownLine.size() > 0 || w.lineMake.isVisible(), "nothing there: it says what to do"); }
    std::cout << lines << " lessons; " << compared << " notes read from SEQ + PITCH, all as they sound\n";
}

// ---- i: the lanes ----------------------------------------------------------------------------------------------------
// Random lanes: own lengths, note values, swing, SHIFT, directions, starts, REVERSE, CLOCK, PITCH steps that are off, SLIDE, NOTE REPEAT.
// The real player plays them, PnordeLaneLine reads them. Every note must be in both, at the same time, equally long.
static void lanesAsPlayed()
{
    int songs = 0, notes = 0, slid = 0, repeated = 0, whole = 0; std::cout << std::unitbuf; std::unique_ptr<Rig> rig;
    for (int seed = 0; seed < 360; ++seed)
    {
        if (seed % 60 == 0) { rig.reset(); rig = std::make_unique<Rig>(); } auto& r = *rig; auto& p = r.p; juce::Random dice(seed * 7919 + 11);
        const auto of = [&](std::initializer_list<int> list) { return *(list.begin() + dice.nextInt(int(list.size()))); };
        const bool plain = seed % 6 == 0, slides = seed % 3 == 1, repeats = seed % 5 == 4;
        for (int row = 0; row < 6; ++row)
        {
            const int length = plain ? 16 : of({ 1, 3, 4, 5, 7, 8, 12, 16, 16, 21, 32 }); p.setLaneLength(row, length); p.setLaneDivision(row, plain ? 1 : of({ 1, 1, 2, 2, 3 })); p.setLaneTiming(row, plain ? 0 : of({ 0, 0, 0, 1, 2 }));
            p.setLaneSwing(row, plain ? 50 : of({ 50, 50, 58, 66, 75 })); p.setLaneRotation(row, plain ? 0 : dice.nextInt(9) - 4); p.setLaneDirection(row, plain ? 0 : of({ 0, 0, 1, 2, 3 })); p.setLaneStartStep(row, plain ? 0 : dice.nextInt(length));
        }
        for (int i = 0; i < 128; ++i)
        {
            p.setStepEnabled(i, dice.nextInt(3) != 0); p.setPitchCellEnabled(i, dice.nextInt(5) != 0); p.setLaneValue(1, i, 10 * (dice.nextInt(20) - 8)); p.setLaneValue(2, i, 1 + dice.nextInt(100));
            p.setLaneValue(3, i, of({ 30, 60, 90, 100, 100 })); p.setLaneValue(4, i, dice.nextInt(3) - 1); p.setLaneValue(5, i, slides ? of({ 0, 40, 80 }) : 0);
            for (int row = 0; row < 6; ++row) p.setCellProbability(row, i, dice.nextInt(9) == 0 && seed % 4 == 3 ? 0 : 100);
        }
        for (int row = 1; row < 6; ++row) p.setCellProbability(row, PnordeRotation::sourceIndex(PnordePlayback::indexWithStart(0, p.getLaneLength(row), p.getLaneDirection(row), p.getLaneStartStep(row), row), p.getLaneLength(row), p.getLaneRotation(row)), 100);      // the first step counts: before it, a lane stands where the last song left it
        p.setGlobalReverse(seed % 4 == 1); p.setGlobalClockIndex(plain ? 2 : of({ 1, 2, 2, 2, 3 })); p.setGlobalOctave(dice.nextInt(3) - 1); p.setKey(dice.nextInt(12)); p.setScale(of({ 0, 1, 2, 5 }));
        if (repeats && seed % 60 != 59) { int row = -1; for (int k = 7; k < P::laneCount; ++k) if (p.isOptionalLaneEnabled(k) && p.getOptionalLaneType(k) == int(PnordeLane::Type::noteRepeat)) row = k; if (row < 0) row = p.addOptionalLane(int(PnordeLane::Type::noteRepeat)); if (row >= 0) { p.setRatchet({}); /* as in an older song; RATCHET: test_v2200_ratchet.cpp */ p.setLaneLength(row, 5); p.setLaneDivision(row, 2); for (int i = 0; i < 128; ++i) p.setLaneValue(row, i, of({ 0, 0, 2, 3, 4 })); } }
        else for (int k = 7; k < P::laneCount; ++k) if (p.isOptionalLaneEnabled(k) && p.getOptionalLaneType(k) == int(PnordeLane::Type::noteRepeat)) for (int i = 0; i < 128; ++i) p.setLaneValue(k, i, 0);
        const auto line = r.editor->readLanes(); const double end = std::min(line.length, 24.0); const auto heard = sounding(r, end); const juce::String where = "lanes " + juce::String(seed) + ": ";
        ++songs; whole += line.length <= 32.0 + 1.0e-6; CHECK(std::abs(line.length / 4.0 - std::round(line.length / 4.0)) < 1.0e-6 && line.length >= 4.0 - 1.0e-6, where << "whole bars: " << line.length);
        for (const auto& n : line.notes)
        {
            if (n.start > end - 0.1) continue; ++notes; if (n.glides) { ++slid; continue; }
            const auto it = std::find_if(heard.begin(), heard.end(), [&](const Sound& h) { return h.note == n.note && std::abs(h.at - n.start) < 0.012; });
            CHECK(it != heard.end(), where << "the lesson shows " << n.note << " at " << n.start << ", the player does not play it"); if (it == heard.end()) break;
            if (!slides && n.start + n.length < end - 0.05) CHECK(std::abs(it->end - n.start - n.length) < 0.025, where << "note at " << n.start << " is " << it->end - it->at << " long, " << n.length << " shown");
            CHECK(std::abs(it->velocity - n.velocity) <= 1, where << "strength " << it->velocity << " / " << n.velocity);
        }
        for (const auto& h : heard) if (h.at < end - 0.1) { const bool there = std::any_of(line.notes.begin(), line.notes.end(), [&](const auto& n) { return (h.note == n.note || n.glides) && std::abs(h.at - n.start) < 0.012; }); CHECK(there, where << "the player plays " << h.note << " at " << h.at << ", the lesson does not show it"); if (!there) break; }
        repeated += repeats ? 1 : 0;
    }
    CHECK(slid > 100 && repeated > 30 && whole > 200, slid << " slides, " << repeated << " with NOTE REPEAT, " << whole << " short rounds");
    std::cout << songs << " random lanes, " << notes << " notes: the lesson shows what the player plays (" << slid << " of them reached by a SLIDE)\n";
}
// ---- j: while it plays --------------------------------------------------------------------------------------------------
static std::multiset<int> struckOn(const PnordeHearLoop::Loop& tape, int part) { std::multiset<int> out; for (const auto& e : tape.events) if (e.on && e.code < 128 && e.part == part) out.insert(e.code); return out; }
static void lessonWhilePlaying()
{
    static const char* four = "v=1\nseed=5\ngenre=11\nperformer=1\nmode=1\nkey=1\nscale=2\nblocks=0,0,0,0,-1,4,,;9,1,0,0,-1,4,,;5,0,0,0,-1,4,,;7,0,0,0,-1,4,,";
    for (int kind : { 0, 1 })
    {
        Composer c(juce::String(four) + "\ntuneKind=" + juce::String(kind)); auto& w = c.panel(); w.setPage(W::melodyPage); c.press("LEARN TO PLAY IT"); const juce::String where = "kind " + juce::String(kind) + ": ";
        // a click on a note takes that note, wherever on it you click
        for (int on : { 1, 2, 3 }) { w.lineOn.setSelectedId(on, juce::sendNotificationSync); w.lineChosen = 0; for (int i = 0; i < w.shownLine.size(); ++i) if (w.shownLine.notes[size_t(i)].start < w.shownLine.bar * 2.0 - 0.01) for (float by : { -3.0f, 0.0f, 3.0f }) { const auto s = w.myLineSpot({ w.lineX(w.shownLine.notes[size_t(i)].start) + w.lineIn() + by, W::stripBox().getCentreY() }); CHECK(s.kind == W::Spot::lineNote && s.index == i, where << "a click on note " << i << " takes note " << s.index); } }
        w.lineOn.setSelectedId(kind == 1 ? 1 : 2, juce::sendNotificationSync);
        // THIS CHANGE: the switches keep the piece
        w.lineChosen = 0; c.press("THIS CHANGE"); c.press("HEAR IT"); CHECK(w.sounding == W::aLine && std::abs(w.linePieceFrom - 2.0) < 1.0e-9 && std::abs(w.linePieceTo - 6.0) < 1.0e-9, where << "from half a bar before the change: " << w.linePieceFrom << " to " << w.linePieceTo); w.followLine(3.0);
        for (const char* button : { "CHORDS TOO", "CLICK", "CHORDS TOO", "CLICK" })
        {
            const auto was = w.machine->loop; w.machine->jump = false; c.press(button); const auto& now = w.machine->loop;
            CHECK(w.sounding == W::aLine && std::abs(w.linePieceFrom - 2.0) < 1.0e-9 && std::abs(now.length - was.length) < 1.0e-9 && !w.machine->jump, where << button << ": the same piece goes on"); CHECK(now.events.size() != was.events.size(), where << button << " changes what you hear");
            CHECK(struckOn(now, kind == 1 ? PnordeHearLoop::bassPart : PnordeHearLoop::melodyPart) == struckOn(was, kind == 1 ? PnordeHearLoop::bassPart : PnordeHearLoop::melodyPart), where << button << ": the line stays");
        }
        if (kind == 0) { const auto was = struckOn(w.machine->loop, PnordeHearLoop::melodyPart); c.press("OCTAVE DOWN"); auto down = std::multiset<int> {}; for (int n : was) down.insert(n - 12); CHECK(struckOn(w.machine->loop, PnordeHearLoop::melodyPart) == down && std::abs(w.linePieceFrom - 2.0) < 1.0e-9, where << "an octave down while it plays: " << [&] { juce::String s; for (int n : was) s << n << " "; s << " -> "; for (int n : struckOn(w.machine->loop, PnordeHearLoop::melodyPart)) s << n << " "; return s << " shift " << w.shownLine.way.shift << " down " << int(w.lineDown) << " note " << w.shownLine.notes[0].midi << " played " << w.shownLine.midi(0) << " low " << int(w.shownLine.low) << " wanted " << int(w.machine->wanted); }()); c.press("OCTAVE DOWN"); }
        // other chords: heard at once
        { const auto was = struckOn(w.machine->loop, PnordeHearLoop::chordPart); w.edit([&] { auto ch = w.prog.blocks[1].chord; ch.root = (ch.root + 1) % 12; w.prog.replace(1, ch); }); CHECK(w.sounding == W::aLine && struckOn(w.machine->loop, PnordeHearLoop::chordPart) != was, where << "another chord is heard while the line plays"); w.goBack(); }
        c.press("STOP"); c.press("THIS BAR"); w.lineChosen = w.shownLine.size() - 1; c.press("HEAR IT"); CHECK(w.linePieceTo > w.shownLine.notes.back().start && w.linePieceTo - w.linePieceFrom <= 4.0 + 1.0e-9, where << "THIS BAR is the bar of the note"); c.press("STOP"); c.press("WHOLE LINE");
        // PLAY takes the picture along
        w.playProgression(); CHECK(w.sounding == W::theSong && w.lineInSong(), where << "PLAY plays this line"); for (int i = 0; i < w.shownLine.size(); ++i) { w.followLine(w.shownLine.notes[size_t(i)].start + 0.02); CHECK(w.lineMoment().now == i && w.lineChosen == i, where << "PLAY: note " << i); }
        { const auto shown = w.shownLine; w.followLine(16.0 + shown.notes[1].start + 0.02); CHECK(w.lineMoment().now == 1, where << "round two"); } w.playProgression(); CHECK(w.sounding == W::nothing && w.lineBeat < 0.0, where << "and stops with it");
        // PRACTICE, then PLAY: the practice is over
        c.press("PRACTICE"); w.playProgression(); CHECK(w.sounding == W::theSong && !w.linePractising && w.linePractise.getButtonText() == "PRACTICE", where << "PLAY ends a practice"); w.playProgression();
        // a hole at the change: still a piece with notes
        for (int part : { 0, 1 }) for (int i = 0; i < w.shownLine.size(); ++i) { w.linePart = part; w.lineChosen = i; double a = 0, z = 0; w.lineRange(a, z); int in = 0; for (const auto& n : w.shownLine.notes) in += n.start >= a - 1.0e-6 && n.start < z - 0.01; CHECK(in > 0 && z > a, where << "piece " << part << " of note " << i << " has " << in << " notes"); } w.linePart = 2;
        // a guitar with a capo; the left hand
        if (kind == 0) { w.lineOn.setSelectedId(2, juce::sendNotificationSync); c.r.p.setStringSetup(PnordeChordDiagram::guitar, PnordeStringTunings::pack(4, 3)); w.refreshTuning(); CHECK(w.shownLine.board.capo == 3 && w.lineTuningButton.getButtonText().contains("CAPO 3") && w.lineTab_().contains("capo 3"), where << "capo: " << w.lineTuningButton.getButtonText()); tidy(w, where + "capo"); }
        const auto right = w.createComponentSnapshot(w.getLocalBounds()); PnordeHandedness::left() = true; const auto left = w.createComponentSnapshot(w.getLocalBounds()); PnordeHandedness::left() = false; int other = 0; for (int x = 40; x < 880; x += 7) for (int y = 270; y < 420; y += 5) other += right.getPixelAt(x, y) != left.getPixelAt(x, y); CHECK(other > 200, where << "left-handed: " << other << " points differ");
        // KEEP MY MELODY says whether the line still fits
        w.applyNow(); c.r.p.setLaneValue(1, 0, c.r.p.getLaneValue(1, 0) + 10); w.edit([&] { for (int i = 0; i < 4; ++i) { auto ch = w.prog.blocks[size_t(i)].chord; ch.root = (ch.root + 6) % 12; w.prog.replace(i, ch); } }); CHECK(w.keptWords().contains("are not in the new chords"), where << w.keptWords()); w.goBack(); CHECK(w.keptWords().contains("it fits"), where << w.keptWords());
        // CHORDS ONLY and notes of your own: YOUR LINE shows yours
        w.setPage(W::strumPage); w.lineLanes = false; w.setMode(PnordeBand::chordsOnly); w.setPage(W::learnPage); c.press("YOUR LINE"); CHECK(w.shownLine.lanes, where << "CHORDS ONLY: the notes in your lanes, not an offer");
    }
    {   // chords you made by hand, a line from RHYTHM: the lesson plays those chords, and THIS CHANGE knows them
        Rig r; auto& p = r.p; p.setChordLaneShown(true); p.setChordPlayMode(1); p.setChordLaneLength(2); p.setChordLaneDivision(5); p.setChordLaneTiming(0); std::array<int, P::maxChordNotes> notes {}; notes[0] = 49; notes[1] = 53; notes[2] = 56; p.setChordNotes(0, notes, 3); notes[0] = 51; notes[1] = 54; notes[2] = 58; p.setChordNotes(1, notes, 3);
        for (int row : { 0, 1, 4 }) { p.setLaneLength(row, 16); p.setLaneDivision(row, 1); } p.setLaneLength(3, 16); for (int i = 0; i < 16; ++i) { p.setStepEnabled(i, i % 4 == 0); p.setLaneValue(1, i, 0); p.setLaneValue(4, i, -2); }
        r.editor->showLaneLine(); pump(10); auto& w = *dynamic_cast<W*>(r.panelWith("APPLY")); CHECK(w.shownLine.lanes && w.shownLine.laneChords && w.shownLine.low && w.shownLine.size() == 8, "one low note all the time is a line, too: " << w.shownLine.size() << " notes, lanes " << w.shownLine.lanes << w.shownLine.laneChords);
        CHECK(std::abs(w.shownLine.total - 8.0) < 1.0e-9 && w.shownLine.changes.size() == 1 && std::abs(w.shownLine.changes[0] - 4.0) < 1.0e-9, "two bars, the chord changes in the middle: " << w.shownLine.total);
        w.playLine(false); const auto chords = struckOn(w.machine->loop, PnordeHearLoop::chordPart); CHECK(chords.count(49) > 0 && chords.count(53) > 0 && chords.count(51) > 0 && chords.count(54) > 0, "the chords of the CHORD lane are heard"); for (int n : chords) CHECK(n == 49 || n == 53 || n == 56 || n == 51 || n == 54 || n == 58, "and no others: " << n);
        w.linePart = 1; w.playLine(true); CHECK(std::abs(w.linePieceFrom - 2.0) < 1.0e-9 && std::abs(w.linePieceTo - 6.0) < 1.0e-9 && w.linePlan.rounds.size() == 6, "THIS CHANGE of the lane"); w.stopPlaying(); tidy(w, "from the lanes");
        // SEQ plays the chords, too (the old way): single notes and chords, nothing twice
        p.setChordPlayMode(0); p.setChordPriority(false); for (int i = 0; i < 16; ++i) p.setPitchCellEnabled(i, i % 8 == 0); w.refreshLine(); CHECK(w.shownLine.size() == 4, "every second hit is a chord: " << w.shownLine.size() << " notes"); w.linePart = 2; w.playLine(false); const auto mixed = struckOn(w.machine->loop, PnordeHearLoop::chordPart); CHECK(mixed.count(w.shownLine.midi(0)) == 0 && mixed.count(49) == 2 && mixed.count(51) == 2, "chords " << int(mixed.count(49)) << ", " << int(mixed.count(51)));
    }
    {   // triplets and thirty-seconds from the lanes; a bar of three
        Rig r; auto& p = r.p; for (int row : { 0, 1, 4 }) { p.setLaneLength(row, 12); p.setLaneDivision(row, 2); p.setLaneTiming(row, 1); } for (int i = 0; i < 12; ++i) { p.setStepEnabled(i, true); p.setLaneValue(1, i, 10 * (i % 7)); p.setLaneValue(4, i, 0); }
        r.editor->showLaneLine(); pump(10); auto& w = *dynamic_cast<W*>(r.panelWith("APPLY")); CHECK(PnordeFingering::gridOf(w.shownLine.notes) == 3 && std::abs(w.shownLine.total - 4.0) < 1.0e-6, "triplets: " << w.shownLine.total); const auto tab = w.lineTab_(); CHECK(!tab.contains("&"), "three in a beat: no and\n" << tab);
        PnordeSheetMusic::on() = true; w.createComponentSnapshot(w.getLocalBounds()); for (int row : { 0, 1, 4 }) { p.setLaneLength(row, 32); p.setLaneDivision(row, 0); p.setLaneTiming(row, 0); } for (int i = 0; i < 32; ++i) { p.setStepEnabled(i, i < 9 || i % 5 == 0); p.setLaneValue(1, i, 10 * (i % 7)); } p.setStrumMeter(PnordeMeter::m34); w.refreshLine(); w.createComponentSnapshot(w.getLocalBounds()); CHECK(PnordeFingering::gridOf(w.shownLine.notes) == 8 && std::abs(w.shownLine.bar - 3.0) < 1.0e-9, "thirty-seconds in 3/4: " << w.shownLine.bar); PnordeSheetMusic::on() = false; tidy(w, "triplets");
    }
    std::cout << "the lesson while it plays: checked\n";
}

// ---- k: note values in every time signature: they fill the time, each is one that musicians write, and none hides how the bar is counted
static void onPaper()
{
    namespace SM = PnordeSheetMusic; long tried = 0; const std::set<int> real { 3, 6, 9, 12, 18, 24, 36, 48, 72, 96, 144 };
    for (int m = 0; m < PnordeMeter::count; ++m)
    {
        const auto b = SM::Beats::of(m); const auto& meter = PnordeMeter::get(m); CHECK(b.length == int(std::lround(meter.barBeats * SM::beat)) && b.ends.back() == b.length && std::is_sorted(b.ends.begin(), b.ends.end()), meter.name);
        for (int t = 0; t < b.length; ++t) { const int g = b.group(t); CHECK(b.from(g) <= t && t < b.to(g), meter.name << " " << t); }
        for (int grid : { 3, 6, 12 }) for (int at = 0; at < b.length; at += grid) for (int length = grid; length <= b.length * 2; length += grid)
        {
            int next = at; ++tried; for (const auto& p : SM::split(at, length, 0, b))
            {
                const int in = p.start % b.length, g = b.group(in), end = in + p.length; CHECK(p.start == next && real.count(p.length) == 1, meter.name << " at " << at << ", " << length << " long: " << p.length); next += p.length;
                CHECK(end <= b.to(g) || (in == b.from(g) && b.endsAt(end)), meter.name << " at " << in << ": " << p.length << " hides a group"); if (b.to(g) - b.from(g) == 36 && in % 12 != b.from(g) % 12) CHECK((in - b.from(g)) / 12 == (end - 1 - b.from(g)) / 12, meter.name << " at " << in << ": " << p.length << " hides an eighth");
                if (b.cut > 0) CHECK(in >= b.cut || end <= b.cut, meter.name << ": three and two stay visible");
            }
            CHECK(next == at + length, meter.name << ": it fills the time");
        }
    }
    const auto lengths = [](int m, int at, int length) { std::string s; for (const auto& p : SM::split(at, length, 0, SM::Beats::of(m))) s += std::to_string(p.length) + " "; return s; };
    CHECK(lengths(PnordeMeter::m68, 0, 72) == "72 " && lengths(PnordeMeter::m68, 0, 36) == "36 " && lengths(PnordeMeter::m68, 0, 48) == "36 12 " && lengths(PnordeMeter::m68, 12, 24) == "24 " && lengths(PnordeMeter::m68, 24, 24) == "12 12 ", "6/8");
    CHECK(lengths(PnordeMeter::m128, 0, 144) == "144 " && lengths(PnordeMeter::m78, 0, 84) == "48 36 " && lengths(PnordeMeter::m54, 0, 120) == "72 48 " && lengths(PnordeMeter::m98, 0, 108) == "72 36 " && lengths(PnordeMeter::m34, 0, 72) == "72 ", "whole bars");
    CHECK(lengths(PnordeMeter::m44, 12, 24) == "12 12 " && lengths(PnordeMeter::m44, 24, 72) == "72 " && lengths(PnordeMeter::m44, 6, 12) == "12 ", "4/4 as in v0.20.0");
    // and it can be drawn: every meter, notes everywhere, also shorter than anything on paper
    juce::Image i(juce::Image::RGB, 600, 90, true, juce::SoftwareImageType()); std::mt19937 dice(9);
    for (int m = 0; m < PnordeMeter::count; ++m) for (int k = 0; k < 40; ++k)
    {
        const auto b = k % 5 == 4 ? SM::Beats::quarters(SM::Beats::of(m).length) : SM::Beats::of(m); const int triplet = k % 5 == 4 ? (k % 2 == 0 ? 8 : 4) : 0, unit = triplet > 0 ? triplet : k % 2 == 0 ? 6 : 3; std::vector<SM::Event> events; std::vector<SM::Placed> all;
        for (int t = 0; t < b.length * 2;) { const int length = unit * (1 + int(dice() % 9)); SM::Event e; e.start = t; e.length = std::min(length, b.length * 2 - t); e.notes.push_back(SM::place(48 + int(dice() % 36), PnordeChordDiagram::piano, PnordeChordDiagram::Spelling::of({ 60, 64, 67 }))); all.push_back(e.notes[0]); events.push_back(e); t += length + unit * int(dice() % 3); }
        juce::Graphics g(i); g.fillAll(juce::Colours::white); const SM::Staves staff { true, false }; const auto page = SM::fit({ 40.0f, 5.0f, 550.0f, 80.0f }, all, PnordeChordDiagram::piano, 1.6f, 0.6f, 7.0f, &staff);
        SM::voice(g, page, events, triplet, 0, b.length * 2, k % 3 != 0, true, [&](int t) { return 40.0f + 550.0f * float(t) / float(b.length * 2); }, juce::Colours::black, 1.0f, b);
    }
    std::cout << tried << " lengths in " << int(PnordeMeter::count) << " time signatures\n";
}
static void save(juce::Component& c, const juce::File& folder, const juce::String& name, float scale = 1.0f)
{ const auto image = c.createComponentSnapshot(c.getLocalBounds(), true, scale); const auto file = folder.getChildFile(name + ".png"); file.deleteFile(); juce::FileOutputStream out(file); juce::PNGImageFormat().writeImageToStream(image, out); }
static void pictures(const juce::File& folder)
{
    folder.createDirectory();
    {   // lines out of the lanes: triplets, thirty-seconds in 3/4, a capo, the left hand, a banjo, a ukulele, a quick strum of the CHORD lane under it
        Rig r; auto& p = r.p; p.setChordLaneShown(true); p.setChordPlayMode(1); p.setChordLaneLength(2); p.setChordLaneDivision(5); std::array<int, P::maxChordNotes> notes {}; notes[0] = 48; notes[1] = 52; notes[2] = 55; p.setChordNotes(0, notes, 3); notes[0] = 45; p.setChordNotes(1, notes, 3);
        for (int row : { 0, 1, 4 }) { p.setLaneLength(row, 24); p.setLaneDivision(row, 2); p.setLaneTiming(row, 1); } static constexpr int tune[] { 0, 4, 7, 12, 11, 7, 4, 2, 0, 4, 7, 9, -3, 0, 4, 9, 7, 4, 0, -1, 0, 2, 4, 2 }; for (int i = 0; i < 24; ++i) { p.setStepEnabled(i, i % 9 != 5); p.setLaneValue(1, i, 10 * tune[i]); p.setLaneValue(4, i, 1); }
        r.editor->showLaneLine(); pump(10); auto& w = *dynamic_cast<W*>(r.panelWith("APPLY")); w.lineOn.setSelectedId(2, juce::sendNotificationSync); save(w, folder, "lanes_triplets_tab"); PnordeSheetMusic::on() = true; save(w, folder, "lanes_triplets_sheet"); PnordeSheetMusic::on() = false;
        p.setStringSetup(PnordeChordDiagram::guitar, PnordeStringTunings::pack(0, 3)); w.refreshTuning(); w.lineChosen = 3; save(w, folder, "lanes_capo"); PnordeHandedness::left() = true; save(w, folder, "lanes_capo_left"); PnordeHandedness::left() = false;
        w.lineOn.setSelectedId(5, juce::sendNotificationSync); save(w, folder, "lanes_banjo"); std::cout << w.lineTab_() << "\n"; w.lineOn.setSelectedId(4, juce::sendNotificationSync); save(w, folder, "lanes_ukulele");
        for (int row : { 0, 1, 4 }) { p.setLaneLength(row, 48); p.setLaneDivision(row, 0); p.setLaneTiming(row, 0); } for (int i = 0; i < 48; ++i) { p.setStepEnabled(i, i < 9 || i % 4 == 0 || i == 26); p.setLaneValue(1, i, 10 * tune[i % 24]); } p.setStrumMeter(PnordeMeter::m34); p.setChordLaneShown(false); w.lineOn.setSelectedId(2, juce::sendNotificationSync); w.refreshLine();
        PnordeSheetMusic::on() = true; save(w, folder, "lanes_fast_34_sheet"); PnordeSheetMusic::on() = false; save(w, folder, "lanes_fast_34_tab"); std::cout << w.lineTab_() << "\n";
        p.setStrumMeter(PnordeMeter::m68); for (int row : { 0, 1, 4 }) { p.setLaneLength(row, 12); p.setLaneDivision(row, 2); } for (int i = 0; i < 12; ++i) { p.setStepEnabled(i, i % 6 != 1); p.setLaneValue(4, i, -1); } w.refreshLine(); w.lineOn.setSelectedId(1, juce::sendNotificationSync); PnordeSheetMusic::on() = true; save(w, folder, "lanes_68_sheet"); PnordeSheetMusic::on() = false; save(w, folder, "lanes_68_tab");
    }
    for (int theme : { 0, 5 })
    {
        const juce::String end = "_" + juce::String(theme);
        Composer c("v=1\nseed=5\ngenre=11\nperformer=10\nkey=12\nscale=3\nblocks=8,1,0,0,-1,4,,;11,0,0,0,-1,4,,;4,0,0,0,-1,2,,;6,0,0,0,-1,6,,", theme); auto& w = c.panel();
        save(w, folder, "chords" + end); c.press("4  MELODY"); save(w, folder, "melody_advanced" + end); w.setMoreTools(0); c.press("BOTH"); c.press("DREAMY"); save(w, folder, "melody" + end);
        c.press("BASS LINE"); save(w, folder, "bass" + end); w.setMoreTools(-1); save(w, folder, "bass_advanced" + end);
        w.askAboutLine(); save(w, folder, "ask" + end); w.askBox.choose(2);
        w.setMoreTools(0); c.press("LEARN TO PLAY IT"); save(w, folder, "line_bass" + end); w.sounding = W::aLine; w.linePieceFrom = 0.0; w.linePieceTo = w.shownLine.total; w.followLine(w.shownLine.notes[5].start - 0.15); save(w, folder, "line_bass_playing" + end); w.sounding = W::nothing; w.lineStopped(); PnordeSheetMusic::on() = true; save(w, folder, "line_bass_sheet" + end); PnordeSheetMusic::on() = false;
        w.lineOn.setSelectedId(3, juce::sendNotificationSync); save(w, folder, "line_bass_keys" + end); w.setPage(W::melodyPage); c.press("MELODY"); c.press("LEARN TO PLAY IT"); w.lineOn.setSelectedId(2, juce::sendNotificationSync); c.press("PRACTICE"); w.followLine(w.linePlan.rounds[2].start + 3.2 / 0.7); save(w, folder, "line_melody_practice" + end); c.press("STOP");
        w.lineOn.setSelectedId(3, juce::sendNotificationSync); save(w, folder, "line_melody_keys" + end); c.press("YOUR STRUM"); save(w, folder, "strum" + end); w.setPage(W::melodyPage); c.press("BASS LINE");
        w.applyNow(); c.r.editor->dismissContainedPanel(); pump(10);
        c.r.editor->showRhythmPanel(); pump(10); auto& h = *dynamic_cast<R*>(c.r.panelWith("REROLL")); h.stopTimer(); for (auto& l : h.lanes) if (l.lane.row == 1 || l.lane.row == 4) l.ticked = true; h.changed(); save(h, folder, "rhythm_melody" + end); c.r.press("BASS LINE", "REROLL"); save(h, folder, "rhythm_bass" + end);
    }
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::TemporaryFile testSettings(".settings");          // never the installed PNORDE's own
    PolyrhythmMIDIEditor::settingsFileForTests = testSettings.getFile();
    if (argc > 3 && juce::String(argv[1]) == "--songs") { songList(argv[2], juce::String(argv[3]).getIntValue()); return 0; }      // tests/SongList.h: compare two versions
    juce::String only;
    for (int i = 1; i < argc; ++i) {
        if (juce::String(argv[i]) == "--pictures" && i + 1 < argc) { pictures(juce::File(juce::String::fromUTF8(argv[i + 1]))); return failures == 0 ? 0 : 1; }
        if (juce::String(argv[i]) == "--only" && i + 1 < argc) only = argv[++i];
    }
    const auto wanted = [&](const char* group) { return only.isEmpty() || only == group; };
    if (wanted("a")) clips();
    if (wanted("b")) spelling();
    if (wanted("c")) colours();
    if (wanted("d")) bassLines();
    if (wanted("e")) linePage();
    if (wanted("f")) rhythmLine();
    if (wanted("g")) moveOldBass();
    if (wanted("h")) lesson();
    if (wanted("i")) lanesAsPlayed();
    if (wanted("j")) lessonWhilePlaying();
    if (wanted("k")) onPaper();
    if (failures == 0) std::cout << "PASS: v0.21.0 line\n"; else std::cout << failures << " FAILURES\n";
    return failures == 0 ? 0 : 1;
}
