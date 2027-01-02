// ============================================================================
// PnordeFooterGeometry.h - where everything in the bottom row stands
// ============================================================================
// WHAT IT DOES
//   Works out a place for every control of the bottom row, for every window size. Only numbers, no drawing.
// WHO USES IT
//   resized() in PluginEditor.cpp. The buttons themselves (icons, colours, clicks): PnordeFooter.inl.
// HOW IT WORKS   (v0.25.1: the groups are ordered by what you use most)
//
//   [MIDI OUT  HOST v][R]   [ KEYS (big) ]  [play][restart][WITH DAW]  [        ]  [SAVE][LOAD][DIR]  [< Q 16 >][*][?]   Designed by
//   [ moon  darkness   ]    [ EXPRESS    ]  [HOLD A KEY][STOP: RESET]  [GENERATE]  [OUT: STANDARD v]  [ THEME      v]    LДNTERNS
//
//   * Two rows of the height bh. The gaps inside a group are about a third of the gaps between the groups.
//   * KEYS is higher than one row, EXPRESS under it is lower. Without EXPRESS (no chords) KEYS takes both rows.
//   * In a narrow window (`stacked`) the four groups in the middle share the room, and the three switches of the playback
//     and DIR have no place (w = 0): the menu of the cog has them.
//   * withChannel (PNORDE MIDI CABLE is on): its channel stands between MIDI OUT and R. In a small window MIDI OUT gets narrower for it.
//   * withHppd (switched on in SETTINGS): HPPD stands under the zoom, and the theme becomes a small button under the cog.
// HOW TO CHANGE IT
//   `least` and `best` say how wide the four groups are, in the narrowest and in a roomy window.
// BE CAREFUL
//   tests/test_v0638_footer.cpp and test_v0708_layout.cpp check hundreds of window sizes: nothing may overlap.
// ============================================================================
#pragma once
#include <algorithm>
#include <cmath>
namespace PnordeFooterGeometry {
struct Rect { int x=0,y=0,w=0,h=0;
    int right()const noexcept{return x+w;}
    int bottom()const noexcept{return y+h;}
};
struct Layout {
    Rect midi,channel,refresh,dim;                      // where the notes go (channel: w = 0 without the cable), and how dark it is
    Rect keys,express;                                  // your keyboard
    Rect pause,reset,withDaw,holdKey,stop;              // playing
    Rect generate;
    Rect save,load,folder,output;                       // files, and how the notes leave
    Rect zoom,settings,help,theme,hppd,credit;
    bool stacked=false;
    int groupGap=12, rowGap=6;
};
inline int outerMargin(int w) noexcept
{ return std::clamp(static_cast<int>(std::lround(w*0.02f)),20,40); }
constexpr int zoomW=116, settingsW=36, utilityW=zoomW+5+settingsW, helpW=30;
constexpr int itemGap=5;
inline Layout compute(int w,int h,bool withHppd=false,bool withChannel=false) noexcept {
    Layout o;
    const int m=outerMargin(w);
    const int bh=std::clamp(static_cast<int>(h*0.030f),23,30);
    const int rowGap=std::clamp(static_cast<int>(std::lround(bh*0.25f)),5,8);
    const int G=std::clamp(static_cast<int>(std::lround(w*0.0125f)),10,24);
    o.groupGap=G; o.rowGap=rowGap;
    const int bandTop=static_cast<int>(h*0.920f)+2;
    const int bandBottom=h-std::clamp(static_cast<int>(std::lround(h*0.006f)),4,10);
    const int stackH=2*bh+rowGap;
    const int y1=bandTop+std::max(0,(bandBottom-bandTop-stackH)/2);
    const int y2=y1+bh+rowGap;

    // Left. The words "MIDI OUT" are drawn in the 44 px beside the selector.
    o.midi={m+46,y1,withChannel?std::clamp(w/13,88,120):120,bh};
    if(withChannel) o.channel={o.midi.right()+3,y1,48,bh};
    o.refresh={(withChannel?o.channel:o.midi).right()+(withChannel?3:itemGap),y1,32,bh};
    o.dim={o.midi.x,y2,o.refresh.right()-o.midi.x,bh};
    // Right: the credit.
    const int creditW=std::clamp(static_cast<int>(std::lround(w*0.15f)),130,240);
    o.credit={w-m-creditW,y1,creditW,stackH};

    // The middle: KEYS, playing, GENERATE, files. Then zoom, cog, "?".
    const int regionX=o.refresh.right()+G;
    const int regionW=std::max(0,o.credit.x-G-regionX);
    const int least[4]={106,184,70,104}, best[4]={176,226,98,140};
    int leastW=0,bestW=0;
    for(int i=0;i<4;++i) { leastW+=least[i]; bestW+=best[i]; }
    int room=regionW-4*G-utilityW-(itemGap+helpW);
    o.stacked=room<leastW;
    int g[4];
    if(!o.stacked)
    {
        const float t=std::min(1.0f,static_cast<float>(room-leastW)/static_cast<float>(bestW-leastW));
        for(int i=0;i<4;++i) g[i]=least[i]+static_cast<int>(std::floor(t*static_cast<float>(best[i]-least[i])));
    }
    else
    {
        room+=itemGap+helpW;                            // no "?" either
        const float share[4]={0.29f,0.20f,0.25f,0.26f};
        for(int i=0;i<4;++i) g[i]=std::max(36,static_cast<int>(std::floor(share[i]*static_cast<float>(std::min(room,leastW)))));
    }
    const int clusterW=g[0]+g[1]+g[2]+g[3]+4*G+utilityW+(o.stacked?0:itemGap+helpW);
    int x=regionX+std::max(0,(regionW-clusterW)/2);

    const int small=std::clamp(static_cast<int>(std::lround(stackH*0.36f)),18,24);
    o.keys={x,y1,g[0],stackH-small-4};
    o.express={x,y1+stackH-small,g[0],small};
    x+=g[0]+G;
    if(!o.stacked)
    {
        const int play=g[1]*27/100, again=g[1]*17/100, half=(g[1]-itemGap)/2;
        o.pause={x,y1,play,bh};
        o.reset={o.pause.right()+itemGap,y1,again,bh};
        o.withDaw={o.reset.right()+itemGap,y1,x+g[1]-o.reset.right()-itemGap,bh};
        o.holdKey={x,y2,half,bh};
        o.stop={o.holdKey.right()+itemGap,y2,x+g[1]-o.holdKey.right()-itemGap,bh};
    }
    else { o.pause={x,y1,g[1],bh}; o.reset={x,y2,g[1],bh}; }
    x+=g[1]+G;
    o.generate={x,y1,g[2],stackH};
    x+=g[2]+G;
    if(!o.stacked)
    {
        const int third=(g[3]-2*3)/3;
        o.save={x,y1,third,bh};
        o.load={o.save.right()+3,y1,third,bh};
        o.folder={o.load.right()+3,y1,x+g[3]-o.load.right()-3,bh};
    }
    else
    {
        o.save={x,y1,(g[3]-3)/2,bh};
        o.load={o.save.right()+3,y1,x+g[3]-o.save.right()-3,bh};
    }
    o.output={x,y2,g[3],bh};
    const int ux=x+g[3]+G;
    o.zoom={ux,y1,zoomW,bh};
    o.settings={o.zoom.right()+itemGap,y1,settingsW,bh};
    if(!o.stacked) o.help={o.settings.right()+itemGap,y1,helpW,bh};
    if(withHppd) { o.hppd={ux,y2,zoomW,bh}; o.theme={o.settings.x,y2,settingsW,bh}; }
    else o.theme={ux,y2,utilityW,bh};
    return o;
}
}
