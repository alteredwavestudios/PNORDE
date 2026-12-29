// ============================================================================
// PnordeShutdownTrace.h - a small diary, for finding out why a DAW hangs while it closes (v0.8.1)
// ============================================================================
// WHAT IT DOES
// PNORDE shutdown trace (v0.8.1).
//
// Plain English: when a DAW closes PNORDE, several things happen in order -
// the window closes, the audio stops, the plug-in is deleted, and finally
// Windows unloads the plug-in file. If the DAW ever freezes while quitting,
// this tiny log shows the last step PNORDE finished, so we know where to look.
//
// The log is one short text file:
//     %TEMP%\PNORDE_shutdown.log        (the previous one: PNORDE_shutdown.old.log)
// v0.8.2: each line starts with the real clock time, e.g. 07:52:34.199, so it
// lines up with Ableton's own log (...\Ableton\Live x\Preferences\Log.txt).
// Older sessions are kept (the file rolls over at 256 KB), and the slow parts
// of PNORDE - saving / loading its state, starting / stopping audio - are
// logged with how long they took. Never written from the audio thread; at most
// 400 lines per session, so it costs nothing.
// Plain C file calls are used on purpose: they are safe even in the very last
// moment when Windows is unloading the plug-in, when JUCE is already gone.
//
// WHO USES IT
//   PluginProcessor.cpp and PluginEditor.cpp leave a line at every step of opening, saving and closing.
// BE CAREFUL
//   No song names, no paths, nothing private. The file stays on this computer. Only on Windows: on a Mac and on Linux it does nothing.
// ============================================================================
#pragma once
#include <cstdio>
#include <ctime>
#if defined(_WIN32)
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #include <windows.h>
 #include <cwchar>
#endif

namespace PnordeShutdownTrace
{
inline int& linesThisSession() { static int lines = 0; return lines; }

// Writes one line. The file is opened and closed each time, so the last line is there even after a crash.
inline void note(const char* step, bool startNewLog = false)
{
#if defined(_WIN32)
    if (!startNewLog && ++linesThisSession() > 400) return;
    wchar_t dir[MAX_PATH] {};
    const DWORD n = GetTempPathW(MAX_PATH, dir);
    if (n == 0 || n > MAX_PATH - 40) return;
    wchar_t path[MAX_PATH] {};
    std::swprintf(path, MAX_PATH, L"%lsPNORDE_shutdown.log", dir);
    if (startNewLog)
    {   // keep history, but roll over to .old.log once it gets big
        WIN32_FILE_ATTRIBUTE_DATA info {};
        if (GetFileAttributesExW(path, GetFileExInfoStandard, &info) && info.nFileSizeLow > 256u * 1024u)
        {
            wchar_t old[MAX_PATH] {};
            std::swprintf(old, MAX_PATH, L"%lsPNORDE_shutdown.old.log", dir);
            MoveFileExW(path, old, MOVEFILE_REPLACE_EXISTING);
        }
    }
    FILE* f = nullptr;
    if (_wfopen_s(&f, path, L"a") != 0 || f == nullptr) return;
    SYSTEMTIME t {};
    GetLocalTime(&t);
    if (startNewLog) std::fprintf(f, "\n");
    std::fprintf(f, "%04u-%02u-%02u %02u:%02u:%02u.%03u  pid %5lu  tid %5lu  %s\n",
                 t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, t.wMilliseconds,
                 static_cast<unsigned long>(GetCurrentProcessId()),
                 static_cast<unsigned long>(GetCurrentThreadId()), step);
    std::fclose(f);
#else
    (void) step; (void) startNewLog;
#endif
}

// Logs "<step> took N ms" when it goes out of scope.
struct Timed
{
    explicit Timed(const char* stepName) : step(stepName)
    {
#if defined(_WIN32)
        QueryPerformanceCounter(&start);
#endif
    }
    ~Timed()
    {
#if defined(_WIN32)
        LARGE_INTEGER end {}, freq {};
        QueryPerformanceCounter(&end);
        QueryPerformanceFrequency(&freq);
        const double ms = 1000.0 * static_cast<double>(end.QuadPart - start.QuadPart) / static_cast<double>(freq.QuadPart);
        char line[160] {};
        std::snprintf(line, sizeof(line), "%s took %.1f ms", step, ms);
        note(line);
#endif
    }
    const char* step;
#if defined(_WIN32)
    LARGE_INTEGER start {};
#endif
};

// One of these lives for as long as the plug-in file is loaded. Its
// destructor runs as Windows unloads the file: the very last thing we log.
struct ModuleMarker
{
    ModuleMarker() { note("plug-in file loaded", true); }
    ~ModuleMarker() { note("plug-in file unloaded (clean exit)"); }
};
}
