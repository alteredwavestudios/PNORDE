// v0.9.1 STRUM / ARPEGGIO / NOTE REPEAT engine tests (file name kept from
// v0.9.0 so the build target stays the same), in plain English:
//   * every pattern in the library reads correctly for chords of 1..12 notes;
//   * every pattern has a real note value (1/4, 1/8, 1/16T ...) and a STRUM
//     step can override it; old v0.9.0 steps migrate to the new library;
//   * guitar / ukulele / banjo / mandolin patterns are only offered for chords
//     a real player could play that way;
//   * patterns are locked to the bar: FOLK at any trigger time lands on the
//     same eighth notes, swung patterns put the off-beat late;
//   * strums go low-to-high (down) or high-to-low (up) with the right spacing;
//   * one-shot patterns (BLOCK / DOWN / ROLL ...) play once;
//   * a held chord changing STRUM step never strikes the same slot twice;
//   * NOTE REPEAT gives N gated hits; nothing is ever shorter than 1/64;
//   * whatever happens, every note that starts is stopped (no stuck notes).
#include "PnordeStrum.h"
#include <cmath>
#include <cstring>
#include <iostream>
#include <set>
#include <string>
#include <vector>
#include <algorithm>
#include <cstdint>
using namespace PnordeStrum;
static int failures = 0;
#define CHECK(c) do { if (!(c)) { ++failures; std::cerr << "FAIL line " << __LINE__ << ": " #c "\n"; } } while (0)

struct Note { double ppq; bool on; int note; int velocity; };
struct Recorder
{
    std::vector<Note> events;
    std::set<int> sounding;
    int doubleOn = 0, strayOff = 0;
    void operator()(double ppq, bool on, int note, int velocity)
    {
        events.push_back({ ppq, on, note, velocity });
        if (on) { if (!sounding.insert(note).second) ++doubleOn; }
        else if (sounding.erase(note) == 0) ++strayOff;
    }
    std::vector<Note> ons() const { std::vector<Note> o; for (auto& e : events) if (e.on) o.push_back(e); return o; }
    // Distinct times at which something started (a strum counts once).
    std::vector<double> hitTimes(double strumWindow) const
    {
        std::vector<double> t;
        for (auto& e : events)
            if (e.on && (t.empty() || e.ppq - t.back() > strumWindow)) t.push_back(e.ppq);
        return t;
    }
};
static void runUntil(Performer& p, Recorder& r, double until)
{
    for (int guard = 0; guard < 100000; ++guard)
    {
        const double t = p.nextTime();
        if (t > until + 1.0e-9) return;
        p.fire(t, r);
    }
    ++failures; std::cerr << "FAIL: performer did not settle\n";
}
static Performer::Setup setupFor(const int* notes, int count, int patternIndex, double end)
{
    Performer::Setup s;
    s.notes = notes; s.count = count; s.velocity = 100; s.patternIndex = patternIndex;
    s.grid = gridBeats(pattern(patternIndex).grid); s.swing = pattern(patternIndex).swing;
    s.origin = 0.0; s.stepEnd = 1.0e300;
    s.strumBeatsPerMs = 120.0 / 60000.0; s.start = 0.0; s.end = end; s.gate = 1.0f;
    return s;
}
static int find(const char* shortName) { return findPattern(shortName); }
static bool near(double a, double b, double tol = 1.0e-9) { return std::abs(a - b) < tol; }

int main()
{
    // ---- Library ---------------------------------------------------------
    CHECK(libraryCount() >= 70);
    CHECK(std::strcmp(pattern(0).shortName, "BLOCK") == 0 && pattern(0).family == block);
    int perFamily[familyCount] {};
    for (int k_ = 0, i = 0; k_ < libraryCount() && ((i = libraryIndex(k_)), true); ++k_)
    {
        const auto& p = pattern(i);
        ++perFamily[p.family];
        CHECK(std::strlen(p.shortName) <= 7);
        CHECK(p.family >= 0 && p.family < familyCount);
        CHECK(p.grid >= 1 && p.grid < gridCount);                 // a real note value
        CHECK(p.swing >= 0.5f && p.swing <= 0.75f);
        CHECK(p.style != nullptr && std::strlen(p.style) > 2);
        for (int j = 0; j < i; ++j)
            CHECK(std::strcmp(pattern(j).shortName, p.shortName) != 0 || pattern(j).family != p.family);
        for (int count = 1; count <= maxVoices; ++count)
        {
            const int length = scoreLength(p.score, count);
            CHECK(length >= 1 && length <= 64);   // 2-octave up-down arps of 12 notes are long
            for (int slot = 0; slot < length; ++slot)
            {
                const auto h = hitAt(p.score, slot, count);
                for (int v = 0; v < h.voiceCount; ++v)
                {
                    const int voice = h.voices[static_cast<size_t>(v)];
                    CHECK((voice >= 0 && voice < 2 * maxVoices) || voice == voiceOctaveBelow
                          || voice == voiceDrone || (voice >= voiceSemitone && voice < voiceSemitone + 24));
                }
            }
        }
        for (int g = 0; g < gridCount; ++g)
        {
            const int packed = pack(i, g);
            CHECK(validPacked(packed) && patternOf(packed) == i);
            CHECK(gridOf(packed) == (g == 0 ? p.grid : g));
            CHECK(hasOwnGrid(packed) == (g != 0));
        }
    }
    for (int f = 0; f < familyCount; ++f) CHECK(perFamily[f] >= 1);
    CHECK(perFamily[guitar] >= 25 && perFamily[keys] >= 8 && perFamily[banjo] >= 4 && perFamily[arp] >= 8);
    CHECK(!validPacked(-1) && validPacked(255) /* v0.14.0: a new pattern */ && !validPacked(((libraryIndex(libraryCount() - 1) + 1) & 255) | (((libraryIndex(libraryCount() - 1) + 1) >> 8) << 12)) && validPacked(99) && validPacked(127) /* v0.9.7: 116..127 = THIS SONG */ && !validPacked(pack(1, 2) | (15 << 8)) && !validPacked(1 << 14));
    CHECK(validPacked(0));
    // Note values in beats (quarter notes).
    CHECK(near(gridBeats(g4), 1.0) && near(gridBeats(g8), 0.5) && near(gridBeats(g8T), 1.0 / 3.0)
          && near(gridBeats(g16), 0.25) && near(gridBeats(g16T), 1.0 / 6.0) && near(gridBeats(g32), 0.125)
          && near(gridBeats(g8D), 0.75) && near(gridBeats(g16D), 0.375));
    CHECK(std::string(gridName(g8T)) == "1/8T" && std::string(gridName(g16D)) == "1/16.");
    // Patterns read as written.
    {
        const int folkIndex = find("FOLK");
        CHECK(pattern(folkIndex).grid == g8 && !pattern(folkIndex).oneShot);
        const char* folk = pattern(folkIndex).score;
        CHECK(scoreLength(folk, 6) == 8);
        CHECK(hitAt(folk, 0, 6).kind == Hit::strike && !hitAt(folk, 0, 6).descending && hitAt(folk, 0, 6).voiceCount == 6);
        CHECK(hitAt(folk, 1, 6).kind == Hit::none);
        CHECK(hitAt(folk, 3, 6).descending && hitAt(folk, 3, 6).voiceCount == 4);   // upstroke: top strings
        const auto pinch = hitAt(pattern(find("TRAVIS")).score, 0, 5);
        CHECK(pinch.voiceCount == 2 && pinch.voices[0] == 0 && pinch.voices[1] == 4);
        CHECK(pattern(find("SHUFFLE")).swing > 0.6f);                               // swung
        CHECK(pattern(find("U TRIP")).grid == g8T && pattern(find("TREMOLO")).grid == g32);
        CHECK(pattern(find("DOWN")).oneShot && pattern(find("GLISS")).oneShot && pattern(0).oneShot);
        // Banjo forward roll: T-I-M = 3-2-1 3-2-1 3-1 (strings counted from the top).
        const char* fwd = pattern(find("FWD")).score;
        CHECK(scoreLength(fwd, 5) == 8);
        CHECK(hitAt(fwd, 0, 5).voices[0] == 2 && hitAt(fwd, 1, 5).voices[0] == 3 && hitAt(fwd, 2, 5).voices[0] == 4);
    }
    // Generated arps adapt to the chord size.
    CHECK(scoreLength("@up", 3) == 3 && scoreLength("@updown", 4) == 6 && scoreLength("@up2", 3) == 6);
    {
        int seq[6]; for (int s = 0; s < 6; ++s) seq[s] = hitAt("@updown", s, 4).voices[0];
        CHECK(seq[0] == 0 && seq[1] == 1 && seq[2] == 2 && seq[3] == 3 && seq[4] == 2 && seq[5] == 1);
        int conv[4]; for (int s = 0; s < 4; ++s) conv[s] = hitAt("@converge", s, 4).voices[0];
        CHECK(conv[0] == 0 && conv[1] == 3 && conv[2] == 1 && conv[3] == 2);
        CHECK(hitAt("@random", 5, 4).voices[0] == hitAt("@random", 5, 4).voices[0]);   // repeatable
        // Boogie: root, 3rd, 5th, 6th, b7, 6th, 5th, 3rd - minor chords use the minor 3rd.
        const int major[] { 48, 52, 55 }, minor[] { 48, 51, 55 };
        CHECK(noteFor(major, 3, hitAt("@boogie", 1, 3, major).voices[0]) == 52);
        CHECK(noteFor(minor, 3, hitAt("@boogie", 1, 3, minor).voices[0]) == 51);
        CHECK(noteFor(major, 3, hitAt("@boogie", 4, 3, major).voices[0]) == 58);
    }
    // Wrapping: voice 4 of a triad is the root an octave up.
    { const int triad[] { 60, 64, 67 }; CHECK(noteFor(triad, 3, 3) == 72 && noteFor(triad, 3, 4) == 76);
      CHECK(noteFor(triad, 3, voiceOctaveBelow) == 48); }

    // ---- v0.9.0 projects --------------------------------------------------
    {
        CHECK(migrateV0900(0) == pack(0, 0));
        CHECK(patternOf(migrateV0900(4)) == find("FOLK"));
        CHECK(patternOf(migrateV0900(4 | (3 << 8))) == find("FOLK") && !hasOwnGrid(migrateV0900(4 | (3 << 8))));
        CHECK(pattern(patternOf(migrateV0900(19))).family == banjo);
        CHECK(pattern(patternOf(migrateV0900(32))).family == arp);
        for (int old = 0; old < 40; ++old) CHECK(validPacked(migrateV0900(old)));
        CHECK(migrateV0900(-5) == 0 && migrateV0900(99) == 0);
    }

    // ---- Availability ----------------------------------------------------
    {
        const int g = find("FOLK"), u = find("ISLAND"), b = find("FWD"), k = find("ALBERTI"), a = find("ARP UP");
        const int m = find("CHOP");
        ChordShape triad { 3, 60, 67, -1 };
        CHECK(available(g, triad) && available(u, triad) && available(b, triad) && available(k, triad) && available(a, triad));
        CHECK(available(m, triad));
        ChordShape dyad { 2, 60, 67, -1 };
        CHECK(!available(g, dyad) && !available(u, dyad) && available(a, dyad) && !available(k, dyad));
        CHECK(available(find("BOOGIE"), dyad));                       // boogie only needs a root
        ChordShape big { 8, 36, 84, -1 };
        CHECK(!available(g, big) && !available(u, big) && !available(b, big) && available(k, big) && !available(m, big));
        ChordShape low { 4, 30, 55, -1 };
        CHECK(!available(g, low) && available(a, low));
        ChordShape guitarBuilt { 6, 40, 64, voicingGuitarComp };
        CHECK(available(g, guitarBuilt) && !available(u, guitarBuilt));
        ChordShape ukeBuilt { 4, 60, 69, voicingUkulele };
        CHECK(available(u, ukeBuilt));
        CHECK(available(0, ChordShape { 1, 60, 60, -1 }));    // BLOCK always works
        CHECK(unavailableReason(g, dyad) != nullptr);
    }

    // ---- Timing names and the 1/64 limit --------------------------------
    {
        char name[24];
        noteValueName(0.5, name, 24); CHECK(std::string(name) == "1/8");
        noteValueName(1.0 / 3.0, name, 24); CHECK(std::string(name) == "1/8T");
        noteValueName(0.75, name, 24); CHECK(std::string(name) == "1/8.");
        noteValueName(0.0625, name, 24); CHECK(std::string(name) == "1/64");
        noteValueName(4.0, name, 24); CHECK(std::string(name) == "1/1");
        CHECK(limitedSlots(0.25, 8) == 4 && limitedSlots(4.0, 32) == 32 && limitedSlots(0.25, 3) == 3);
        CHECK(repeatHits(16, 0.25) == 4 && repeatHits(0, 1.0) == 1 && repeatHits(1, 1.0) == 1 && repeatHits(3, 1.0) == 3);
        for (int v = 0; v <= 16; ++v)
            for (double span : { 0.125, 0.25, 1.0 / 3.0, 0.5, 1.0, 4.0 })
                CHECK(span / repeatHits(v, span) >= shortestBeats - 1.0e-9 || repeatHits(v, span) == 1);
        // A 1/32 grid at clock x4 would be 1/128: the performer holds it at 1/64.
        const int one[] { 60 };
        Performer p; Recorder r;
        auto s = setupFor(one, 1, find("ARP UP"), 1.0);
        s.grid = 0.03125;
        p.begin(s);
        runUntil(p, r, 1.0);
        CHECK(r.ons().size() == 16);
        p.stop(1.0, r);
    }

    // ---- The swung slot clock -----------------------------------------
    {
        CHECK(near(slotTime(0.0, 0.5, 0.5, 1), 0.5) && near(slotTime(0.0, 0.5, 0.5, 3), 1.5));
        CHECK(near(slotTime(0.0, 0.5, 2.0 / 3.0, 1), 2.0 / 3.0) && near(slotTime(0.0, 0.5, 2.0 / 3.0, 2), 1.0));
        CHECK(slotAt(0.0, 0.5, 2.0 / 3.0, 0.6) == 0 && slotAt(0.0, 0.5, 2.0 / 3.0, 0.7) == 1);
        CHECK(slotAt(4.0, 0.5, 0.5, 3.9) == -1 && near(slotTime(4.0, 0.5, 0.5, -1), 3.5));
        for (std::int64_t k = -9; k < 40; ++k)
            for (double sw : { 0.5, 0.58, 2.0 / 3.0, 0.75 })
                CHECK(slotAt(1.25, 1.0 / 3.0, sw, slotTime(1.25, 1.0 / 3.0, sw, k) + 1.0e-7) == k);
    }

    const int triad[] { 67, 60, 64 };   // unsorted on purpose
    const double strumWindow = 0.1;     // 50 ms at 120 BPM
    // ---- BLOCK: all together, held until stopped, played once ----------
    {
        Performer p; Recorder r;
        p.begin(setupFor(triad, 3, 0, 4.0));
        runUntil(p, r, 4.0);
        const auto ons = r.ons();
        CHECK(ons.size() == 3);
        for (auto& o : ons) CHECK(o.ppq == 0.0);
        CHECK(r.sounding.size() == 3);
        p.stop(4.0, r);
        CHECK(r.sounding.empty() && r.strayOff == 0 && r.doubleOn == 0);
    }
    // ---- Down and up strums ----------------------------------------------
    {
        Performer p; Recorder r;
        p.begin(setupFor(triad, 3, find("DOWN"), 4.0));
        runUntil(p, r, 4.0);
        auto ons = r.ons();
        CHECK(ons.size() == 3);                          // once, not every beat
        if (ons.size() == 3)
        {
            CHECK(ons[0].note == 60 && ons[1].note == 64 && ons[2].note == 67);
            const double gap = 14.0 * 120.0 / 60000.0;   // 14 ms at 120 BPM
            CHECK(near(ons[1].ppq, gap) && near(ons[2].ppq, 2 * gap));
            CHECK(ons[0].velocity > ons[2].velocity);     // downstroke tapers slightly
        }
        p.stop(4.0, r);
        Performer q; Recorder s;
        q.begin(setupFor(triad, 3, find("UP"), 4.0));
        runUntil(q, s, 4.0);
        ons = s.ons();
        CHECK(ons.size() == 3 && ons[0].note == 67 && ons[2].note == 60);
        q.stop(4.0, s);
        CHECK(s.sounding.empty());
    }
    // ---- FOLK: D . D U . U D U on eighth notes, locked to the bar ------
    {
        const double expect[] { 0.0, 1.0, 1.5, 2.5, 3.0, 3.5, 4.0, 5.0, 5.5, 6.5, 7.0, 7.5 };
        Performer p; Recorder r;
        p.begin(setupFor(triad, 3, find("FOLK"), 8.0));
        runUntil(p, r, 7.99);
        const auto times = r.hitTimes(strumWindow);
        CHECK(times.size() == 12);
        for (size_t i = 0; i < times.size() && i < 12; ++i) CHECK(near(times[i], expect[i]));
        p.stop(8.0, r);
        CHECK(r.sounding.empty() && r.strayOff == 0);
        // Triggered late (beat 1.2, between slots): waits for the pattern's next
        // hit (beat 1.5) - it does NOT restart the pattern from the trigger.
        Performer q; Recorder s;
        auto late = setupFor(triad, 3, find("FOLK"), 4.0);
        late.start = 1.2;
        q.begin(late);
        runUntil(q, s, 3.99);
        const auto lateTimes = s.hitTimes(strumWindow);
        CHECK(lateTimes.size() == 4 && near(lateTimes[0], 1.5) && near(lateTimes[1], 2.5));
        q.stop(4.0, s);
        // Triggered right on a slot: plays at once.
        Performer w; Recorder x;
        auto onBeat = setupFor(triad, 3, find("FOLK"), 4.0);
        onBeat.start = 1.0;
        w.begin(onBeat);
        runUntil(w, x, 3.99);
        const auto onTimes = x.hitTimes(strumWindow);
        CHECK(!onTimes.empty() && near(onTimes[0], 1.0));
        w.stop(4.0, x);
        // Restart-each-step mode = the origin is the trigger itself.
        Performer y; Recorder z;
        auto restart = setupFor(triad, 3, find("FOLK"), 5.2);
        restart.start = 1.2; restart.origin = 1.2;
        y.begin(restart);
        runUntil(y, z, 5.19);
        const auto restartTimes = z.hitTimes(strumWindow);
        CHECK(restartTimes.size() >= 2 && near(restartTimes[0], 1.2) && near(restartTimes[1], 2.2));
        y.stop(5.2, z);
    }
    // ---- Swing: SHUFFLE's off-beat strums land late ---------------------
    {
        Performer p; Recorder r;
        auto s = setupFor(triad, 3, find("SHUFFLE"), 2.0);
        s.swing = 2.0 / 3.0;
        p.begin(s);
        runUntil(p, r, 1.99);
        const auto times = r.hitTimes(strumWindow);
        CHECK(times.size() == 4 && near(times[1], 2.0 / 3.0) && near(times[2], 1.0) && near(times[3], 5.0 / 3.0));
        p.stop(2.0, r);
    }
    // ---- Arpeggio on the note-value grid -----------------------------
    {
        Performer p; Recorder r;
        auto s = setupFor(triad, 3, find("ARP UP"), 2.0);
        CHECK(near(s.grid, 0.25));                     // arps default to 1/16
        p.begin(s);
        runUntil(p, r, 1.99);
        const auto ons = r.ons();
        CHECK(ons.size() == 8);
        const int expect[] { 60, 64, 67, 60, 64, 67, 60, 64 };
        for (size_t i = 0; i < ons.size() && i < 8; ++i)
        { CHECK(near(ons[i].ppq, 0.25 * static_cast<double>(i))); CHECK(ons[i].note == expect[i]); }
        CHECK(r.doubleOn == 0 && r.strayOff == 0);
        p.stop(2.0, r);
        CHECK(r.sounding.empty());
        // Triplet override: 1/8T = three per beat.
        Performer q; Recorder t;
        auto trip = setupFor(triad, 3, find("ARP UP"), 1.0);
        trip.grid = gridBeats(g8T);
        q.begin(trip);
        runUntil(q, t, 0.99);
        CHECK(t.ons().size() == 3 && near(t.ons()[1].ppq, 1.0 / 3.0));
        q.stop(1.0, t);
    }
    // ---- A held chord crossing a STRUM step: no double strike -----------
    {
        Performer p; Recorder r;
        auto s = setupFor(triad, 3, find("ARP UP"), 4.0);
        s.grid = 0.5; s.stepEnd = 2.0;
        p.begin(s);
        runUntil(p, r, 2.0);
        CHECK(r.ons().size() == 4);                         // slots 0, .5, 1, 1.5 only
        p.retarget(find("DOWN"), 1.0, 0.5, 0.0, 4.0, 2.0);
        runUntil(p, r, 4.0);
        const auto ons = r.ons();
        CHECK(ons.size() == 7);                             // the down strum, once
        int at2 = 0; for (auto& o : ons) if (near(o.ppq, 2.0)) ++at2;
        CHECK(at2 == 1);                                    // its first string only
        // A plain BLOCK step without strike: the chord keeps ringing.
        p.retarget(0, 1.0, 0.5, 0.0, 6.0, 4.0, false);
        p.extend(6.0);
        const size_t before = r.ons().size();
        runUntil(p, r, 6.0);
        CHECK(r.ons().size() == before);
        p.stop(6.0, r);
        CHECK(r.sounding.empty() && r.strayOff == 0);
    }
    // ---- NOTE REPEAT: 4 gated hits ----------------------------------------
    {
        Performer p; Recorder r;
        auto s = setupFor(triad, 3, 0, 1.0);
        s.grid = 0.25; s.swing = 0.5; s.stepEnd = 1.0; s.gate = 0.5f;
        s.eachHitGated = true; s.repeatFirstHit = true;
        p.begin(s);
        runUntil(p, r, 1.0);
        const auto ons = r.ons();
        CHECK(ons.size() == 12);
        int offs = 0; for (auto& e : r.events) if (!e.on) { ++offs; }
        CHECK(offs == 12);
        for (auto& e : r.events) if (!e.on) { const double phase = std::fmod(e.ppq, 0.25); CHECK(near(phase, 0.125)); }
        CHECK(r.sounding.empty() && r.doubleOn == 0);
    }
    // ---- Every pattern x chord size x stop time x note value: nothing stuck
    {
        const int big[] { 40, 45, 50, 55, 59, 64, 67, 71, 74, 79, 83, 88 };
        int checked = 0;
        for (int k_ = 0, pi = 0; k_ < libraryCount() && ((pi = libraryIndex(k_)), true); ++k_)
            for (int count : { 1, 2, 3, 4, 6, 12 })
                for (double stopAt : { 0.01, 0.37, 1.0, 3.3 })
                    for (int g : { 0, static_cast<int>(g16T), static_cast<int>(g4) })
                    {
                        Performer p; Recorder r;
                        auto s = setupFor(big, count, pi, 3.0);
                        if (g != 0) s.grid = gridBeats(g);
                        s.stepEnd = 4.0;
                        p.begin(s);
                        runUntil(p, r, std::min(stopAt, 3.0));
                        p.stop(stopAt, r);
                        CHECK(r.sounding.empty());
                        CHECK(r.doubleOn == 0 && r.strayOff == 0);
                        for (auto& e : r.events) { CHECK(e.note >= 0 && e.note <= 127); CHECK(!e.on || (e.velocity >= 1 && e.velocity <= 127)); }
                        CHECK(!p.active() && !p.anythingSounding());
                        ++checked;
                    }
        CHECK(checked == libraryCount() * 72);
    }
    if (failures) { std::cerr << failures << " STRUM failures\n"; return 1; }
    std::cout << "PASS v0.9.1 STRUM: " << libraryCount()
              << " patterns, note values, bar lock, swing, v0.9.0 migration, availability, 1/64 limit,"
                 " strum spacing, arp grid, step changes, note repeat, no stuck notes\n";
    return 0;
}
