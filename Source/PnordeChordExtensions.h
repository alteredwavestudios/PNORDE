// ============================================================================
// PnordeChordExtensions.h - 9, 11, 13 and the altered ones: which fit, and which notes they add (v0.7.4)
// ============================================================================
// WHAT IT DOES
//   supports()     may this kind of chord have that extension?
//   toggle()       one on or off; those that fight with it go off
//   generate()     the notes of the chord with all its extensions
// WHO USES IT
//   The chord window and PnordeBand.h.
// BE CAREFUL
//   The bits in Mask are saved in songs (PnordeChordBuilderState.h): never give one another meaning.
//   Never used from the audio thread.
// ============================================================================
#pragma once
#include "PnordeChordBuilder.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <string>

namespace PnordeChordExtensions
{
    enum Tension : unsigned { Flat9, Nine, Sharp9, Eleven, Sharp11,
                              Flat13, Thirteen, Flat5, Sharp5, Count };
    using Mask = std::uint32_t;
    constexpr Mask bit(Tension tension) noexcept { return Mask(1) << unsigned(tension); }
    constexpr Mask allBits = (Mask(1) << unsigned(Count)) - 1;
    struct Option { const char* label; int semitones; int degree; };
    inline constexpr Option options[] = {
        {"♭9", 13, 9}, {"9", 14, 9}, {"♯9", 15, 9},
        {"11", 17, 11}, {"♯11", 18, 11},
        {"♭13", 20, 13}, {"13", 21, 13},
        {"♭5", 6, 5}, {"♯5", 8, 5}
    };
    constexpr bool has(Mask mask, Tension t) noexcept { return (mask & bit(t)) != 0; }
    constexpr bool hasMajorThird(int quality) noexcept
    {
        using Q = PnordeChordBuilder::Quality;
        switch (static_cast<Q>(quality)) {
            case Q::Major: case Q::Dominant7: case Q::Major7: case Q::Major6:
            case Q::Augmented: return true;
            default: return false;
        }
    }
    constexpr bool supports(int quality, Tension tension) noexcept
    {
        using Q = PnordeChordBuilder::Quality;
        if (!PnordeChordBuilder::validQuality(quality)) return false;
        const auto q = static_cast<Q>(quality);
        // Altered fifths only belong to dominant-seventh recipes in this
        // first release. No alterations are silently added to triads.
        if (tension == Flat5 || tension == Sharp5) return q == Q::Dominant7;
        if (tension == Eleven && hasMajorThird(quality)) return false;
        if (tension == Flat9 || tension == Sharp9 || tension == Flat13)
            return q == Q::Dominant7 || q == Q::Dominant7Sus4;
        // Keep diminished and augmented quality choices unaltered for now.
        if (q == Q::Diminished || q == Q::Diminished7 ||
            q == Q::HalfDiminished7 || q == Q::Augmented) return false;
        return true;
    }
    // Does this kind of chord have all of these extensions, and do they go together?
    constexpr bool valid(int quality, Mask mask) noexcept
    {
        if (!PnordeChordBuilder::validQuality(quality) || (mask & ~allBits)) return false;
        for (unsigned i=0;i<unsigned(Count);++i)
            if ((mask & (Mask(1)<<i)) && !supports(quality,static_cast<Tension>(i))) return false;
        const Mask nines=bit(Flat9)|bit(Nine)|bit(Sharp9);
        const Mask elevens=bit(Eleven)|bit(Sharp11);
        const Mask thirteens=bit(Flat13)|bit(Thirteen);
        const Mask fifths=bit(Flat5)|bit(Sharp5);
        auto multiple=[](Mask x) constexpr { return x && (x & (x-1)); };
        return !multiple(mask & nines) && !multiple(mask & elevens) &&
               !multiple(mask & thirteens) && !multiple(mask & fifths) &&
               !(has(mask,Sharp5) && (has(mask,Flat13) || has(mask,Thirteen)));
    }
    // On quality changes, preserve only compatible choices. In the list UI,
    // choosing a different tension of the same degree REPLACES the old one.
    constexpr Mask compatibleSubset(int quality, Mask mask) noexcept
    {
        Mask answer=0;
        for (unsigned i=0;i<unsigned(Count);++i) {
            const auto t=static_cast<Tension>(i);
            if ((mask & bit(t)) && supports(quality,t)) {
                const int degree=options[i].degree;
                for (unsigned old=0;old<i;++old)
                    if (options[old].degree==degree) answer &= ~bit(static_cast<Tension>(old));
                answer |= bit(t);
            }
        }
        if (!valid(quality,answer)) answer &= ~(bit(Flat13)|bit(Thirteen));
        return answer;
    }
    constexpr Mask toggle(int quality, Mask current, Tension selected) noexcept
    {
        if (!supports(quality,selected)) return compatibleSubset(quality,current);
        current=compatibleSubset(quality,current);
        if (has(current,selected)) return current & ~bit(selected);
        for (unsigned i=0;i<unsigned(Count);++i)
            if (options[i].degree==options[unsigned(selected)].degree)
                current &= ~bit(static_cast<Tension>(i));
        if (selected==Sharp5) current &= ~(bit(Flat13)|bit(Thirteen));
        if (selected==Thirteen || selected==Flat13) current &= ~bit(Sharp5);
        return current | bit(selected);
    }
    // The notes of the chord with its extensions, from low to high.
    inline PnordeChordBuilder::Chord generate(int quality,int root,int inversion,Mask mask)
    {
        using namespace PnordeChordBuilder;
        if (!valid(quality,mask)) return {};
        auto chord=PnordeChordBuilder::generate(quality,root,0);
        if (!chord.valid || inversion<0 || inversion>=voicingCount(quality)) return {};
        if (!mask) return PnordeChordBuilder::generate(quality,root,inversion);
        // Build the chord in ascending thirds: retain the original quality,
        // append selected tensions, replace the perfect fifth if altered.
        std::array<int,maxVoices> pitches{};
        pitches.fill(-1);
        int n=0;
        for (int i=0;i<chord.count;++i) {
            int interval=chord.notes[static_cast<size_t>(i)]-(48+root);
            if (interval==7 && (has(mask,Flat5)||has(mask,Sharp5)))
                interval=has(mask,Flat5)?6:8;
            pitches[static_cast<size_t>(n++)]=48+root+interval;
        }
        for (unsigned i=0;i<unsigned(Count);++i) {
            const auto t=static_cast<Tension>(i);
            if (!(mask & bit(t)) || t==Flat5 || t==Sharp5) continue;
            if (n>=maxVoices) return {};
            pitches[static_cast<size_t>(n++)]=48+root+options[i].semitones;
        }
        std::sort(pitches.begin(),pitches.begin()+n);
        if (std::adjacent_find(pitches.begin(),pitches.begin()+n)!=pitches.begin()+n)
            return {}; // same pitch twice isn't a useful generated chord
        // The inversion selection applies to the core lower voices, moving
        // them higher than EVERY other sounding note, not just up 12.
        for (int i=0;i<inversion;++i) {
            int moved=pitches[0];
            while (moved <= pitches[static_cast<size_t>(n-1)]) moved+=12;
            for (int v=0;v<n-1;++v)
                pitches[static_cast<size_t>(v)]=pitches[static_cast<size_t>(v+1)];
            pitches[static_cast<size_t>(n-1)]=moved;
        }
        for (int i=0;i<n;++i)
            if (pitches[static_cast<size_t>(i)]<0 || pitches[static_cast<size_t>(i)]>127) return {};
        chord.notes=pitches; chord.count=n;
        // Compact lead-sheet label: the highest natural extension subsumes
        // lower implied tones. Alterations remain explicit.
        std::string suffix=recipes[quality].suffix;
        const bool ninth=has(mask,Nine), eleventh=has(mask,Eleven), thirteen=has(mask,Thirteen);
        using Q=Quality;
        const auto q=static_cast<Q>(quality);
        if (ninth || eleventh || thirteen) {
            const int highest=thirteen?13:eleventh?11:9;
            if (q==Q::Major6 || q==Q::Minor6)
                suffix=q==Q::Major6?"6/9":"m6/9";
            else if (q==Q::Major || q==Q::Minor)
                suffix=(q==Q::Major?"add":"madd")+std::to_string(highest);
            else if (q==Q::Dominant7) suffix=std::to_string(highest);
            else if (q==Q::Major7) suffix="Δ"+std::to_string(highest);
            else if (q==Q::Minor7) suffix="m"+std::to_string(highest);
            else if (q==Q::MinorMajor7) suffix="mΔ"+std::to_string(highest);
            else if (q==Q::Dominant7Sus4) suffix=""+std::to_string(highest)+"sus4";
        }
        std::string alterations;
        for (auto t : {Flat9,Sharp9,Sharp11,Flat13,Flat5,Sharp5})
            if (has(mask,t)) {
                if (!alterations.empty()) alterations+=",";
                alterations+=options[unsigned(t)].label;
            }
        if (!alterations.empty()) {
            if (q==Q::Dominant7 && suffix=="7" && alterations.find(',')==std::string::npos)
                suffix+=alterations;
            else suffix+="("+alterations+")";
        }
        chord.symbol=std::string(rootName(root))+suffix;
        if (inversion>0 && pitches[0]%12!=root)
            chord.symbol+="/"+std::string(rootName(pitches[0]%12));
        return chord;
    }
}
