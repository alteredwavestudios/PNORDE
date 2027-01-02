// ============================================================================
// PnordeInstallCore.h - what the double-click installer does with files (v0.19.0, three parts since v1.0.0)
// ============================================================================
// WHAT IT DOES
//   PNORDE has up to three parts: the VST3 plug-in, the program (no DAW needed) and the LV2 plug-in (only when wanted).
//   install()   1. checks that everything it brought along is complete (SHA-256)
//               2. keeps a copy of the VST3 you have now, in Documents\PNORDE-Backups, and compares it
//               3. writes every new part beside the old one, under another name, and reads it back
//               4. changes the names. That takes a moment, and until then the old PNORDE works as before
//   remove()    takes PNORDE away again. Your songs, presets, settings and backups stay.
// WHO USES IT
//   PnordeSetup.cpp (the window with the buttons) and tests/test_v1900_installer.cpp.
// HOW IT WORKS
//   All places are in `Places`, so the test can use a folder of its own. Every part has two helper names beside it:
//   "....pnorde-new" while it is written, "....pnorde-old" while the names change. All parts change together: when one
//   of them fails, all go back, and the answer says in plain words what happened.
// HOW TO CHANGE IT
//   Another part: a place in `Places`, a line in `parts()`, and its files in PnordeSetup.cpp.
// BE CAREFUL
//   Never delete the old PNORDE before the new one is complete. Never touch another plug-in: only the places in
//   `Places` and the two names made from each are ever changed. Windows only, no JUCE.
// ============================================================================
#pragma once
#ifndef NOMINMAX
 #define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string>
#include <system_error>
#include <utility>
#include <vector>
#pragma comment(lib, "bcrypt.lib")

namespace PnordeInstall
{
namespace fs = std::filesystem;
struct Places
{
    fs::path plugin;               // ...\Common Files\VST3\PNORDE - Dream Sequencer.vst3
    fs::path backups;              // ...\Documents\PNORDE-Backups
    fs::path program;              // ...\Program Files\Altered Wave Studios\PNORDE (the program, the uninstaller and the licences)
    fs::path lv2;                  // ...\Common Files\LV2\PNORDE - Dream Sequencer.lv2
    fs::path app() const { return program.empty() ? fs::path() : program / L"PNORDE - Dream Sequencer.exe"; }
};
struct Piece { const void* data = nullptr; size_t size = 0; };
// One file of a part. `inside`: where it lies in the folder of the part; empty when the part is just this file.
struct File { fs::path inside; Piece piece; std::string sha256; };       // sha256: 64 letters, or empty for small text files
// What the installer brings along.
struct Payload
{
    Piece binary, info, notices;
    std::string sha256;            // of `binary`, 64 letters
    std::wstring version;          // "0.19.0"
    std::vector<File> app, lv2;    // v1.0.0: the program; the LV2 plug-in, empty when it is not wanted
    std::vector<File> port;        // PNORDE MIDI CABLE: the files of its MIDI port. They lie beside the plug-in, the LV2 and the program. May be empty
};
struct Result { bool ok = false; std::wstring text; fs::path backup; };

inline fs::path binaryIn(const fs::path& bundle) { return bundle / L"Contents" / L"x86_64-win" / L"PNORDE - Dream Sequencer.vst3"; }
inline fs::path infoIn(const fs::path& bundle) { return bundle / L"Contents" / L"Resources" / L"moduleinfo.json"; }
inline fs::path libraryIn(const fs::path& bundle) { return bundle / L"PNORDE - Dream Sequencer.dll"; }        // of the LV2
// The files of the PNORDE MIDI CABLE port (midicable/CMakeLists.txt). Microsoft's DLL needs the .pri.
constexpr const wchar_t* portFiles[] { L"PnordeMidiCable.dll", L"Windows.Devices.Midi2.dll", L"Windows.Devices.Midi2.pri" };
// Does this computer get file number i of them? Microsoft's two are a preview: only for Windows 11 25H2 (build 26200) and newer, and only until
// Windows has its own.
inline bool portFileIsFor(size_t i, unsigned long build, bool windowsHasIt) { return build >= 26200 && (i == 0 || !windowsHasIt); }
inline fs::path beside(const fs::path& plugin, const wchar_t* end) { auto p = plugin; p += end; return p; }
inline fs::path freshOf(const fs::path& place) { return beside(place, L".pnorde-new"); }
inline fs::path oldOf(const fs::path& place) { return beside(place, L".pnorde-old"); }

// The fingerprint of some bytes. Two files with the same fingerprint are the same file.
inline std::string sha256(const void* data, size_t size)
{
    unsigned char hash[32] {};
    if (BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, static_cast<PUCHAR>(const_cast<void*>(data)), static_cast<ULONG>(size), hash, 32) != 0) return {};
    static const char* digits = "0123456789ABCDEF";
    std::string text;
    for (const auto b : hash) { text += digits[b >> 4]; text += digits[b & 15]; }
    return text;
}
// Reads a whole file. False: it is not there, or it cannot be read.
inline bool read(const fs::path& file, std::vector<char>& data)
{
    std::ifstream in(file, std::ios::binary | std::ios::ate);
    if (!in) return false;
    data.resize(static_cast<size_t>(in.tellg()));
    in.seekg(0);
    return data.empty() || static_cast<bool>(in.read(data.data(), static_cast<std::streamsize>(data.size())));
}
// Does this file hold exactly these bytes?
inline bool same(const fs::path& file, const Piece& piece)
{
    std::vector<char> data;
    return read(file, data) && data.size() == piece.size && (piece.size == 0 || std::memcmp(data.data(), piece.data, piece.size) == 0);
}
// Writes a file and reads it back.
inline bool put(const fs::path& file, const Piece& piece)
{
    std::error_code e;
    fs::create_directories(file.parent_path(), e);
    {
        std::ofstream out(file, std::ios::binary | std::ios::trunc);
        if (!out || !out.write(static_cast<const char*>(piece.data), static_cast<std::streamsize>(piece.size))) return false;
        out.flush();
        if (!out) return false;
    }
    return same(file, piece);
}
// Is every file of one folder in the other, with the same content? (Also for a single file.)
inline bool sameTree(const fs::path& a, const fs::path& b)
{
    std::error_code e;
    if (fs::is_regular_file(a, e)) { std::vector<char> x, y; return fs::is_regular_file(b, e) && read(a, x) && read(b, y) && x == y; }
    if (!fs::is_directory(a, e) || !fs::is_directory(b, e)) return false;
    for (fs::recursive_directory_iterator i(a, e), end; !e && i != end; i.increment(e))
    {
        const auto other = b / fs::relative(i->path(), a);
        if (i->is_directory()) { if (!fs::is_directory(other)) return false; continue; }
        std::vector<char> x, y;
        if (!read(i->path(), x) || !read(other, y) || x != y) return false;
    }
    return !e;
}
// Deletes a file or a folder, read-only files too. False: something is still there.
inline bool erase(const fs::path& what)
{
    std::error_code e;
    if (!fs::exists(fs::symlink_status(what, e))) return true;
    if (!fs::is_symlink(fs::symlink_status(what, e)) && fs::is_directory(what, e))
        for (fs::recursive_directory_iterator i(what, e), end; !e && i != end; i.increment(e)) { std::error_code ignored; fs::permissions(i->path(), fs::perms::owner_write, fs::perm_options::add, ignored); }
    else { std::error_code ignored; fs::permissions(what, fs::perms::owner_write, fs::perm_options::add, ignored); }
    fs::remove_all(what, e);
    return !fs::exists(fs::symlink_status(what, e));
}
inline bool renamed(const fs::path& from, const fs::path& to) { std::error_code e; fs::rename(from, to, e); return !e; }
// Is there a whole part at this place? (The program is one file. Very old VST3 versions were one single file, too.)
inline bool complete(const fs::path& bundle) { std::error_code e; return fs::is_regular_file(bundle, e) || fs::is_regular_file(binaryIn(bundle), e) || fs::is_regular_file(libraryIn(bundle), e); }
// Deletes a part that is no longer needed. If a program still has its file open, the file gets another
// name first: a DAW looks into every folder, and must not find a second PNORDE there.
inline bool discard(const fs::path& bundle)
{
    std::error_code e;
    if (fs::exists(binaryIn(bundle), e)) renamed(binaryIn(bundle), bundle / L"Contents" / L"x86_64-win" / L"old.bin");
    if (fs::exists(libraryIn(bundle), e)) { renamed(libraryIn(bundle), bundle / L"old.bin"); fs::remove(bundle / L"manifest.ttl", e); }
    return erase(bundle);
}
// Date and time for the name of a backup.
inline std::wstring stamp()
{
    SYSTEMTIME t; GetLocalTime(&t);
    wchar_t text[32]; swprintf_s(text, L"%04d%02d%02d_%02d%02d%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    return text;
}
// Every place where a part of PNORDE can be on this computer.
inline std::vector<fs::path> placesOf(const Places& at)
{
    std::vector<fs::path> all;
    for (const auto& place : { at.plugin, at.app(), at.lv2 }) if (!place.empty()) all.push_back(place);
    return all;
}
// Was the computer switched off in the middle of an installation? Then the old part comes back first.
inline void tidyUp(const fs::path& place)
{
    std::error_code e;
    const auto old = oldOf(place);
    if (!fs::exists(place, e) && complete(old)) renamed(old, place);
    discard(freshOf(place));
    if (fs::exists(place, e) || !complete(old)) discard(old);
}
inline void tidyUp(const Places& at) { for (const auto& place : placesOf(at)) tidyUp(place); }

// One part on its way to its place. No files: it is not wanted, and one that is there goes away.
struct Part { fs::path place; std::vector<File> files; bool had = false, away = false; };
inline std::vector<Part> parts(const Payload& load, const Places& at)
{
    std::vector<Part> all;
    all.push_back({ at.plugin, { { fs::path(L"Contents") / L"x86_64-win" / L"PNORDE - Dream Sequencer.vst3", load.binary, load.sha256 },
                                 { fs::path(L"Contents") / L"Resources" / L"moduleinfo.json", load.info, {} } } });
    for (const auto& f : load.port) all.front().files.push_back({ fs::path(L"Contents") / L"x86_64-win" / f.inside, f.piece, f.sha256 });
    if (!at.app().empty()) all.push_back({ at.app(), load.app });
    if (!at.lv2.empty()) all.push_back({ at.lv2, load.lv2 });
    if (!at.lv2.empty() && !load.lv2.empty()) for (const auto& f : load.port) all.back().files.push_back(f);
    return all;
}
inline fs::path fileIn(const fs::path& place, const File& f) { return f.inside.empty() ? place : place / f.inside; }

inline Result install(const Payload& load, const Places& at)
{
    const auto failed = [](std::wstring why) { return Result { false, std::move(why), {} }; };
    const std::wstring inUse = L"PNORDE is still in use. Please close PNORDE, Ableton Live and every other music program, then try again. Nothing was changed.";
    std::error_code e;
    auto all = parts(load, at);

    // 1. Is everything complete that came along? Files with a fingerprint are checked with it.
    bool whole = load.binary.size >= 1000 && load.sha256.size() == 64;
    for (const auto& part : all) for (const auto& f : part.files) if (!f.sha256.empty() && sha256(f.piece.data, f.piece.size) != f.sha256) whole = false;
    if (!whole) return failed(L"This installer is damaged. Please copy or download it again. Nothing was changed.");
    tidyUp(at);

    // 2. A copy of the plug-in you have now.
    Result done;
    for (auto& part : all) part.had = fs::exists(part.place, e);
    if (all.front().had)
    {
        fs::create_directories(at.backups, e);
        auto copy = at.backups / (L"PNORDE_before_v" + load.version + L"_" + stamp() + L".vst3");
        for (int n = 2; fs::exists(copy, e) && n < 1000; ++n) copy = at.backups / (L"PNORDE_before_v" + load.version + L"_" + stamp() + L"_" + std::to_wstring(n) + L".vst3");
        fs::copy(at.plugin, copy, fs::copy_options::recursive, e);
        if (e || !sameTree(at.plugin, copy)) { erase(copy); return failed(L"The PNORDE you have now could not be backed up to\n" + at.backups.wstring() + L"\n\nNothing was changed."); }
        done.backup = copy;
    }

    // 3. The new parts, beside the old ones.
    for (const auto& part : all) for (const auto& f : part.files)
        if (!put(fileIn(freshOf(part.place), f), f.piece))
        {
            for (const auto& other : all) erase(freshOf(other.place));
            return failed(L"The new PNORDE could not be written to\n" + part.place.parent_path().wstring() + L"\n\nIs the disk full? Nothing was changed.");
        }

    // 4. The names change. takeBack() puts every part back that was already moved.
    const auto takeBack = [&]
    {
        bool good = true;
        for (auto& part : all)
        {
            if (part.away || !part.had) { if (!part.files.empty()) good = erase(part.place) && good; }
            if (part.away) good = renamed(oldOf(part.place), part.place) && good;
            erase(freshOf(part.place));
        }
        return good;
    };
    for (auto& part : all)
        if (part.had)
        {
            part.away = renamed(part.place, oldOf(part.place));
            if (!part.away) return takeBack() ? failed(inUse) : failed(L"The old PNORDE could not be put back. Your copy of it is here:\n" + done.backup.wstring());
        }
    for (const auto& part : all)
    {
        if (part.files.empty()) continue;
        bool good = renamed(freshOf(part.place), part.place);
        for (const auto& f : part.files) good = good && same(fileIn(part.place, f), f.piece);
        if (good) continue;
        const bool had = all.front().had, back = takeBack();
        return failed(back ? had ? L"The new PNORDE could not be put in its place. The one you had is back." : L"PNORDE could not be put in its place. Nothing was changed."
                           : L"The new PNORDE could not be put in its place, and the old one could not be put back. Your copy of it is here:\n" + done.backup.wstring());
    }

    for (const auto& part : all) discard(oldOf(part.place));             // if a file of it is still open, tidyUp() takes it away next time
    if (!at.program.empty() && load.notices.size > 0) put(at.program / L"Licences.txt", load.notices);
    if (!at.program.empty()) erase(at.program / L"Third party notices.txt");     // its name before v1.0.0
    done.ok = true;
    done.text = L"PNORDE " + load.version + L" is installed.";
    if (!at.program.empty() && !load.app.empty())
    {
        // One that this computer should not have (any more) goes. In the VST3 and the LV2 that happens by itself: those folders are new.
        for (const auto* name : portFiles)
        {
            bool wanted = false;
            for (const auto& f : load.port) wanted = wanted || f.inside == name;
            if (!wanted) erase(at.program / name);
        }
        for (const auto& f : load.port)
            if (!same(at.program / f.inside, f.piece) && !put(at.program / f.inside, f.piece)) { done.text += L"\n\nOnly the PNORDE MIDI CABLE in the PNORDE program is not ready: " + f.inside.wstring() + L" could not be written. Restart the computer and install once more."; break; }
    }
    return done;
}
// Takes PNORDE away. The uninstaller itself is removed by Windows (PnordeSetup.cpp).
inline Result remove(const Places& at)
{
    std::error_code e;
    tidyUp(at);
    std::vector<fs::path> moved;
    const auto takeBack = [&] { for (const auto& place : moved) if (complete(oldOf(place))) renamed(oldOf(place), place); };
    for (const auto& place : placesOf(at))
    {
        if (!fs::exists(place, e)) continue;
        if (!renamed(place, oldOf(place))) { takeBack(); return { false, L"PNORDE is still in use. Please close PNORDE, Ableton Live and every other music program, then try again. Nothing was changed.", {} }; }
        moved.push_back(place);
    }
    if (moved.empty()) return { true, L"PNORDE was not installed any more.", {} };
    bool stuck = false;
    for (const auto& place : moved) if (!discard(oldOf(place)) && complete(oldOf(place))) stuck = true;
    if (!stuck && !at.program.empty()) for (const auto* name : portFiles) erase(at.program / name);
    if (stuck) { takeBack(); return { false, L"PNORDE could not be removed completely. Please close every music program, or restart the computer, and try again.", {} }; }
    return { true, L"PNORDE was removed. Your songs, presets, settings and backups are still there.", {} };
}
}
