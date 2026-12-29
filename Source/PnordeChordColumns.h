// ============================================================================
// PnordeChordColumns.h - the columns of the chord window, in the order you like (v0.7.5)
// ============================================================================
// WHAT IT DOES
//   TYPE, ROOT, VOICING, EXTENSIONS, BASS: which one stands where, moving one, and how wide each one is.
// WHO USES IT
//   The chord window in PluginEditor.cpp. The order is a setting of this computer, not of the song.
// BE CAREFUL
//   The numbers in enum Kind are saved in the settings.
// ============================================================================
#pragma once
#include <array>
#include <cstddef>
#include <algorithm>
namespace PnordeChordColumns {
constexpr int count=5;
enum Kind { Type=0,Root=1,Voicing=2,Extensions=3,Bass=4 };
using Order=std::array<int,count>;
constexpr Order defaults {{Type,Root,Voicing,Extensions,Bass}};
inline bool valid(const Order& order) noexcept {
    std::array<bool,count> seen {};
    for(int id:order) {
        if(id<0||id>=count||seen[size_t(id)])return false;
        seen[size_t(id)]=true;
    }
    return true;
}
inline bool move(Order& order,int from,int to) noexcept {
    if(!valid(order)||from<0||from>=count||to<0||to>=count||from==to)return false;
    const int id=order[size_t(from)];
    if(from<to)for(int p=from;p<to;++p)order[size_t(p)]=order[size_t(p+1)];
    else for(int p=from;p>to;--p)order[size_t(p)]=order[size_t(p-1)];
    order[size_t(to)]=id;return true;
}
inline int widthWeight(int id) noexcept {
    return id==Type?110:id==Voicing?120:id==Extensions?95:0;
}
}
