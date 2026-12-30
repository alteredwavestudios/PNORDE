// ============================================================================
// MessagePump.h - lets a test wait while the window goes on living (Windows, Mac and Linux)
// ============================================================================
// WHAT IT DOES
//   Timers and "do this later" only work when somebody hands out the messages of the computer. In a DAW the DAW does that.
//   In a test nobody does, so pump(50) does it for 50 milliseconds.
// WHO USES IT
//   WindowRig.h and test_v1100_window.cpp.
// BE CAREFUL
//   <windows.h> takes simple words like "small" for itself. That is why it is taken back at the end.
// ============================================================================
#pragma once
#if defined(_WIN32)
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
 #undef small
#elif defined(__APPLE__)
// The two things from Apple's CoreFoundation, written down by hand: its header has a "Point" and a "Size" of its own, JUCE has them, too.
extern "C" { extern const struct __CFString* const kCFRunLoopDefaultMode; int CFRunLoopRunInMode(const struct __CFString* mode, double seconds, unsigned char stopAfterOne); }
#else
namespace juce::detail { bool dispatchNextMessageOnSystemQueue(bool returnIfNoPendingMessages); }      // JUCE's own way on Linux (juce_Messaging_linux.cpp)
#endif

namespace
{
void pump(int ms)
{
    const auto end = juce::Time::getMillisecondCounter() + static_cast<juce::uint32>(ms);
    while (juce::Time::getMillisecondCounter() < end)
    {
       #if defined(_WIN32)
        MSG m;
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); }
        Sleep(4);
       #elif defined(__APPLE__)
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.004, false);
       #else
        while (juce::detail::dispatchNextMessageOnSystemQueue(true)) {}
        juce::Thread::sleep(4);
       #endif
    }
}
}
