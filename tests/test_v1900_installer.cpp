// v0.19.0: what the double-click installer does with files. v1.0.0: also with the program and the LV2 plug-in. Everything happens in a folder of its own
// under the temporary files; the real plug-in folder, Documents and the registry are never touched.
#include "../tools/installer/PnordeInstallCore.h"
#include <iostream>
#include <random>
using namespace PnordeInstall;
static int failures = 0;
#define CHECK(c, m) do { if (!(c)) { ++failures; std::cout << "FAIL line " << __LINE__ << ": " #c "  " << m << "\n"; } } while (false)

static std::vector<char> bytes(size_t n, unsigned seed) { std::mt19937 r(seed); std::vector<char> v(n); for (auto& c : v) c = char(r()); return v; }
static Piece piece(const std::vector<char>& v) { return { v.data(), v.size() }; }
static void text(const fs::path& f, const std::string& s) { fs::create_directories(f.parent_path()); std::ofstream(f, std::ios::binary) << s; }
static std::string textOf(const fs::path& f) { std::vector<char> v; read(f, v); return std::string(v.begin(), v.end()); }
static size_t filesIn(const fs::path& d) { size_t n = 0; std::error_code e; for (fs::directory_iterator i(d, e), end; !e && i != end; i.increment(e)) ++n; return n; }

int main()
{
    CHECK(sha256("abc", 3) == "BA7816BF8F01CFEA414140DE5DAE2223B00361A396177A9CB410FF61F20015AD", "SHA-256");
    const auto home = fs::temp_directory_path() / (L"pnorde installer t\u00e9st \u266b " + std::to_wstring(GetCurrentProcessId()));
    fs::remove_all(home); fs::create_directories(home);
    const Places at { home / L"Common Files" / L"VST3" / L"PNORDE - Dream Sequencer.vst3", home / L"Documents" / L"PNORDE-Backups", home / L"Program Files" / L"PNORDE", {} };
    const auto vst = at.plugin.parent_path(); const auto neighbour = vst / L"Another plug-in.vst3";
    const auto one = bytes(3000000, 1), two = bytes(2500000, 2), info = bytes(900, 3), info2 = bytes(901, 4), notices = bytes(5000, 5);
    Payload first { piece(one), piece(info), piece(notices), sha256(one.data(), one.size()), L"0.19.0", {}, {} }, second { piece(two), piece(info2), piece(notices), sha256(two.data(), two.size()), L"0.20.0", {}, {} };
    const auto isInstalled = [&](const Payload& p) { return same(binaryIn(at.plugin), p.binary) && same(infoIn(at.plugin), p.info); };
    // a damaged installer changes nothing, not even an empty folder
    { auto bad = one; bad[1234567] ^= 1; auto p = first; p.binary = piece(bad); const auto r = install(p, at); CHECK(!r.ok && !fs::exists(vst) && !fs::exists(at.backups), "damaged"); p = first; p.binary = {}; CHECK(!install(p, at).ok && !fs::exists(vst), "empty"); p = first; p.sha256 = "?"; CHECK(!install(p, at).ok, "no number"); }
    // the first time
    { const auto r = install(first, at); CHECK(r.ok && r.backup.empty() && isInstalled(first), "first time"); CHECK(filesIn(vst) == 1, "nothing left over"); CHECK(same(at.program / L"Licences.txt", first.notices), "licences"); CHECK(!fs::exists(at.backups), "no backup of nothing"); }
    text(neighbour, "not ours"); text(at.backups / L"mine.txt", "a file of yours");
    // an update keeps the old one, twice in one second too, and a read-only file is no problem
    { text(at.plugin / L"Contents" / L"Resources" / L"extra.txt", "x"); fs::permissions(binaryIn(at.plugin), fs::perms::owner_read | fs::perms::group_read | fs::perms::others_read); const auto r = install(second, at); CHECK(r.ok && isInstalled(second) && fs::exists(r.backup) && same(binaryIn(r.backup), first.binary) && textOf(r.backup / L"Contents" / L"Resources" / L"extra.txt") == "x", "update, backup"); CHECK(!fs::exists(at.plugin / L"Contents" / L"Resources" / L"extra.txt"), "nothing old inside"); const auto again = install(second, at); CHECK(again.ok && again.backup != r.backup && same(binaryIn(again.backup), second.binary), "the same second"); CHECK(filesIn(vst) == 2 && filesIn(at.backups) == 3 && textOf(neighbour) == "not ours", "only ours, " << filesIn(vst) << " / " << filesIn(at.backups)); }
    // a file of it is open, the way a DAW would hold it
    { HANDLE h = CreateFileW(binaryIn(at.plugin).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr); const auto r = install(first, at); CHECK(!r.ok && isInstalled(second) && filesIn(vst) == 2 && r.text.find(L"in use") != std::wstring::npos, "in use"); const auto gone = remove(at); CHECK(!gone.ok && isInstalled(second), "in use: not removed"); CloseHandle(h); CHECK(install(first, at).ok && isInstalled(first), "closed: it works"); }
    // a real library that is loaded
    { wchar_t sys[MAX_PATH]; GetSystemDirectoryW(sys, MAX_PATH); std::vector<char> dll; read(fs::path(sys) / L"version.dll", dll); Payload real { piece(dll), piece(info), {}, sha256(dll.data(), dll.size()), L"0.19.0", {}, {} }; CHECK(install(real, at).ok, "a real library"); const auto module = LoadLibraryExW(binaryIn(at.plugin).c_str(), nullptr, 0); CHECK(module != nullptr, "loaded"); const auto r = install(second, at); CHECK(r.ok ? isInstalled(second) : isInstalled(real), "whole, one or the other"); std::cout << "a loaded plug-in: " << (r.ok ? "replaced" : "refused, nothing changed") << "\n"; int found = 0; for (const auto& f : fs::recursive_directory_iterator(vst)) found += f.is_regular_file() && f.path().extension() == L".vst3" && f.path() != neighbour; CHECK(found == 1, "a DAW finds one PNORDE: " << found); if (module != nullptr) FreeLibrary(module); CHECK(install(second, at).ok && isInstalled(second) && filesIn(vst) == 2, "tidied up next time"); }
    // the computer went off in the middle: every place it can happen
    { const auto old = beside(at.plugin, L".pnorde-old"), fresh = beside(at.plugin, L".pnorde-new");
      text(fresh / L"half.txt", "half"); tidyUp(at); CHECK(isInstalled(second) && filesIn(vst) == 2, "while it wrote");
      renamed(at.plugin, old); text(binaryIn(fresh), "half"); tidyUp(at); CHECK(isInstalled(second) && filesIn(vst) == 2, "between the two names");
      fs::copy(at.plugin, old, fs::copy_options::recursive); tidyUp(at); CHECK(isInstalled(second) && filesIn(vst) == 2, "before the old one was deleted");
      renamed(at.plugin, old); fs::remove(binaryIn(old)); tidyUp(at); CHECK(!fs::exists(at.plugin) && filesIn(vst) == 1, "a half deleted one does not come back"); CHECK(install(first, at).ok, "and on"); }
    // no backup possible: nothing happens
    { Places bad = at; bad.backups = neighbour / L"no folder"; const auto r = install(second, bad); CHECK(!r.ok && isInstalled(first) && filesIn(vst) == 2, "no backup, no update"); }
    // no place for the new one
    { Places bad = at; bad.plugin = neighbour / L"PNORDE.vst3"; const auto r = install(second, bad); CHECK(!r.ok && textOf(neighbour) == "not ours", "cannot write"); }
    // a very old PNORDE that was one single file
    { CHECK(erase(at.plugin), "away"); text(at.plugin, "one file"); const auto r = install(first, at); CHECK(r.ok && isInstalled(first) && textOf(r.backup) == "one file", "a single file"); }
    // removing
    { const size_t backups = filesIn(at.backups); const auto r = remove(at); CHECK(r.ok && !fs::exists(at.plugin) && filesIn(vst) == 1 && textOf(neighbour) == "not ours", "removed"); CHECK(filesIn(at.backups) == backups && textOf(at.backups / L"mine.txt") == "a file of yours", "backups stay"); CHECK(remove(at).ok, "twice"); CHECK(install(first, at).ok && isInstalled(first), "and back"); }
    // ---- v1.0.0: three parts, all or none ----
    {
        Places all = at; all.lv2 = home / L"Common Files" / L"LV2" / L"PNORDE - Dream Sequencer.lv2"; const auto lv2s = all.lv2.parent_path();
        text(lv2s / L"another.lv2" / L"manifest.ttl", "not ours"); text(all.program / L"Third party notices.txt", "the old name");
        const auto app1 = bytes(1500000, 11), app2 = bytes(1600000, 12), dll1 = bytes(1400000, 13), dll2 = bytes(1300000, 14), ttl = bytes(700, 15);
        const auto with = [&](Payload p, const std::vector<char>& app, const std::vector<char>* dll) { p.app = { { {}, piece(app), sha256(app.data(), app.size()) } }; if (dll != nullptr) p.lv2 = { { L"PNORDE - Dream Sequencer.dll", piece(*dll), sha256(dll->data(), dll->size()) }, { L"manifest.ttl", piece(ttl), {} } }; return p; };
        const auto v1 = with(first, app1, &dll1), v2 = with(second, app2, &dll2), noLv2 = with(second, app2, nullptr);
        const auto is = [&](const Payload& p) { bool good = isInstalled(p) && same(all.app(), p.app.front().piece) && fs::exists(all.lv2) == !p.lv2.empty(); for (const auto& f : p.lv2) good = good && same(all.lv2 / f.inside, f.piece); return good && filesIn(vst) == 2 && filesIn(lv2s) == (p.lv2.empty() ? 1u : 2u) && filesIn(all.program) == 2 && textOf(lv2s / L"another.lv2" / L"manifest.ttl") == "not ours"; };
        const auto locked = [](const fs::path& f) { return CreateFileW(f.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr); };
        CHECK(install(v1, all).ok && is(v1), "beside an older PNORDE without the program"); CHECK(install(v2, all).ok && is(v2), "an update of all three");
        { auto bad = app1; bad[99] ^= 1; auto p = v1; p.app.front().piece = piece(bad); CHECK(!install(p, all).ok && is(v2), "a damaged program: nothing changes"); auto bad2 = dll1; bad2[5] ^= 1; p = v1; p.lv2.front().piece = piece(bad2); CHECK(!install(p, all).ok && is(v2), "a damaged LV2"); }
        for (const auto& busy : { binaryIn(all.plugin), all.app(), libraryIn(all.lv2) })
        { const auto h = locked(busy); const auto r = install(v1, all); CHECK(!r.ok && is(v2) && r.text.find(L"in use") != std::wstring::npos, "in use, all parts stay: " << busy.filename().string()); CHECK(!remove(all).ok && is(v2), "in use, nothing is removed: " << busy.filename().string()); CloseHandle(h); }
        CHECK(install(noLv2, all).ok && is(noLv2), "LV2 is not wanted any more"); CHECK(install(v1, all).ok && is(v1), "and wanted again");
        for (const auto& place : placesOf(all)) { renamed(place, oldOf(place)); text(freshOf(place), "half"); } tidyUp(all); CHECK(is(v1), "the computer went off between the names");
        { Places bad = all; bad.lv2 = neighbour / L"no folder" / L"x.lv2"; const auto r = install(v2, bad); CHECK(!r.ok && is(v1), "no place for one part: nothing changes"); }
        // the program is running: Windows lets a running program be renamed, so the new one takes its place and the old file goes next time
        { wchar_t sys[MAX_PATH]; GetSystemDirectoryW(sys, MAX_PATH); std::vector<char> exe; read(fs::path(sys) / L"ping.exe", exe); auto p = with(first, exe, &dll1); CHECK(install(p, all).ok, "a real program");
          STARTUPINFOW s {}; s.cb = sizeof(s); PROCESS_INFORMATION run {}; std::wstring line = L"\"" + all.app().wstring() + L"\" -n 30 127.0.0.1"; const bool started = CreateProcessW(nullptr, line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &s, &run) != 0; CHECK(started, "it runs");
          const auto r = install(v2, all); CHECK(isInstalled(r.ok ? v2 : p) && same(all.app(), (r.ok ? v2 : p).app.front().piece), "whole, one or the other"); if (started) { TerminateProcess(run.hProcess, 0); WaitForSingleObject(run.hProcess, 5000); CloseHandle(run.hProcess); CloseHandle(run.hThread); }
          CHECK(install(v2, all).ok && is(v2), "tidied up next time"); }
        // the files of the PNORDE MIDI CABLE port lie beside all three, go away with them, and a damaged one changes nothing
        { const auto p1 = bytes(180000, 21), p2 = bytes(700000, 22), p3 = bytes(712, 23); auto hot = v1; const std::vector<char>* data[] { &p1, &p2, &p3 }; for (int i = 0; i < 3; ++i) hot.port.push_back({ portFiles[i], piece(*data[i]), sha256(data[i]->data(), data[i]->size()) });
          const auto there = [&](int i, bool lv2 = true) { return same(binaryIn(all.plugin).parent_path() / portFiles[i], hot.port[size_t(i)].piece) && same(all.program / portFiles[i], hot.port[size_t(i)].piece) && (!lv2 || same(all.lv2 / portFiles[i], hot.port[size_t(i)].piece)); };
          auto bad = hot; auto broken = p2; broken[77] ^= 1; bad.port[1].piece = piece(broken); CHECK(!install(bad, all).ok && is(v2) && !fs::exists(all.program / portFiles[0]), "a damaged port"); const auto done = install(hot, all); CHECK(done.ok && isInstalled(v1) && same(all.app(), v1.app.front().piece) && done.text.find(L"PNORDE MIDI CABLE") == std::wstring::npos, "with the port"); for (int i = 0; i < 3; ++i) CHECK(there(i), "file " << i);
          // Microsoft's preview: not before Windows 11 25H2, and gone once Windows has its own
          CHECK(!portFileIsFor(0, 26100, false) && !portFileIsFor(1, 26100, false) && !portFileIsFor(1, 0, false) && portFileIsFor(0, 26200, false) && portFileIsFor(1, 26200, false) && portFileIsFor(2, 26300, false) && portFileIsFor(0, 26300, true) && !portFileIsFor(1, 26300, true) && !portFileIsFor(2, 26300, true), "who gets it");
          { auto later = hot; later.port.resize(1); CHECK(install(later, all).ok && there(0), "only our own"); for (int i = 1; i < 3; ++i) CHECK(!fs::exists(all.program / portFiles[i]) && !fs::exists(all.lv2 / portFiles[i]) && !fs::exists(binaryIn(all.plugin).parent_path() / portFiles[i]), "gone " << i); CHECK(install(hot, all).ok && there(1) && there(2), "and back"); }
          auto less = hot; less.lv2.clear(); CHECK(install(less, all).ok && there(1, false) && !fs::exists(all.lv2), "without LV2"); CHECK(remove(all).ok, "away"); for (const auto* f : portFiles) CHECK(!fs::exists(all.program / f), "nothing of it stays"); CHECK(install(v2, all).ok && is(v2), "and without it again"); }
        const auto r = remove(all); CHECK(r.ok && !fs::exists(all.plugin) && !fs::exists(all.app()) && !fs::exists(all.lv2) && filesIn(vst) == 1 && filesIn(lv2s) == 1 && filesIn(all.program) == 1, "all three are removed"); CHECK(remove(all).ok, "twice");
    }
    fs::remove_all(home); CHECK(!fs::exists(home), "the test tidied up");
    if (failures == 0) std::cout << "PASS: v0.19.0 installer\n"; else std::cout << failures << " FAILURES\n";
    return failures == 0 ? 0 : 1;
}
