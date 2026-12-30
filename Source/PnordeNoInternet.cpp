// ============================================================================
// PnordeNoInternet.cpp - v0.17.0 PNORDE cannot go online
// ============================================================================
// WHAT IT DOES
//   PNORDE never uses the internet. But JUCE, the framework it is built with, contains code that could:
//   web addresses (Windows' WININET.dll) and sockets (WS2_32.dll). Until v0.16.0 that unused code was
//   part of the plug-in, and Windows loaded both libraries together with it.
//   This file gives every one of those functions a dead end. JUCE's code finds these instead of the real
//   ones, so the finished plug-in does not contain the two libraries any more. Whatever would try to
//   go online gets the answer "failed", as if the computer had no network at all.
//
// WHO USES IT
//   only the linker. A name like `__imp_socket` is what a compiled program calls the function
//   `socket` of a Windows library. The linker takes the first one it finds, and ours comes first.
//
// HOW TO CHANGE IT
//   Windows: a newer JUCE may use one more function. Then Build-And-Test.ps1 stops with "NETWORK LIBRARY FOUND".
//   Look for its name with:   dumpbin -imports "PNORDE - Dream Sequencer.vst3"
//   and add one line at the end of this file.
//
// BE CAREFUL
//   Never add a real network function to PNORDE. Fonts, presets, help and lessons are all inside the
//   plug-in. Web addresses in the About page are text to copy, not links.
// Words and the big picture: docs/SOURCE_GUIDE.md
// ============================================================================

#ifdef _WIN32
#include <cstdint>

namespace
{
// All functions of 64-bit Windows are called in the same way, so one dead end fits any of them.
std::intptr_t nothing() noexcept { return 0; }                   // "no connection", "no", "false"
std::intptr_t failed() noexcept { return -1; }                   // SOCKET_ERROR, INVALID_SOCKET, INADDR_NONE
std::intptr_t notAllowed() noexcept { return 10013; }            // WSAEACCES: access denied
const char* noText() noexcept { return ""; }
// Only arithmetic: the byte order of numbers.
std::uint16_t turn16(std::uint16_t v) noexcept { return static_cast<std::uint16_t>((v << 8) | (v >> 8)); }
std::uint32_t turn32(std::uint32_t v) noexcept { return (v << 24) | ((v & 0xFF00u) << 8) | ((v >> 8) & 0xFF00u) | (v >> 24); }
}

// `extern` makes a constant visible to the linker.
#define PNORDE_DEAD_END(name, answer) extern "C" { extern const void* const __imp_##name; const void* const __imp_##name = reinterpret_cast<const void*>(&answer); }

// Web addresses (WININET.dll)
PNORDE_DEAD_END(InternetOpenW, nothing)
PNORDE_DEAD_END(InternetOpenA, nothing)
PNORDE_DEAD_END(InternetOpenUrlW, nothing)
PNORDE_DEAD_END(InternetOpenUrlA, nothing)
PNORDE_DEAD_END(InternetConnectW, nothing)
PNORDE_DEAD_END(InternetConnectA, nothing)
PNORDE_DEAD_END(InternetCrackUrlW, nothing)
PNORDE_DEAD_END(InternetCrackUrlA, nothing)
PNORDE_DEAD_END(InternetReadFile, nothing)
PNORDE_DEAD_END(InternetWriteFile, nothing)
PNORDE_DEAD_END(InternetSetFilePointer, failed)
PNORDE_DEAD_END(InternetSetOptionW, nothing)
PNORDE_DEAD_END(InternetSetOptionA, nothing)
PNORDE_DEAD_END(InternetQueryOptionW, nothing)
PNORDE_DEAD_END(InternetCloseHandle, nothing)
PNORDE_DEAD_END(InternetGetLastResponseInfoW, nothing)
PNORDE_DEAD_END(InternetGetConnectedState, nothing)
PNORDE_DEAD_END(HttpOpenRequestW, nothing)
PNORDE_DEAD_END(HttpOpenRequestA, nothing)
PNORDE_DEAD_END(HttpSendRequestW, nothing)
PNORDE_DEAD_END(HttpSendRequestExW, nothing)
PNORDE_DEAD_END(HttpSendRequestExA, nothing)
PNORDE_DEAD_END(HttpEndRequestW, nothing)
PNORDE_DEAD_END(HttpEndRequestA, nothing)
PNORDE_DEAD_END(HttpQueryInfoW, nothing)
PNORDE_DEAD_END(HttpQueryInfoA, nothing)
PNORDE_DEAD_END(FtpOpenFileW, nothing)
PNORDE_DEAD_END(FtpOpenFileA, nothing)

// Sockets (WS2_32.dll)
PNORDE_DEAD_END(WSAStartup, notAllowed)
PNORDE_DEAD_END(WSACleanup, failed)
PNORDE_DEAD_END(WSAGetLastError, notAllowed)
PNORDE_DEAD_END(WSASetLastError, nothing)
PNORDE_DEAD_END(WSAIoctl, failed)
PNORDE_DEAD_END(__WSAFDIsSet, nothing)
PNORDE_DEAD_END(socket, failed)
PNORDE_DEAD_END(accept, failed)
PNORDE_DEAD_END(bind, failed)
PNORDE_DEAD_END(closesocket, failed)
PNORDE_DEAD_END(connect, failed)
PNORDE_DEAD_END(getpeername, failed)
PNORDE_DEAD_END(getsockname, failed)
PNORDE_DEAD_END(getsockopt, failed)
PNORDE_DEAD_END(setsockopt, failed)
PNORDE_DEAD_END(ioctlsocket, failed)
PNORDE_DEAD_END(listen, failed)
PNORDE_DEAD_END(recv, failed)
PNORDE_DEAD_END(recvfrom, failed)
PNORDE_DEAD_END(select, failed)
PNORDE_DEAD_END(send, failed)
PNORDE_DEAD_END(sendto, failed)
PNORDE_DEAD_END(shutdown, failed)
PNORDE_DEAD_END(gethostbyname, nothing)
PNORDE_DEAD_END(gethostbyaddr, nothing)
PNORDE_DEAD_END(gethostname, failed)
PNORDE_DEAD_END(getaddrinfo, notAllowed)
PNORDE_DEAD_END(freeaddrinfo, nothing)
PNORDE_DEAD_END(getnameinfo, notAllowed)
PNORDE_DEAD_END(inet_addr, failed)
PNORDE_DEAD_END(inet_ntoa, noText)
PNORDE_DEAD_END(inet_pton, failed)
PNORDE_DEAD_END(inet_ntop, nothing)
PNORDE_DEAD_END(htons, turn16)
PNORDE_DEAD_END(ntohs, turn16)
PNORDE_DEAD_END(htonl, turn32)
PNORDE_DEAD_END(ntohl, turn32)
// This one is also called by its plain name.
extern "C" std::intptr_t __WSAFDIsSet() { return 0; }
#else
#include <cerrno>
// Linux and Mac: every connection begins with `socket`, so one dead end is enough. "hidden" = only for PNORDE itself; the
// sound system and the DAW keep the real one. (On a Mac the web code belongs to macOS, not to PNORDE. Nothing here calls it.)
extern "C" __attribute__((visibility("hidden"))) int socket(int, int, int) { errno = EACCES; return -1; }      // access denied
#endif
