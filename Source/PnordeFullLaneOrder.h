// ============================================================================
// PnordeFullLaneOrder.h - the order of the lanes on the screen
// ============================================================================
// WHAT IT DOES
//   Which lane is shown in which row, and moving one before or after another.
// WHO USES IT
//   PluginEditor.cpp (dragging a lane), PluginProcessor.cpp (saving the order).
// BE CAREFUL
//   Only the picture changes. A lane keeps its number for ever: songs and the DAW know it by that number. SEQ is always first.
// ============================================================================
#pragma once
#include <array>
#include <cstddef>
namespace PnordeFullLaneOrder
{
template <std::size_t N> using Rows = std::array<int, N>;
template <std::size_t N> constexpr Rows<N> defaults() noexcept
{
    Rows<N> rows{};
    for (int i=0; i<static_cast<int>(N); ++i) rows[static_cast<size_t>(i)]=i;
    return rows;
}
template <std::size_t N> bool valid(const Rows<N>& a) noexcept
{
    if (a[0]!=0) return false;
    std::array<bool,N> seen{};
    for (const auto r : a)
    {
        if (r<0 || r>=static_cast<int>(N) || seen[static_cast<size_t>(r)]) return false;
        seen[static_cast<size_t>(r)] = true;
    }
    return true;
}
template <std::size_t N> bool moveBefore(Rows<N>& rows,int source,int target) noexcept
{
    if (!valid(rows) || source<=0 || target<=0 || source>=static_cast<int>(N) || target>=static_cast<int>(N) || source==target) return false;
    int sourcePos=-1, targetPos=-1;
    for (int i=0;i<static_cast<int>(N);++i) {if(rows[i]==source)sourcePos=i;if(rows[i]==target)targetPos=i;}
    if(sourcePos<0 || targetPos<0) return false;
    for (int i=sourcePos;i<static_cast<int>(N)-1;++i) rows[i]=rows[i+1];
    int insertion=0;
    while(insertion<static_cast<int>(N)-1 && rows[insertion]!=target) ++insertion;
    for(int i=static_cast<int>(N)-1;i>insertion;--i)rows[i]=rows[i-1];
    rows[insertion]=source;
    return true;
}
template <std::size_t N> bool moveAfter(Rows<N>& rows,int source,int preceding) noexcept
{
    if (!valid(rows) || source<=0 || preceding<0 || preceding>=static_cast<int>(N) || source>=static_cast<int>(N) || source==preceding) return false;
    int sourcePos=-1;
    for(int i=0;i<static_cast<int>(N);++i)if(rows[i]==source) sourcePos=i;
    for(int i=sourcePos;i<static_cast<int>(N)-1;++i) rows[i]=rows[i+1];
    int pos=0;
    while(pos<static_cast<int>(N)-1 && rows[pos]!=preceding) ++pos;
    const int insertion=pos+1;
    for(int i=static_cast<int>(N)-1;i>insertion;--i) rows[i]=rows[i-1];
    rows[insertion]=source;
    return valid(rows);
}
}
