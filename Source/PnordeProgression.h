// ============================================================================
// PnordeProgression.h - v0.12.0 the chord blocks of the COMPOSITION window
// ============================================================================
// WHAT IT DOES
//   A progression is a row of blocks. A block is one chord, how many beats it
//   lasts, and (only if you changed them by hand) its exact notes. This file has
//   every edit you can make to that row - add, delete, move, copy, stretch, split,
//   transpose - and turns it into text for the project and back.
//
// THE ROPES
//   `joins` are the ropes of the VOICES page. A join {2, 3} means: voice 2 of this
//   chord slides into voice 3 of the NEXT chord (voices count from the lowest, 0).
//   A rope only makes sense between two neighbours, so every edit that gives a
//   block a new neighbour drops its ropes (see tidy()).
//
// BEATS
//   One beat = one count of the bar: a quarter note in 4/4 or 3/4, an eighth note in
//   7/8 or 6/8 (PnordeMeter decides). 16 bars at most.
//
// HOW TO CHANGE IT
//   * a new edit: write it here (no window needed, easy to test), then call it from
//     PnordeComposerPanel.inl.
//   * something new to remember per block: add it to Block, encode() and decode().
//     decode() must keep accepting shorter, older lines.
//
// No JUCE. Never used by the audio thread.
// ============================================================================
#pragma once
#include "PnordeTheory.h"
#include <algorithm>
#include <array>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>
#include <type_traits>

// The strip of chord blocks at the top of COMPOSITION.
namespace PnordeProgression
{
using PnordeTheory::Chord;
constexpr int maxBlocks = 64, maxBars = 16;

// One chord on the strip: the chord, its length, its own notes and the ropes to the next one.
struct Block
{
    Chord chord;
    int beats = 4;
    std::array<int, 12> notes {};      // your own notes, low to high ...
    int count = 0;                     // ... 0 = let PNORDE voice it
    bool hand = false;                 // you moved a note of this chord yourself
    int rhythm = 0;                    // v0.13.0: 0 = PNORDE decides, 1 MAIN, 2 VARIATION, 3 FILL, else see PnordeBand::ownRhythm
    std::vector<std::pair<int, int>> joins;   // ropes into the next block
    int id = 0, joinedTo = 0;          // who this is / whom the ropes were tied to
};

// The whole strip. Every change goes through its functions, so ropes and lengths stay right.
class Progression
{
public:
    std::vector<Block> blocks;

    int size() const noexcept { return static_cast<int>(blocks.size()); }
    bool empty() const noexcept { return blocks.empty(); }
    bool has(int i) const noexcept { return i >= 0 && i < size(); }
    int beats() const noexcept { int n = 0; for (const auto& b : blocks) n += b.beats; return n; }
    int startOf(int i) const noexcept { int n = 0; for (int k = 0; k < i && k < size(); ++k) n += blocks[static_cast<size_t>(k)].beats; return n; }
    int blockAtBeat(int beat) const noexcept
    { int at = 0; for (int i = 0; i < size(); ++i) { at += blocks[static_cast<size_t>(i)].beats; if (beat < at) return i; } return -1; }
    int next(int i) const noexcept { return size() < 2 ? -1 : (i + 1) % size(); }   // the loop: the last one leads to the first

    // ---- edits. Each returns the index of the block it made or changed, -1 = no room.
    int insert(int at, const Chord& c, int beatsWanted, int barBeats)
    {
        const int room = maxBars * std::max(1, barBeats) - beats();
        if (size() >= maxBlocks || room < 1 || !PnordeTheory::valid(c)) return -1;
        Block b;
        b.chord = c; b.beats = std::clamp(beatsWanted, 1, room); b.id = ++lastId;
        at = std::clamp(at, 0, size());
        blocks.insert(blocks.begin() + at, std::move(b));
        tidy();
        return at;
    }
    int add(const Chord& c, int beatsWanted, int barBeats) { return insert(size(), c, beatsWanted, barBeats); }
    void remove(int i) { if (has(i)) { blocks.erase(blocks.begin() + i); tidy(); } }
    void clear() { blocks.clear(); }
    // Another chord in the same place, for the same time.
    void replace(int i, const Chord& c)
    {
        if (!has(i) || !PnordeTheory::valid(c)) return;
        auto& b = blocks[static_cast<size_t>(i)];
        if (b.chord == c) return;
        b.chord = c; b.count = 0; b.hand = false; b.joins.clear(); b.id = ++lastId;
        tidy();
    }
    // v0.14.0, the arrows on a chord: another chord with exactly these notes, in the same place. Its
    // strum and its length stay. Ropes to and from it were tied to the old notes, so they go.
    void moveTo(int i, const Chord& c, const std::array<int, 12>& notes, int count, bool byHand)
    {
        if (!has(i) || !PnordeTheory::valid(c) || count < 1 || count > 12) return;
        auto& b = blocks[static_cast<size_t>(i)];
        b.chord = c; b.notes = notes; b.count = count; b.hand = byHand; b.joins.clear(); b.id = ++lastId;
        tidy();
    }
    // v0.18.0, WHOLE SONG: every chord moves to another one with exactly these notes. Lengths, strums and
    // block ids stay. So do the ropes: voice k is still voice k, as long as a chord keeps as many notes.
    void moveAll(const std::vector<Chord>& chords, const std::vector<std::array<int, 12>>& notes, const std::vector<int>& counts)
    {
        if (chords.size() != blocks.size() || notes.size() != blocks.size() || counts.size() != blocks.size()) return;
        for (size_t i = 0; i < blocks.size(); ++i) if (!PnordeTheory::valid(chords[i]) || counts[i] < 1 || counts[i] > 12) return;
        std::vector<int> before;
        for (const auto& b : blocks) before.push_back(b.count);
        for (size_t i = 0; i < blocks.size(); ++i) { auto& b = blocks[i]; b.chord = chords[i]; b.notes = notes[i]; b.count = counts[i]; }
        for (size_t i = 0; i < blocks.size(); ++i)
            if (const size_t next = (i + 1) % blocks.size(); counts[i] != before[i] || counts[next] != before[next]) blocks[i].joins.clear();
        tidy();
    }
    // Pick a block up and put it down in front of block `before` (size() = at the end).
    int move(int from, int before)
    {
        if (!has(from)) return -1;
        before = std::clamp(before, 0, size());
        if (before == from || before == from + 1) return from;
        auto b = blocks[static_cast<size_t>(from)];
        blocks.erase(blocks.begin() + from);
        const int at = before > from ? before - 1 : before;
        blocks.insert(blocks.begin() + at, std::move(b));
        tidy();
        return at;
    }
    // The rope copy. Onto a block = it takes over chord and notes but keeps its own
    // length; between two blocks = a new block with the same length.
    int copyOnto(int from, int onto)
    {
        if (!has(from) || !has(onto) || from == onto) return -1;
        const auto source = blocks[static_cast<size_t>(from)];
        auto& b = blocks[static_cast<size_t>(onto)];
        b.chord = source.chord; b.notes = source.notes; b.count = source.count; b.hand = source.hand; b.rhythm = source.rhythm; b.joins.clear(); b.id = ++lastId;
        tidy();
        return onto;
    }
    int copyBefore(int from, int before, int barBeats)
    {
        if (!has(from)) return -1;
        const auto source = blocks[static_cast<size_t>(from)];
        const int at = insert(before, source.chord, source.beats, barBeats);
        if (at >= 0) { auto& b = blocks[static_cast<size_t>(at)]; b.notes = source.notes; b.count = source.count; b.hand = source.hand; b.rhythm = source.rhythm; }
        return at;
    }
    void setBeats(int i, int wanted, int barBeats)
    {
        if (!has(i)) return;
        auto& b = blocks[static_cast<size_t>(i)];
        b.beats = std::clamp(wanted, 1, std::max(1, maxBars * std::max(1, barBeats) - (beats() - b.beats)));
    }
    // v0.25.2: a longer or shorter chord, and the one after it gives or takes the time: all the others stay where they
    // are. false = that one has not enough (each keeps at least one beat), or there is none. Then nothing changed.
    bool moveBorder(int i, int wanted)
    {
        if (!has(i) || !has(i + 1)) return false;
        auto& a = blocks[static_cast<size_t>(i)]; auto& b = blocks[static_cast<size_t>(i + 1)];
        const int both = a.beats + b.beats;
        if (wanted < 1 || wanted >= both) return false;
        a.beats = wanted; b.beats = both - wanted;
        return true;
    }
    int split(int i)     // one chord becomes two of half the length
    {
        if (!has(i) || size() >= maxBlocks) return -1;
        auto& b = blocks[static_cast<size_t>(i)];
        if (b.beats < 2) return -1;
        auto second = b;
        second.beats = b.beats / 2; b.beats -= second.beats;
        second.id = ++lastId;
        blocks.insert(blocks.begin() + i + 1, std::move(second));
        tidy();
        return i + 1;
    }
    // Play it all again (A A), if there is room.
    bool repeat(int barBeats)
    {
        if (empty() || beats() * 2 > maxBars * barBeats || size() * 2 > maxBlocks) return false;
        const auto once = blocks;
        for (auto b : once) { b.id = ++lastId; blocks.push_back(std::move(b)); }
        for (size_t i = once.size(); i < blocks.size(); ++i) if (!blocks[i].joins.empty()) blocks[i].joinedTo = blocks[(i + 1) % blocks.size()].id;
        tidy();
        return true;
    }
    void transpose(int semitones)
    {
        semitones = PnordeTheory::pc(semitones);
        const int by = semitones > 6 ? semitones - 12 : semitones;
        for (auto& b : blocks)
        {
            b.chord = PnordeTheory::moved(b.chord, by);
            for (int v = 0; v < b.count; ++v) b.notes[static_cast<size_t>(v)] += by;
            if (b.count > 0 && (b.notes[0] < 21 || b.notes[static_cast<size_t>(b.count - 1)] > 108)) { b.count = 0; b.hand = false; }
        }
    }
    // Another meter: every chord keeps its share of the bar.
    void changeBar(int oldBeats, int newBeats)
    {
        if (oldBeats == newBeats || oldBeats < 1 || newBeats < 1) return;
        for (auto& b : blocks)
        {
            const int bars = b.beats / oldBeats, rest = b.beats % oldBeats;
            b.beats = std::max(1, bars * newBeats + (rest * newBeats + oldBeats / 2) / oldBeats);
        }
        while (size() > 1 && beats() > maxBars * newBeats) blocks.pop_back();
        tidy();
    }

    // What a session player does with a plain lead sheet: now and then another chord with
    // mostly the same notes, and small chords that lead into the next one. The first chord
    // stays (it sets the key). A new `seed` is another idea.
    void reharmonise(int key, int barBeats, int daring, std::uint32_t seed)
    {
        using Q = PnordeChordBuilder::Quality;
        const auto roll = [state = seed | 1u](int below) mutable { state ^= state << 13; state ^= state >> 17; state ^= state << 5; return static_cast<int>(state % static_cast<std::uint32_t>(std::max(1, below))); };
        auto dice = roll;
        const auto chord = [&](int degree, Q q) { return Chord { PnordeTheory::pc(key + degree), static_cast<int>(q), 0, false, -1 }; };
        for (int i = 1; i < size(); ++i)
        {
            const auto c = blocks[static_cast<size_t>(i)].chord;
            if (c.power || c.bass >= 0 || dice(100) >= std::max(12, daring / 3)) continue;
            const int degree = PnordeTheory::pc(c.root - key);
            const bool major = c.quality == int(Q::Major) || c.quality == int(Q::Major7) || c.quality == int(Q::Major6);
            const bool five = degree == 7 && (major || c.quality == int(Q::Dominant7));
            if (five) replace(i, dice(100) < 55 ? chord(1, Q::Dominant7) : chord(7, Q::Dominant7Sus4));
            else if (degree == 0 && major) replace(i, dice(100) < 60 ? chord(9, Q::Minor7) : chord(4, Q::Minor7));
            else if (degree == 5 && major) replace(i, dice(100) < 60 ? chord(2, Q::Minor7) : chord(5, Q::Minor6));
        }
        for (int i = size() - 1; i >= 0 && size() < maxBlocks; --i)
        {
            const auto from = blocks[static_cast<size_t>(i)].chord, to = blocks[static_cast<size_t>(size() == 1 ? 0 : next(i))].chord;
            const int length = blocks[static_cast<size_t>(i)].beats;
            if (length < 2 || to.power || (from.root == to.root && from.quality == to.quality) || dice(100) >= std::max(30, daring)) continue;
            const int up = PnordeTheory::pc(to.root - from.root), kind = dice(10);
            Chord lead { PnordeTheory::pc(to.root + 7), int(Q::Dominant7), 0, false, -1 };                       // its own V7
            if (up == 2 && kind < 4) lead = { PnordeTheory::pc(to.root - 1), int(Q::Diminished7), 0, false, -1 };  // the step between
            else if (kind < 6 && daring >= 45) lead.root = PnordeTheory::pc(to.root + 1);                          // from a half step above
            else if (to.root == PnordeTheory::pc(key) && kind == 9) lead.root = PnordeTheory::pc(key + 10);        // the back door
            if (lead.root == from.root && lead.quality == from.quality) continue;
            const int take = std::min(length / 2, std::max(1, barBeats / 2));
            blocks[static_cast<size_t>(i)].beats -= take;
            insert(i + 1, lead, take, barBeats);
        }
    }

    // For the generator. `voices` / `slides` (one per block) are optional: the exact
    // voicings of the VOICES page.
    std::vector<PnordeBand::BlockIn> forGenerator() const
    {
        std::vector<PnordeBand::BlockIn> out;
        for (const auto& b : blocks)
        {
            PnordeBand::BlockIn in;
            in.root = b.chord.root; in.quality = b.chord.quality; in.tensions = b.chord.tensions; in.power = b.chord.power; in.bass = b.chord.bass;
            in.beats = b.beats; in.notes = b.notes; in.count = b.count; in.rhythm = b.rhythm;
            out.push_back(in);
        }
        return out;
    }
    // From anything the generator made: every chord with its length, colours included.
    static Progression fromResult(const PnordeBand::Result& r)
    {
        Progression p;
        const int barBeats = PnordeBand::beatsPerBar(r.meter), length = std::max(1, barBeats / std::max(1, r.perBar));
        for (const auto& s : r.chords)
        {
            const Chord c { s.root, s.quality, s.tensions, s.power, s.bass == s.root ? -1 : s.bass };
            if (!p.empty() && (s.held || p.blocks.back().chord == c)) p.blocks.back().beats += length;
            else p.add(c, length, barBeats);
        }
        return p;
    }

    // ---- ropes -------------------------------------------------------------------------
    void join(int i, int voice, int voiceThere)
    {
        const int n = next(i);
        if (n < 0 || voice < 0 || voice > 11 || voiceThere < 0 || voiceThere > 11) return;
        auto& b = blocks[static_cast<size_t>(i)];
        // One rope per voice at each end.
        b.joins.erase(std::remove_if(b.joins.begin(), b.joins.end(), [&](const auto& j) { return j.first == voice || j.second == voiceThere; }), b.joins.end());
        b.joins.push_back({ voice, voiceThere });
        std::sort(b.joins.begin(), b.joins.end());
        b.joinedTo = blocks[static_cast<size_t>(n)].id;
    }
    void unjoin(int i, int voice)
    {
        if (!has(i)) return;
        auto& j = blocks[static_cast<size_t>(i)].joins;
        j.erase(std::remove_if(j.begin(), j.end(), [&](const auto& x) { return x.first == voice; }), j.end());
    }
    // Close the progression with these chords: they take the places (and lengths) of the
    // last ones. A progression shorter than its ending simply gets longer.
    bool endWith(const std::vector<Chord>& ending, int beats, int barBeats)
    {
        if (ending.empty()) return false;
        while (size() < static_cast<int>(ending.size())) if (add(ending.front(), beats, barBeats) < 0) return false;
        const int from = size() - static_cast<int>(ending.size());
        for (size_t i = 0; i < ending.size(); ++i) replace(from + static_cast<int>(i), ending[i]);
        return true;
    }

    // ---- your own notes (the dots of the VOICES page) -----------------------------------------
    // Voices are numbered from the lowest, so a new or missing note renumbers the ropes.
    bool addNote(int i, int note)
    {
        if (!has(i) || note < 21 || note > 108) return false;
        auto& b = blocks[static_cast<size_t>(i)];
        const auto end = b.notes.begin() + b.count, at = std::lower_bound(b.notes.begin(), end, note);
        if (b.count < 1 || b.count >= 10 || (at != end && *at == note)) return false;
        const int v = static_cast<int>(at - b.notes.begin());
        std::copy_backward(b.notes.begin() + v, end, end + 1);
        b.notes[static_cast<size_t>(v)] = note; ++b.count; b.hand = true;
        renumber(i, v, 1);
        return true;
    }
    bool removeNote(int i, int voice)
    {
        if (!has(i)) return false;
        auto& b = blocks[static_cast<size_t>(i)];
        if (voice < 0 || voice >= b.count || b.count <= 2) return false;
        std::copy(b.notes.begin() + voice + 1, b.notes.begin() + b.count, b.notes.begin() + voice);
        --b.count; b.hand = true;
        renumber(i, voice, -1);
        return true;
    }
    // Drop ropes whose other end is no longer next door.
    void tidy()
    {
        for (int i = 0; i < size(); ++i)
        {
            auto& b = blocks[static_cast<size_t>(i)];
            const int n = next(i);
            if (!b.joins.empty() && (n < 0 || blocks[static_cast<size_t>(n)].id != b.joinedTo)) b.joins.clear();
        }
    }

    // ---- text: "root,quality,tensions,power,bass,beats,notes,joins,hand,rhythm;..." -----
    std::string encode() const
    {
        std::string s;
        for (const auto& b : blocks)
        {
            if (!s.empty()) s += ';';
            const auto& c = b.chord;
            s += std::to_string(c.root) + "," + std::to_string(c.quality) + "," + std::to_string(c.tensions) + "," + (c.power ? "1" : "0") + "," + std::to_string(c.bass) + "," + std::to_string(b.beats) + ",";
            for (int v = 0; v < b.count; ++v) s += (v ? "-" : "") + std::to_string(b.notes[static_cast<size_t>(v)]);
            s += ",";
            for (size_t j = 0; j < b.joins.size(); ++j) s += (j ? "-" : "") + std::to_string(b.joins[j].first) + ">" + std::to_string(b.joins[j].second);
            if (b.hand || b.rhythm != 0) s += b.hand ? ",1" : ",0";
            if (b.rhythm != 0) s += "," + std::to_string(b.rhythm);
        }
        return s;
    }
    // Anything damaged is skipped, never trusted.
    static Progression decode(const std::string& text)
    {
        Progression p;
        for (const auto& line : cut(text, ';'))
        {
            const auto f = cut(line, ',');
            if (f.size() < 6 || p.size() >= maxBlocks) continue;
            Block b;
            b.chord = { number(f[0]), number(f[1]), static_cast<PnordeTheory::Mask>(std::max(0, number(f[2]))), number(f[3]) == 1, number(f[4]) };
            b.beats = std::clamp(number(f[5]), 1, 128);
            if (!PnordeTheory::valid(b.chord) || !PnordeChordBuilder::validQuality(b.chord.quality)) continue;
            if (f.size() > 6)
                for (const auto& n : cut(f[6], '-'))
                {
                    const int note = number(n);
                    if (note < 0 || note > 127 || b.count >= 12 || (b.count > 0 && note <= b.notes[static_cast<size_t>(b.count - 1)])) { b.count = 0; break; }
                    b.notes[static_cast<size_t>(b.count++)] = note;
                }
            if (f.size() > 7)
                for (const auto& j : cut(f[7], '-'))
                    if (const auto at = j.find('>'); at != std::string::npos)
                    {
                        const int a = number(j.substr(0, at)), c = number(j.substr(at + 1));
                        if (a >= 0 && a < 12 && c >= 0 && c < 12 && b.joins.size() < 12) b.joins.push_back({ a, c });
                    }
            b.hand = b.count > 0 && f.size() > 8 && number(f[8]) == 1;
            if (f.size() > 9 && PnordeBand::validRhythm(number(f[9]))) b.rhythm = number(f[9]);
            b.id = ++p.lastId;
            p.blocks.push_back(std::move(b));
        }
        for (int i = 0; i < p.size(); ++i) if (const int n = p.next(i); n >= 0) p.blocks[static_cast<size_t>(i)].joinedTo = p.blocks[static_cast<size_t>(n)].id;
        p.tidy();
        return p;
    }

    // ---- from Roman numerals / chord names (the library, the grammar, old projects) ------
    // `tokens`: perBar per bar, a hold makes the chord before it longer.
    static Progression from(const std::vector<PnordeBand::ChordToken>& tokens, int perBar, int key, int barBeats)
    {
        Progression p;
        perBar = std::max(1, perBar);
        for (size_t i = 0; i < tokens.size(); ++i)
        {
            const int inBar = static_cast<int>(i) % perBar;
            const int length = std::max(1, (inBar + 1) * barBeats / perBar - inBar * barBeats / perBar);
            if (tokens[i].hold) { if (!p.empty()) p.blocks.back().beats += length; continue; }
            if (!tokens[i].ok) continue;
            p.add(PnordeTheory::fromToken(tokens[i], key), length, barBeats);
        }
        return p;
    }
    static Progression fromRoman(const std::string& romans, int perBar, int key, int barBeats)
    { return from(PnordeBand::parseProgression(romans.c_str()), perBar, key, barBeats); }
    static Progression fromText(const std::string& typed, int key, int barBeats)
    {
        const auto parsed = PnordeBand::user::parse(typed, key);
        return parsed.ok ? from(parsed.tokens, parsed.perBar, key, barBeats) : Progression {};
    }
    // Chord names with bar lines, for people ("C | Am F | G7").
    std::string names(int barBeats) const
    {
        std::string s;
        int at = 0;
        for (const auto& b : blocks)
        {
            if (at > 0) s += at % std::max(1, barBeats) == 0 ? " | " : " ";
            s += PnordeTheory::symbol(b.chord);
            at += b.beats;
        }
        return s;
    }

private:
    int lastId = 0;
    // Voice `at` of block i appeared (+1) or went away (-1): ropes to higher voices move along.
    void renumber(int i, int at, int by)
    {
        const auto fix = [&](std::vector<std::pair<int, int>>& ropes, bool here)
        {
            std::vector<std::pair<int, int>> kept;
            for (auto r : ropes)
            {
                int& voice = here ? r.first : r.second;
                if (by < 0 && voice == at) continue;
                if (voice >= at) voice += by;
                kept.push_back(r);
            }
            ropes = std::move(kept);
        };
        fix(blocks[static_cast<size_t>(i)].joins, true);
        if (size() > 1) fix(blocks[static_cast<size_t>(i > 0 ? i - 1 : size() - 1)].joins, false);
    }
    static std::vector<std::string> cut(const std::string& s, char at)
    {
        std::vector<std::string> out;
        if (s.empty()) return out;
        std::string word;
        for (char c : s) { if (c == at) { out.push_back(word); word.clear(); } else word += c; }
        out.push_back(word);
        return out;
    }
    static int number(const std::string& s) noexcept { return s.empty() || s.size() > 9 ? -999 : std::atoi(s.c_str()); }
};
}
