// ============================================================================
// MessagePump.h - lets a test wait while the window goes on living (Windows, Mac and Linux)
// ============================================================================
// WHAT IT DOES
//   Timers and "do this later" only work when somebody hands out the messages of the computer. In a DAW the DAW does that.
//   In a test nobody does, so pump(50) does it for 50 milliseconds.
// WHO USES IT
//   WindowRig.h and test_v1100_window.cpp.
// BE CAREFUL
//   A Mac hands out only four messages at a time, and the Macs of GitHub are slow. So there pump(50) does not look at the clock: it
//   waits for a timer of its own (every timer that was due earlier has had its turn by then) and for all messages sent until then.
//   PNORDE's windows count 30 beats a second ("12 beats of calm"). So it waits for that many beats, too, however slow they come.
//   <windows.h> takes simple words like "small" for itself. That is why it is taken back at the end.
// ============================================================================
#pragma once
#include <memory>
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
#if defined(__APPLE__)
struct PumpEnd final : juce::Timer { int left = 1; bool reached = false; void timerCallback() override { if (--left <= 0) { stopTimer(); reached = true; } } };
void pump(int ms)
{
    const auto giveUp = juce::Time::getMillisecondCounter() + static_cast<juce::uint32>(ms) + 20000u;      // never wait for ever
    const auto until = [&](const bool& done) { while (!done && juce::Time::getMillisecondCounter() < giveUp) CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.004, false); };
    PumpEnd end, beats; end.startTimer(juce::jmax(1, ms)); beats.left = ms / 33; beats.reached = beats.left < 1; if (!beats.reached) beats.startTimer(33);
    until(end.reached); until(beats.reached);
    const auto last = std::make_shared<bool>(false); juce::MessageManager::callAsync([last] { *last = true; }); until(*last);
}
#else
void pump(int ms)
{
    const auto end = juce::Time::getMillisecondCounter() + static_cast<juce::uint32>(ms);
    while (juce::Time::getMillisecondCounter() < end)
    {
       #if defined(_WIN32)
        MSG m;
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); }
        Sleep(4);
       #else
        while (juce::detail::dispatchNextMessageOnSystemQueue(true)) {}
        juce::Thread::sleep(4);
       #endif
    }
}
#endif
}
