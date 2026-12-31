// old_mac_drawing.h - only for PnordeSpeedOldMac: switches the new way off in which a Mac shows the window (CMakeLists.txt).
// It is included before everything else, because JUCE's own files have to see it, too.
#undef JUCE_COREGRAPHICS_RENDER_WITH_MULTIPLE_PAINT_CALLS
#define JUCE_COREGRAPHICS_RENDER_WITH_MULTIPLE_PAINT_CALLS 0
