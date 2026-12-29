// ============================================================================
// PnordeStateLimits.h - how much a saved song may contain
// ============================================================================
// WHAT IT DOES
//   Limits that stop a damaged file from using up all memory.
// WHO USES IT
//   loading songs, presets and Quick Programs.
// HOW TO CHANGE IT
//   the normal limit follows the number of parameters by itself.
// Words and the big picture: docs/SOURCE_GUIDE.md
// ============================================================================

#pragma once

// ============================================================================
// BEGINNER GUIDE: Why does this file exist?
// ============================================================================
// Ableton saves PNORDE's knobs/dials/switches as XML "child" entries.
//
// Example (simplified):
//   <PARAMETERS>
//       <PARAM id="pn_key" value="0" />
//       <PARAM id="pn_scale" value="1" />
//   </PARAMETERS>
//
// The outer PARAMETERS tag is the parent. Each PARAM tag inside is a child.
// When we add a new automatable control, the saved state usually gains one
// more child. PNORDE v0.6.25 had 151 registered host parameters. Its old
// "160 children maximum" safety rule was too small for v0.6.26's 173.
// As a result, Quick Program snapshots failed validation and could not switch.
//
// These functions calculate limits from the REAL number of parameters in the
// running plugin. Adding new controls then automatically increases the normal
// limit. However, we KEEP absolute ceilings to reject suspicious or corrupt
// files rather than allowing unlimited XML data.
//
// This file is just simple C++ maths. It does not know about JUCE, Ableton,
// audio threads, or files; so we can compile and test it on its own.
// ============================================================================

namespace PnordeStateLimits
{
// Preserve acceptance of states that were valid under the old 160-child rule.
constexpr int historicalChildMinimum = 160;

// Extra space for a few migration nodes or future auxiliary state entries.
// This is NOT permission to accept an unlimited amount of unknown XML.
constexpr int spareChildNodes = 32;

// Absolute safety ceiling. Increasing this requires a deliberate review of
// XML depth, size, parsing, and the Program bank's four nested snapshots.
constexpr int absoluteChildMaximum = 384;

// The XML preflight counts opening AND closing tags, whereas JUCE's
// ValueTree::getNumChildren() counts each child only once. These ceilings must
// therefore grow TOGETHER. The extra 16 accounts for root/wrapper tags and a
// small number of future, structurally validated elements.
constexpr int tagOverhead = 16;

// For a normal 151-parameter build: 151 + 32 = 183 children are permitted.
// For a hypothetical 173-parameter build: 173 + 32 = 205 are permitted.
// IMPORTANT: this does not add parameters or change their existing IDs.
constexpr int allowedChildren(int registeredParameters) noexcept
{
    if (registeredParameters < 0)
        return historicalChildMinimum;

    // Prevent overflow on the addition by comparing BEFORE adding.
    if (registeredParameters >= absoluteChildMaximum - spareChildNodes)
        return absoluteChildMaximum;

    const int withSpare = registeredParameters + spareChildNodes;
    return withSpare < historicalChildMinimum ? historicalChildMinimum : withSpare;
}

// A saved state starts with eight bytes that are NOT text: JUCE's sign ("VC2!") and the length of the
// text as a number. A number can contain any byte, so these eight must never be read as letters.
// (Until v0.12.0 they were: when the length contained the byte 0x3C, the check saw a '<' and refused
// the whole song. The four Quick Programs inside a song have such a beginning, too, so it happened to
// about one song in 85.)
constexpr int headerBytes = 8;

// The longest text one entry of a song may have. The biggest one is MY STRUMS: 16 patterns of up to
// 2100 letters. (Until v0.12.0 this was 8192: a song with many long patterns of your own could be
// saved, but not loaded.) When you add a longer text to the song, check that it still fits in here.
constexpr int longestText = 65536;

// A Quick Program is a whole saved state inside the song. As data it may have 1 MB; written as letters
// that is a third more. (v0.17.0: there was only room for 390 kB of it.)
constexpr int mostProgramBytes = 1024 * 1024;
constexpr int longestProgram = 1500000;

// The whole song with its four programs (v0.17.0: 8 MB, before that 4). A song of today has less than
// 1 MB. The rest is room: tests/test_v1700_safety.cpp works out how big a song would be if every value in
// PnordeLimits.h were raised to its `room`, and that has to fit in here.
constexpr int mostSongBytes = 8 * 1024 * 1024;

// How many entries (not counting the host's parameters) one song may have. Today there are about 330.
constexpr int mostEntries = 1024;

// An invalid count is NEVER a valid state, even if the allowed limit is large.
constexpr bool acceptsChildren(int actualChildren, int registeredParameters) noexcept
{
    return actualChildren >= 0 && actualChildren <= allowedChildren(registeredParameters);
}

// An XML file needs up to two tags per PARAM: <PARAM ...> and </PARAM>.
// JUCE typically uses self-closing tags, but the safety calculation must not
// assume the serializer will always do that.
constexpr int allowedXmlTags(int registeredParameters) noexcept
{
    return 2 * allowedChildren(registeredParameters) + tagOverhead;
}

// This helps reveal a future architectural change that no longer fits the
// deliberate hard safety ceiling; it does not silently loosen that ceiling.
constexpr bool hasExpansionRoom(int registeredParameters) noexcept
{
    return registeredParameters >= 0 &&
        registeredParameters <= absoluteChildMaximum - spareChildNodes;
}

static_assert(allowedChildren(151) == 183, "Unexpected v0.6.25 state capacity");
static_assert(allowedChildren(173) == 205, "Future parameter growth must fit");
static_assert(allowedXmlTags(173) >= (2 * 173 + 2), "XML tag limit too small");
}
