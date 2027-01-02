// v0.23.0 COLOUR: 128 hits, RATCHET cells with wishes of their own, BEGINNING markers, CROP, chord colours, FIT TO GENRE.
//   (no arguments)        every check, one after the other
//   --only a|b|c...       one group, to run them side by side
//                         a THE MATHS of the wishes and the markers
//                         b ONE CELL: every wish, played by the real engine
//                         c THE LANES: YOUR LINE reads what the player plays, with markers and wishes
//                         d MARKERS AND CROP: what is skipped stays, CROP throws it away, the rest sounds the same
//                         e WILD: chords, strums, KEYS THRU, changes while it plays: nothing hangs
//                         f SONGS: saved, opened, copied, Quick Programs; nothing new in a song that does not use it
//                         g THE MOUSE on the markers, CROP and its question
//                         h COLOURS of the chords in every key and theme, the X of the CHORD lane
//                         i NAMES of MACRO lanes, CC numbers
//                         j LEARN: one controller wiggles, everything else is silent until DONE
//                         k THE WINDOW of one ratchet cell, UNLOCK
//                         m FIT TO GENRE   n FCK MY SH*T UP
//                         l FOLLOW: this window or my CHORD lane; REPLACE or KEEP the SEQUENCE
//   --pictures <folder>   draws the lanes and the windows
#define PNORDE_TEST_LOOKS_INSIDE 1
#include "ComposerRig.h"
#include "PlayRig.h"
#include <set>

static juce::MemoryBlock songOf(P& p) { juce::MemoryBlock m; p.writeSong(m); return m; }
static juce::String xmlOf(P& p) { const auto m = songOf(p); const auto x = juce::AudioProcessor::getXmlFromBinary(m.getData(), int(m.getSize())); return x != nullptr ? x->toString() : juce::String(); }
static void open(P& p, const juce::MemoryBlock& song) { p.setStateInformation(song.getData(), int(song.getSize())); }

// ---- a ---------------------------------------------------------------------------------------------------------------
static void maths()
{
    juce::Random dice(4);
    for (int i = 0; i < 20000; ++i)
    {
        const Q::Own o { dice.nextBool(), dice.nextInt(5), dice.nextInt(5), dice.nextInt(4), dice.nextInt(Q::pitchCount), 5 * dice.nextInt(21), dice.nextInt(Q::partCount), dice.nextInt(65536) };
        CHECK(Q::unpackOwn(Q::packOwn(o)) == o && (Q::packOwn(o) == 0) == o.plain(), "wishes " << i);
        const auto odd = Q::unpackOwn(dice.nextInt64()); CHECK(odd.hits <= Q::hitsCount && odd.loud <= Q::loudMix && odd.speed <= Q::speedMix && odd.pitch < Q::pitchCount && odd.gate <= 100 && odd.part < Q::partCount, "any number");
        // every split goes forwards and never faster than allowed
        const Q::Setting s { true, dice.nextInt(4), dice.nextInt(5), dice.nextInt(4), false, dice.nextBool() }; const int value = dice.nextInt(129), timing = dice.nextInt(3); const double span = 0.05 * (1 + dice.nextInt(80));
        const auto x = Q::split(s, o, value, timing, i, span, 0.01); const double least = s.open || o.open ? 0.002 : 0.01; const int n = x.count - x.lead;
        bool fine = x.count >= 1 && n <= (s.open || o.open ? Q::most : Q::usualMost) && x.at[0] == 0.0 && std::abs(x.at[size_t(x.count)] - 1.0) < 1.0e-12;
        for (int k = 0; k < x.count; ++k) fine = fine && x.at[size_t(k + 1)] > x.at[size_t(k)] && (x.count == 1 || (x.at[size_t(k + 1)] - x.at[size_t(k)]) * span >= least - 1.0e-7) && x.level[size_t(k)] > 0.2f && x.level[size_t(k)] <= 1.0f;
        CHECK(fine, "split " << i << " x" << value << " = " << x.count);
        // the notes stay in the scale, the first hit is the note itself
        const int mask = 1 | (dice.nextInt(4096)), note = 60, hits = 2 + dice.nextInt(127);
        for (int pitch = 1; pitch < Q::pitchCount; ++pitch) for (int h : { 0, 1, hits / 2, hits - 1 })
        {
            const int d = Q::shift(pitch, h, hits, i, note, mask); CHECK(h > 0 || d == 0, "the first hit"); CHECK(std::abs(d) <= 24 || (mask & (mask - 1)) == 0 || pitch <= Q::fall || pitch == Q::scramble, "far: " << d);
            if (pitch == Q::climb || pitch == Q::fall || pitch == Q::scramble) CHECK(d == 0 || ((mask >> ((note + d + 1200) % 12)) & 1) != 0, "in the scale");
            if (pitch == Q::climb) CHECK(d >= 0, "up"); if (pitch == Q::fall) CHECK(d <= 0, "down");
        }
    }
    { const auto x = Q::split({ true, 0, 0, 0, false, true }, 128, 0, 0, 1.0, 0.0001); CHECK(x.count == 128, "128 hits: " << x.count); const auto y = Q::split({ true }, 128, 0, 0, 1.0, 0.0001); CHECK(y.count == 16, "locked: 16"); }
    { const auto x = Q::split({ true }, { false, 0, 0, 0, 0, 0, Q::lastHalf }, 4, 0, 0, 1.0, 0.0001); CHECK(x.count == 5 && x.lead == 1 && x.at[1] == 0.5 && x.at[2] == 0.625, "LAST HALF"); }
    // markers: 0 = as before; otherwise the lane is as if the steps before the marker were not there
    for (int i = 0; i < 40000; ++i)
    {
        const int length = 1 + dice.nextInt(128), way = dice.nextInt(4), start = dice.nextInt(length), row = dice.nextInt(21), begin = dice.nextInt(length), shift = dice.nextInt(length); const std::int64_t tick = dice.nextInt(100000) - 50000;
        CHECK(PnordePlayback::indexFrom(tick, 0, length, way, start, row) == PnordePlayback::indexWithStart(tick, length, way, start, row) && PnordeRotation::sourceFrom(start, 0, length, shift) == PnordeRotation::sourceIndex(start, length, shift) && PnordeRotation::visibleFrom(start, 0, length, shift) == PnordeRotation::visibleIndex(start, length, shift), "marker 1 = nothing");
        const int at = PnordePlayback::indexFrom(tick, begin, length, way, std::max(start, begin), row); CHECK(at >= begin && at < length, "inside"); CHECK(at - begin == PnordePlayback::indexWithStart(tick, length - begin, way, std::max(start, begin) - begin, row), "the same as the short lane");
        const int from = PnordeRotation::sourceFrom(at, begin, length, shift); CHECK(from >= begin && from < length && PnordeRotation::visibleFrom(from, begin, length, shift) == at, "there and back");
    }
}
// ---- b ---------------------------------------------------------------------------------------------------------------
static void oneCell()
{
    auto rig = std::make_unique<Rig>(); auto& p = rig->p; auto& head = rig->head; const auto wish = [&p](const Q::Own& o) { p.clearRatchetCells(); p.setRatchetCell(1, o); };
    const auto notes = [&](const juce::String& where, std::initializer_list<int> want) { const auto h = play(p, head, 2.0); std::vector<int> got; juce::String all; for (const auto& n : h.notes) if (n.at > 0.99) { got.push_back(n.note); all << n.note << " "; } CHECK(got == std::vector<int>(want) && h.hanging == 0 && h.doubled == 0, where << ": " << all << " hanging " << h.hanging); };
    plain(p, 3); for (int i = 0; i < 128; ++i) p.setLaneValue(1, i, 0); ratchetLane(p, 3, 0, { 0, 4 }); p.setKey(0); p.setScale(1);       // C major
    const int home = play(p, head, 1.0).notes.at(0).note;
    wish({}); expect(play(p, head, 2.0), { 0, 1, 1.25, 1.5, 1.75 }, "like the lane"); notes("same", { home, home, home, home });
    wish({ false, 0, 0, 0, Q::climb }); notes("CLIMB", { home, home + 2, home + 4, home + 5 }); wish({ false, 0, 0, 0, Q::fall }); notes("FALL", { home, home - 1, home - 3, home - 5 });
    wish({ false, 0, 0, 0, Q::octaveJumps }); notes("OCTAVES", { home, home + 12, home, home + 12 }); wish({ false, 0, 0, 0, Q::dive }); notes("DIVE", { home, home - 8, home - 16, home - 24 });
    wish({ false, 0, 0, 0, Q::rise }); notes("RISE", { home, home + 8, home + 16, home + 24 });
    { const auto h = play(p, head, 3.0); CHECK(!h.notes.empty() && h.notes.back().note == home, "the next note is at home again: " << h.notes.back().note); }
    wish({ false, 0, 0, 0, Q::climb, 0, 0, 1 }); { const auto h = play(p, head, 2.0); expect(h, { 0, 1.25, 1.5, 1.75 }, "the first hit is silent"); notes("silent first", { home + 2, home + 4, home + 5 }); }
    wish({ false, 0, 0, 0, 0, 0, 0, 1 << 2 }); { const auto h = play(p, head, 2.0); expect(h, { 0, 1, 1.25, 1.75 }, "the third is silent"); if (h.notes.size() == 4) CHECK(std::abs(h.notes[2].end - 1.5) < 0.003, "and nothing sounds there: " << h.notes[2].end); }
    wish({ false, 0, 0, 0, 0, 0, 0, 0xffff }); expect(play(p, head, 3.0), { 0, 2 }, "all silent");
    wish({ false, 0, 0, 0, 0, 50 }); { const auto h = play(p, head, 2.0); expect(h, { 0, 1, 1.25, 1.5, 1.75 }, "its own length"); if (h.notes.size() == 5) CHECK(std::abs(h.notes[1].end - 1.125) < 0.003 && std::abs(h.notes[4].end - 1.875) < 0.003, "50 %: " << h.notes[1].end << " " << h.notes[4].end); }
    wish({ false, 0, 0, 0, 0, 0, Q::lastHalf }); expect(play(p, head, 2.0), { 0, 1, 1.5, 1.625, 1.75, 1.875 }, "LAST HALF"); wish({ false, 0, 0, 0, 0, 0, Q::lastQuarter }); expect(play(p, head, 2.0), { 0, 1, 1.75, 1.8125, 1.875, 1.9375 }, "LAST QUARTER");
    wish({ false, 0, 0, 0, 0, 0, Q::firstHalf }); { const auto h = play(p, head, 2.0); expect(h, { 0, 1, 1.125, 1.25, 1.375 }, "FIRST HALF"); }
    wish({ false, 1 + Q::triplets }); expect(play(p, head, 2.0), { 0, 1, 1 + 1.0 / 3, 1 + 2.0 / 3 }, "its own split");
    wish({ false, 0, 1 + Q::fadeOut, 1 + Q::speedUp }); { const auto h = play(p, head, 2.0); CHECK(h.notes.size() == 5 && h.notes[1].velocity > h.notes[4].velocity && h.notes[2].at - h.notes[1].at > h.notes[4].at - h.notes[3].at, "FADE OUT, FASTER"); }
    // 128 hits: for the lane, and for one cell
    const int row = ratchetLane(p, 3, 0, { 64, 100 }); p.clearRatchetCells(); CHECK(p.getLaneValue(row, 1) == 100, "the lane keeps 100"); { const auto h = play(p, head, 2.0); CHECK(h.notes.size() == 32, "locked: 16 and 16, not " << int(h.notes.size())); }
    wish({ true }); { const auto h = play(p, head, 2.0); CHECK(h.notes.size() == 116 && h.hanging == 0 && h.doubled == 0, "one cell open: " << int(h.notes.size())); } p.clearRatchetCells(); auto s = p.getRatchet(); s.open = true; p.setRatchet(s); { const auto h = play(p, head, 2.0); CHECK(h.notes.size() == 164 && h.hanging == 0, "the lane open: " << int(h.notes.size())); }
    CHECK(p.ratchetMost(0) == 128, "128 allowed"); s.open = false; p.setRatchet(s); wish({ true }); CHECK(p.ratchetMost(0) == 16 && p.ratchetMost(1) == 128, "only this cell");
    // the size of the audio blocks changes nothing
    for (int seed = 0; seed < 60; ++seed)
    {
        juce::Random dice(seed + 77); plain(p, dice.nextInt(3) + 1, 30 + dice.nextInt(71)); for (int i = 0; i < 128; ++i) p.setStepEnabled(i, dice.nextInt(3) > 0); ratchetLane(p, dice.nextInt(4) + 1, dice.nextInt(3), { dice.nextInt(129), dice.nextInt(33), 0, dice.nextInt(9) }); p.setLaneBegin(0, dice.nextInt(5));
        for (int i = 0; i < 4; ++i) p.setRatchetCell(i, { dice.nextBool(), dice.nextInt(5), dice.nextInt(5), dice.nextInt(4), dice.nextInt(Q::pitchCount), 5 * dice.nextInt(21), dice.nextInt(Q::partCount), dice.nextBool() ? 0 : dice.nextInt(65536) });
        auto a = play(p, head, 8.0, 480), b = play(p, head, 8.0, 64), c = play(p, head, 8.0, 2048); for (auto* o : { &a, &b, &c }) { CHECK(o->hanging == 0 && o->doubled == 0, "seed " << seed << " hangs " << o->hanging << " twice " << o->doubled); o->notes.erase(std::remove_if(o->notes.begin(), o->notes.end(), [](const auto& n) { return n.at > 7.9; }), o->notes.end()); }
        bool same = a.notes.size() == b.notes.size() && a.notes.size() == c.notes.size(); for (size_t i = 0; same && i < a.notes.size(); ++i) for (const auto* o : { &b, &c }) same = same && std::abs(a.notes[i].at - o->notes[i].at) < 0.0004 && a.notes[i].note == o->notes[i].note; CHECK(same, "seed " << seed << ": " << int(a.notes.size()) << " " << int(b.notes.size()) << " " << int(c.notes.size()));
    }
}
// ---- d ---------------------------------------------------------------------------------------------------------------
static juce::String heardAs(const Heard& h) { juce::String s; for (const auto& n : h.notes) s << n.note << "@" << juce::roundToInt(n.at * 500) << "-" << juce::roundToInt(n.end * 500) << "v" << n.velocity << "c" << n.channel << " "; return s; }
static void markers()
{
    auto rig = std::make_unique<Rig>(); auto& p = rig->p; auto& head = rig->head;
    plain(p); for (int i = 0; i < 128; ++i) p.setLaneValue(1, i, i % 16 * 10); for (int row : { 0, 1 }) { p.setLaneLength(row, 8); p.setLaneBegin(row, 3); }
    { const auto h = play(p, head, 2.0); juce::String s; for (const auto& n : h.notes) s << n.note - 48 << " "; CHECK(s == "3 4 5 6 7 3 4 5 ", "it plays 4 to 8: " << s); } CHECK(p.getLaneStartStep(0) == 3, "the start went along"); p.setLaneStartStep(0, 0); CHECK(p.getLaneStartStep(0) == 3, "never before the marker");
    p.setLaneStartStep(0, 5); p.setLaneBegin(0, 4); CHECK(p.getLaneStartStep(0) == 5, "a start of its own stays"); p.setLaneBegin(0, 6); CHECK(p.getLaneStartStep(0) == 6, "until the marker reaches it"); p.setLaneBegin(0, 0); p.setLaneStartStep(0, 0);
    p.setLaneBegin(1, 6); p.setLaneLength(1, 4); CHECK(p.getLaneBegin(1) == 3, "never behind the end"); p.setLaneLength(1, 8); CHECK(p.getLaneBegin(1) == 6, "and it comes back"); p.setLaneBegin(1, 0);
    // CROP: any lanes, any markers: the same music before and after, and nothing left outside
    int cropped = 0;
    for (int seed = 0; seed < 120; ++seed)
    {
        juce::Random dice(seed * 77 + 1); auto r2 = std::make_unique<Rig>(); auto& q = r2->p; plain(q, 1 + dice.nextInt(2), 60); q.setChordLaneShown(seed % 2 == 0); q.setChordPlayMode(seed % 4 == 0 ? 1 : 0); q.setChordChannel(5); q.setStrumShown(seed % 4 == 2); q.setStrumHumanise(0);
        const int ratchet = ratchetLane(q, 1 + dice.nextInt(3), 0, { 0, 3, 4, 0, 8, 2, 0 }); for (int i = 0; i < 7; ++i) q.setRatchetCell(i, { false, 0, dice.nextInt(5), 0, dice.nextInt(Q::pitchCount) });
        for (int s = 0; s < 32; ++s) { q.setStepEnabled(s, dice.nextInt(4) > 0); q.setPitchCellEnabled(s, dice.nextInt(5) > 0); q.setLaneValue(1, s, dice.nextInt(24) * 10 - 120); q.setLaneValue(2, s, 1 + dice.nextInt(100)); q.setLaneValue(4, s, dice.nextInt(3) - 1); if (dice.nextInt(3) > 0) { std::array<int, P::maxChordNotes> n {}; n.fill(-1); n[0] = 48 + dice.nextInt(5); n[1] = 55 + dice.nextInt(4); n[2] = 62; q.setChordNotes(s, n, 3); q.setChordSemitones(s, dice.nextInt(3)); } q.setStrumStep(s, dice.nextBool() ? 0 : PnordeStrum::pack(PnordeStrum::libraryIndex(dice.nextInt(PnordeStrum::libraryCount())), -1)); }
        q.setChordLaneLength(2 + dice.nextInt(7)); q.setChordLaneDivision(2 + dice.nextInt(2)); q.setChordDirection(dice.nextInt(3)); q.setLaneBegin(P::chordRow, dice.nextInt(q.getChordLaneLength()));
        for (int row : { 0, 1, 2, 4, ratchet }) { if (row != ratchet) q.setLaneLength(row, 2 + dice.nextInt(20)); q.setLaneDirection(row, dice.nextInt(3)); q.setLaneBegin(row, dice.nextInt(q.getLaneLength(row))); if (dice.nextInt(3) == 0) q.setLaneStartStep(row, dice.nextInt(q.getLaneLength(row))); q.setLaneRotation(row, dice.nextInt(4)); }
        const auto before = heardAs(play(q, r2->head, 16.0));
        for (int row : { 0, 1, 2, 4, ratchet, int(P::chordRow) }) { const int left = q.lengthOf(row) - q.getLaneBegin(row); if (q.cropLane(row)) ++cropped; CHECK(q.lengthOf(row) == left && q.getLaneBegin(row) == 0, "row " << row << " has " << q.lengthOf(row) << " steps, not " << left); CHECK(!q.cropLane(row), "a second time there is nothing to do"); }
        for (int s = q.getChordLaneLength(); s < 128; ++s) CHECK(q.getChordNoteCount(s) == 0, "a chord outside"); for (int s = q.getLaneLength(0); s < 128; ++s) CHECK(!q.getStepEnabled(s), "a step outside"); for (int s = q.getLaneLength(ratchet); s < 128; ++s) CHECK(q.getRatchetCell(s).plain() && q.getLaneValue(ratchet, s) == 0, "a roll outside");
        const auto after = heardAs(play(q, r2->head, 16.0)); CHECK(before == after, "CROP " << seed << " changed the music\n   " << before.substring(0, 240) << "\n   " << after.substring(0, 240));
    }
    CHECK(cropped > 300, cropped); std::cout << cropped << " lanes cropped\n";
    // PROGRAM lane
    { P q; q.prepareToPlay(48000.0, 480); for (int i = 0; i < 8; ++i) q.setProgramLaneValue(i, i % 5); q.setProgramLaneLength(6); q.setLaneBegin(P::programRow, 2); CHECK(q.getProgramLaneStart() == 2, "its start"); CHECK(q.cropLane(P::programRow) && q.getProgramLaneLength() == 4 && q.getProgramLaneValue(0) == 2 && q.getProgramLaneValue(3) == 0 && q.getProgramLaneValue(4) == 0, "PROGRAM cropped"); }
    // double: only what plays, and the skipped steps stay in front
    { plain(p); p.setLaneLength(0, 8); p.setLaneBegin(0, 2); for (int i = 0; i < 128; ++i) p.setStepEnabled(i, i == 0 || i == 3); CHECK(p.duplicateLanePattern(0) && p.getLaneLength(0) == 14 && p.getStepEnabled(9) && !p.getStepEnabled(8) && p.getStepEnabled(0), "doubled: " << p.getLaneLength(0)); }
}
// ---- e ---------------------------------------------------------------------------------------------------------------
static void wild()
{
    juce::int64 struck = 0; int runs = 0;
    for (int seed = 0; seed < 90; ++seed)
    {
        Rig r; auto& q = r.p; juce::Random dice(seed * 37 + 5); plain(q, dice.nextInt(3) + 1, 20 + dice.nextInt(81)); q.setChordLaneShown(seed % 3 != 0); q.setStrumShown(true); q.setChordPlayMode(seed % 2); q.setChordChannel(5); q.setChordPriority(dice.nextBool()); q.setChordLaneLength(1 + dice.nextInt(8)); q.setChordLaneDivision(2 + dice.nextInt(4)); q.setKeysThru(seed % 5 == 4);
        for (int s = 0; s < 16; ++s) { q.setStepEnabled(s, dice.nextInt(3) > 0); q.setLaneValue(5, s, dice.nextInt(3) * 40); if (dice.nextInt(4) > 0) { std::array<int, P::maxChordNotes> n {}; n.fill(-1); n[0] = 45 + dice.nextInt(5); n[1] = 52 + dice.nextInt(4); n[2] = 57 + dice.nextInt(4); n[3] = 64; q.setChordNotes(s, n, 4); } q.setStrumStep(s, dice.nextBool() ? 0 : PnordeStrum::pack(PnordeStrum::libraryIndex(dice.nextInt(PnordeStrum::libraryCount())), -1)); }
        const auto own = [&dice] { return Q::Own { dice.nextInt(3) == 0, dice.nextInt(5), dice.nextInt(5), dice.nextInt(4), dice.nextInt(Q::pitchCount), 5 * dice.nextInt(21), dice.nextInt(Q::partCount), dice.nextBool() ? 0 : dice.nextInt(65536) }; };
        const int row = ratchetLane(q, dice.nextInt(5), dice.nextInt(3), { 0, 3, 2, 40, 8, 5, 128 }, { true, dice.nextInt(4), dice.nextInt(5), dice.nextInt(4), dice.nextBool(), dice.nextInt(3) == 0 }); for (int i = 0; i < 7; ++i) q.setRatchetCell(i, own()); q.setOutputMode(seed % 7 == 3 ? int(PnordeTuningOutput::mpe) : seed % 7 == 5 ? int(PnordeTuningOutput::keymap) : 0);
        juce::AudioBuffer<float> audio(2, 480); juce::MidiBuffer midi; std::map<int, int> on; r.head.info.setBpm(140.0);
        const auto hear = [&] { for (const auto m : midi) { const auto x = m.getMessage(); const int id = x.getChannel() * 200 + x.getNoteNumber(); if (x.isNoteOn()) { ++on[id]; ++struck; } else if (x.isNoteOff()) on[id] = std::max(0, on[id] - 1); } };
        for (int b = 0; b < 900; ++b)
        {
            if (b % 23 == 7) q.setLaneValue(row, dice.nextInt(7), dice.nextInt(129)); if (b % 17 == 3) q.setRatchetCell(dice.nextInt(7), own()); if (b % 61 == 9) q.setRatchet({ dice.nextInt(5) > 0, dice.nextInt(4), dice.nextInt(5), dice.nextInt(4), dice.nextBool(), dice.nextBool() }); if (b % 97 == 11) q.setLaneDivision(row, dice.nextInt(5)); if (b % 53 == 17) q.setLaneBegin(dice.nextInt(P::chordRow + 1), dice.nextInt(9)); if (b % 211 == 100) q.setGlobalReverse(dice.nextBool()); if (b % 199 == 50) q.cropLane(dice.nextBool() ? int(P::chordRow) : dice.nextInt(7));
            midi.clear(); if (seed % 5 == 4 && b % 40 == 1) midi.addEvent(juce::MidiMessage::noteOn(1, 50 + b % 3 * 4, juce::uint8(90)), 3); if (seed % 5 == 4 && b % 40 == 30) midi.addEvent(juce::MidiMessage::noteOff(1, 50 + (b - 29) % 3 * 4), 3);
            r.head.info.setIsPlaying(b % 450 != 449); r.head.info.setPpqPosition(b * 0.02333); q.processBlock(audio, midi); hear();
        }
        for (int k = 50; k < 62; k += 4) { midi.clear(); midi.addEvent(juce::MidiMessage::noteOff(1, k), 0); q.processBlock(audio, midi); hear(); }
        r.head.info.setIsPlaying(false); for (int i = 0; i < 4; ++i) { midi.clear(); q.processBlock(audio, midi); hear(); } int hanging = 0; for (const auto& [id, n] : on) hanging += n; CHECK(hanging == 0, "seed " << seed << ": " << hanging << " notes hang"); ++runs;
    }
    std::cout << runs << " wild songs, " << struck << " notes, none hangs\n";
}
// ---- f ---------------------------------------------------------------------------------------------------------------
static void songs()
{
    { P q; q.prepareToPlay(48000.0, 480); const auto x = xmlOf(q); CHECK(!x.contains("PnordeRatchetCells") && !x.contains("PnordeLaneBegins"), "a plain song says nothing about them"); }
    auto rig = std::make_unique<Rig>(); auto& p = rig->p; const int row = ratchetLane(p, 2, 0, { 3, 0, 100 }, { true, 0, 0, 0, false, true }); const Q::Own one { true, 2, 3, 1, Q::scramble, 35, Q::lastQuarter, 0x8003 };
    p.setRatchetCell(2, one); p.setLaneBegin(0, 4); p.setLaneBegin(P::chordRow, 2); p.setLaneBegin(P::programRow, 1); p.setLaneStartStep(0, 6);
    const auto same = [&](P& q, const juce::String& where) { CHECK(q.getRatchetCell(2) == one && q.getRatchetCell(1).plain() && q.getLaneValue(row, 2) == 100 && q.getRatchet().open, where << ": wishes"); CHECK(q.getLaneBegin(0) == 4 && q.getLaneBegin(1) == 0 && q.getLaneBegin(P::chordRow) == 2 && q.getLaneBegin(P::programRow) == 1 && q.getLaneStartStep(0) == 6 && q.getChordLaneStart() == 2 && q.getProgramLaneStart() == 1, where << ": markers"); };
    { P q; q.prepareToPlay(48000.0, 480); open(q, songOf(p)); same(q, "opened again"); P o; o.prepareToPlay(48000.0, 480); open(q, songOf(o)); CHECK(q.getRatchetCell(2).plain() && q.getLaneBegin(0) == 0 && q.getLaneBegin(P::chordRow) == 0, "an old song after it is clean"); }
    p.selectProgram(1); p.clearRatchetCells(); p.setLaneBegin(0, 0); p.selectProgram(0); same(p, "Quick Program 1"); p.selectProgram(1); CHECK(p.getLaneBegin(0) == 0 && p.getRatchetCell(2).plain(), "Quick Program 2"); p.selectProgram(0);
    // the lane menu: copy, paste, clear, take away, bring back
    { const auto clip = p.copyLane(row); p.clearLane(row); CHECK(p.getRatchetCell(2).plain(), "cleared"); p.pasteLane(row, clip); same(p, "pasted"); }
    { const auto clip = p.copyChordLane(); p.setLaneBegin(P::chordRow, 0); p.pasteChordLane(clip); CHECK(p.getLaneBegin(P::chordRow) == 2, "CHORD pasted"); }
    // broken numbers: never a crash, never something impossible
    for (const char* text : { "", "-1", "abc", "9,9,9", "99999999999999999999" }) for (const char* name : { "PnordeRatchetCells", "PnordeLaneBegins" })
    { const auto song = songOf(p); auto x = juce::AudioProcessor::getXmlFromBinary(song.getData(), int(song.getSize())); x->setAttribute(name, text); juce::MemoryBlock m; juce::AudioProcessor::copyXmlToBinary(*x, m); P q; q.prepareToPlay(48000.0, 480); open(q, m); for (int r = 0; r <= P::chordRow; ++r) CHECK(q.getLaneBegin(r) >= 0 && q.getLaneBegin(r) < std::max(1, q.lengthOf(r)), name << " " << text); }
}
static void save(juce::Component& c, const juce::File& folder, const juce::String& name, float scale = 1.0f)
{ const auto image = c.createComponentSnapshot(c.getLocalBounds(), true, scale); const auto file = folder.getChildFile(name + ".png"); file.deleteFile(); juce::FileOutputStream out(file); juce::PNGImageFormat().writeImageToStream(image, out); }
// Sixteen chords of a key: the seven of the scale, then the spicy ones.
static void manyChords(P& p, int key, bool isMinor)
{
    p.setKey(key); p.setScale(isMinor ? 5 : 1); p.setChordLaneShown(true); p.setChordLaneLength(16); const int k = 48 + key;
    const std::initializer_list<int> up[] { { 0, 4, 7 }, { 2, 5, 9 }, { 4, 7, 11 }, { 5, 9, 12 }, { 7, 11, 14 }, { 9, 12, 16 }, { 11, 14, 17 }, { 0, 4, 7, 11, 14 }, { 7, 11, 14, 17 }, { 2, 5, 9, 12, 16 }, { 5, 7, 12 }, { 0, 4, 8 }, { 7, 11, 17, 20, 22 }, { 1, 5, 8, 11 }, { 10, 14, 17 }, { 8, 12, 15 } };
    const std::initializer_list<int> low[] { { 0, 3, 7 }, { 2, 5, 8 }, { 3, 7, 10 }, { 5, 8, 12 }, { 7, 10, 14 }, { 8, 12, 15 }, { 10, 14, 17 }, { 0, 3, 7, 10, 14 }, { 7, 11, 14, 17 }, { 5, 8, 12, 15 }, { 0, 5, 7 }, { 0, 7 }, { 7, 11, 17, 20 }, { 1, 5, 8, 12 }, { 11, 14, 17 }, { 0, 3, 7, 11 } };
    for (int i = 0; i < 16; ++i) { std::array<int, P::maxChordNotes> n {}; n.fill(-1); int c = 0; for (int v : (isMinor ? low : up)[i]) n[size_t(c++)] = k + v; p.markChordRecordedInCurrentKey(i); p.setChordNotes(i, n, c); }
}
static void lanePictures(const juce::File& folder)
{
    folder.createDirectory();
    for (int theme : { 0, 1, 2, 4, 6 }) for (int dark : { 0, 1 })
    {
        Rig r(theme); auto& p = r.p; auto& e = *r.editor; manyChords(p, theme * 5 % 12, theme % 2 == 1); p.setExperimentalLightsEnabled(dark != 0); p.setDarknessPercent(dark ? 60 : 0);
        p.setLaneBegin(0, 3); p.setLaneBegin(1, 5); if (theme == 1) p.setLaneBegin(P::chordRow, 2);
        r.head.info.setBpm(120.0); r.head.info.setTimeSignature(juce::AudioPlayHead::TimeSignature { 4, 4 }); r.head.info.setIsPlaying(true); juce::AudioBuffer<float> audio(2, 480); juce::MidiBuffer midi; for (int b = 0; b < 180; ++b) { r.head.info.setPpqPosition(b * 0.02); midi.clear(); p.processBlock(audio, midi); }
        e.syncFromProcessor(true); e.syncCCVisibility(); e.resized(); for (int i = 0; i < 20; ++i) e.timerCallback(); e.scrollY = e.targetScrollY = juce::jmin(e.maxScroll(), e.chordLaneTop() - e.getHeight() * 0.62f + e.scrollY); e.scrollContent.setTopLeftPosition(0, -juce::roundToInt(e.scrollY));
        save(e, folder, "lanes_" + juce::String(theme) + (dark ? "_dark" : ""));
    }
}
// ---- the mouse in the main window --------------------------------------------------------------------------------------
static juce::MouseEvent at(PolyrhythmMIDIEditor& e, juce::Point<float> where, juce::Point<float> from, bool right = false, int clicks = 1)
{
    const auto now = juce::Time::getCurrentTime();
    return { juce::Desktop::getInstance().getMainMouseSource(), where, juce::ModifierKeys(right ? juce::ModifierKeys::rightButtonModifier : juce::ModifierKeys::leftButtonModifier), 1.0f, juce::MouseInputSource::defaultOrientation, juce::MouseInputSource::defaultRotation,
             juce::MouseInputSource::defaultTiltX, juce::MouseInputSource::defaultTiltY, &e, &e, now, from, now, clicks, where != from };
}
static void pull(PolyrhythmMIDIEditor& e, juce::Point<float> a, juce::Point<float> b)
{ e.mouseDown(at(e, a, a)); for (int i = 1; i <= 5; ++i) e.mouseDrag(at(e, a + (b - a) * (i / 5.0f), a)); e.mouseUp(at(e, b, a)); }
static void twice(PolyrhythmMIDIEditor& e, juce::Point<float> a) { e.mouseDown(at(e, a, a)); e.mouseUp(at(e, a, a)); e.mouseDoubleClick(at(e, a, a, false, 2)); e.mouseUp(at(e, a, a, false, 2)); }
static void showRow(PolyrhythmMIDIEditor& e, int row)
{
    e.syncFromProcessor(true); e.syncCCVisibility(); e.resized(); e.scrollY = e.targetScrollY = 0.0f;
    e.scrollY = e.targetScrollY = juce::jlimit(0.0f, e.maxScroll(), e.visualLaneTop(row) - e.getHeight() * 0.4f); e.resized();
}

// What differs between two songs (the order of the values does not matter).
static juce::String difference(const juce::MemoryBlock& a, const juce::MemoryBlock& b)
{
    const auto x = juce::AudioProcessor::getXmlFromBinary(a.getData(), int(a.getSize())), y = juce::AudioProcessor::getXmlFromBinary(b.getData(), int(b.getSize())); if (x == nullptr || y == nullptr) return "unreadable";
    for (auto* z : { x.get(), y.get() }) { z->removeAttribute("PnordeRhythmMemory"); for (const char* id : { "pn_reset_counter", "pn_program_slot" }) if (auto* c = z->getChildByAttribute("id", id)) z->removeChildElement(c, true); z->removeAttribute("PnordeProgramSlot0"); z->removeAttribute("pn_program_slot"); }
    juce::String s; for (int i = 0; i < x->getNumAttributes(); ++i) if (const auto n = x->getAttributeName(i); y->getStringAttribute(n) != x->getAttributeValue(i)) s << n << ": " << x->getAttributeValue(i).substring(0, 50) << " / " << y->getStringAttribute(n).substring(0, 50) << "; ";
    for (int i = 0; i < y->getNumAttributes(); ++i) if (!x->hasAttribute(y->getAttributeName(i))) s << "+" << y->getAttributeName(i) << "; ";
    for (auto* c : x->getChildIterator()) if (auto* d = y->getChildByAttribute("id", c->getStringAttribute("id")); d == nullptr || !d->isEquivalentTo(c, true)) s << c->getStringAttribute("id") << " " << c->getStringAttribute("value") << " / " << (d == nullptr ? juce::String("-") : d->getStringAttribute("value")) << "; "; return s.substring(0, 700);
}
static bool alike(P& p, const juce::MemoryBlock& before) { const auto d = difference(before, songOf(p)); if (d.isNotEmpty()) std::cout << "   different: " << d.substring(0, 300) << "\n"; return d.isEmpty(); }
// ---- g ---------------------------------------------------------------------------------------------------------------
static void markerMouse()
{
    for (int theme : { 0, 1 })
    {
        Rig r(theme); auto& p = r.p; auto& e = *r.editor; manyChords(p, 0, false); p.setProgramLaneEnabled(true); p.setProgramLaneLength(16);
        const int macro = p.addOptionalLane(int(PnordeLane::Type::ccMacro));
        for (int row : { 0, 1, 4, macro, int(P::programRow), int(P::chordRow) })
        {
            if (row < P::laneCount) { p.setLaneLength(row, 16); p.setLaneStartStep(row, 0); } showRow(e, row); const float h = float(e.getHeight());
            CHECK(p.getLaneBegin(row) == 0, "begins with step 1"); const auto grip = [&] { return juce::Point<float>(e.beginMarkerX(row), e.visualLaneTop(row) + h * 0.027f); };
            CHECK(e.beginMarkerX(row) > 0 && e.beginMarkerAt(grip()) == row, "row " << row << ": the marker can be grabbed"); CHECK(e.getTooltip().length() >= 0, "");
            const auto was = songOf(p); const int length = p.lengthOf(row);
            pull(e, grip(), grip().translated(e.stepStride() * 5.0f, 3.0f)); CHECK(p.getLaneBegin(row) == 5 && p.startOf(row) == 5 && p.lengthOf(row) == length, "row " << row << ": dragged to step 6, " << p.getLaneBegin(row) << ", start " << p.startOf(row));
            e.createComponentSnapshot(e.getLocalBounds()); e.undoEdit(); CHECK(p.getLaneBegin(row) == 0 && alike(p, was), "row " << row << ": one drag is one UNDO"); showRow(e, row);
            pull(e, grip(), grip().translated(e.stepStride() * 40.0f, 0.0f)); CHECK(p.getLaneBegin(row) == length - 1, "never past the end"); pull(e, grip(), grip().translated(-3000.0f, 0.0f)); CHECK(p.getLaneBegin(row) == 0, "and back to the left");
            pull(e, grip(), grip().translated(e.stepStride() * 4.0f, 0.0f)); CHECK(p.getLaneBegin(row) == 4, "4");
            // a click on a number in front of it brings it there; one behind it is still the length
            const auto number = [&](int i) { const auto b = e.anyCell(row, i); return juce::Point<float>(b.getCentreX() + 4.0f, e.visualLaneTop(row) + h * 0.036f); };
            pull(e, number(2), number(2)); CHECK(p.getLaneBegin(row) == 2 && p.lengthOf(row) == length, "row " << row << ": a number before it, " << p.getLaneBegin(row) << " length " << p.lengthOf(row));
            pull(e, number(9), number(9)); CHECK(p.getLaneBegin(row) == 2 && p.lengthOf(row) == 10, "row " << row << ": a number behind it is the length, " << p.lengthOf(row));
            CHECK(e.stepNumberAt(number(7)) == std::make_pair(row, 7) && e.stepNumberAt(e.anyCell(row, 1).getCentre()) == std::make_pair(row, 1) && e.stepNumberAt(e.anyCell(row, 12).getCentre()) == std::make_pair(row, 12) && e.stepNumberAt(e.anyCell(row, 5).getCentre()).first == -1, "row " << row << ": where the menu opens");
            e.stepMenuAction(row, 6, 1); CHECK(p.getLaneBegin(row) == 6, "begins here"); e.stepMenuAction(row, 8, 2); CHECK(p.lengthOf(row) == 9, "ends here, " << p.lengthOf(row)); e.stepMenuAction(row, 7, 3); CHECK(p.startOf(row) == 7, "starts here");
            // CROP: asks, CANCEL does nothing, CROP cuts, UNDO brings it back
            const auto before = songOf(p); e.stepMenuAction(row, 7, 5); CHECK(e.askBox.open(), "it asks"); CHECK(alike(p, before), "nothing happens before the answer"); e.createComponentSnapshot(e.getLocalBounds()); e.askBox.choose(1); CHECK(alike(p, before), "CANCEL: nothing happened"); e.stepMenuAction(row, 7, 5); e.askBox.choose(0); CHECK(p.lengthOf(row) == 3, "CROP"); e.undoEdit(); showRow(e, row);
            e.cropNow(row); CHECK(p.getLaneBegin(row) == 0 && p.lengthOf(row) == 3 && p.startOf(row) == 1, "row " << row << ": cropped, " << p.lengthOf(row) << " steps, start " << p.startOf(row)); e.undoEdit(); CHECK(alike(p, before), "row " << row << ": UNDO after CROP");
            showRow(e, row); CHECK(p.getLaneBegin(row) == 6, "back"); twice(e, grip()); CHECK(p.getLaneBegin(row) == 0, "double-click: from step 1");
            if (row < P::laneCount) { p.setLaneBegin(row, 6); e.setLength(row, 2, false); CHECK(p.getLaneLength(row) == 7, "the end stays behind the beginning"); p.setLaneBegin(row, 0); }
        }
    }
}

// ---- h ---------------------------------------------------------------------------------------------------------------
static void colours()
{
    namespace K = PnordeChordColour; const auto set = [](std::initializer_list<int> n) { int b = 0; for (int v : n) b |= 1 << (v % 12); return b; };
    // the same chord of the key has the same look in every key
    for (int key = 0; key < 12; ++key)
    {
        const auto look = [&](int root, std::initializer_list<int> n) { std::vector<int> v; int b = 0; for (int x : n) b |= 1 << ((key + root + x) % 12); return K::lookOf(key, (key + root) % 12, b); };
        CHECK(look(0, { 0, 4, 7 }).step == 0 && look(0, { 0, 4, 7 }).kind == K::major && look(0, { 0, 4, 7 }).stripes == 0 && look(0, { 0, 4, 7 }).tension == 0.0f, "home"); CHECK(look(7, { 0, 4, 7 }).step == 7, "the fifth"); CHECK(look(9, { 0, 3, 7 }).kind == K::minor && look(9, { 0, 3, 7 }).step == 9, "sixth, minor");
        CHECK(look(11, { 0, 3, 6 }).kind == K::diminished && look(5, { 0, 5, 7 }).kind == K::suspended && look(5, { 0, 2, 7 }).kind == K::suspended && look(0, { 0, 4, 8 }).kind == K::augmented && look(0, { 0, 7 }).kind == K::major, "kinds");
        const auto seven = look(7, { 0, 4, 7, 10 }); CHECK(seven.stripes == 1 && seven.stripe[0] == 5, "V7: one stripe, the fourth of the key"); const auto nine = look(0, { 0, 4, 7, 11, 2 }); CHECK(nine.stripes == 2 && nine.stripe[0] == 11 && nine.stripe[1] == 2, "maj9"); CHECK(look(7, { 0, 4, 7, 10, 1, 3 }).tension > seven.tension && seven.tension > 0.0f, "more dissonant, brighter edge");
    }
    CHECK(!K::lookOf(0, -1, 5).valid && !K::lookOf(0, 3, 0).valid, "no chord"); juce::ignoreUnused(set);
    // every theme: twelve different colours, the fifth opposite, names that can be read
    double least = 99.0;
    for (int theme = 0; theme < themeCount; ++theme)
    {
        K::Palette pal; const auto home = PnordeLaneVisual::accent(themes[theme], true); pal.use(home); CHECK(pal.of(0) == home, "home wears the colour of the lane"); const auto turn = [](double a, double b) { double d = std::fmod(std::abs(a - b), 360.0); return std::min(d, 360.0 - d); };
        CHECK(turn(K::lchOf(pal.of(7)).hue, K::lchOf(home).hue) > 135.0, "theme " << theme << ": the fifth is on the other side"); for (int i = 0; i < 12; ++i) for (int j = 0; j < i; ++j) { const auto a = K::lchOf(pal.of(i)), b = K::lchOf(pal.of(j)); const double x = a.colour * std::cos(a.hue / 57.29578) - b.colour * std::cos(b.hue / 57.29578), y = a.colour * std::sin(a.hue / 57.29578) - b.colour * std::sin(b.hue / 57.29578); const double d = std::sqrt(x * x + y * y + (a.light - b.light) * (a.light - b.light)); least = std::min(least, d); }
        for (int kind = 0; kind < K::kindCount; ++kind) for (int i = 0; i < 12; ++i) { const auto hue = pal.of(i, K::Kind(kind)), face = hue.brighter(0.54f).interpolatedWith(hue, 0.30f), text = PnordeStyle::readableOn(face, juce::Colours::black, 6.0f); CHECK(PnordeStyle::contrast(face, text) >= 4.5f, "theme " << theme << " step " << i << " kind " << kind << ": contrast " << PnordeStyle::contrast(face, text)); }
        for (int i = 0; i < 12; ++i) CHECK(K::lchOf(pal.of(i, K::minor)).light < K::lchOf(pal.of(i)).light - 0.03, "minor is deeper");
    }
    std::cout << "the two colours most alike: " << least << "\n"; CHECK(least > 0.035, "two steps look the same: " << least);
    // the lane: the switch, the X, the bar that moves
    Rig r(0); auto& p = r.p; auto& e = *r.editor; manyChords(p, 0, false); showRow(e, P::chordRow); CHECK(K::on(), "on by itself"); const auto song = songOf(p); const auto shot = [&] { return e.createComponentSnapshot(e.chordCell(1).toNearestInt()); };
    const auto dm = e.chordHue(1), c = e.chordHue(0), g = e.chordHue(4); CHECK(dm != c && g != c, "colours in the lane"); p.setKey(5); CHECK(e.chordLookOf(0).step == 7, "another key: C is the fifth now"); p.setKey(0);
    e.setChordColours(false); CHECK(e.chordHue(1) == c && !e.presetPreferences->getBoolValue("chordColours", true), "one colour, remembered"); shot(); CHECK(songOf(p) == song, "a song knows nothing about it"); e.setChordColours(true); CHECK(e.chordHue(1) == dm, "and back");
    CHECK(e.deleteChord.isVisible(), "the X"); e.deleteChord.onClick(); CHECK(!p.getChordLaneShown() && !e.deleteChord.isVisible() && p.getChordNoteCount(3) > 0, "hidden, the chords are kept"); e.undoEdit(); CHECK(p.getChordLaneShown() && e.deleteChord.isVisible(), "UNDO shows it again");
}

// ---- i ---------------------------------------------------------------------------------------------------------------
static void laneNames()
{
    for (int theme : { 0, 1 })
    {
        Rig r(theme); auto& p = r.p; auto& e = *r.editor; const int macro = p.addOptionalLane(int(PnordeLane::Type::ccMacro)), pan = p.addOptionalLane(int(PnordeLane::Type::pan)); showRow(e, macro);
        const auto name = [&](int row) { return juce::Point<float>(e.workLeft() + 110.0f, e.rowTop(row) + e.getHeight() * 0.016f); }; const auto area = [&] { return juce::Rectangle<int>(int(e.workLeft()) + 40, int(e.rowTop(macro)), 150, int(e.getHeight() * 0.04f)); };
        for (int row = 7; row < P::laneCount; ++row) CHECK(!e.laneNameEditors[size_t(row)].isVisible(), "no field while nobody types");
        twice(e, name(macro)); auto& box = e.laneNameEditors[size_t(macro)]; CHECK(e.renamingRow == macro && box.isVisible() && box.getText() == "MACRO 1", "double-click opens the box with the name in it, " << box.getText()); CHECK(!box.findColour(juce::TextEditor::backgroundColourId).isTransparent(), "a clean box");
        box.setText("Wobble filter", false); box.onReturnKey(); CHECK(p.getLaneName(macro) == "Wobble filter" && !box.isVisible() && e.renamingRow == -1 && e.laneDisplayName(macro) == "Wobble filter", "Enter keeps it");
        // after typing, the lane looks exactly like one that was called that from the start: no second text under it
        const auto typed = e.createComponentSnapshot(area()); box.setText({}, false); const auto clean = e.createComponentSnapshot(area()); int other = 0; for (int y = 0; y < clean.getHeight(); ++y) for (int x = 0; x < clean.getWidth(); ++x) other += typed.getPixelAt(x, y) != clean.getPixelAt(x, y) ? 1 : 0; CHECK(other == 0, "doubled text: " << other << " pixels");
        e.undoEdit(); CHECK(p.getLaneName(macro).isEmpty(), "UNDO"); showRow(e, macro);
        twice(e, name(macro)); box.setText("no", false); box.onEscapeKey(); CHECK(p.getLaneName(macro).isEmpty() && !box.isVisible(), "Escape does not"); twice(e, name(macro)); box.setText("elsewhere", false); box.onFocusLost(); CHECK(p.getLaneName(macro) == "elsewhere", "a click elsewhere keeps it"); twice(e, name(macro)); box.setText("", false); box.onReturnKey(); CHECK(e.laneDisplayName(macro) == "MACRO 1", "empty = the usual name");
        showRow(e, pan); twice(e, name(pan)); CHECK(e.renamingRow == -1, "PAN has no name of its own"); twice(e, name(1)); CHECK(e.renamingRow == -1, "PITCH neither"); p.setLaneName(pan, "old name"); CHECK(e.laneDisplayName(pan) == "old name", "a name of an older song stays");
        showRow(e, macro); e.startRename(macro); p.removeOptionalLane(macro); e.syncCCVisibility(); CHECK(e.renamingRow == -1, "the lane is gone: so is the box");
        const int again = p.addOptionalLane(int(PnordeLane::Type::ccMacro)); showRow(e, again); auto& list = e.ccSelect[size_t(again - 7)]; int n = 0; for (int i = 0; i < list.getNumItems(); ++i) n += PnordeSafeCC::allowed(list.getItemId(i) - 1) ? 1 : 0; CHECK(n == 39, n << " numbers"); list.setSelectedId(103, juce::sendNotificationSync); CHECK(p.getCustomCCNumber(again - 7) == 102, "CC 102"); const auto song = songOf(p); P other2; open(other2, song); CHECK(other2.getCustomCCNumber(again - 7) == 102, "saved");
    }
}

// ---- j ---------------------------------------------------------------------------------------------------------------
// LEARN: from the click until DONE only one controller goes out. Before and after, everything is as it would have been.
static void learning()
{
    using M = juce::MidiMessage;
    for (bool playing : { false, true }) for (int block : { 64, 480, 2048 }) for (int again : { 0, 1 })
    {
        const auto where = juce::String(playing ? "playing" : "stopped") + ", blocks of " + juce::String(block) + (again ? ", two lanes" : "");
        FakePlayHead head, head2; P p, q; p.setPlayHead(&head); p.prepareToPlay(48000.0, block); plain(p);
        const int a = p.addOptionalLane(int(PnordeLane::Type::ccMacro)), b = p.addOptionalLane(int(PnordeLane::Type::ccMacro)), pan = p.addOptionalLane(int(PnordeLane::Type::pan));
        p.setCustomCCNumber(a - 7, 85); p.setCustomCCNumber(b - 7, 21);
        for (int i = 0; i < 128; ++i) { p.setLaneValue(a, i, i * 7 % 100); p.setLaneValue(b, i, i * 13 % 100); p.setLaneValue(pan, i, i * 11 % 127); p.setLaneValue(6, i, i * 3 % 100); }
        q.setPlayHead(&head2); q.prepareToPlay(48000.0, block); open(q, songOf(p));
        head.info.setBpm(120.0); head.info.setTimeSignature(juce::AudioPlayHead::TimeSignature { 4, 4 }); head2.info = head.info;
        // state: the last value of every controller, pressure (500) and bend (501). down: keys that are down.
        using State = std::map<int, int>; using Keys = std::map<int, int>;
        const auto take = [](const M& x, State& s, Keys& k)
        {
            if (x.isController() && x.getControllerNumber() < 120) s[x.getControllerNumber()] = x.getControllerValue();
            else if (x.isChannelPressure()) s[500] = x.getChannelPressureValue();
            else if (x.isPitchWheel()) s[501] = x.getPitchWheelValue();
            else if (x.isNoteOn()) ++k[x.getChannel() * 128 + x.getNoteNumber()];
            else if (x.isNoteOff()) --k[x.getChannel() * 128 + x.getNoteNumber()];
        };
        State state, plainState; Keys down, plainDown; juce::AudioBuffer<float> audio(2, block); juce::MidiBuffer midi; double beat = 0.0;
        const auto at = [block](double s) { return int(48000 * s / block); };
        const int press = at(1.0), other = at(1.2), done = at(3.2), blocks = at(5.0), last = again ? other : press;      // one click, one wiggle
        int own[2] {}, wrong = 0, later = 0, low = 127, high = 0, second = 0; juce::String what;
        for (int i = 0; i < blocks; ++i)
        {
            if (i == press) p.sendLearn(a - 7);
            if (again && i == other) p.sendLearn(b - 7);
            const int only = again && i >= other ? 21 : 85;
            for (auto* h : { &head, &head2 }) { h->info.setIsPlaying(playing); h->info.setPpqPosition(beat); }
            // your own keyboard is playing, too: a key, the wheel, a bend and pressure
            const auto hands = [&] { midi.clear(); if (i % at(0.25) == 0) { const int n = i / at(0.25); midi.addEvent(M::noteOn(5, 40 + n % 7, 0.5f), 0); if (n > 0) midi.addEvent(M::noteOff(5, 40 + (n - 1) % 7), 0); midi.addEvent(M::controllerEvent(5, 1, n * 5 % 128), 1); midi.addEvent(M::pitchWheel(5, 8192 + n * 100), 2); midi.addEvent(M::aftertouchChange(5, 40, n), 3); } };
            hands(); p.processBlock(audio, midi);
            const bool quiet = p.learnSlot() >= 0; CHECK(!quiet || p.learnSlot() == (only == 21 ? b : a) - 7, where << ": which lane is lit");
            if (i < press || i > last + at(0.5) + 2) CHECK(!quiet, where << ": dark, " << i * block / 48000.0); else if (i < last + at(0.45)) CHECK(quiet, where << ": lit, " << i * block / 48000.0);
            for (const auto m : midi)
            {
                const auto x = m.getMessage(); take(x, state, down);
                if (!quiet) { later += i > done && x.isNoteOn() ? 1 : 0; continue; }
                if (x.isNoteOff()) { const int key = x.getChannel() * 128 + x.getNoteNumber(); if (down[key] < 0) { ++wrong; what << "an end without a note  "; } continue; }      // it was sounding before
                if (x.isController() && x.getControllerNumber() == only) { const int v = x.getControllerValue(); ++own[only == 21]; low = std::min(low, v); high = std::max(high, v); second += v >= 115 ? 1 : 0; }
                else { ++wrong; if (what.length() < 200) what << x.getDescription() << "  "; }
            }
            hands(); q.processBlock(audio, midi); for (const auto m : midi) take(m.getMessage(), plainState, plainDown); beat += block / 24000.0;
        }
        CHECK(wrong == 0, where << ": " << wrong << " other messages: " << what);
        CHECK(own[again] == 40 && (again == 0 || (own[0] >= 10 && own[0] < 30)) && low == 0 && high >= 120 && second <= 8, where << ": " << own[0] << " + " << own[1] << " values, " << low << ".." << high << ", up once: " << second);
        CHECK(later > 2, where << ": afterwards there are notes again");
        plainState.erase(64); state.erase(64);      // opening a song lets the pedal go
        if (!playing) for (int cc : { 85, 21 }) if (cc == 85 || again) { CHECK(state[cc] == juce::roundToInt(p.getLaneValue(cc == 85 ? a : b, 0) * 1.27f), where << ": CC " << cc << " is back where it was"); state.erase(cc); plainState.erase(cc); }
        juce::String d; for (auto& [k, v] : plainState) if (state[k] != v) d << k << ": " << state[k] << " not " << v << "  ";
        CHECK(state == plainState, where << ": afterwards everything stands where it would: " << d);
        for (auto& [k, n] : down) CHECK(n == plainDown[k], where << ": key " << k << " is down " << n << " times, not " << plainDown[k]);
    }
    // It ends by itself: after one wiggle, when the lane goes, and for an export. Another number in the lane is learned at once, and another click starts again.
    for (int way = 0; way < 5; ++way)
    {
        P p; p.prepareToPlay(48000.0, 2048); plain(p); const int a = p.addOptionalLane(int(PnordeLane::Type::ccMacro)); p.setCustomCCNumber(a - 7, 85);
        juce::AudioBuffer<float> audio(2, 2048); juce::MidiBuffer midi; const auto go = [&](double s) { std::set<int> heard; for (int i = 0; i < int(s * 48000 / 2048); ++i) { midi.clear(); p.processBlock(audio, midi); for (const auto m : midi) if (m.getMessage().isController()) heard.insert(m.getMessage().getControllerNumber()); } return heard; };
        p.sendLearn(a - 7); CHECK(p.isLearning(), "lit at once"); CHECK(go(0.2) == std::set<int>({ 85 }) && p.isLearning(), "it wiggles");
        if (way == 0) { go(0.5); CHECK(!p.isLearning(), "once"); CHECK(go(3.0).empty(), "then it is silent"); p.sendLearn(a - 7); CHECK(go(0.2) == std::set<int>({ 85 }) && p.isLearning(), "and once more"); go(0.5); CHECK(!p.isLearning(), "again once"); }
        if (way == 1) { p.removeOptionalLane(a); go(0.2); CHECK(!p.isLearning(), "the lane is gone"); }
        if (way == 2) { p.setNonRealtime(true); go(0.2); CHECK(!p.isLearning(), "an export"); p.sendLearn(a - 7); go(0.2); CHECK(!p.isLearning(), "not in an export"); p.setNonRealtime(false); go(0.2); CHECK(!p.isLearning(), "and not afterwards"); }
        if (way == 3) { p.setCustomCCNumber(a - 7, 22); go(0.1); CHECK(go(0.2) == std::set<int>({ 22 }) && p.isLearning(), "the new number"); p.stopLearn(); CHECK(!p.isLearning(), "dark at once"); go(0.2); CHECK(go(2.0).empty(), "silent again"); }
        if (way == 4) { go(0.15); p.sendLearn(a - 7); go(0.35); CHECK(p.isLearning(), "clicked again: from the start"); go(0.3); CHECK(!p.isLearning(), "and then it ends"); }
    }
    // The button is lit while it wiggles. No audio here, so it stays lit; after three seconds it gives up.
    Rig r(0); auto& p = r.p; const int a = p.addOptionalLane(int(PnordeLane::Type::ccMacro)), b = p.addOptionalLane(int(PnordeLane::Type::ccMacro)); auto& e = *r.editor; e.syncCCVisibility();
    auto& one = e.learnCC[size_t(a - 7)]; auto& two = e.learnCC[size_t(b - 7)]; const auto says = [&](bool x, bool y) { e.animationTick(); CHECK(one.getToggleState() == x && two.getToggleState() == y && one.getButtonText() == "LEARN" && two.getButtonText() == "LEARN", int(one.getToggleState()) << " / " << int(two.getToggleState())); };
    says(false, false); one.onClick(); says(true, false); two.onClick(); says(false, true); two.onClick(); says(false, true); p.stopLearn(); says(false, false);
    one.onClick(); says(true, false); juce::Thread::sleep(3050); e.animationTick(); says(false, false); CHECK(!p.isLearning(), "nothing waits for later");
}
// ---- k ---------------------------------------------------------------------------------------------------------------
static void press(PnordeRatchetCellPanel& w, const juce::String& text, int nth = 0)
{
    for (auto& c : w.chips) if (c.text == text && nth-- == 0) { CHECK(c.enabled, text << " is not enabled"); const auto now = juce::Time::getCurrentTime(); const auto p = c.area.getCentre().toFloat(); w.mouseDown({ juce::Desktop::getInstance().getMainMouseSource(), p, juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &w, &w, now, p, now, 1, false }); return; }
    CHECK(false, "no " << text);
}
static void cellWindow()
{
    for (int theme : { 0, 1 }) for (int turned : { 0, 3 })
    {
        Rig r(theme); auto& p = r.p; auto& e = *r.editor; const int row = p.addOptionalLane(int(PnordeLane::Type::noteRepeat)); e.startRatchetLane(row); p.setLaneLength(row, 16); p.setLaneRotation(row, turned); for (int i = 0; i < 16; i += 2) p.setLaneValue(row, i, 4); showRow(e, row);
        const int shown = 5, stored = e.storedStepAt(row, shown); p.setLaneValue(row, stored, 6); const auto cog = e.ratchetCog(e.cell(row, shown)).getCentre();
        e.mouseMove(at(e, cog, cog)); CHECK(e.cogHover == std::make_pair(row, shown), "the cog appears"); e.createComponentSnapshot(e.getLocalBounds()); const auto length = p.getLaneLength(row); e.mouseDown(at(e, cog, cog)); e.mouseUp(at(e, cog, cog)); CHECK(e.ratchetCell != nullptr && p.getLaneLength(row) == length, "a click opens the window, the length stays"); if (e.ratchetCell == nullptr) continue; auto& w = *e.ratchetCell;
        CHECK(w.storedStep() == stored && w.own().plain() && w.hits() == 6, "this cell"); CHECK(e.getLocalBounds().contains(w.box()), "inside the window"); for (auto& c : w.chips) { CHECK(w.box().contains(c.area) && c.area.getWidth() >= 28, c.text << " is inside"); for (auto& d : w.chips) CHECK(&c == &d || !c.area.intersects(d.area), c.text << " over " << d.text); CHECK(juce::GlyphArrangement::getStringWidth(PnordeFonts::ui(12.0f, true), c.text) * 0.72f <= float(c.area.getWidth()) - 6.0f, c.text << " does not fit"); }
        const auto before = songOf(p); press(w, "BUILD UP"); CHECK(w.own().loud == Q::buildUp + 1, "loudness"); press(w, "CLIMB"); press(w, "TRIPLET"); press(w, "FASTER"); press(w, "25%"); press(w, "LAST HALF"); const auto o = w.own(); CHECK(o.pitch == Q::climb && o.hits == Q::triplets + 1 && o.speed == Q::speedUp + 1 && o.gate == 25 && o.part == Q::lastHalf, "every row"); w.createComponentSnapshot(w.getLocalBounds());
        for (int i = 0; i < 6; ++i) e.undoEdit(); CHECK(alike(p, before), "one UNDO each"); CHECK(e.ratchetCell != nullptr, "it stays open");
        // UNLOCK this one only
        CHECK(p.ratchetMost(stored) == 16, "16"); press(w, "UNLOCK"); CHECK(p.ratchetMost(stored) == 128 && p.ratchetMost((stored + 1) % 16) == 16, "this cell alone"); press(w, "128"); CHECK(p.getLaneValue(row, stored) == 128 && w.hits() == 128, "128 hits"); press(w, "UNLOCKED: 128"); CHECK(w.hits() == 16 && p.getLaneValue(row, stored) == 128, "locked: 16 play, 128 are kept"); press(w, "UNLOCK");
        // the slider
        const auto x = [&](float part) { return juce::Point<float>(w.slider.getX() + w.slider.getWidth() * part, float(w.slider.getCentreY())); }; const auto now = juce::Time::getCurrentTime(); const auto ev = [&](juce::Point<float> q) { return juce::MouseEvent { juce::Desktop::getInstance().getMainMouseSource(), q, juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &w, &w, now, q, now, 1, false }; };
        const auto slid = songOf(p); w.mouseDown(ev(x(1.0f))); for (float f : { 0.8f, 0.5f, 0.3f }) w.mouseDrag(ev(x(f))); w.mouseUp(ev(x(0.3f))); CHECK(w.hits() == w.valueAt(0.3f) && w.hits() < 8, "the slider, " << w.hits()); e.undoEdit(); CHECK(alike(p, slid), "one drag, one UNDO"); w.mouseDown(ev(x(0.0f))); w.mouseUp(ev(x(0.0f))); CHECK(p.getLaneValue(row, stored) == 0, "OFF"); w.createComponentSnapshot(w.getLocalBounds());
        // silent hits
        press(w, "8"); const auto parts = e.ratchetSplit(row, stored); CHECK(parts.count == 8, "8"); w.mouseDown(ev(w.barOf(parts, 3).getCentre())); w.mouseUp(ev({})); CHECK(w.own().mutes == 8, "hit 4 is silent"); w.mouseDown(ev(w.barOf(parts, 3).getCentre())); w.mouseUp(ev({})); CHECK(w.own().mutes == 0, "and back");
        // GLITCH, COPY, AGAIN
        std::set<std::int64_t> ways; for (int i = 0; i < 30; ++i) { press(w, "GLITCH ME ONE"); ways.insert(Q::packOwn(w.own())); CHECK(e.ratchetSplit(row, stored).count >= 2, "always a roll"); CHECK(w.own().open, "UNLOCK stays"); } CHECK(ways.size() > 25, ways.size() << " surprises"); const auto same = w.own(); press(w, "COPY TO ALL ROLLS"); for (int i = 0; i < 128; ++i) CHECK(p.getRatchetCell(i) == (p.getLaneValue(row, i) >= 2 ? same : Q::Own {}), "cell " << i); press(w, "LIKE THE LANE AGAIN"); CHECK(w.own().plain() && p.getRatchetCell((stored + 1) % 16) == (p.getLaneValue(row, (stored + 1) % 16) >= 2 ? same : Q::Own {}), "only this one");
        // a click beside it; a click on another cog
        const auto other = e.ratchetCog(e.cell(row, 9)).getCentre(); w.mouseDown(ev(other)); pump(30); CHECK(e.ratchetCell != nullptr && e.ratchetCell->storedStep() == e.storedStepAt(row, 9), "another cog opens that cell"); if (e.ratchetCell != nullptr) { e.leaveRatchetCell({ 3.0f, 3.0f }); pump(30); } CHECK(e.ratchetCell == nullptr, "closed");
        e.openRatchetCell(row, 2); p.removeOptionalLane(row); e.timerCallback(); CHECK(e.ratchetCell == nullptr, "the lane is gone, the window too");
    }
    // the lane's UNLOCK, dragging above 16, and the window while dragging
    Rig r(0); auto& p = r.p; auto& e = *r.editor; const int row = p.addOptionalLane(int(PnordeLane::Type::noteRepeat)); e.startRatchetLane(row); showRow(e, row); const auto c = e.cell(row, 4).getCentre();
    pull(e, c, c.translated(0.0f, -900.0f)); CHECK(p.getLaneValue(row, 4) == 16, "locked: 16, " << p.getLaneValue(row, 4)); auto s = p.getRatchet(); s.open = true; e.setRatchet(s); pull(e, c, c.translated(0.0f, -900.0f)); CHECK(p.getLaneValue(row, 4) == 128, "unlocked: 128, " << p.getLaneValue(row, 4));
    s.open = false; e.setRatchet(s); auto o = p.getRatchetCell(4); o.open = true; p.setRatchetCell(4, o); p.setLaneValue(row, 4, 0); e.syncFromProcessor(true); pull(e, c, c.translated(0.0f, -900.0f)); CHECK(p.getLaneValue(row, 4) == 128, "one cell unlocked");
}
static void cellPictures(const juce::File& folder)
{
    folder.createDirectory();
    for (int theme : { 0, 1, 4 })
    {
        Rig r(theme); auto& p = r.p; auto& e = *r.editor; const int macro = p.addOptionalLane(int(PnordeLane::Type::ccMacro)), row = p.addOptionalLane(int(PnordeLane::Type::noteRepeat)); e.startRatchetLane(row); for (int i = 0; i < 16; i += 2) p.setLaneValue(row, i, 3 + i); p.setLaneName(macro, "WOBBLE FILTER"); auto s = p.getRatchet(); s.open = true; p.setRatchet(s);
        Q::Own o; o.loud = Q::buildUp + 1; o.pitch = Q::climb; o.speed = Q::speedUp + 1; o.mutes = 0x24; p.setRatchetCell(6, o); p.setLaneValue(row, 6, 12); p.setLaneValue(row, 10, 64); showRow(e, row); e.scrollY = e.targetScrollY = e.maxScroll(); e.resized(); for (int i = 0; i < 20; ++i) e.timerCallback();
        const auto over = e.cell(row, 3).getCentre(); e.mouseMove(at(e, over, over)); e.cogHover = { row, 3 }; const auto c = e.cell(row, 8).getCentre(); e.mouseDown(at(e, c, c)); e.mouseDrag(at(e, c.translated(0.0f, -30.0f), c)); save(e, folder, "drag_" + juce::String(theme)); e.mouseUp(at(e, c, c)); e.openRatchetCell(row, 6); save(e, folder, "cell_" + juce::String(theme));
    }
}
// ---- l ---------------------------------------------------------------------------------------------------------------
static bool soundsChords(Rig& r) { r.p.requestSequenceReset(); std::map<int, int> at; for (const auto& [t, m] : r.listen(8.0)) if (m.isNoteOn()) ++at[int(t * 48)]; for (const auto& [t, n] : at) if (n >= 3) return true; return false; }
static void followChoice()
{
    using W = PnordeComposerPanel;
    const auto four = [](P& p) { p.setKey(0); p.setScale(1); p.setChordLaneShown(true); p.setChordLaneDivision(5); p.setChordLaneTiming(0); p.setChordLaneLength(4); p.setChordPlayMode(1); const int roots[] { 53, 55, 57, 52 }; for (int i = 0; i < 4; ++i) { std::array<int, P::maxChordNotes> n {}; n.fill(-1); n[0] = roots[i]; n[1] = roots[i] + (i > 1 ? 3 : 4); n[2] = roots[i] + 7; p.markChordRecordedInCurrentKey(i); p.setChordNotes(i, n, 3); } };
    for (bool low : { false, true })
    {
        const auto where = juce::String(low ? "bass: " : "melody: "); Composer c(pianoPop); auto& p = c.r.p; auto& w = c.panel(); w.setPage(W::melodyPage); if (low) c.press("BASS LINE");
        CHECK(w.followButtons[0].isVisible() && w.followButtons[1].isVisible() && !w.followButtons[1].isEnabled() && w.followButtons[1].getButtonText().contains("empty"), where << "always there; the lane is empty"); CHECK(w.followButtons[0].getButtonText().contains("Am") && w.followButtons[0].getButtonText().contains("G"), where << w.followButtons[0].getButtonText());
        four(p); w.update(); CHECK(w.followButtons[1].isEnabled() && w.followButtons[1].getButtonText().contains("F") && w.followButtons[1].getButtonText().contains("Em"), where << "chords that came later: " << w.followButtons[1].getButtonText());
        for (int i = 0; i < 16; ++i) p.setLaneValue(1, i, 0); w.followButtons[1].onClick(); pump(5); CHECK(w.overLaneNow() && w.result.overLane && w.result.valid, where << "MY CHORD LANE"); c.press("APPLY"); pump(5); if (w.askBox.open()) { CHECK(w.askBox.answers.size() == 2, where << "no chords to write: REPLACE or CANCEL"); w.askBox.choose(0); pump(5); }
        CHECK(p.getChordLaneLength() == 4 && p.getChordNote(0, 0) == 53 && p.getChordPlayMode() == 1, where << "the chords stay as they are"); CHECK(soundsChords(c.r), where << "and they play"); CHECK(c.r.editor->lanesHoldLine(w.result), where << "the line is in the lanes");
        // skipped steps are not there
        p.setLaneBegin(P::chordRow, 2); w.update(); CHECK(!w.followButtons[1].getButtonText().contains("F  ") && w.givenChords.size() == 2, where << "BEGINNING marker: " << w.followButtons[1].getButtonText()); p.setLaneBegin(P::chordRow, 0);
        w.followButtons[0].onClick(); pump(5); CHECK(!w.overLaneNow() && !w.result.overLane, where << "THIS WINDOW");
        // the question
        c.press("BOTH"); p.setLaneValue(1, 0, 70); p.setLaneValue(1, 1, 30); c.press("APPLY"); pump(5); CHECK(w.askBox.open() && w.askBox.answers.size() == 3 && w.askBox.title.contains("SEQUENCE"), where << "it asks"); for (auto& b : w.askBox.buttons) CHECK(juce::GlyphArrangement::getStringWidth(PnordeFonts::ui(13.0f, true), b->getButtonText()) < float(b->getWidth()), b->getButtonText() << " fits"); const int note = p.getLaneValue(1, 0); w.askBox.choose(1); pump(5); CHECK(p.getLaneValue(1, 0) == note && p.getChordNoteCount(0) > 0 && p.getChordNote(0, 0) != 53, where << "KEEP SEQUENCE: only the chords changed");
    }
}
// ---- m ---------------------------------------------------------------------------------------------------------------
static int addRatchet(Rig& r) { const int row = r.p.addOptionalLane(int(PnordeLane::Type::noteRepeat)); r.editor->syncFromProcessor(true); return row; }
static void fitToGenre()
{
    using W = PnordeComposerPanel; namespace F = PnordeGenreFit;
    for (int g = 0; g < PnordeBand::genreCount; ++g)
    {
        const auto& f = F::feel(g); bool found = false; for (int i = 0; i < PnordeRhythm::styleCount(); ++i) found = found || juce::String(PnordeRhythm::style(i).name) == f.style;
        CHECK(found, PnordeBand::genreName(g) << ": no style " << f.style); CHECK(f.brief <= f.plain && f.plain <= f.ring && f.ring <= 96 && f.brief >= 20, PnordeBand::genreName(g) << ": lengths");
    }
    // the maker: the same notes, other lengths; short, plain and ringing ones
    int genresWithThree = 0, rolling = 0;
    for (int g = 0; g < PnordeBand::genreCount; ++g)
    {
        std::set<int> lengths; bool rolls = false;
        for (std::uint32_t seed = 1; seed < 7; ++seed) for (int kind : { 0, 1 })
        {
            PnordeBand::Options o; o.genre = g; o.mode = PnordeBand::chordsAndMelody; o.tuneOn = true; o.bars = 4; o.seed = seed; o.tune.seed = seed * 7 + 1; o.lineKind = kind; o.bass.idea = PnordeBassLines::fitsFor(g)[0];
            const auto plain = PnordeBand::generate(o); o.fit = true; const auto fit = PnordeBand::generate(o); if (!plain.hasMelody) continue;
            CHECK(!plain.fit && plain.rolls.empty() && fit.fit && int(fit.rolls.size()) == fit.melody.length, PnordeBand::genreName(g)); const auto a = PnordeBand::melodyNotes(plain), b = PnordeBand::melodyNotes(fit); CHECK(a.size() == b.size(), "the same notes");
            for (size_t i = 0; i < std::min(a.size(), b.size()); ++i) CHECK(a[i].start == b[i].start && a[i].length == b[i].length && a[i].pitch == b[i].pitch, PnordeBand::genreName(g) << " seed " << seed << " kind " << kind << " note " << i);
            for (int i = 0; i < fit.melody.length; ++i)
            {
                const auto k = size_t(i); CHECK(fit.melody.gates[k] == plain.melody.gates[k] && fit.melody.pitch[k] == plain.melody.pitch[k] && fit.melody.octave[k] == plain.melody.octave[k] && fit.melody.slide[k] == plain.melody.slide[k], "only lengths and strengths");
                if (fit.melody.gates[k] && kind == 0) lengths.insert(fit.melody.duration[k]); if (kind == 1) CHECK(fit.melody.duration[k] == plain.melody.duration[k], "a bass line keeps its own lengths");
                rolls = rolls || fit.rolls[k] > 1; CHECK(fit.rolls[k] == 0 || fit.melody.gates[k], "a roll is on a note");
            }
        }
        genresWithThree += lengths.size() >= 3 ? 1 : 0; rolling += rolls ? 1 : 0; if (F::feel(g).hits == 0) CHECK(!rolls, PnordeBand::genreName(g) << " does not roll");
    }
    std::cout << genresWithThree << " of " << PnordeBand::genreCount << " genres use three lengths or more, " << rolling << " roll\n"; CHECK(genresWithThree >= 46 && rolling >= 6, "genres sound different");
    // the page: on in a new song, off in an old one with a melody
    {
        Composer fresh("", 0); CHECK(fresh.panel().tune.fit && fresh.panel().fitGenre.getToggleState(), "new: on");
        const auto old = juce::String(pianoPop) + "\nmode=1\ntune=1\ntuneNotes=72\ntuneSeed=5"; Composer c(old.toRawUTF8()); auto& w = c.panel(); CHECK(!w.tune.fit && !w.result.fit, "an older melody stays as it is"); CHECK(!w.memory().contains("tuneFit"), "and nothing new is saved");
        w.setPage(W::melodyPage); CHECK(w.fitGenre.isVisible(), "visible"); w.fitGenre.setToggleState(true, juce::dontSendNotification); w.fitGenre.onClick(); CHECK(w.result.fit && w.memory().contains("tuneFit=1"), "switched on"); const auto text = w.memory(); const auto song = w.result.melody.duration;
        c.r.p.setCompositionMemory(text); c.r.editor->dismissContainedPanel(); c.r.editor->showBandPanel(); pump(5); CHECK(c.panel().tune.fit && c.panel().result.melody.duration == song, "opened again: the same");
        auto& v = c.panel(); v.setPage(W::melodyPage); c.press("BASS LINE"); v.setIdea(PnordeBassLines::gallop); v.genre.setSelectedId(PnordeBand::Reggae + 1, juce::sendNotificationSync); const auto best = PnordeBassLines::fitsFor(PnordeBand::Reggae); CHECK(std::find(best.begin(), best.end(), v.tune.bassIdea) != best.end(), "another genre, another bass idea");
    }
    // the RATCHET lane: filled when it is empty, never when the rolls are yours
    {
        Composer c(pianoPop); auto& p = c.r.p; const int row = addRatchet(c.r); auto& w = c.panel(); w.setPage(W::melodyPage); w.genre.setSelectedId(PnordeBand::Trap + 1, juce::sendNotificationSync); c.press("BOTH");
        const auto roll = [&] { int n = 0; for (int i = 0; i < p.getLaneLength(row); ++i) n += p.getLaneValue(row, i) > 1; return n; }; for (int i = 0; i < 12 && !W::hasRolls(w.result); ++i) c.press("NEW MELODY"); CHECK(W::hasRolls(w.result), "trap rolls"); const auto before = songOf(p);
        c.press("APPLY"); pump(5); if (w.askBox.open()) { w.askBox.choose(0); pump(5); } CHECK(roll() > 0 && p.getLaneLength(row) == p.getLaneLength(0) && w.rollMark != 0, roll() << " rolls written");
        w.genre.setSelectedId(PnordeBand::Classical + 1, juce::sendNotificationSync); c.press("APPLY"); pump(5); if (w.askBox.open()) { w.askBox.choose(0); pump(5); } CHECK(roll() == 0, "classical: our own rolls go away again");
        p.setLaneValue(row, 2, 7); w.genre.setSelectedId(PnordeBand::Trap + 1, juce::sendNotificationSync); for (int i = 0; i < 12 && !W::hasRolls(w.result); ++i) c.press("NEW MELODY"); c.press("APPLY"); pump(5); if (w.askBox.open()) { w.askBox.choose(0); pump(5); } CHECK(roll() == 1 && p.getLaneValue(row, 2) == 7, "yours stay"); juce::ignoreUnused(before);
    }
    // RHYTHM
    {
        Rig r; auto& p = r.p; p.setLaneLength(3, 16); p.setCompositionMemory("v=1\ngenre=" + juce::String(PnordeBand::Trap + 1)); const int row = addRatchet(r); const auto before = songOf(p); r.editor->showRhythmPanel(0); pump(5); auto& w = *dynamic_cast<PnordeRhythmPanel*>(r.panelWith("REROLL"));
        CHECK(w.fitOn && w.fitGenre == PnordeBand::Trap && juce::String(PnordeRhythm::style(w.options.style).name) == "TRAP", "starts with the genre of the song"); CHECK(songOf(p) == before, "and writes nothing"); bool ticked = false; for (auto& l : w.lanes) if (l.lane.row == row) ticked = l.ticked; CHECK(ticked, "an empty RATCHET lane is ticked");
        w.fitBox.setSelectedId(PnordeBand::Reggae + 1, juce::sendNotificationSync); CHECK(w.fitOn && juce::String(PnordeRhythm::style(w.options.style).name) == "REGGAE", "GENRE picks the style"); std::set<int> long_; for (const auto& l : w.output) if (l.row == 3) for (int i = 0; i < l.length; ++i) long_.insert(l.values[size_t(i)]); CHECK(!long_.empty(), "GATE LENGTH has " << long_.size() << " lengths");
        w.fitBox.setSelectedId(PnordeBand::Funk + 1, juce::sendNotificationSync); long_.clear(); for (const auto& l : w.output) if (l.row == 3) for (int i = 0; i < l.length; ++i) long_.insert(l.values[size_t(i)]); CHECK(long_.size() >= 3, "FUNK: GATE LENGTH has " << long_.size() << " lengths");
        const auto text = w.memory(); w.styleBox.setSelectedId(1, juce::sendNotificationSync); CHECK(!w.fitOn && !w.fitToggle.getToggleState() && !w.memory().contains("fitGenre"), "your own STYLE switches it off"); w.restore(text); CHECK(w.fitOn && w.memory() == text, "BACK");
        w.restore("v=1\nstyle=6\nseed=9\nrows=0,2,3"); CHECK(!w.fitOn && w.options.contrast == 0 && w.mess == 0, "a rhythm from before: off");
    }
}
// ---- n ---------------------------------------------------------------------------------------------------------------
static void messUp()
{
    Rig r; auto& p = r.p; const int row = addRatchet(r), macro = p.addOptionalLane(int(PnordeLane::Type::ccMacro)); for (int i = 0; i < 32; ++i) p.setLaneValue(1, i, (i % 7) * 10); p.setLaneLength(0, 32); p.setLaneLength(macro, 16); r.editor->syncFromProcessor(true); const auto before = songOf(p);
    r.editor->showRhythmPanel(0); pump(5); auto& w = *dynamic_cast<PnordeRhythmPanel*>(r.panelWith("REROLL")); CHECK(w.messUp.isVisible() && w.messUp.getTooltip().containsIgnoreCase("ticked"), "there, and explained");
    for (auto& l : w.lanes) l.ticked = l.lane.row == 0 || l.lane.row == 2 || l.lane.row == row || l.lane.row == macro;
    const int gateWas = p.getLaneValue(3, 0); int most = 0, rolls = 0, stuck = 0, together = 0, still = 0; std::set<std::string> all;
    for (int press = 0; press < 40; ++press)
    {
        w.messUp.onClick(); w.write(); CHECK(w.mess != 0 && !w.fitOn, "on"); all.insert(w.heard());
        for (int i = 0; i < 32; ++i) CHECK(p.getLaneValue(1, i) == (i % 7) * 10 && p.getLaneValue(3, i) == gateWas, "PITCH and GATE are not ticked");
        for (int i = 0; i < p.getLaneLength(row); ++i) { const int v = p.getLaneValue(row, i); most = std::max(most, v); rolls += v > 1; CHECK(v <= p.ratchetMost(i), v << " hits in a cell that takes " << p.ratchetMost(i)); }
        stuck += int(PnordeMess::stuckBits(w.result.length, w.result.barSteps, w.mess).size()); std::set<int> move; for (int i = 0; i < p.getLaneLength(macro); ++i) move.insert(p.getLaneValue(macro, i)); still += move.size() < 2;
        if (press % 10 == 3) { int notes = 0; for (const auto& [t, m] : r.listen(4.0)) notes += m.isNoteOn(); together += notes; CHECK(notes > 2, notes << " notes in four beats"); }      // a mess can be a very empty one
    }
    CHECK(together > 60, together << " notes in four times four beats");
    CHECK(still <= 4, "MACRO stands still in " << still << " of 40");      // about 1 of 170 does: a shape as fast as the steps meets every one at the same place
    std::cout << all.size() << " different messes, the biggest burst " << most << " hits, " << rolls / 40 << " bursts each, " << stuck / 40 << " stuck loops\n"; CHECK(all.size() == 40 && most >= 48 && rolls > 40 * 5 && stuck >= 40, "wild");
    const auto text = w.memory(); const auto heard = w.heard(); w.messUp.onClick(); w.restore(text); CHECK(w.heard() == heard, "the same mess comes back"); w.reset.onClick(); CHECK(w.mess == 0 && !w.memory().contains("mess="), "RESET tidies up"); w.write();
    for (int i = 0; i < 16; ++i) CHECK(p.getRatchetCell(i).plain(), "the cells are plain again");
    w.messUp.onClick(); w.write(); r.editor->dismissContainedPanel(); pump(5); CHECK(songOf(p) != before, "written"); r.editor->undoEdit(); CHECK(alike(p, before), "one UNDO brings everything back");
    // nothing ticked but SEQ, no RATCHET lane, every speed and meter
    for (int kind = 0; kind < 12; ++kind) { Rig one; one.p.setLaneLength(0, 3 + kind * 11); one.p.setLaneDivision(0, kind % 5); one.p.setLaneTiming(0, kind % 3); one.editor->showRhythmPanel(0); pump(2); auto& v = *dynamic_cast<PnordeRhythmPanel*>(one.panelWith("REROLL")); v.meter.setSelectedId(2 + kind % PnordeMeter::count, juce::sendNotificationSync); for (auto& l : v.lanes) l.ticked = kind % 2 == 0 || l.lane.row == 0; v.messUp.onClick(); v.write(); CHECK(v.result.hits > 0, "kind " << kind); }
}
static void rhythmPictures(const juce::File& folder)
{
    for (int theme : { 0, 5 }) { Rig r(theme); addRatchet(r); r.p.addOptionalLane(int(PnordeLane::Type::ccMacro)); r.editor->showRhythmPanel(0); pump(5); auto& w = *dynamic_cast<PnordeRhythmPanel*>(r.panelWith("REROLL")); save(w, folder, "rhythm_fit_" + juce::String(theme)); for (auto& l : w.lanes) l.ticked = true; w.messUp.onClick(); save(w, folder, "rhythm_mess_" + juce::String(theme)); w.setAdvanced(true); save(w, folder, "rhythm_adv_" + juce::String(theme)); }
}
static void composerPictures(const juce::File& folder)
{
    for (int theme : { 0, 5 }) { Composer c(pianoPop, theme); auto& p = c.r.p; manyChords(p, 0, false); p.setChordLaneDivision(5); auto& w = c.panel(); w.setMoreTools(0); w.setPage(PnordeComposerPanel::melodyPage); w.follow(true); save(w, folder, "follow_" + juce::String(theme)); w.setMode(PnordeBand::chordsAndMelody); w.askAboutLine(); save(w, folder, "ask_" + juce::String(theme)); }
}
int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::TemporaryFile testSettings(".settings");          // never the installed PNORDE's own
    PolyrhythmMIDIEditor::settingsFileForTests = testSettings.getFile();
    std::cout << std::unitbuf; juce::String only;
    if (argc > 2 && juce::String(argv[1]) == "--pictures") { lanePictures(juce::File(juce::String::fromUTF8(argv[2]))); cellPictures(juce::File(juce::String::fromUTF8(argv[2]))); composerPictures(juce::File(juce::String::fromUTF8(argv[2]))); rhythmPictures(juce::File(juce::String::fromUTF8(argv[2]))); return 0; }
    for (int i = 1; i < argc; ++i) if (juce::String(argv[i]) == "--only" && i + 1 < argc) only = argv[++i];
    const auto wanted = [&](const char* group) { return only.isEmpty() || only == group; };
    if (wanted("a")) maths();
    if (wanted("b")) oneCell();
    if (wanted("c")) lanesAgree(300, true);
    if (wanted("d")) markers();
    if (wanted("e")) wild();
    if (wanted("f")) songs();
    if (wanted("g")) markerMouse();
    if (wanted("h")) colours();
    if (wanted("i")) laneNames();
    if (wanted("j")) learning();
    if (wanted("k")) cellWindow();
    if (wanted("l")) followChoice();
    if (wanted("m")) fitToGenre();
    if (wanted("n")) messUp();
    if (failures == 0) std::cout << "PASS: v0.23.0 colour\n"; else std::cout << failures << " FAILURES\n";
    return failures == 0 ? 0 : 1;
}
