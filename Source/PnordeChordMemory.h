// ============================================================================
// PnordeChordMemory.h - what one step of the CHORD lane can hold (v0.6.42)
// ============================================================================
// WHAT IT DOES
//   Up to 12 notes, whether they are allowed (validChord), and where each note slides to in the next chord (packSlides, slideOf).
// WHO USES IT
//   PluginProcessor.h and .cpp for the lane, PluginEditor.cpp for the chord window.
// BE CAREFUL
//   Every chord from a song or a preset goes through validChord() first.
//   The packed slides are saved in songs: never change how they are packed.
// ============================================================================
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
namespace PnordeChordMemory
{
constexpr int steps = 128;
constexpr int maxNotes = 12;
constexpr int empty = -1;
// Safely double the active pattern: -1 signals that the target exceeds 128.
constexpr int doubledLength(int current) noexcept
{
    return current >= 1 && current <= steps / 2 ? current * 2 : -1;
}
constexpr bool validMidiNote(int midi) noexcept { return midi >= 0 && midi <= 127; }
// v0.12.0 SLIDES: one number per chord step says for each of its 12 notes how far
// away (semitones, -12..12) it starts before it slides into place. 5 bits a note.
constexpr int farthestSlide = 12;
inline std::uint64_t packSlides(const std::array<int, 12>& from) noexcept
{
    std::uint64_t packed = 0;
    for (size_t v = 0; v < 12; ++v)
        if (from[v] >= -farthestSlide && from[v] <= farthestSlide)
            packed |= static_cast<std::uint64_t>(from[v] & 31) << (5 * v);
    return packed;
}
inline int slideOf(std::uint64_t packed, int voice) noexcept
{
    if (voice < 0 || voice >= 12) return 0;
    const int bits = static_cast<int>((packed >> (5 * voice)) & 31u), value = bits > 15 ? bits - 32 : bits;
    return value >= -farthestSlide && value <= farthestSlide ? value : 0;
}
inline bool validChord(const std::array<int, maxNotes>& notes, int count) noexcept
{
    if (count < 0 || count > maxNotes) return false;
    for (int i = 0; i < count; ++i)
    {
        if (!validMidiNote(notes[static_cast<std::size_t>(i)])) return false;
        for (int j = 0; j < i; ++j)
            if (notes[static_cast<std::size_t>(i)] == notes[static_cast<std::size_t>(j)]) return false;
    }
    return true;
}
} // namespace PnordeChordMemory
