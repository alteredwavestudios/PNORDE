// ============================================================================
// PnordeAdvancedVoicings.h - the ways to spread a chord over the keyboard (v0.7.5)
// ============================================================================
// WHAT IT DOES
// PNORDE v0.7.5: optional, GUI-side arrangement of full chord-note lists.
//
// IMPORTANT: an "extended chord" does not stop at four notes. The existing
// chord memory stores up to TWELVE unique MIDI pitches. This file arranges
// however many notes the chord formula actually contains (3..12), and only
// deliberately omits tones for recipes such as a shell or a rootless voicing.
// This header is pure C++17 and is NEVER used from the audio callback.
//
// WHO USES IT
//   The chord window and COMPOSITION (PnordeBand.h); PnordeChordDiagram.h, when it looks for a grip.
// HOW TO CHANGE IT
//   A new voicing: a name in enum Kind and in name(), when it may be used in permitted(), and its notes in arrange().
// BE CAREFUL
//   Songs save the number of a voicing. A new one goes at the end of enum Kind, before Count.
//   Never used from the audio thread.
// ============================================================================
#pragma once
#include "PnordeChordBuilder.h"
#include "PnordeGuitarShapes.h"
#include "PnordePiano.h"
#include <algorithm>
#include <array>
#include <string>

namespace PnordeAdvancedVoicings {
using Chord=PnordeChordBuilder::Chord;
using Quality=PnordeChordBuilder::Quality;
constexpr int baseInversions = 4; // Root + up to three conventional inversions.
enum Kind { Shell=4, RootlessA, RootlessB, Drop2, Drop3, Wide, OctaveDoubling, GuideTones, Drop2And4, Quartal, SoWhat, Quintal, Cluster, GuitarComp, GuitarShell, Ukulele, OrganBlock,
            // v0.10.0 (appended: saved voicing numbers never move) - two hands, see PnordePiano.h
            PianoTwoHands, PianoShell, PianoOpen, PianoFifths, PianoLocked, PianoOctaves, Count };
inline bool isPiano(int kind) noexcept { return kind >= PianoTwoHands && kind <= PianoOctaves; }
inline const char* name(int index) noexcept {
    static constexpr const char* names[] = {
        "Root position", "1st inversion", "2nd inversion", "3rd inversion",
        "Jazz shell", "Rootless A", "Rootless B", "Drop 2", "Drop 3",
        "Wide / spread", "Octave doubling", "Guide tones", "Drop 2 + 4",
        "Quartal stack", "So What (modal)", "Quintal stack", "Close cluster",
        "Guitar comp (6 strings)", "Guitar shell (6 strings)",
        "Ukulele (4 strings)", "Organ (full chord + pedal bass)",
        "Piano: two hands", "Piano: shell + colours", "Piano: open tenths",
        "Piano: open fifths (no 3rd)", "Piano: locked hands", "Piano: octave triad"
    };
    return index>=0 && index<int(Count) ? names[index] : "?";
}

inline bool seventhQuality(int q) noexcept {
    switch(static_cast<Quality>(q)) {
        case Quality::Dominant7: case Quality::Major7: case Quality::Minor7:
        case Quality::MinorMajor7: case Quality::Diminished7:
        case Quality::HalfDiminished7: case Quality::Dominant7Sus4: return true;
        default:return false;
    }
}
inline bool permitted(int kind, int quality, const Chord& chord) noexcept {
    if (!chord.valid) return false;
    if (kind >= 0 && kind < 4)
        return kind < PnordeChordBuilder::voicingCount(quality);
    if (kind == Shell) return seventhQuality(quality) && chord.count>=4;
    if (kind == RootlessA || kind == RootlessB)
        return seventhQuality(quality) && chord.count>=4;
    if (kind == Drop2) return chord.count>=4;
    if (kind == Drop3) return chord.count>=4;
    if (kind == Wide) return chord.count>=3;
    if (kind == OctaveDoubling || kind == OrganBlock)
        return chord.count < PnordeChordBuilder::maxVoices;
    if (kind == GuideTones) return seventhQuality(quality) && chord.count>=4;
    if (kind == Drop2And4) return chord.count>=4;
    if (kind == Quartal || kind == Quintal) return chord.count>=3;
    if (kind == SoWhat) return quality==int(Quality::Minor) ||
        quality==int(Quality::Minor7) || quality==int(Quality::Dominant7Sus4);
    if (kind == Cluster) return chord.count>=3;
    if (kind == GuitarComp || kind == GuitarShell) return chord.count>=3;
    if (kind == Ukulele) return chord.count>=3;
    if (kind == PianoShell) return seventhQuality(quality) && chord.count>=4;
    if (isPiano(kind)) return chord.count>=3;
    return false;
}
inline void sort(Chord& chord) noexcept {
    std::sort(chord.notes.begin(),chord.notes.begin()+chord.count);
}
inline bool check(const Chord& chord) noexcept {
    if (!chord.valid || chord.count<1 || chord.count>PnordeChordBuilder::maxVoices) return false;
    for (int i=0;i<chord.count;++i) {
        const int note=chord.notes[size_t(i)];
        if (note<0 || note>127) return false;
        if (i>0 && chord.notes[size_t(i-1)]>=note) return false;
    }
    return true;
}

// String-aware generator: one distinct MIDI note per string, not an arbitrary
// piano inversion labelled "guitar". Standard tuning is low to high. The
// 4-string instrument uses common re-entrant ukulele G4-C4-E4-A4 tuning.
inline Chord stringVoicing(const Chord& source,int root,int quality,bool uke,bool shell) noexcept {
    Chord answer=source;
    if (!check(source)) {answer.valid=false;return answer;}
    // v0.9.1: guitar voicings come from the real-shape database first
    // (CAGED / barre / jazz shapes, extensions placed like a guitarist).
    if (!uke) {
        int wanted=0;
        for (int i=0;i<source.count;++i) wanted|=1<<(((source.notes[size_t(i)]-root)%12+12)%12);
        const auto real=PnordeGuitarShapes::voice(root,quality,wanted,shell);
        if (real.valid && real.score>0) {
            answer.notes.fill(-1);answer.count=0;
            for(int i=0;i<real.count;++i) answer.notes[size_t(answer.count++)]=real.notes[size_t(i)];
            if (check(answer)) return answer;
            answer=source;
        }
    }
    const std::array<int,6> tunings=uke ? std::array<int,6>{{67,60,64,69,-1,-1}}
                                        : std::array<int,6>{{40,45,50,55,59,64}};
    const int strings=uke?4:6;
    bool allowed[12]{};
    for (int i=0;i<source.count;++i) allowed[source.notes[size_t(i)]%12]=true;
    // Avoid a 6-string voicing that ignores its defining third or seventh.
    int third=4;
    if(quality==int(Quality::Minor)||quality==int(Quality::Minor7)||
       quality==int(Quality::Minor6)||quality==int(Quality::MinorMajor7)||
       quality==int(Quality::Diminished)||quality==int(Quality::Diminished7)||
       quality==int(Quality::HalfDiminished7)) third=3;
    const int seventh=(quality==int(Quality::Major7)||quality==int(Quality::MinorMajor7))?11:10;
    // v0.10.0: a ukulele triad doubles a note on its 4th string (C = 0003, not 000x);
    // two strings on the SAME pitch (G = 0232) are one MIDI note.
    int names=0; for(bool a:allowed)names+=a;
    const bool doubles=uke && names==3;
    std::array<int,6> best{}; best.fill(-1);
    int bestScore=-100000;
    // The limited 5-fret windows are inexpensive and run on the GUI only.
    for(int window=0;window<=9;++window) {
        std::array<int,6> current{};current.fill(-1);
        const auto search=[&](auto&& self,int string,int used,int minF,int maxF,int score,
                              unsigned pcs)->void {
            if(string==strings) {
                if(used<(uke?3:shell?2:3))return;
                int final=score+used*12;
                if((pcs&(1u<<unsigned((root+third)%12)))!=0)final+=16;
                if((pcs&(1u<<unsigned((root+seventh)%12)))!=0)final+=14;
                if((pcs&(1u<<unsigned(root)))!=0)final+=8;
                if(shell && used>4) final-=60;
                if(final>bestScore){bestScore=final;best=current;}
                return;
            }
            // Mute is always legal. Prefer naturally playable compact shapes.
            self(self,string+1,used,minF,maxF,score-2,pcs);
            for(int fret=0;fret<=12;++fret){
                if(fret!=0 && (fret<window || fret>window+4))continue;
                const int note=tunings[size_t(string)]+fret;
                const int pc=note%12;
                if(!allowed[pc])continue;
                if(shell && pc!=root && pc!=(root+third)%12 && pc!=(root+seventh)%12)continue;
                if((pcs&(1u<<unsigned(pc)))!=0) {            // distinct tones
                    if(!doubles)continue;
                }
                current[size_t(string)]=note;
                const int nextMin=fret==0?minF:std::min(minF,fret);
                const int nextMax=fret==0?maxF:std::max(maxF,fret);
                if(nextMax-nextMin<=4)
                    self(self,string+1,used+1,nextMin,nextMax,
                         score-(fret==0?0:fret/2),pcs|(1u<<unsigned(pc)));
                current[size_t(string)]=-1;
            }
        };
        search(search,0,0,13,0,0,0);
    }
    if(bestScore < -99999){ answer.valid=false;return answer; }
    answer.notes.fill(-1);answer.count=0;
    for(int s=0;s<strings;++s)if(best[size_t(s)]>=0)
        answer.notes[size_t(answer.count++)]=best[size_t(s)];
    std::sort(answer.notes.begin(),answer.notes.begin()+answer.count);
    {
        const auto end=std::unique(answer.notes.begin(),answer.notes.begin()+answer.count);
        answer.count=int(end-answer.notes.begin());
        std::fill(end,answer.notes.end(),-1);
    }
    if(!check(answer))answer.valid=false;
    return answer;
}
inline Chord arrange(const Chord& source,int root,int quality,int kind) noexcept {
    Chord out=source;
    if (!permitted(kind,quality,source) || root<0 || root>=12) {out.valid=false;return out;}
    if (kind<4) {
        // Conventional inversions are generated in the original MIDI
        // extension engine, which already handles 5-, 6- and 7-note chords.
        return out;
    }
    if (kind==GuitarComp || kind==GuitarShell || kind==Ukulele)
        return stringVoicing(source,root,quality,kind==Ukulele,kind==GuitarShell);
    if (isPiano(kind)) {
        out=PnordePiano::voice(source,root,quality,kind-PianoTwoHands);
        if(!check(out))out.valid=false;
        return out;
    }
    if (kind==SoWhat) {
        out.notes.fill(-1);out.count=5;
        // 9 - 5 - 1 - 11 - 13, modal stack of fourths plus a third.
        for(int i=0;i<5;++i)
            out.notes[size_t(i)]=48+root+std::array<int,5>{{2,7,12,17,21}}[size_t(i)];
        if(!check(out))out.valid=false;
        return out;
    }
    if (kind==Shell || kind==GuideTones) {
        Chord shell=out; shell.notes.fill(-1); shell.count=0;
        const auto add=[&](int index) {
            if (index>=0 && shell.count<3) shell.notes[size_t(shell.count++)]=out.notes[size_t(index)];
        };
        const auto findPitch=[&](int semi)->int {
            for(int i=0;i<out.count;++i)
                if((out.notes[size_t(i)]-root+120)%12==semi) return i;
            return -1;
        };
        if(kind==Shell) add(findPitch(0));
        // The 3rd can be major/minor, or the 4th for suspended sevenths.
        int third=findPitch(4);if(third<0)third=findPitch(3);
        if(third<0)third=findPitch(5);
        add(third);
        int seventh=findPitch(10);if(seventh<0)seventh=findPitch(11);
        if(seventh<0)seventh=findPitch(9);
        add(seventh);
        if(shell.count<2) {out.valid=false;return out;}
        out=shell;
    } else if (kind==RootlessA || kind==RootlessB) {
        // v0.10.0: the pianist's two rootless forms, in close position.
        //   A: 3-5-7-9 (dominant 13th: 3-13-b7-9)   B: 7-9-3-5 (b7-9-3-13)
        // No root (the bass has it); a dominant 13th leaves out its plain 5th.
        bool has[12]{};
        for(int i=0;i<out.count;++i)has[((out.notes[size_t(i)]-root)%12+12)%12]=true;
        has[0]=false;
        if(quality==int(Quality::Dominant7) && has[9]) has[7]=false;
        const int seventh=has[10]?10:has[11]?11:9;
        const int third=has[4]?4:has[3]?3:has[5]?5:2;
        const int from=kind==RootlessB?seventh:third;
        const int base=48+(root+from)%12;            // C3..B3: clear of the bass, under the tune
        out.notes.fill(-1);out.count=0;
        for(int s=0;s<12;++s)if(has[(from+s)%12])out.notes[size_t(out.count++)]=base+s;
        if(out.count<2) {out.valid=false;return out;}
    } else if (kind==Quartal || kind==Quintal) {
        const int jump=kind==Quartal?5:7;
        // Find the longest chain of fourths/fifths from AVAILABLE notes.
        std::array<int,PnordeChordBuilder::maxVoices> best{};int count=0;
        for(int start=0;start<out.count;++start){
            std::array<int,PnordeChordBuilder::maxVoices> chain{};int n=1;
            chain[0]=out.notes[size_t(start)];
            for(;;){
                const int targetPc=(chain[size_t(n-1)]+jump)%12;
                int next=-1;
                for(int j=0;j<out.count;++j)
                    if(out.notes[size_t(j)]%12==targetPc){
                        next=out.notes[size_t(j)];break;
                    }
                if(next<0 || n>=PnordeChordBuilder::maxVoices)break;
                while(next<=chain[size_t(n-1)])next+=12;
                if(next>127)break;
                bool seen=false;
                for(int j=0;j<n;++j)if(chain[size_t(j)]%12==targetPc)seen=true;
                if(seen)break;
                chain[size_t(n++)]=next;
            }
            if(n>count){count=n;best=chain;}
        }
        if(count<3){out.valid=false;return out;}
        out.notes.fill(-1);out.count=count;
        for(int i=0;i<count;++i)out.notes[size_t(i)]=best[size_t(i)];
    } else if (kind==Drop2||kind==Drop3||kind==Drop2And4) {
        const int index=out.count-(kind==Drop3?3:2);
        out.notes[size_t(index)]-=12;
        if(kind==Drop2And4) out.notes[size_t(out.count-4)]-=12;
    } else if (kind==Cluster) {
        // Fold extended notes into a compact pitch-class cluster around C3
        // plus the root offset. Never manufacture a new chromatic tone.
        const int anchor=48+root;
        std::array<int,PnordeChordBuilder::maxVoices> folded{};
        for(int i=0;i<out.count;++i){
            int n=anchor+((out.notes[size_t(i)]-anchor)%12+12)%12;
            while(std::find(folded.begin(),folded.begin()+i,n)!=folded.begin()+i)
                n+=12;
            folded[size_t(i)]=n;
        }
        for(int i=0;i<out.count;++i)out.notes[size_t(i)]=folded[size_t(i)];
    } else if (kind==Wide) {
        // Open position: every second note goes up an octave (1-5 below, 3-7 above).
        for(int i=1;i<out.count;i+=2) {
            int up=out.notes[size_t(i)]+12;
            while(std::find(out.notes.begin(),out.notes.begin()+out.count,up)!=out.notes.begin()+out.count) up+=12;
            out.notes[size_t(i)]=up;
        }
    } else if (kind==OctaveDoubling || kind==OrganBlock) {
        // Doubling: the lowest note again, an octave above (a thicker chord).
        // Organ: the ROOT below everything (the pedal / left hand).
        int added=kind==OrganBlock ? 36+root : out.notes[0]+12;
        while (kind==OrganBlock && added>=out.notes[0]) added-=12;
        while (added<=127 && std::find(out.notes.begin(),out.notes.begin()+out.count,added)
                                  !=out.notes.begin()+out.count) added+=12;
        if(added<0 || added>127) {out.valid=false;return out;}
        out.notes[size_t(out.count++)]=added;
    }
    sort(out);
    if(!check(out))out.valid=false;
    return out;
}
// v0.10.0: a chord with a chosen bass. Two-hand piano shapes are rebuilt so the
// left hand plays that bass; every other voicing gets it added underneath.
inline Chord addBass(const Chord& source,int root,int pitchClass,int octave) noexcept;
inline Chord withBass(const Chord& voiced,const Chord& full,int root,int quality,int kind,int pitchClass,int octave) {
    if(isPiano(kind) && pitchClass>=0 && pitchClass<12) {
        if(pitchClass==root) return voiced;          // the left hand already has it
        auto out=PnordePiano::voice(full,root,quality,kind-PianoTwoHands,pitchClass);
        if(check(out)) {
            const auto slash=out.symbol.find('/');
            if(slash!=std::string::npos && out.symbol.substr(slash)!="/9") out.symbol.erase(slash);
            out.symbol+="/"+std::string(PnordeChordBuilder::rootName(pitchClass));
            return out;
        }
    }
    return addBass(voiced,root,pitchClass,octave);
}
// An optional bass is a *note*, not a change to the named harmonic root.
// For now it retriggers with the chord. True sustained pedal notes are a
// separate future MIDI scheduling feature.
inline Chord addBass(const Chord& source,int root,int pitchClass,int octave) noexcept {
    Chord out=source;
    if(!check(out)||out.count>=PnordeChordBuilder::maxVoices ||
       root<0||root>=12||pitchClass<0||pitchClass>=12||octave<0||octave>8){out.valid=false;return out;}
    int bass=(octave+1)*12+pitchClass; // MIDI: C2=36, C3=48.
    while(bass>=out.notes[0] && bass>=12) bass-=12;
    if(bass<0||bass>=out.notes[0]) {out.valid=false;return out;}
    out.notes[size_t(out.count++)]=bass;
    sort(out);
    if(pitchClass!=root) {
        // Replace any inversion slash with the explicit selected bass.
        const auto slash=out.symbol.find('/');
        // Do not mistake '6/9' for an inversion slash.
        if(slash!=std::string::npos && out.symbol.substr(slash)!="/9")
            out.symbol.erase(slash);
        out.symbol+="/"+std::string(PnordeChordBuilder::rootName(pitchClass));
    }
    if(!check(out))out.valid=false;
    return out;
}
}
