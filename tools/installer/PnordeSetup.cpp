// ============================================================================
// PnordeSetup.cpp - the double-click installer (v0.19.0, with the program and LV2 since v1.0.0)
// ============================================================================
// WHAT IT DOES
//   One small program, "PNORDE Setup 1.0.0.exe". Double-click, INSTALL, done. No PowerShell, no script.
//   It installs the VST3 plug-in and the PNORDE program (with an entry in the Start menu). LV2 only when you tick it:
//   programs that know both formats, like REAPER, would show PNORDE twice.
//   It also is the uninstaller: a copy of it stays in Program Files, and Windows starts that copy with
//   "/uninstall" when you remove PNORDE in the Windows settings (Apps).
// WHO USES IT
//   You, and everybody you give PNORDE to. Built by scripts/Make-Installer.ps1, after all tests passed.
// HOW IT WORKS
//   All parts are inside this .exe (PnordeSetup.rc.in says which number is what). Everything that touches files is in
//   PnordeInstallCore.h, which has its own test. Here are only the questions, the places on this computer
//   and the entry in the list of apps. Windows asks for permission first (PnordeSetup.manifest),
//   because plug-ins live in a folder that belongs to the whole computer.
// HOW TO CHANGE IT
//   The words are all in this file. The places are in `placesOnThisComputer()`.
// BE CAREFUL
//   It never goes online, never closes your DAW by itself, and never deletes songs, presets, settings
//   or backups. It is not signed, so Windows may say "unknown publisher".
// ============================================================================
#include "PnordeInstallCore.h"
#include <commctrl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <tlhelp32.h>
#include <cwctype>
#include "PnordeSetupInfo.h"         // written by CMake: pnordeVersion, and a fingerprint of every part: pnordeSha256, pnordeAppSha256, pnordeLv2Sha256
#pragma comment(lib, "uuid.lib")

namespace
{
constexpr const wchar_t* title = L"PNORDE Setup";
#ifndef PNORDE_SETUP_TEST_FOLDER
const HKEY listRoot = HKEY_LOCAL_MACHINE;
constexpr const wchar_t* listEntry = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\PNORDE Dream Sequencer";
constexpr const wchar_t* daw = L"Ableton Live";
constexpr const wchar_t* app = L"PNORDE - Dream Sequencer.exe";
#else       // a build for trying out the window: everything goes into one folder, nothing of this computer is touched
const HKEY listRoot = HKEY_CURRENT_USER;
constexpr const wchar_t* listEntry = L"Software\\PNORDE Setup Test";
constexpr const wchar_t* daw = L"PNORDE test DAW";
constexpr const wchar_t* app = L"PNORDE test program.exe";
#endif

PnordeInstall::Piece resource(int id)
{
    const auto found = FindResourceW(nullptr, MAKEINTRESOURCEW(id), MAKEINTRESOURCEW(10));
    if (found == nullptr) return {};
    const auto loaded = LoadResource(nullptr, found);
    return { loaded == nullptr ? nullptr : LockResource(loaded), SizeofResource(nullptr, found) };
}
std::wstring known(const KNOWNFOLDERID& id)
{
    PWSTR path = nullptr;
    std::wstring text;
    if (SHGetKnownFolderPath(id, 0, nullptr, &path) == S_OK) text = path;
    CoTaskMemFree(path);
    return text;
}
// False: Windows does not say where its folders are. Then nothing is touched.
bool placesOnThisComputer(PnordeInstall::Places& at)
{
#ifdef PNORDE_SETUP_TEST_FOLDER
    const PnordeInstall::fs::path home(PNORDE_SETUP_TEST_FOLDER);
    at.plugin = home / L"VST3" / L"PNORDE - Dream Sequencer.vst3"; at.backups = home / L"PNORDE-Backups"; at.program = home / L"PNORDE"; at.lv2 = home / L"LV2" / L"PNORDE - Dream Sequencer.lv2";
    return true;
#else
    const auto common = known(FOLDERID_ProgramFilesCommon), programs = known(FOLDERID_ProgramFiles), documents = known(FOLDERID_Documents);
    if (common.empty() || programs.empty() || documents.empty()) return false;
    at.plugin = PnordeInstall::fs::path(common) / L"VST3" / L"PNORDE - Dream Sequencer.vst3";
    at.lv2 = PnordeInstall::fs::path(common) / L"LV2" / L"PNORDE - Dream Sequencer.lv2";
    at.backups = PnordeInstall::fs::path(documents) / L"PNORDE-Backups";
    at.program = PnordeInstall::fs::path(programs) / L"Altered Wave Studios" / L"PNORDE";
    return true;
#endif
}
// The number of this Windows, 26200 for Windows 11 25H2. 0: unknown.
unsigned long windowsBuild()
{
    OSVERSIONINFOW v {}; v.dwOSVersionInfoSize = sizeof(v);
    const auto library = GetModuleHandleW(L"ntdll.dll");
    const auto tell = library == nullptr ? nullptr : reinterpret_cast<LONG (WINAPI*)(OSVERSIONINFOW*)>(reinterpret_cast<void*>(GetProcAddress(library, "RtlGetVersion")));
    return tell != nullptr && tell(&v) == 0 ? v.dwBuildNumber : 0;
}
// Has Windows got Microsoft's MIDI file itself by now?
bool windowsHasMidi()
{
    wchar_t folder[MAX_PATH] {};
    const auto length = GetSystemDirectoryW(folder, MAX_PATH);
    std::error_code e;
    return length > 0 && length < MAX_PATH && PnordeInstall::fs::exists(PnordeInstall::fs::path(folder) / PnordeInstall::portFiles[1], e);
}
// Is a program open whose name begins like this?
bool isOpen(const wchar_t* name)
{
    const auto all = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (all == INVALID_HANDLE_VALUE) return false;
    PROCESSENTRY32W one {}; one.dwSize = sizeof(one);
    bool open = false;
    for (BOOL more = Process32FirstW(all, &one); more && !open; more = Process32NextW(all, &one)) open = _wcsnicmp(one.szExeFile, name, wcslen(name)) == 0;
    CloseHandle(all);
    return open;
}
// A question with your own words on the buttons. Returns the number of the button (from 100), or IDCANCEL.
// `tick`: words beside a box to tick; `ticked` is how it starts, and what was chosen.
int ask(PCWSTR icon, const std::wstring& big, const std::wstring& small_, std::initializer_list<const wchar_t*> buttons, bool cancel, const wchar_t* tick = nullptr, bool* ticked = nullptr)
{
    TASKDIALOG_BUTTON list[4] {};
    int n = 0;
    for (const auto* text : buttons) if (n < 4) { list[n] = { 100 + n, text }; ++n; }
    TASKDIALOGCONFIG c {}; c.cbSize = sizeof(c);
    c.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_SIZE_TO_CONTENT;
    c.pszWindowTitle = title; c.pszMainIcon = icon; c.pszMainInstruction = big.c_str(); c.pszContent = small_.c_str();
    c.pButtons = list; c.cButtons = static_cast<UINT>(n); c.nDefaultButton = 100;
    c.dwCommonButtons = cancel ? TDCBF_CANCEL_BUTTON : 0;
    c.pszVerificationText = tick;
    if (ticked != nullptr && *ticked) c.dwFlags |= TDF_VERIFICATION_FLAG_CHECKED;
    int pressed = IDCANCEL; BOOL box = ticked != nullptr && *ticked;
    TaskDialogIndirect(&c, &pressed, nullptr, &box);
    if (ticked != nullptr) *ticked = box != FALSE;
    return pressed;
}
// Waits until the PNORDE program and Ableton Live are closed. False: you changed your mind.
bool everythingIsClosed()
{
    while (isOpen(app))
        if (ask(TD_WARNING_ICON, L"Please close PNORDE first", L"The PNORDE program is open. Close it (your work is kept), then click \"It is closed\".", { L"It is closed" }, true) != 100) return false;
    while (isOpen(daw))
        if (ask(TD_WARNING_ICON, L"Please close Ableton Live first", L"It is using PNORDE. Save your song, close Ableton Live, then click \"It is closed\".", { L"It is closed" }, true) != 100) return false;
    return true;
}
// The entry in the Start menu, for everybody on this computer. PNORDE works without it, so a problem here is no failure.
PnordeInstall::fs::path startMenuEntry(const PnordeInstall::Places& at)
{
#ifdef PNORDE_SETUP_TEST_FOLDER
    return at.program.parent_path() / L"PNORDE - Dream Sequencer.lnk";
#else
    (void) at;
    const auto menu = known(FOLDERID_CommonPrograms);
    return menu.empty() ? PnordeInstall::fs::path() : PnordeInstall::fs::path(menu) / L"PNORDE - Dream Sequencer.lnk";
#endif
}
bool addToStartMenu(const PnordeInstall::Places& at)
{
    const auto entry = startMenuEntry(at);
    if (entry.empty()) return false;
    IShellLinkW* link = nullptr; IPersistFile* file = nullptr;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&link)))) return false;
    link->SetPath(at.app().c_str()); link->SetWorkingDirectory(at.program.c_str()); link->SetDescription(L"PNORDE without a DAW");
    bool good = false;
    if (SUCCEEDED(link->QueryInterface(IID_PPV_ARGS(&file)))) { good = SUCCEEDED(file->Save(entry.c_str(), TRUE)); file->Release(); }
    link->Release();
    return good;
}
void write(HKEY key, const wchar_t* name, const std::wstring& text)
{ RegSetValueExW(key, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(text.c_str()), static_cast<DWORD>((text.size() + 1) * sizeof(wchar_t))); }
// The uninstaller and the entry in the Windows list of apps. PNORDE works without them, so a problem here is no failure.
bool addToListOfApps(const PnordeInstall::Places& at)
{
    wchar_t me[32768] {};
    GetModuleFileNameW(nullptr, me, 32767);
    const auto copy = at.program / L"PNORDE Uninstall.exe";
    std::error_code e;
    PnordeInstall::fs::create_directories(at.program, e);
    if (!CopyFileW(me, copy.c_str(), FALSE)) return false;
    HKEY key {};
    if (RegCreateKeyExW(listRoot, listEntry, 0, nullptr, 0, KEY_WRITE | KEY_WOW64_64KEY, nullptr, &key, nullptr) != ERROR_SUCCESS) return false;
    write(key, L"DisplayName", L"PNORDE - Dream Sequencer"); write(key, L"DisplayVersion", pnordeVersion); write(key, L"Publisher", L"Altered Wave Studios");
    write(key, L"DisplayIcon", copy.wstring()); write(key, L"InstallLocation", at.plugin.wstring());
    write(key, L"UninstallString", L"\"" + copy.wstring() + L"\" /uninstall");
    const DWORD yes = 1, size = static_cast<DWORD>((3 * static_cast<size_t>(resource(1).size) + 2 * static_cast<size_t>(resource(4).size)) / 1024);      // about: the parts, and this uninstaller
    RegSetValueExW(key, L"NoModify", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&yes), sizeof(yes));
    RegSetValueExW(key, L"NoRepair", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&yes), sizeof(yes));
    RegSetValueExW(key, L"EstimatedSize", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&size), sizeof(size));
    RegCloseKey(key);
    return true;
}
int installNow(const PnordeInstall::Places& at)
{
    std::error_code e;
    const bool had = PnordeInstall::fs::exists(at.plugin, e);
    bool lv2 = PnordeInstall::fs::exists(at.lv2, e);              // ticked when it is there already
    if (ask(TD_INFORMATION_ICON, std::wstring(had ? L"Update PNORDE to version " : L"Install PNORDE ") + pnordeVersion + L"?",
            had ? L"The PNORDE you have now is kept as a backup in Documents\\PNORDE-Backups.\nYour songs, presets and settings stay as they are." : L"You get two things: the plug-in for your DAW (VST3), and a program that works without a DAW.",
            { had ? L"Update" : L"Install" }, true, L"Also the LV2 plug-in (only for Ardour, Carla and other programs without VST3)", &lv2) != 100) return 1;
    if (!everythingIsClosed()) return 1;
    PnordeInstall::Payload load { resource(1), resource(2), resource(3), pnordeSha256, pnordeVersion, {}, {} };
    load.app = { { {}, resource(4), pnordeAppSha256 } };
    if (lv2) load.lv2 = { { L"PNORDE - Dream Sequencer.dll", resource(5), pnordeLv2Sha256 }, { L"manifest.ttl", resource(6), {} }, { L"dsp.ttl", resource(7), {} }, { L"ui.ttl", resource(8), {} } };
    if (pnordePortSha256[0] != nullptr)                           // PNORDE MIDI CABLE has a MIDI port of its own
        for (int i = 0; i < 3; ++i)
            if (PnordeInstall::portFileIsFor(static_cast<size_t>(i), windowsBuild(), windowsHasMidi())) load.port.push_back({ PnordeInstall::portFiles[i], resource(9 + i), pnordePortSha256[i] });
    PnordeInstall::Result result;
    for (;;)
    {
        SetCursor(LoadCursor(nullptr, IDC_WAIT));
        result = PnordeInstall::install(load, at);
        SetCursor(LoadCursor(nullptr, IDC_ARROW));
        if (result.ok) break;
        if (ask(TD_ERROR_ICON, L"PNORDE was not installed", result.text, { L"Try again" }, true) != 100) return 1;
    }
    const bool listed = addToListOfApps(at), inMenu = addToStartMenu(at);
    std::wstring more = had ? L"In Ableton Live, PNORDE is where it always was: under Plug-Ins, VST3." : L"In Ableton Live, you find PNORDE under Plug-Ins, VST3.";
    more += inMenu ? L"\n\nWithout a DAW: open \"PNORDE - Dream Sequencer\" in the Start menu." : L"\n\nWithout a DAW: the program is here:\n" + at.app().wstring();
    if (!result.backup.empty()) more += L"\n\nThe version before is kept here:\n" + result.backup.wstring();
    if (!listed) more += L"\n\n(PNORDE could not be added to the Windows list of apps. It works all the same.)";
    ask(TD_INFORMATION_ICON, result.text, more, { L"Done" }, false);
    return 0;
}
int removeNow(const PnordeInstall::Places& at)
{
    if (ask(TD_WARNING_ICON, L"Remove PNORDE from this computer?", L"The plug-in and the program go away. Your songs, presets, settings and backups stay. Songs that use PNORDE need it to play.", { L"Remove" }, true) != 100) return 1;
    if (!everythingIsClosed()) return 1;
    const auto result = PnordeInstall::remove(at);
    if (!result.ok) { ask(TD_ERROR_ICON, L"PNORDE was not removed", result.text, { L"Close" }, false); return 1; }
    RegDeleteKeyExW(listRoot, listEntry, KEY_WOW64_64KEY, 0);
    std::error_code e;
    PnordeInstall::fs::remove(at.program / L"Licences.txt", e);
    if (const auto entry = startMenuEntry(at); !entry.empty()) PnordeInstall::fs::remove(entry, e);
    // A running program cannot delete itself: Windows does it when the computer starts the next time.
    MoveFileExW((at.program / L"PNORDE Uninstall.exe").c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);
    MoveFileExW(at.program.c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);          // only when it is empty
    ask(TD_INFORMATION_ICON, L"PNORDE was removed", result.text, { L"Done" }, false);
    return 0;
}
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR arguments, int)
{
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32);       // only libraries of Windows itself, never one that lies beside this file
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    INITCOMMONCONTROLSEX controls { sizeof(controls), ICC_STANDARD_CLASSES };
    InitCommonControlsEx(&controls);
    const auto only = CreateMutexW(nullptr, TRUE, L"PNORDE Setup is open");
    const bool twice = GetLastError() == ERROR_ALREADY_EXISTS;
    int answer = 1;
    PnordeInstall::Places at;
    if (twice) ask(TD_WARNING_ICON, L"PNORDE Setup is already open", L"Look for its other window.", { L"Close" }, false);
    else if (!placesOnThisComputer(at)) ask(TD_ERROR_ICON, L"PNORDE was not installed", L"Windows did not say where its program folders are. Nothing was changed.", { L"Close" }, false);
    else answer = wcsstr(arguments, L"/uninstall") != nullptr ? removeNow(at) : installNow(at);
    if (only != nullptr) CloseHandle(only);
    if (SUCCEEDED(com)) CoUninitialize();
    return answer;
}
