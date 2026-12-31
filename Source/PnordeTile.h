// ============================================================================
// PnordeTile.h - v1.0.0 a finished piece of the page, on its way to the screen
// ============================================================================
// WHAT IT DOES
//   make() gives an empty picture for a finished piece of the page. On Windows and Linux it is one of JUCE's usual pictures.
//   On a Mac JUCE would copy such a picture each time before it is shown. So there it is one that the Mac reads directly.
// WHO USES IT
//   PnordeOnePass.h for the finished page, and PnordeLayers.h for the one of TOASTER.
// HOW IT WORKS
//   The part for the Mac is in PnordeTile.cpp. It needs Apple's headers, and they bring many short names (Point, Size ...)
//   that must not get mixed up with ours.
// ============================================================================
#pragma once
#include <juce_graphics/juce_graphics.h>

namespace PnordeTile
{
// type: the kind of picture that is shown fastest here.
#if JUCE_MAC
juce::Image make(int w, int h, const juce::ImageType& type);
#else
inline juce::Image make(int w, int h, const juce::ImageType& type)
{
    juce::Image picture(juce::Image::ARGB, w, h, false, type);
    picture.setBackupEnabled(false);
    return picture;
}
#endif
}
