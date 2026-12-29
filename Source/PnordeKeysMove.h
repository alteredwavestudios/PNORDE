// ============================================================================
// PnordeKeysMove.h - v0.25.0 KEYS: MOVE. The key you press moves the whole sequence
// ============================================================================
// WHAT IT DOES
//   With KEYS: MOVE the keys of your keyboard (or the notes of a MIDI clip on the track) are not played themselves. They
//   say in which key PNORDE plays: melody, chords, strums and bass all move together. The KEY note in the middle of the
//   keyboard plays everything as you wrote it, the same key an octave higher plays it an octave higher. Nothing in the
//   lanes changes. Four questions, each with two answers:
//     A NEW KEY    GOES ON: every lane goes on where it is     /  STARTS AGAIN: the lanes begin at their first step
//     YOU LET GO   KEEPS PLAYING, in the last key              /  STOPS, until you press the next one
//     THE NOTES    SAME SHAPE: all notes move equally far      /  STAY IN MY SCALE: they move along the steps of the scale
//     THE CHORDS   MOVE TOO                                    /  STAY as written, and only the melody moves (v0.25.1).
//                  The bass line goes with its chords. YOU LET GO: STOPS and STARTS AGAIN are for everything, as always.
//
// WHO USES IT
//   PluginProcessor.cpp: playPiece() (look for "KEYS: MOVE"), samplesToNextChange() (a new piece of the block begins with
//   every key) and renderSequence() (a dragged clip is in the key that plays now). PnordeKeysPanel.inl is the window to it.
//
// HOW IT WORKS
//   The players (SEQ, chords, STRUM, bass) know nothing of all this. They play what is written. Only on its way out a
//   note is moved. So a strum, a slide, a roll or a chance is exactly the same in every key.
//     Keys      which keys are down, and which of them counts: the newest. Keys that are pressed together are a chord,
//               and its lowest note counts.
//     Map       from a written note to the note that is sent.
//     Sounding  every note that sounds: what was written, and which key was really pressed for it. When the note ends,
//               THAT key goes up, whatever you have pressed in between. So no note can hang.
//   You press a new key while a long note sounds: it is struck again in the new key, at once. But a note that ends soon,
//   or whose player strikes again soon, is left alone: the next one is in the new key anyway, and you do not hear it twice.
//
//   STARTS AGAIN begins on a 1/16 of the song. Press a little early: it waits for it. Press a little late: it begins at
//   once, and PNORDE plays twice as fast for a moment, until it has caught up. So it is always in time with your song.
//   Two lanes do not start again: PROGRAM (it is the plan of the whole song) and MUTATE (it would never get further than
//   its first cells). And "every 4th time" goes on counting: every new key is the next round. CHANCE and the direction
//   RANDOM throw new dice. Otherwise a key in every bar would make every bar the same.
//
// HOW TO CHANGE IT
//   shortest: so soon is "soon". line: where STARTS AGAIN may begin. Keys::together: how far apart the keys of one chord
//   may come.
//
// BE CAREFUL
//   Audio thread: no memory from the system, no waiting. Settings::packed() is saved in songs: new bits only at the top,
//   and not in the same number (see inOldSongs).
// ============================================================================
#pragma once
#include "PnordeSharedKeys.h"
#include <algorithm>
#include <array>
#include <cmath>

struct PnordeKeysMove
{
    // ---- what you have chosen --------------------------------------------------
    enum NewKey { goesOn, startsAgain };
    enum LetGo { keepsPlaying, stops };
    enum Notes { sameShape, inMyScale };
    enum Chords { moveToo, stayAsWritten };            // v0.25.1
    struct Settings
    {
        bool on = false;
        int newKey = goesOn, letGo = keepsPlaying, notes = sameShape, chords = moveToo;
        int packed() const noexcept { return (on ? 1 : 0) | (newKey & 1) << 1 | (letGo & 1) << 2 | (notes & 1) << 3 | (chords & 1) << 4; }
        static Settings from(int bits) noexcept { return { (bits & 1) != 0, bits >> 1 & 1, bits >> 2 & 1, bits >> 3 & 1, bits >> 4 & 1 }; }
    };
    static constexpr int highest = 31;                 // the highest packed() there is
    // In a song the first four bits stand in PnordeKeysMove, as in v0.25.0. THE CHORDS has a name of its own there
    // (PnordeKeysChords): v0.25.0 takes a number above 15 for 15, and that would be other answers to the other questions.
    static constexpr int inOldSongs = 15;

    static constexpr int never = -1;                   // no key
    static constexpr double none = 1.0e300;            // no such moment
    static constexpr int middle = 60;                  // in the octave that begins here, the KEY note plays everything as written
    static constexpr double shortest = 0.125;          // beats: so long a note may wait for its end or for its next stroke
    static constexpr double nearlyOver = 0.05;         // beats: what ends so soon is never struck again
    static constexpr double line = 0.25;               // beats: STARTS AGAIN begins on a 1/16
    // A key that comes exactly with a step must reach PNORDE before the step does. Your DAW may round it one sample up or
    // down. So with KEYS: MOVE everything PNORDE plays comes this many samples later. Nobody can hear 0.03 ms.
    static constexpr double later = 1.5;

    // ---- the keys that are down ------------------------------------------------
    class Keys
    {
    public:
        static constexpr double together = 0.030;      // seconds
        enum What { nothing, lower, fresh };           // fresh = a new key. lower = the chord that has just begun has a lower note
        void clear() noexcept { count = 0; since = -1.0e9; }
        What press(int note, double seconds) noexcept
        {
            release(note);
            if (count >= static_cast<int>(down.size())) return nothing;
            const int counts = key();
            const bool chord = counts >= 0 && seconds >= since && seconds - since <= together;
            if (chord && note > counts) { down[static_cast<size_t>(count++)] = { note, false }; return nothing; }
            if (chord) for (int i = 0; i < count; ++i) if (down[static_cast<size_t>(i)].note == counts) down[static_cast<size_t>(i)].counts = false;
            if (!chord) since = seconds;
            down[static_cast<size_t>(count++)] = { note, true };
            return chord ? lower : fresh;
        }
        void release(int note) noexcept
        {
            for (int i = 0; i < count; ++i)
                if (down[static_cast<size_t>(i)].note == note)
                {
                    for (int k = i + 1; k < count; ++k) down[static_cast<size_t>(k - 1)] = down[static_cast<size_t>(k)];
                    --count;
                    return;
                }
        }
        // The key that counts, never = none. The other notes of a chord do not count, but they are down.
        int key() const noexcept { for (int i = count; --i >= 0;) if (down[static_cast<size_t>(i)].counts) return down[static_cast<size_t>(i)].note; return never; }
        bool any() const noexcept { return count > 0; }

    private:
        struct Down { int note = 0; bool counts = false; };
        std::array<Down, 32> down {};                  // in the order in which they were pressed
        int count = 0;
        double since = -1.0e9;                         // when the last chord began
    };

    // ---- from a written note to the one that is sent -----------------------------
    struct Map
    {
        bool silent = false;                           // STOPS, and no key is down
        int by = 0;                                    // SAME SHAPE: so many keys up or down
        int steps = 0;                                 // STAY IN MY SCALE: so many steps of the scale
        int key = 0, scale = 0xfff;                    // the KEY note, and the notes of its scale (12 bits, bit 0 = C)
        int octave = 12;                               // so many keys are one octave (OUTPUT: KEYMAP can have more than 12)

        int operator()(int note) const noexcept
        {
            int to = steps != 0 ? along(note) : note + by;
            while (to < 0) to += octave;               // a keyboard has 128 keys: what falls off comes back an octave further in
            while (to > 127) to -= octave;
            return to;
        }
        // The note of this player. THE CHORDS: STAY: chords (block, STRUM, on their own clock) and the bass line are not moved.
        bool chordsStay = false;
        static bool withTheChords(int who) noexcept { return (who >= 0 && who <= 2) || who == PnordeSharedKeys::bassLane; }
        int of(int who, int note) const noexcept { return chordsStay && withTheChords(who) ? note : (*this)(note); }
        bool same(const Map& m) const noexcept
        { return silent == m.silent && chordsStay == m.chordsStay && by == m.by && steps == m.steps && octave == m.octave && (steps == 0 || (key == m.key && scale == m.scale)); }

        // pressed: the key that is down (never = as written). perOctave: 12, with KEYMAP its keys per octave.
        static Map of(int pressed, int keyNote, int scaleNotes, bool stay, int perOctave) noexcept
        {
            Map m;
            m.key = keyNote; m.octave = std::max(1, perOctave); m.scale = (scaleNotes & 0xfff) == 0 ? 0xfff : scaleNotes & 0xfff;
            if (pressed < 0) return m;
            const int distance = pressed - (middle + keyNote);
            if (stay) m.steps = m.stepOf(distance).number;
            else m.by = m.octave == 12 ? distance : static_cast<int>(std::lround(distance * m.octave / 12.0));
            return m;
        }

    private:
        struct Step { int number = 0, beside = 0; };   // the n-th step of the scale counted from the KEY note, and how far beside it
        static int whole(int a, int b) noexcept { return a >= 0 ? a / b : -((-a + b - 1) / b); }
        int notes(std::array<int, 12>& at) const noexcept
        {
            int n = 0;
            for (int i = 0; i < 12; ++i) if (scale >> (key + i) % 12 & 1) at[static_cast<size_t>(n++)] = i;
            return n;
        }
        Step stepOf(int distance) const noexcept
        {
            std::array<int, 12> at {};
            const int n = notes(at), octaves = whole(distance, 12), rest = distance - 12 * octaves;
            int s = n - 1;
            while (s > 0 && at[static_cast<size_t>(s)] > rest) --s;
            return { octaves * n + s, rest - at[static_cast<size_t>(s)] };
        }
        // A note beside the scale stays as far beside it as it was.
        int along(int note) const noexcept
        {
            std::array<int, 12> at {};
            const int n = notes(at);
            const auto from = stepOf(note - key);
            const int to = from.number + steps, octaves = whole(to, n);
            return key + 12 * octaves + at[static_cast<size_t>(to - octaves * n)] + from.beside;
        }
    };

    // ---- what sounds -----------------------------------------------------------
    // who: the player (PnordeSharedKeys::Player). written: what it plays. sent: the key that is really down for it, never =
    // none (no key of yours was down, or its key was taken by a newer note of this player).
    struct Note { int who = 0, channel = 1, written = 0, velocity = 100, sent = never, next = never; bool stays = false; };
    // The players whose notes are moved. Not your own keys (3), not what a window plays for you (4, 5, tape).
    static bool moves(int who) noexcept { return (who >= 0 && who <= 2) || who == PnordeSharedKeys::line || who == PnordeSharedKeys::bassLane; }

    class Sounding
    {
    public:
        bool empty() const noexcept { return count == 0; }
        void clear() noexcept { count = 0; }

        // A note begins. Which key has to go down for it? never = none.
        int begin(const Map& map, int who, int channel, int written, int velocity) noexcept
        {
            if (count >= static_cast<int>(list.size())) return never;
            Note n;
            n.who = who; n.channel = channel; n.written = written; n.velocity = velocity;
            n.sent = map.silent ? never : map.of(who, written);
            if (n.sent >= 0) for (int i = 0; i < count; ++i) if (auto& o = list[static_cast<size_t>(i)]; o.sent == n.sent && mate(o, n)) o.sent = never;
            list[static_cast<size_t>(count++)] = n;
            return n.sent;
        }
        // It ends. Which key has to go up? never = none. A note that began before KEYS: MOVE was switched on is not in the
        // list: it was not moved. who everyone = one of the chords.
        int end(int who, int channel, int written) noexcept
        {
            for (int i = 0; i < count; ++i)
                if (const auto n = list[static_cast<size_t>(i)]; (who < 0 ? n.who < PnordeSharedKeys::line : n.who == who) && n.channel == channel && n.written == written) { drop(i); return n.sent; }
            return written;
        }
        // Another key counts now, or it is time to look again. What sounds goes along.
        //   now, pressed     this moment, and when you pressed the key (beats)
        //   endsAt(note)     when it ends. struckAt(note): when its player strikes again, none = it does not say
        //   send(note, key, down)
        // Returns when to look again. none = everything that has to go along is there.
        template <typename EndsAt, typename StruckAt, typename Send>
        double move(const Map& map, double now, double pressed, EndsAt&& endsAt, StruckAt&& struckAt, Send&& send) noexcept
        {
            double again = none;
            // First everything that goes up, then what goes down: a chord can move onto its own keys.
            for (int i = 0; i < count; ++i)
            {
                auto& n = list[static_cast<size_t>(i)];
                n.next = never;
                const int to = map.silent ? never : map.of(n.who, n.written);
                if (to == n.sent || (n.stays && !map.silent)) continue;
                if (!map.silent)
                {
                    const double ends = endsAt(n), next = std::min(ends, struckAt(n));
                    if (next > now && next < pressed + shortest) { again = std::min(again, next); continue; }
                    // Its player may still make it longer (the same chord comes again): then look once more.
                    if (ends - now < (n.sent >= 0 ? nearlyOver : shortest)) { if (ends > now) again = std::min(again, ends); continue; }
                }
                if (n.sent >= 0) send(n, n.sent, false);
                n.sent = never;
                n.next = to;
            }
            for (int i = 0; i < count; ++i)
            {
                auto& n = list[static_cast<size_t>(i)];
                if (n.next < 0) continue;
                bool taken = false;                    // by another note of this player that went along just now
                for (int k = 0; k < count; ++k)
                    if (auto& o = list[static_cast<size_t>(k)]; k != i && o.sent == n.next && mate(o, n)) { if (o.next == n.next) taken = true; else o.sent = never; }
                if (taken) continue;
                n.sent = n.next;
                send(n, n.sent, true);
            }
            return again;
        }
        // KEY or SCALE was changed, not your key: what sounds now stays as it is until it ends.
        void leaveAlone() noexcept { for (int i = 0; i < count; ++i) list[static_cast<size_t>(i)].stays = true; }
        // Does this note still sound in the key before? Then nothing may be tied to it.
        bool inOldKey(const Map& map, int who, int channel, int written) const noexcept
        {
            for (int i = 0; i < count; ++i)
                if (const auto& n = list[static_cast<size_t>(i)]; n.who == who && n.channel == channel && n.written == written)
                    return n.stays || (!map.silent && n.sent != map.of(who, written));
            return false;
        }
        // The keys that are down for this written note (for a pressure of its own). false: it is not in the list.
        template <typename Key> bool keysOf(int channel, int written, Key&& key) const noexcept
        {
            bool found = false;
            for (int i = 0; i < count; ++i)
                if (const auto& n = list[static_cast<size_t>(i)]; n.channel == channel && n.written == written) { found = true; if (n.sent >= 0) key(n.sent); }
            return found;
        }
        // Is this key down for a note that its player really plays? plays(written)
        template <typename Plays> bool holds(int who, int channel, int key, Plays&& plays) const noexcept
        {
            bool moved = false;                        // this very note is in the list, so it went to another key
            for (int i = 0; i < count; ++i)
                if (const auto& n = list[static_cast<size_t>(i)]; n.who == who && n.channel == channel)
                {
                    if (n.sent == key && plays(n.written)) return true;
                    moved = moved || n.written == key;
                }
            return !moved && plays(key);
        }
        // Forget what its player has forgotten. plays(who, channel, written)
        template <typename Plays> void tidy(Plays&& plays) noexcept
        { for (int i = count; --i >= 0;) if (const auto n = list[static_cast<size_t>(i)]; !plays(n.who, n.channel, n.written)) drop(i); }

    private:
        static bool mate(const Note& a, const Note& b) noexcept { return a.who == b.who && a.channel == b.channel; }
        void drop(int i) noexcept
        {
            for (int k = i + 1; k < count; ++k) list[static_cast<size_t>(k - 1)] = list[static_cast<size_t>(k)];
            --count;
        }
        std::array<Note, 192> list {};
        int count = 0;
    };

    // ---- everything the audio thread remembers about it ---------------------------
    struct State
    {
        Keys keys;
        Map map;
        Sounding sounding;
        bool wasOn = false, silent = false;            // silent: STOPS, and no key is down
        int wanted = never, now = never;               // the last key that counts, and the one you hear (STARTS AGAIN may wait a moment)
        int before = 0, heard = never;                 // the settings and the key a moment ago
        bool begin = false;                            // a new key was pressed: the lanes begin again ...
        double beginAt = none;                         // ... here. In beats of the real time (PNORDE's clock + behind). none = still to be worked out
        double behind = 0.0;                           // so many beats PNORDE's clock is behind the real time
        double pressed = 0.0, lookAgain = none;        // see Sounding::move()
        std::int64_t samples = 0;                      // a clock that never stands still, for Keys::press()
        int starts = 0;                                // how often a key made the lanes begin again: new dice every time
        void stopped() noexcept { begin = false; beginAt = lookAgain = none; behind = 0.0; }
        void forget() noexcept { keys.clear(); wanted = now = never; silent = false; begin = false; beginAt = none; }
    };
};
