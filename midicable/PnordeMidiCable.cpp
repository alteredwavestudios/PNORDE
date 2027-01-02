// ============================================================================
// PnordeMidiCable.cpp - PNORDE MIDI CABLE on Windows: the MIDI port "PNORDE MIDI CABLE"
// ============================================================================
// WHAT IT DOES
//   Makes a MIDI port that every music program on this PC can see, as loopMIDI does, but without loopMIDI. It uses the
//   new MIDI of Windows 11 (Windows MIDI Services, version 25H2 and newer).
//
// WHO USES IT
//   Source/PnordeCable.h. This is a small DLL of its own: it needs C++20 and Microsoft's files, and PNORDE needs neither.
//   Without this DLL PNORDE works as always, only PNORDE MIDI CABLE has no port of its own.
//
// HOW IT WORKS
//   cableOpen()   a thread of its own makes the port and keeps it until cableClose().
//   cableSend()   one short MIDI message.
//   lookAgain()   Ableton Live asks Windows for its MIDI ports when something is plugged in, and it asks at once. Our port is not
//                 always in the list by then, and Live did not ask again (2027-01-02). So we tell our own DAW once more.
//
// BE CAREFUL
//   - Never two ports with the same id at once: that ended the whole MIDI service of Windows (tried on 2027-01-01, Windows
//     26300 with Midi2.VirtualMidiTransport 1.0.15). `only` below sees to it, for every program on this PC.
//   - The name and the id stay the same for ever. A DAW finds its settings again by them.
//   - Windows.Devices.Midi2.dll has to be in the same folder, until Windows brings its own. Ours is a preview. Microsoft allows us to give
//     it away for Windows 11 25H2 and newer, and wants it gone once Windows has its own. So we look in Windows first.
//   - Opening, closing and opening again in one program has to work: a DAW that loads another song does exactly that.
// ============================================================================
#include <windows.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Devices.Midi2.h>
#include <winrt/Windows.Devices.Midi2.Enumeration.h>
#include <winrt/Windows.Devices.Midi2.Transports.Virtual.h>
#include <chrono>
#include <future>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

namespace midi = winrt::Windows::Devices::Midi2;
namespace about = midi::Enumeration;
namespace own = midi::Transports::Virtual;

namespace
{
// The same numbers as PnordeCable::Answer.
enum Answer { works = 0, notPossible = 1, usedElsewhere = 2, failed = 3 };
constexpr wchar_t portName[] = L"PNORDE MIDI CABLE", portId[] = L"PNORDE_MIDI_CABLE_1";

struct Port
{
    midi::MidiSession session { nullptr };
    own::MidiVirtualDevice device { nullptr };
    midi::MidiEndpointConnection line { nullptr };
};
// On purpose never deleted: a program that ends without closing the port must not fall over a running thread.
struct State
{
    std::mutex lock;
    std::unique_ptr<Port> port;
    std::thread keeper;
    std::promise<void> end;
};
State& state() { static auto* s = new State; return *s; }

// Windows.Devices.Midi2.dll: the one of Windows, or else the one from our own folder. Once it is loaded, C++/WinRT finds it by its name.
bool loadMidi() noexcept
{
    if (LoadLibraryExW(L"Windows.Devices.Midi2.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32) != nullptr) return true;
    HMODULE self = nullptr;
    wchar_t path[2048] {};
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&loadMidi), &self)) return false;
    const auto length = GetModuleFileNameW(self, path, 2048);
    if (length == 0 || length >= 2048) return false;
    std::wstring folder(path, length);
    folder.resize(folder.find_last_of(L'\\') + 1);
    return LoadLibraryExW((folder + L"Windows.Devices.Midi2.dll").c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32) != nullptr;
}
Answer make(std::unique_ptr<Port>& made)
{
    if (!loadMidi() || !midi::MidiApi::EnsureServiceAvailable() || !own::MidiVirtualDeviceManager::IsTransportAvailable()) return notPossible;
    auto p = std::make_unique<Port>();
    p->session = midi::MidiSession::Create(portName);
    if (!p->session) return failed;
    about::MidiDeclaredEndpointInfo info;
    info.Name(portName);
    info.ProductInstanceId(portId);
    info.HasStaticFunctionBlocks(true);
    info.DeclaredFunctionBlockCount(1);
    info.SupportsMidi10Protocol(true);
    info.SupportsMidi20Protocol(false);
    info.SpecificationVersionMajor(1);
    info.SpecificationVersionMinor(1);
    own::MidiVirtualDeviceCreationConfig wanted { portName, L"Moves the knobs of your DAW", L"Altered Wave Studios", info };
    about::MidiFunctionBlock block;
    block.Number(0);
    block.Name(portName);
    block.IsActive(true);
    block.Direction(about::MidiFunctionBlockDirection::BlockOutput);      // PNORDE sends, so the DAW sees an input and no output
    block.UIHint(about::MidiFunctionBlockUIHint::Sender);
    block.FirstGroup(midi::MidiGroup(std::uint8_t { 0 }));
    block.GroupCount(1);
    block.RepresentsMidi10Connection(about::MidiFunctionBlockRepresentsMidi10Connection::YesBandwidthUnrestricted);
    wanted.FunctionBlocks().Append(block);
    p->device = own::MidiVirtualDeviceManager::CreateVirtualDevice(wanted);
    if (!p->device) return failed;
    p->line = p->session.CreateEndpointConnection(p->device.DeviceEndpointDeviceId());
    if (!p->line) { p->session.Close(); return failed; }
    p->line.AddMessageProcessingPlugin(p->device);
    if (!p->line.Open()) { p->session.Close(); return failed; }
    made = std::move(p);
    return works;
}
// Tells the windows of this program, and only these, what Windows tells them when a device comes or goes. They look at their MIDI ports again.
void lookAgain() noexcept
{
    EnumWindows([](HWND window, LPARAM) noexcept -> BOOL
    {
        DWORD program = 0;
        GetWindowThreadProcessId(window, &program);
        constexpr WPARAM somethingChanged = 7;      // DBT_DEVNODES_CHANGED
        if (program == GetCurrentProcessId()) PostMessageW(window, WM_DEVICECHANGE, somethingChanged, 0);
        return TRUE;
    }, 0);
}
// Holds the port from the beginning to the end. Everything of Windows happens on this thread.
void keep(std::promise<int>& answer, std::future<void> end)
{
    const auto only = CreateMutexW(nullptr, FALSE, L"Local\\PNORDE_MIDI_CABLE");
    const auto turn = only != nullptr ? WaitForSingleObject(only, 0) : WAIT_FAILED;
    int result = usedElsewhere;
    bool apartment = false;
    if (turn == WAIT_OBJECT_0 || turn == WAIT_ABANDONED)      // abandoned: the other program has crashed, and its port is gone
    {
        result = failed;
        try
        {
            // C++/WinRT remembers parts of Windows.Devices.Midi2.dll. They must not go away between two ports, or the next one crashes.
            static const bool stays = [] { CO_MTA_USAGE_COOKIE cookie {}; return SUCCEEDED(CoIncrementMTAUsage(&cookie)); }();
            if (!stays) throw winrt::hresult_error(E_FAIL);
            winrt::init_apartment(winrt::apartment_type::multi_threaded);
            apartment = true;
            std::unique_ptr<Port> made;
            result = make(made);
            const std::lock_guard<std::mutex> guard(state().lock);
            state().port = std::move(made);
        }
        catch (...) { result = notPossible; }      // an older Windows does not know these parts
    }
    const bool open = result == works;
    answer.set_value(result);      // `answer` must not be used after this line
    if (open)
    {
        // Once soon, and once more for a slow computer.
        for (const int ms : { 1500, 4000 }) if (end.wait_for(std::chrono::milliseconds(ms)) == std::future_status::timeout) lookAgain();
        end.wait();
        std::unique_ptr<Port> old;
        { const std::lock_guard<std::mutex> guard(state().lock); old = std::move(state().port); }
        try { if (old) { old->session.DisconnectEndpointConnection(old->line.ConnectionId()); old->session.Close(); } } catch (...) {}
        try { old.reset(); } catch (...) {}
    }
    if (apartment) winrt::uninit_apartment();
    if (turn == WAIT_OBJECT_0 || turn == WAIT_ABANDONED) ReleaseMutex(only);
    if (only != nullptr) CloseHandle(only);
}
}

// Makes the port. 0 = it is there, otherwise an Answer. Takes about 0.2 seconds.
extern "C" __declspec(dllexport) int __cdecl cableOpen() noexcept
{
    try
    {
        auto& s = state();
        if (s.keeper.joinable()) return failed;      // it is open already
        std::promise<int> answer;
        auto made = answer.get_future();
        s.end = {};
        s.keeper = std::thread([&answer, end = s.end.get_future()]() mutable { keep(answer, std::move(end)); });
        const int result = made.get();
        if (result != works) s.keeper.join();
        return result;
    }
    catch (...) { return failed; }
}
// One short message (note, controller, bend). 1 = it went out.
extern "C" __declspec(dllexport) int __cdecl cableSend(int status, int first, int second) noexcept
{
    try
    {
        auto& s = state();
        const std::lock_guard<std::mutex> guard(s.lock);
        if (!s.port) return 0;
        const auto word = 0x20000000u | static_cast<std::uint32_t>(status & 0xff) << 16 | static_cast<std::uint32_t>(first & 127) << 8 | static_cast<std::uint32_t>(second & 127);
        return midi::MidiEndpointConnection::SendMessageSucceeded(s.port->line.SendSingleMessageWords(0, word)) ? 1 : 0;
    }
    catch (...) { return 0; }
}
// Takes the port away.
extern "C" __declspec(dllexport) void __cdecl cableClose() noexcept
{
    try
    {
        auto& s = state();
        if (!s.keeper.joinable()) return;
        s.end.set_value();
        s.keeper.join();
    }
    catch (...) {}
}
