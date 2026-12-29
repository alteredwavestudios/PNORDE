// ============================================================================
// PnordeSongGate.h - v0.17.0 the gate every loaded song goes through
// ============================================================================
// WHAT IT DOES
//   Looks at every saved value before PNORDE takes it over (the list is in PnordeLimits.h):
//     a number outside its range        goes to the nearest one that is allowed
//     something that is no number       becomes the normal value
//     a list of numbers                 the same, for every entry
//     a text that is far too long       is left out
//     a host parameter ("nan", "inf")   becomes its normal value. JUCE reads the word "nan" as a value
//                                       that is no number, and hands it on without looking.
//   A song that is all right is not touched: not one letter of it changes.
//
// WHO USES IT
//   PolyrhythmMIDIProcessor::loadValidatedTree(), after its checks. Those refuse a song that is broken as
//   a whole (then it is kept, see PnordeSongRescue.h); this gate mends single values.
//
// HOW TO CHANGE IT
//   limits                 PnordeLimits.h
//   a new kind of value    one branch in tidy()
// Words and the big picture: docs/SOURCE_GUIDE.md, "Safety".
// ============================================================================
#pragma once
#include <JuceHeader.h>
#include "PnordeLimits.h"
#include <cmath>

namespace PnordeSongGate
{
// Reads one whole number: "12", "-3", also "12.0" (older songs). Letters, nothing at all and numbers with
// more than nine digits are no answer.
inline bool readWhole(const char*& c, const char* end, int& value) noexcept
{
    while (c < end && *c == ' ') ++c;
    const bool minus = c < end && *c == '-';
    if (minus) ++c;
    int digits = 0, n = 0;
    for (; c < end && *c >= '0' && *c <= '9'; ++c) if (++digits <= 9) n = n * 10 + (*c - '0');
    if (digits > 0 && c < end && *c == '.') for (++c; c < end && *c >= '0' && *c <= '9'; ++c) {}
    while (c < end && *c == ' ') ++c;
    value = digits > 9 ? (minus ? -999999999 : 999999999) : minus ? -n : n;
    return digits > 0;
}

// One value. true = it was all right.
inline bool wholeIsFine(const juce::String& text, const PnordeLimits::Range& range, int& better)
{
    const char* c = text.toRawUTF8();
    const char* end = c + text.getNumBytesAsUTF8();
    int v = 0;
    if (!readWhole(c, end, v) || c != end)
    {   // switches may also be written as words
        better = text.equalsIgnoreCase("true") || text.equalsIgnoreCase("yes") ? range.keep(1) : range.normal;
        return false;
    }
    better = range.keep(v);
    return better == v;
}

// A list "1,2,3". true = it was all right; if not, `better` is the mended list.
inline bool listIsFine(const juce::String& text, const PnordeLimits::Rule& rule, juce::String& better)
{
    const char* const begin = text.toRawUTF8();
    const char* const end = begin + text.getNumBytesAsUTF8();
    bool fine = true;
    for (const char* c = begin; c <= end;)
    {
        int v = 0;
        if (!readWhole(c, end, v) || (c != end && *c != ',') || !rule.range.holds(v)) { fine = false; break; }
        if (c == end) break;
        ++c;
    }
    if (fine) return true;
    juce::StringArray mended;
    for (const auto& one : juce::StringArray::fromTokens(text, ",", ""))
    {
        int v = 0;
        (void) wholeIsFine(one.trim(), rule.range, v);
        mended.add(juce::String(v));
        if (mended.size() > rule.mostRoom) break;
    }
    better = mended.joinIntoString(",");
    return false;
}

// Goes through the song. Returns how many values had to be mended.
inline int tidy(juce::ValueTree& song, juce::AudioProcessorValueTreeState& parameters)
{
    int mended = 0;
    juce::StringArray leaveOut;
    for (int i = 0; i < song.getNumProperties(); ++i)
    {
        const auto name = song.getPropertyName(i);
        const auto* rule = PnordeLimits::ruleFor(name.toString().toRawUTF8());
        if (rule == nullptr) continue;             // from a later version: kept, never used
        const auto& value = song.getProperty(name);
        switch (rule->kind)
        {
            case PnordeLimits::whole:
            {
                int better = 0;
                if (wholeIsFine(value.toString(), rule->range, better)) break;
                song.setProperty(name, better, nullptr); ++mended;
                break;
            }
            case PnordeLimits::list:
            {
                juce::String better;
                if (listIsFine(value.toString(), *rule, better)) break;
                song.setProperty(name, better, nullptr); ++mended;
                break;
            }
            case PnordeLimits::text:
                if (value.toString().length() > rule->mostRoom) leaveOut.add(name.toString());
                break;
            case PnordeLimits::letters:
            case PnordeLimits::program_:
                break;                              // checked by the loader: these make a song unreadable
        }
    }
    for (const auto& name : leaveOut) { song.removeProperty(name, nullptr); ++mended; }
    static const juce::Identifier idName("id"), valueName("value");
    for (int i = 0; i < song.getNumChildren(); ++i)
    {   // the host's parameters
        auto child = song.getChild(i);
        const auto id = child.getProperty(idName).toString();
        if (!child.hasProperty(valueName) || parameters.getParameter(id) == nullptr) continue;
        const auto range = parameters.getParameterRange(id);
        const double v = child.getProperty(valueName).toString().getDoubleValue();
        if (std::isfinite(v) && v >= range.start && v <= range.end) continue;
        if (std::isfinite(v)) child.setProperty(valueName, v < range.start ? range.start : range.end, nullptr);
        else child.removeProperty(valueName, nullptr);      // JUCE then takes the normal value
        ++mended;
    }
    return mended;
}
}
