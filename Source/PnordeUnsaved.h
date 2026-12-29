// ============================================================================
// PnordeUnsaved.h - "this song has changes that are not saved yet" (v0.19.0)
// ============================================================================
// WHAT IT DOES
//   Your DAW only asks "save changes?" when it knows that something changed. It sees its own knobs, but
//   not the steps and chords you edit in the PNORDE window. This class notices such a change, and the
//   window then tells the DAW (PolyrhythmMIDIProcessor::tellHostSongChanged).
// WHO USES IT
//   The main window only (PluginEditor.cpp: finishEdit, undoEdit, redoEdit, timerCallback, the destructor).
// HOW IT WORKS
//   It keeps one number for the whole song as it was last known (fingerprint). After you did something
//   (a click, the mouse wheel, a key) the window writes the song again and compares the numbers: twice,
//   a second apart, because menus and windows often write a moment after the click. Different = the song
//   changed. When you do nothing, nothing is compared, so an open window costs nothing. A song that the
//   DAW loads is not a change: then only the number is renewed.
// HOW TO CHANGE IT
//   How often it looks: `pause` below.
// BE CAREFUL
//   Message thread only. Never call it from processBlock: writing a song takes a few milliseconds.
// ============================================================================
#pragma once
#include <cstdint>
#include <cstring>

class PnordeUnsaved
{
public:
    static constexpr double pause = 1000.0;              // milliseconds between two looks

    // One number for all the bytes. Two songs that differ anywhere practically never share it.
    static std::uint64_t fingerprint(const void* data, size_t size) noexcept
    {
        const auto* p = static_cast<const unsigned char*>(data);
        std::uint64_t h = 0x9E3779B97F4A7C15ull ^ size;
        const auto mix = [&h](std::uint64_t v) { h ^= v; h *= 0xFF51AFD7ED558CCDull; h ^= h >> 32; };
        for (; size >= 8; p += 8, size -= 8) { std::uint64_t v; std::memcpy(&v, p, 8); mix(v); }
        std::uint64_t rest = 0;
        if (size > 0) std::memcpy(&rest, p, size);
        mix(rest);
        return h;
    }
    // The song is known like this. Nobody is told.
    void know(const void* data, size_t size) noexcept { known = fingerprint(data, size); fresh = true; }
    // Is it another song than the one that was known? From now on it is the known one.
    bool changed(const void* data, size_t size) noexcept
    {
        const auto now = fingerprint(data, size);
        const bool different = fresh && now != known;
        known = now; fresh = true;
        return different;
    }
    // Is it time to look? `inputs` counts everything you did so far (clicks, wheel, keys); `busy` = not now,
    // for example because a mouse button is down and the change is not finished. The look is kept for later.
    bool due(int inputs, bool busy, double nowMs) noexcept
    {
        if (inputs != seen) { seen = inputs; looks = 2; }
        if (looks == 0 || busy || nowMs - looked < pause) return false;
        looked = nowMs; --looks;
        return true;
    }
    // The window closes: is there anything that was not looked at?
    bool pending(int inputs) const noexcept { return looks > 0 || inputs != seen; }

private:
    std::uint64_t known = 0;
    bool fresh = false;
    int seen = 0, looks = 0;
    double looked = 0.0;
};
