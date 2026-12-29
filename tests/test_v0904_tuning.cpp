// v0.9.4 TUNING: OUTPUT modes + EXPRESS router, KEYMAP / Scala files, retired
// the scale numbers of old projects, MY PATTERNS (strum editor) score syntax,
// the editor model round trip, and the footer OUTPUT / EXPRESS slots.
#include "PnordeTuningOutput.h"
#include "PnordeTunings.h"
#include "PnordeLegacyTuning.h"
#include "PnordeScales.h"
#include "PnordeStrum.h"
#include "PnordeStrumEdit.h"
#include "PnordeFooterGeometry.h"
#include <cmath>
#include <cstring>
#include <iostream>
#include <set>
#include <string>
#include <vector>
#include <algorithm>
#include <cstdio>
#include <utility>

static int failures = 0;
#define CHECK(x) do { if (!(x)) { std::cerr << "FAIL line " << __LINE__ << ": " #x "\n"; ++failures; } } while (0)

namespace T = PnordeTuningOutput;
// The exact pitch (semitones, 60 = middle C) a scale gives a PITCH value.
static double exactPitch(int tenths, int key, int scale)
{
    if (PnordeTunings::isTuned(scale)) return 60.0 + PnordeTunings::quantiseSemitones(tenths, 0, key, scale);
    return 60.0 + PnordeScales::quantiseExtra(tenths, 0, key, scale) / 10.0;
}
struct Msg { int kind, channel, d1, d2; };

int main()
{
    // ---- Router: STANDARD passes notes through untouched -------------------
    {
        T::Router r;
        T::Router::Settings s; s.mode = T::standard;
        r.configure(s);
        std::vector<Msg> out;
        auto sink = [&](int k, int c, int a, int b, int) { out.push_back({ k, c, a, b }); };
        r.setCents(0, 64, -14.0);
        r.noteOn(0, 1, 64, 100, 0, 0.0, sink);
        CHECK(out.size() == 1 && out[0].kind == T::Router::noteOnMsg && out[0].channel == 1 && out[0].d1 == 64);
        r.noteOff(0, 1, 64, 0, sink);
        CHECK(out.size() == 2 && out[1].kind == T::Router::noteOffMsg && out[1].d1 == 64);
        CHECK(r.activeCount() == 0);
    }
    // ---- Router: MPE gives every note its own member channel + exact bend ---
    {
        T::Router r;
        T::Router::Settings s; s.mode = T::mpe; s.members = 4; s.bendRange = 48;
        r.configure(s);
        std::vector<Msg> out;
        auto sink = [&](int k, int c, int a, int b, int) { out.push_back({ k, c, a, b }); };
        const int chord[3] { 60, 64, 67 };
        r.setChord(0, chord, 3);
        r.setCents(0, 64, -13.7);   // a pure-ish major third
        r.setCents(0, 67, -3.2);
        std::set<int> channels;
        for (int n : chord) { r.noteOn(0, 1, n, 90, 0, 0.0, sink); channels.insert(r.channelOf(0, n)); }
        CHECK(channels.size() == 3);
        for (int c : channels) CHECK(c >= 3 && c <= 5);   // channel 2 = the SEQ melody
        int bendFor64 = -1;
        for (const auto& m : out) if (m.kind == T::Router::bendMsg && m.channel == r.channelOf(0, 64)) bendFor64 = m.d1;
        CHECK(bendFor64 == T::Router::bendValue(-0.137, 48));
        // A 4th note steals the oldest member channel; never more than 3 used.
        r.noteOn(0, 1, 72, 90, 0, 0.0, sink);
        CHECK(r.channelOf(0, 72) >= 3 && r.channelOf(0, 72) <= 5);
        r.allOff(-1, 0, sink);
        CHECK(r.activeCount() == 0);
        // The configuration message: RPN 6 on channel 1 with the member count.
        std::vector<Msg> config;
        r.sendMpeConfiguration(0, [&](int k, int c, int a, int b, int) { config.push_back({ k, c, a, b }); });
        CHECK(config.size() >= 3 && config[0].channel == 1 && config[1].d2 == 6 && config[2].d1 == 6 && config[2].d2 == 4);
    }
    // ---- Router: KEYMAP plays one key per step of the grid --------------------------
    {
        T::Router r;
        T::Router::Settings s; s.mode = T::keymap; s.divisions = 31; s.keyPc = 0;
        r.configure(s);
        std::vector<Msg> out;
        auto sink = [&](int k, int c, int a, int b, int) { out.push_back({ k, c, a, b }); };
        r.setCents(0, 64, -13.7);
        r.noteOn(0, 1, 64, 100, 0, 0.0, sink);
        CHECK(r.outNoteOf(0, 64) == T::keymapNote(64 - 0.137, 0, 31));
        CHECK(r.outNoteOf(0, 64) == 70);   // 10 of 31 steps above C
        for (const auto& m : out) CHECK(m.kind != T::Router::bendMsg);
    }
    // ---- KEYMAP maths and Scala text ----------------------------------------
    for (int divisions : { 12, 19, 22, 24, 31, 53 })
        for (int key = 0; key < 12; ++key)
            for (int note = 30; note <= 100; ++note)
            {
                const double pitch = T::keymapPitch(note, key, divisions);
                if (pitch < 0.0 || pitch > 127.0) continue;
                CHECK(T::keymapNote(pitch, key, divisions) == note);
            }
    {
        const std::string scl = T::sclText(31);
        int lines = 0;
        for (size_t i = 0; i < scl.size(); ++i) if (scl[i] == '\n') ++lines;
        CHECK(scl.find(" 31\n") != std::string::npos && scl.find(" 2/1\n") != std::string::npos);
        CHECK(lines == 5 + 31);   // header (5 lines) + 30 cents lines + 2/1
        const std::string kbm = T::kbmText(9, 31);
        CHECK(kbm.find("\n60\n440.000000\n") != std::string::npos);   // key A: key 60 sounds A4 = 440 Hz
        CHECK(kbm.size() > 10 && kbm.substr(kbm.size() - 4) == "\n31\n");
    }
    // ---- EXPRESS: depth 0 is exactly the AFTERTOUCH lane ---------------------
    {
        T::Express e;
        for (int motion = 0; motion < T::motionCount; ++motion)
        {
            e.motion = motion;
            for (double beat = 0.0; beat < 8.0; beat += 0.37)
            {
                const auto x = T::evaluate(e, 1, 4, beat, 0.0, 77, 5u);
                CHECK(x.pressure == 77 && x.detuneCents == 0.0);
            }
        }
        e.depth = 100; e.spread = 100; e.motion = T::breathe; e.rate = 2;
        bool differ = false;
        for (double beat = 0.0; beat < 4.0; beat += 0.25)
            differ |= T::evaluate(e, 0, 4, beat, 0.0, 64, 5u).pressure != T::evaluate(e, 3, 4, beat, 0.0, 64, 5u).pressure;
        CHECK(differ);   // SPREAD: the voices of one chord move differently
        e.detune = 20;
        CHECK(std::abs(T::evaluate(e, 0, 4, 1.0, 0.0, 64, 5u).detuneCents) <= 20.0 + 1.0e-9);
        CHECK(T::perNotePressure(T::polyAT) && T::perNotePressure(T::mpe) && !T::perNotePressure(T::standard));
    }
    // ---- v0.10.0: old scale numbers -------------------------------------------
    {
        namespace P = PnordeTunings;
        // The coarse Rast / Bayati copies sound exactly like their maqam entries.
        for (int index : { 32, 33 })
        {
            const int twin = P::replacementFor(index);
            CHECK(P::isRetired(index) && P::isTuned(twin));
            for (int key = 0; key < 12; ++key)
                for (int tenths = -110; tenths <= 110; ++tenths)
                {
                    const double a = exactPitch(tenths, key, index), b = exactPitch(tenths, key, twin);
                    const auto edge = [](double x) { return std::abs(x - 48.0) < 1.0e-9 || std::abs(x - 72.0) < 1.0e-9; };
                    if (!edge(a) && !edge(b)) CHECK(std::abs(a - b) < 1.0e-9);
                }
        }
        // Every reserved number converts to FREE, and its melody notes are baked:
        // each PITCH value lands within 0.05 semitone of a note of the old scale,
        // baking twice changes nothing, and unrelated scales are left alone.
        int converted = 0;
        for (int index = 0; index < PnordeScales::count; ++index)
        {
            const auto* old = PnordeLegacyTuning::find(index);
            CHECK((old != nullptr) == P::isReserved(index));
            if (old == nullptr) { CHECK(PnordeLegacyTuning::bake(37, index) == 37); continue; }
            ++converted;
            CHECK(P::replacementFor(index) == 13);
            const int size = old->size == 0 ? old->divisions : old->size;
            for (int tenths = -120; tenths <= 120; ++tenths)
            {
                const int baked = PnordeLegacyTuning::bake(tenths, index);
                double nearest = 99.0, wanted = 99.0;
                for (int octave = -2; octave <= 2; ++octave)
                    for (int d = 0; d < size; ++d)
                    {
                        const double note = 12.0 * octave + 12.0 * (old->size == 0 ? d : old->steps[static_cast<size_t>(d)]) / old->divisions;
                        nearest = std::min(nearest, std::abs(note - baked / 10.0));
                        wanted = std::min(wanted, std::abs(note - tenths / 10.0));
                    }
                CHECK(nearest <= 0.0500001);
                CHECK(std::abs(std::abs(baked - tenths) / 10.0 - wanted) <= 0.0500001);   // it moved to the NEAREST one
                CHECK(PnordeLegacyTuning::bake(baked, index) == baked);
            }
        }
        CHECK(converted == 39);
        CHECK(PnordeLegacyTuning::bake(40, 78) == 39);   // a 31-step major third (3.871) becomes +3.9
    }
    // ---- MY PATTERNS: indices, packing, per-voice score syntax ---------------
    {
        using namespace PnordeStrum;
        CHECK(isUser(userFirst) && isUser(userFirst + userCount - 1) && !isUser(userFirst - 1) && !isUser(userFirst + userCount));
        CHECK(!isLibrary(userFirst) && !isLibrary(userFirst + userCount - 1));
        const int packed = pack(userFirst + 5, g8);
        CHECK(validPacked(packed) && patternOf(packed) == userFirst + 5 && gridOf(packed) == g8);
        CHECK(!validPacked(((libraryIndex(libraryCount() - 1) + 1) & 255) | (((libraryIndex(libraryCount() - 1) + 1) >> 8) << 12)));   // the number after the last strum
        CHECK(std::strcmp(pattern(userFirst + 3).score, "A") == 0);   // empty slot = a block chord
        UserSlot slot;
        slot.used = true; slot.grid = g16;
        std::snprintf(slot.name, sizeof slot.name, "TEST");
        std::snprintf(slot.score, sizeof slot.score, "s+1:80:150+3:120:50 . z+2+O:60:0 -");
        userBank().set(3, slot);
        CHECK(std::strcmp(pattern(userFirst + 3).name, "TEST") == 0 && pattern(userFirst + 3).grid == g16);
        CHECK(unavailableReason(userFirst + 3, ChordShape { 2, 60, 64, -1 }) == nullptr);
        const int chord[4] { 60, 64, 67, 71 };
        Hit h = hitAt(pattern(userFirst + 3).score, 0, 4, chord);
        CHECK(h.kind == Hit::strike && h.spreadScale >= 1.0f && !h.descending && h.voiceCount == 2);
        CHECK(std::abs(h.velocityOf(0) - 0.8f) < 1.0e-6f && std::abs(h.velocityOf(2) - 1.2f) < 1.0e-6f);
        CHECK(std::abs(h.lengthOf(0) - 1.5f) < 1.0e-6f && std::abs(h.lengthOf(2) - 0.5f) < 1.0e-6f);
        h = hitAt(pattern(userFirst + 3).score, 2, 4, chord);
        CHECK(h.kind == Hit::strike && h.descending && h.voiceCount == 2 && h.velocityOf(1) == 1.0f
              && std::abs(h.velocityOf(voiceOctaveBelow) - 0.6f) < 1.0e-6f && h.lengthOf(voiceOctaveBelow) == 0.0f);
        CHECK(hitAt(pattern(userFirst + 3).score, 3, 4, chord).kind == Hit::stop);
        CHECK(hitAt(pattern(userFirst + 3).score, 1, 4, chord).kind == Hit::none);
        // Old scores are unchanged by the new syntax.
        const Hit folk = hitAt("D . D U . U D U", 3, 6);
        CHECK(folk.kind == Hit::strike && folk.descending && folk.velocityOf(5) == 1.0f && folk.lengthOf(5) == 0.0f);
        // The Performer plays per-voice lengths.
        Performer performer;
        Performer::Setup setup;
        setup.notes = chord; setup.count = 4; setup.velocity = 100; setup.patternIndex = userFirst + 3;
        setup.grid = 0.25; setup.start = 0.0; setup.end = 4.0; setup.strumBeatsPerMs = 0.002;
        performer.begin(setup);
        std::vector<std::pair<double, int>> ons, offs;
        std::vector<int> velocities;
        for (int guard = 0; guard < 200 && performer.nextTime() < 0.99; ++guard)
            performer.fire(performer.nextTime(), [&](double t, bool on, int note, int velocity)
            {
                if (note >= 128) return;
                if (on) { ons.push_back({ t, note }); velocities.push_back(velocity); }
                else offs.push_back({ t, note });
            });
        CHECK(ons.size() >= 2 && ons[0].second == 60 && ons[1].second == 67);   // strum low -> high
        CHECK(!velocities.empty() && velocities[0] == 80);
        bool shortOff = false;
        for (const auto& o : offs) shortOff |= o.second == 67 && o.first < 0.2;   // 0.5 slot = 1/32 note
        CHECK(shortOff);
        userBank().clear(3);
        CHECK(std::strcmp(pattern(userFirst + 3).score, "A") == 0 && userBank().usedCount() == 0);
    }
    // ---- STRUM EDITOR model: every preset opens, round trips are exact -------
    {
        using namespace PnordeStrum;
        const int chord[6] { 43, 47, 50, 55, 59, 67 };
        for (int k_ = 0, i = 0; k_ < libraryCount() && ((i = libraryIndex(k_)), true); ++k_)
        {
            int lost = 0;
            const auto m = PnordeStrumEdit::fromPattern(pattern(i), chord, 6, &lost);
            CHECK(m.columns >= 1 && m.columns <= PnordeStrumEdit::maxColumns);
            CHECK(static_cast<int>(m.direction.size()) == m.columns);
            for (const auto& n : m.notes) CHECK(n.column < m.columns && n.row >= 0 && n.row < PnordeStrumEdit::rowCount && n.length >= 10);
            // Copy -> score -> back again: the same grid.
            UserSlot slot;
            slot.used = true; slot.grid = m.grid;
            const auto score = PnordeStrumEdit::toScore(m);
            CHECK(score.size() < sizeof slot.score);
            std::snprintf(slot.score, sizeof slot.score, "%s", score.c_str());
            userBank().set(0, slot);
            const auto back = PnordeStrumEdit::fromPattern(pattern(userFirst), chord, 6);
            CHECK(back.columns == m.columns && back.notes.size() == m.notes.size());
            for (const auto& n : m.notes)
            {
                const int j = back.find(n.column, n.row);
                if (j < 0) { std::cerr << "round trip lost a note in " << pattern(i).name << "\n"; ++failures; break; }
                const auto& b = back.notes[static_cast<size_t>(j)];
                CHECK(std::abs(b.velocity - n.velocity) <= 1 && b.length == n.length);
            }
            for (int c = 0; c < m.columns; ++c)
                if (m.notesIn(c) > 0 || m.direction[static_cast<size_t>(c)] == PnordeStrumEdit::stopAll)
                    CHECK(back.direction[static_cast<size_t>(c)] == m.direction[static_cast<size_t>(c)]);
        }
        userBank().clear(0);
        CHECK(PnordeStrumEdit::countName(g16, 0) == "1" && PnordeStrumEdit::countName(g16, 1) == "e"
              && PnordeStrumEdit::countName(g16, 2) == "&" && PnordeStrumEdit::countName(g16, 7) == "a"
              && PnordeStrumEdit::countName(g8T, 1) == "trip" && PnordeStrumEdit::countName(g4, 5) == "2");
        // The FOLK strum reads as D - DU - UDU with the right strokes.
        const auto folk = PnordeStrumEdit::fromPattern(pattern(findPattern("FOLK", guitar)), chord, 6);
        CHECK(folk.direction[0] == PnordeStrumEdit::strumUp && folk.direction[3] == PnordeStrumEdit::strumDown);
    }
    // ---- Footer: OUTPUT + EXPRESS have their own place ----------------------
    for (int w : { 800, 1024, 1260, 1720, 2800 })
    {
        const auto f = PnordeFooterGeometry::compute(w, 900);
        CHECK(f.output.w >= 50 && f.express.w >= 50 && f.output.bottom() <= 900);
        CHECK(!(f.output.x < f.express.right() && f.express.x < f.output.right() && f.output.y < f.express.bottom() && f.express.y < f.output.bottom()));
    }
    if (failures) { std::cerr << failures << " failures\n"; return 1; }
    std::cout << "PASS v0.9.4: OUTPUT router (STANDARD / MPE / KEYMAP), Scala files, EXPRESS, scale twins, "
                 "MY PATTERNS syntax + editor round trip, footer\n";
    return 0;
}
