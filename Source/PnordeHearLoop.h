// ============================================================================
// PnordeHearLoop.h - v0.13.0: play a piece of music round and round, any time
// ============================================================================
// WHAT IT DOES
//   PLAY in the COMPOSITION window lets you hear your chords WITH their strum, also
//   while the DAW (Ableton ...) is standing still. This file is the tape and the tape
//   machine for that:
//     Loop     the tape: a list of "this note starts / stops now", in beats
//     Player   the machine: start it, change the tape while it runs, stop it
//     strokes  finds the strums on a tape, so that they can be drawn as small arrows
//
// WHO USES IT
//   PnordeMidiExport.h        fills a tape from a finished progression
//   PluginProcessor.cpp       plays it (Player::process, once per audio block)
//   PnordeComposerPanel.inl   starts and stops it and draws the moving line
//   the EXPRESS window        its HEAR IT button
//
// HOW TO CHANGE IT
//   A new kind of event: add a code below 'Codes', put it on the tape in
//   PnordeMidiExport.h, and handle it where PluginProcessor.cpp plays the preview.
//   Whatever you switch on must also be switched off in release().
//
// BE CAREFUL
//   process() runs on the audio thread. It must never wait, allocate or free memory.
//   That is why the window swaps the whole tape while holding `busy`: if the audio
//   thread finds it taken, it does nothing in this block and goes on in the next one.
//   And the old tape is thrown away by the window, never by the audio thread.
// ============================================================================
#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <thread>
#include <utility>
#include <vector>

// The tape and the tape machine behind every HEAR and PLAY button.
namespace PnordeHearLoop
{
// ---- the tape --------------------------------------------------------------------
// Codes above 127 are not notes. The first three are the STRUM performer's own
// (PnordeStrum.h uses the same numbers), the last two exist only here.
enum Codes
{
    pressureCode = 256,     // 256 + note: how hard that note is pressed
    bendCode = 512,         // the bend of the whole channel, 8192 = none
    slideCode = 1024,       // 1024 + note: that one note slides (MPE)
    chordCode = 2048,       // a new chord begins; value = its place in Loop::chords
    pedalCode = 2049        // sustain pedal, 0 or 127
};
// Who plays a note of the tape: the chords or the tune.
enum Part { chordPart = 0, melodyPart, bassPart, partCount };

// One thing on the tape: a note starts or ends, or a controller moves.
struct Event
{
    double beat = 0.0;
    int code = 60, value = 0;
    bool on = true;
    int part = chordPart;
    float cents = 0.0f;     // melody in a scale with notes between the keys
};
// The notes of one chord as they are held.
struct ChordNotes { std::array<int, 12> notes {}; int count = 0; };

// A tape: everything that sounds in one round, with its length.
struct Loop
{
    std::vector<Event> events;           // in the order they happen
    std::vector<ChordNotes> chords;      // the chords chordCode points to (EXPRESS wants to know which notes belong together)
    double length = 0.0;                 // beats
    double barBeats = 4.0;
    bool again = true;                   // false: play it once, then stop
    // v0.19.0 PRACTICE (PnordePractice.h):
    double loopStart = 0.0;              // where it goes on after its end (0 = from the start again)
    bool ownTime = false;                // true: it does not follow the bars of the DAW

    bool empty() const noexcept { return events.empty() || length < 0.05; }
    void add(double beat, bool on, int code, int value, int part = chordPart, float cents = 0.0f) { events.push_back({ beat, code, value, on, part, cents }); }
    // Puts everything in order. Two events count as "at the same time" when they are less than a
    // ten-millionth of a beat apart: 3.9999999999 and 4.0 are the same moment, and then the order
    // in which they were added counts (the old note stops, then the new one starts).
    void tidy()
    {
        const auto moment = [](const Event& e) { return std::llround(e.beat * 1.0e7); };
        std::stable_sort(events.begin(), events.end(), [&](const Event& a, const Event& b) { return moment(a) < moment(b); });
    }
};

// ---- the strums, for the eye --------------------------------------------------------
// One stroke = notes that start almost together. direction: 1 = from the low string to the
// high one (down stroke), -1 = from high to low (up stroke), 0 = all at once or a single note.
// low, high (v0.18.0): its lowest and its highest note.
struct Stroke { double beat = 0.0; int velocity = 0, notes = 0, direction = 0, low = 0, high = 0; };
// The strokes of a tape, for the small arrows in the strip.
inline std::vector<Stroke> strokes(const Loop& loop)
{
    std::vector<Stroke> out;
    double last = -10.0, first = 0.0;
    int lastNote = 0, up = 0, down = 0;
    const auto finish = [&] { if (!out.empty()) out.back().direction = up > down * 2 ? 1 : down > up * 2 ? -1 : 0; };
    for (const auto& e : loop.events)
    {
        if (e.part != chordPart || !e.on || e.code > 127) continue;
        if (out.empty() || e.beat - last > 0.105 || e.beat - first > 0.6)
        {
            finish();
            out.push_back({ e.beat, e.value, 1, 0, e.code, e.code });
            first = e.beat; up = down = 0;
        }
        else
        {
            auto& s = out.back();
            ++s.notes; s.velocity = std::max(s.velocity, e.value); s.low = std::min(s.low, e.code); s.high = std::max(s.high, e.code);
            if (e.beat - last > 0.002) { if (e.code > lastNote) ++up; else ++down; }
        }
        last = e.beat; lastNote = e.code;
    }
    finish();
    return out;
}

// ---- the machine ---------------------------------------------------------------------
class Player
{
public:
    // ---- for the window (message thread) ----
    // Put a tape in and play it from this beat on.
    void start(Loop tape, double from = 0.0)
    {
        tape.tidy();
        {
            const Hold hold(busy);
            std::swap(loop, tape);
            wanted = !loop.empty();
            startAt = loop.empty() ? 0.0 : std::clamp(from, 0.0, loop.length - 0.001);
            jump = true; changed = false;
            running.store(wanted, std::memory_order_release);
            published.store(-1.0, std::memory_order_relaxed);
        }
    }   // `tape` is the old one now, and it is thrown away here
    // Another tape, without stopping: notes that both tapes hold at this moment go on ringing.
    void replace(Loop tape)
    {
        tape.tidy();
        {
            const Hold hold(busy);
            if (!wanted) return;
            std::swap(loop, tape);
            changed = true;
            if (loop.empty()) { wanted = false; running.store(false, std::memory_order_release); }
        }
    }
    void stop()
    {
        const Hold hold(busy);
        wanted = false;
        running.store(false, std::memory_order_release);
    }
    bool playing() const noexcept { return running.load(std::memory_order_acquire); }
    // Where it is, in beats. -1 = no sound yet (the DAW has not asked for any).
    double beat() const noexcept { return published.load(std::memory_order_relaxed); }

    // ---- for the audio thread ----
    // Is there anything to do? (Also true for the one block that switches the last notes off.)
    bool busyNow() const noexcept { return playing() || anythingOn(); }
    // Which notes belong to a chord of the tape. Only inside out() of process().
    const ChordNotes& chord(int i) const noexcept
    {
        static const ChordNotes none {};
        return i >= 0 && i < static_cast<int>(loop.chords.size()) ? loop.chords[static_cast<size_t>(i)] : none;
    }
    // Beats since the start; it never jumps back (EXPRESS needs a clock like that).
    double clock() const noexcept { return played; }
    // Plays `beats` more. songBeat: where the song of the DAW is, or below 0 when it stands
    // still: then the machine keeps its own time. out(offset in beats, event) sends it.
    template <typename Out>
    void process(double beats, double songBeat, Out&& out) noexcept
    {
        if (busy.test_and_set(std::memory_order_acquire)) return;     // the window is changing the tape
        struct Free { std::atomic_flag& f; ~Free() { f.clear(std::memory_order_release); } } free { busy };
        if (!wanted)
        {
            release(0.0, out);
            published.store(-1.0, std::memory_order_relaxed);
            anchored = false;
            return;
        }
        if (!(beats > 0.0)) return;
        if (jump)
        {
            release(0.0, out);
            at = startAt; played = startAt;
            jump = changed = anchored = false;
            settle(out);
        }
        else if (changed)
        {
            changed = false;
            at = inside(at);
            settle(out);
        }
        follow(songBeat, out);
        double left = beats, offset = 0.0;
        for (int guard = 0; left > 1.0e-9 && guard < 64; ++guard)
        {
            const double stretch = std::min(left, loop.length - at), until = at + stretch;
            const bool last = until >= loop.length - 1.0e-9;
            while (next < loop.events.size() && (last || loop.events[next].beat < until - 1.0e-9))
            {
                const auto& e = loop.events[next++];
                fire(e, offset + std::clamp(e.beat - at, 0.0, stretch), out);
            }
            offset += stretch; left -= stretch; at = until;
            if (!last) continue;
            release(offset, out);                                     // the end of the tape: nothing may hang
            at = inside(loop.length); next = 0;
            while (at > 0.0 && next < loop.events.size() && loop.events[next].beat < at - 1.0e-6) ++next;
            if (!loop.again)
            {
                wanted = false;
                running.store(false, std::memory_order_release);
                published.store(-1.0, std::memory_order_relaxed);
                played += beats;
                return;
            }
        }
        played += beats;
        published.store(at, std::memory_order_relaxed);
    }

private:
    // The same place on the tape for a beat behind its end.
    double inside(double beat) const noexcept
    {
        const double from = loop.loopStart > 0.0 && loop.loopStart < loop.length - 0.05 ? loop.loopStart : 0.0;
        if (beat < loop.length) return beat;
        return from + std::fmod(beat - from, loop.length - from);
    }
    // Waits until the audio thread is done with the tape (a few microseconds at most).
    struct Hold
    {
        std::atomic_flag& f;
        explicit Hold(std::atomic_flag& flag) : f(flag) { while (f.test_and_set(std::memory_order_acquire)) std::this_thread::yield(); }
        ~Hold() { f.clear(std::memory_order_release); }
        Hold(const Hold&) = delete; Hold& operator=(const Hold&) = delete;
    };
    // While the DAW plays, the tape runs in time with its bars: beat 1 of a bar is beat 1 of a bar.
    template <typename Out>
    void follow(double songBeat, Out&& out) noexcept
    {
        if (songBeat < 0.0 || loop.ownTime) { anchored = false; return; }
        const double bar = std::max(0.25, loop.barBeats);
        if (!anchored) { anchor = (std::floor(songBeat / bar + 1.0e-6) - std::floor(at / bar + 1.0e-6)) * bar; anchored = true; }
        double there = std::fmod(songBeat - anchor, loop.length);
        if (there < 0.0) there += loop.length;
        const double gap = std::abs(there - at);
        if (std::min(gap, loop.length - gap) < 1.0 / 256.0) return;
        at = there;
        settle(out);
    }
    // The tape was moved: find the place, start what should be sounding here, stop the rest.
    template <typename Out>
    void settle(Out&& out) noexcept
    {
        std::array<std::array<std::uint8_t, 128>, partCount> should {};
        std::array<float, 128> tuned {};
        int chord = -1;
        bool pedalDown = false;
        next = loop.events.size();
        for (size_t i = 0; i < loop.events.size(); ++i)
        {
            const auto& e = loop.events[i];
            if (e.beat >= at - 1.0e-6)
            {
                if (next > i) next = i;
                if (e.beat > at + 1.0e-6) break;
                if (e.on || e.code > 127) continue;          // it starts right now: the normal way plays it
            }
            if (e.code < 128)
            {
                should[static_cast<size_t>(e.part)][static_cast<size_t>(e.code)] = static_cast<std::uint8_t>(e.on ? std::clamp(e.value, 1, 127) : 0);
                if (e.part == melodyPart) tuned[static_cast<size_t>(e.code)] = e.cents;
            }
            else if (e.code == chordCode) chord = e.value;
            else if (e.code == pedalCode) pedalDown = e.value > 0;
        }
        if (bent) send({ 0.0, bendCode, 8192, true, chordPart, 0.0f }, 0.0, out);
        if (chord >= 0) send({ 0.0, chordCode, chord, true, chordPart, 0.0f }, 0.0, out);
        for (int part = 0; part < partCount; ++part)
            for (int n = 0; n < 128; ++n)
            {
                const int velocity = should[static_cast<size_t>(part)][static_cast<size_t>(n)];
                if (isOn(part, n) == (velocity > 0)) continue;
                send({ 0.0, n, velocity, velocity > 0, part, part == melodyPart ? tuned[static_cast<size_t>(n)] : 0.0f }, 0.0, out);
            }
        // A slide that was under way belongs to the place we left: a voice that rings on goes back in tune.
        for (int n = 0; n < 128; ++n)
            if ((sliding[static_cast<size_t>(n >> 6)] >> (n & 63)) & 1u) send({ 0.0, slideCode + n, 8192, true, chordPart, 0.0f }, 0.0, out);
        if (pedal != pedalDown) send({ 0.0, pedalCode, pedalDown ? 127 : 0, true, chordPart, 0.0f }, 0.0, out);
    }
    template <typename Out>
    void fire(const Event& e, double offset, Out&& out) noexcept
    {
        if (e.code < 128)
        {
            if (!e.on && !isOn(e.part, e.code)) return;
            if (e.on && isOn(e.part, e.code)) send({ e.beat, e.code, 0, false, e.part, 0.0f }, offset, out);   // struck again
        }
        send(e, offset, out);
    }
    // Sends it and remembers what is on.
    template <typename Out>
    void send(const Event& e, double offset, Out&& out) noexcept
    {
        if (e.code < 0) return;
        if (e.code < 128)
        {
            auto& word = sounding[static_cast<size_t>(std::clamp(e.part, 0, partCount - 1) * 2 + (e.code >> 6))];
            const auto bit = std::uint64_t(1) << (e.code & 63);
            word = e.on ? (word | bit) : (word & ~bit);
        }
        else if (e.code == bendCode) bent = e.value != 8192;
        else if (e.code == pedalCode) pedal = e.value > 0;
        else if (e.code >= slideCode && e.code < slideCode + 128)
        {
            auto& word = sliding[static_cast<size_t>((e.code - slideCode) >> 6)];
            const auto bit = std::uint64_t(1) << ((e.code - slideCode) & 63);
            word = e.value != 8192 ? (word | bit) : (word & ~bit);
        }
        out(offset, e);
    }
    // Everything off, bends and pedal back to rest.
    template <typename Out>
    void release(double offset, Out&& out) noexcept
    {
        if (!anythingOn()) return;
        for (int part = 0; part < partCount; ++part)
            for (int n = 0; n < 128; ++n)
                if (isOn(part, n)) send({ 0.0, n, 0, false, part, 0.0f }, offset, out);
        for (int n = 0; n < 128; ++n)
            if ((sliding[static_cast<size_t>(n >> 6)] >> (n & 63)) & 1u) send({ 0.0, slideCode + n, 8192, true, chordPart, 0.0f }, offset, out);
        if (bent) send({ 0.0, bendCode, 8192, true, chordPart, 0.0f }, offset, out);
        if (pedal) send({ 0.0, pedalCode, 0, true, chordPart, 0.0f }, offset, out);
    }
    bool isOn(int part, int note) const noexcept { return (sounding[static_cast<size_t>(part * 2 + (note >> 6))] >> (note & 63)) & 1u; }
    bool anythingOn() const noexcept
    {
        for (const auto word : sounding) if (word != 0) return true;
        return bent || pedal || sliding[0] != 0 || sliding[1] != 0;
    }

    std::atomic_flag busy = ATOMIC_FLAG_INIT;
    std::atomic<bool> running { false };
    std::atomic<double> published { -1.0 };
    // Only while holding `busy`:
    Loop loop;
    bool wanted = false, jump = false, changed = false;
    double startAt = 0.0;
    // Only the audio thread:
    double at = 0.0, played = 0.0, anchor = 0.0;
    bool anchored = false, bent = false, pedal = false;
    size_t next = 0;
    std::array<std::uint64_t, partCount * 2> sounding {};
    std::array<std::uint64_t, 2> sliding {};
};
}
