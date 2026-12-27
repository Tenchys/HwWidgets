#include "core/frames.hpp"
#include "core/game_detection.hpp"

#include <Windows.h>
#include <evntrace.h>
#include <evntcons.h>
#include <evntprov.h>
#include <TlHelp32.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstring>
#include <cwctype>
#include <deque>
#include <filesystem>
#include <map>
#include <mutex>
#include <thread>
#include <tuple>
#include <vector>

namespace hw {
namespace {

constexpr GUID dxgi{0xca11c036, 0x0102, 0x4a2d, {0xa6, 0xad, 0xf0, 0x3c, 0xfe, 0xd5, 0xd3, 0xc9}};
constexpr GUID d3d9{0x783aca0a, 0x790e, 0x4d7f, {0x84, 0x51, 0xaa, 0x85, 0x05, 0x11, 0xc6, 0xb9}};
constexpr GUID dxgkrnl{0x802ec45a, 0x1e99, 0x4b83, {0x99, 0x20, 0x87, 0xc9, 0x82, 0x77, 0xba, 0x9a}};

struct PresentChain {
    std::deque<double> timestamps;
    std::chrono::steady_clock::time_point arrival;
};

bool fills_monitor(HWND window) {
    if (!window) return false;
    RECT rect{};
    MONITORINFO monitor{sizeof(MONITORINFO)};
    if (!GetWindowRect(window, &rect) || !GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitor)) return false;
    return rect.left <= monitor.rcMonitor.left + 2 && rect.top <= monitor.rcMonitor.top + 2 &&
           rect.right >= monitor.rcMonitor.right - 2 && rect.bottom >= monitor.rcMonitor.bottom - 2;
}

std::wstring executable_path(DWORD pid) {
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process) return {};
    std::wstring path(32768, L'\0');
    DWORD length = static_cast<DWORD>(path.size());
    const bool valid = QueryFullProcessImageNameW(process, 0, path.data(), &length) != FALSE;
    CloseHandle(process);
    if (!valid) return {};
    path.resize(length);
    return path;
}

std::wstring process_name(DWORD pid) {
    // A snapshot exposes the executable name without opening protected game process memory.
    const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) return {};
    PROCESSENTRY32W entry{sizeof(entry)};
    std::wstring result;
    if (Process32FirstW(snapshot, &entry)) {
        do {
            if (entry.th32ProcessID == pid) { result = entry.szExeFile; break; }
        } while (Process32NextW(snapshot, &entry));
    }
    CloseHandle(snapshot);
    return result;
}

bool registered_game(const std::wstring& path) {
    if (path.empty()) return false;
    HKEY games = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"System\\GameConfigStore\\Children", 0, KEY_READ, &games) != ERROR_SUCCESS) return false;
    bool found = false;
    for (DWORD index = 0; !found; ++index) {
        wchar_t key[256]{};
        DWORD length = static_cast<DWORD>(std::size(key));
        const auto result = RegEnumKeyExW(games, index, key, &length, nullptr, nullptr, nullptr, nullptr);
        if (result == ERROR_NO_MORE_ITEMS) break;
        if (result != ERROR_SUCCESS) break;
        DWORD bytes = 0;
        if (RegGetValueW(games, key, L"MatchedExeFullPath", RRF_RT_REG_SZ, nullptr, nullptr, &bytes) != ERROR_SUCCESS || bytes == 0) continue;
        std::wstring name(bytes / sizeof(wchar_t), L'\0');
        if (RegGetValueW(games, key, L"MatchedExeFullPath", RRF_RT_REG_SZ, nullptr, name.data(), &bytes) != ERROR_SUCCESS) continue;
        if (!name.empty() && name.back() == L'\0') name.pop_back();
        found = _wcsicmp(name.c_str(), path.c_str()) == 0;
    }
    RegCloseKey(games);
    return found;
}

struct Candidate {
    std::wstring path;
    std::wstring name;
    bool registered = false;
};

Candidate inspect_process(DWORD pid) {
    Candidate candidate;
    candidate.path = executable_path(pid);
    candidate.name = candidate.path.empty() ? process_name(pid) : std::filesystem::path(candidate.path).filename().wstring();
    candidate.registered = registered_game(candidate.path);
    return candidate;
}

std::wstring window_title(HWND window) {
    wchar_t title[256]{};
    const int length = window ? GetWindowTextW(window, title, static_cast<int>(std::size(title))) : 0;
    return std::wstring(title, static_cast<std::size_t>(std::max(length, 0)));
}

} // namespace

struct FrameReader::Impl {
    std::wstring session_name = L"HwWidgets-Cplus-" + std::to_wstring(GetCurrentProcessId());
    std::vector<std::byte> properties_buffer;
    TRACEHANDLE session = 0;
    TRACEHANDLE trace = INVALID_PROCESSTRACE_HANDLE;
    std::thread worker;
    std::mutex mutex;
    std::map<std::tuple<DWORD, int, std::uint64_t>, PresentChain> chains;
    std::map<DWORD, Candidate> candidates;
    LARGE_INTEGER frequency{};
    DWORD game = 0;
    Unavailable failure = Unavailable::starting;
    std::atomic<bool> trace_stopped = false;

    EVENT_TRACE_PROPERTIES* properties() { return reinterpret_cast<EVENT_TRACE_PROPERTIES*>(properties_buffer.data()); }

    Impl() {
        QueryPerformanceFrequency(&frequency);
        properties_buffer.resize(sizeof(EVENT_TRACE_PROPERTIES) + (session_name.size() + 1) * sizeof(wchar_t));
        auto* props = properties();
        props->Wnode.BufferSize = static_cast<ULONG>(properties_buffer.size());
        props->Wnode.Flags = WNODE_FLAG_TRACED_GUID;
        props->Wnode.ClientContext = 1;
        props->BufferSize = 64;
        props->MinimumBuffers = 4;
        props->MaximumBuffers = 16;
        props->LogFileMode = EVENT_TRACE_REAL_TIME_MODE;
        props->FlushTimer = 1;
        props->LoggerNameOffset = sizeof(EVENT_TRACE_PROPERTIES);
        auto result = StartTraceW(&session, session_name.c_str(), props);
        if (result != ERROR_SUCCESS) {
            session = 0;
            failure = result == ERROR_ACCESS_DENIED ? Unavailable::permission : Unavailable::read_failed;
            return;
        }
        if (!enable(dxgi, 0x2, {42, 55}) || !enable(d3d9, 0x2, {1}) || !enable(dxgkrnl, 0x8000000, {184})) {
            failure = Unavailable::permission;
            stop();
            return;
        }
        EVENT_TRACE_LOGFILEW logfile{};
        logfile.LoggerName = session_name.data();
        logfile.ProcessTraceMode = PROCESS_TRACE_MODE_REAL_TIME | PROCESS_TRACE_MODE_EVENT_RECORD | PROCESS_TRACE_MODE_RAW_TIMESTAMP;
        logfile.EventRecordCallback = event_callback;
        logfile.Context = this;
        trace = OpenTraceW(&logfile);
        if (trace == INVALID_PROCESSTRACE_HANDLE) { failure = Unavailable::read_failed; stop(); return; }
        failure = Unavailable::none;
        worker = std::thread([this] { ProcessTrace(&trace, 1, nullptr, nullptr); trace_stopped = true; });
    }

    ~Impl() { stop(); }

    bool enable(const GUID& provider, ULONGLONG keywords, std::initializer_list<USHORT> ids) {
        // Filter the trace session to only the frame-present event IDs.
        std::vector<std::byte> bytes(sizeof(EVENT_FILTER_EVENT_ID) + (ids.size() - 1) * sizeof(USHORT));
        auto* filter = reinterpret_cast<EVENT_FILTER_EVENT_ID*>(bytes.data());
        filter->FilterIn = TRUE;
        filter->Count = static_cast<USHORT>(ids.size());
        std::copy(ids.begin(), ids.end(), filter->Events);
        EVENT_FILTER_DESCRIPTOR descriptor{reinterpret_cast<ULONGLONG>(filter), static_cast<ULONG>(bytes.size()), EVENT_FILTER_TYPE_EVENT_ID};
        ENABLE_TRACE_PARAMETERS parameters{};
        parameters.Version = ENABLE_TRACE_PARAMETERS_VERSION_2;
        parameters.EnableFilterDesc = &descriptor;
        parameters.FilterDescCount = 1;
        return EnableTraceEx2(session, &provider, EVENT_CONTROL_CODE_ENABLE_PROVIDER, TRACE_LEVEL_INFORMATION, keywords, 0, 0, &parameters) == ERROR_SUCCESS;
    }

    void stop() {
        if (session) { ControlTraceW(session, session_name.c_str(), properties(), EVENT_TRACE_CONTROL_STOP); session = 0; }
        if (trace != INVALID_PROCESSTRACE_HANDLE) CloseTrace(trace);
        if (worker.joinable()) worker.join();
        trace = INVALID_PROCESSTRACE_HANDLE;
    }

    static void WINAPI event_callback(EVENT_RECORD* record) {
        if (auto* self = static_cast<Impl*>(record->UserContext)) self->on_event(*record);
    }

    void on_event(const EVENT_RECORD& record) {
        const auto& header = record.EventHeader;
        const auto id = header.EventDescriptor.Id;
        const auto pointer_size = (header.Flags & EVENT_HEADER_FLAG_32_BIT_HEADER) ? 4u : 8u;
        std::uint64_t swapchain = 0;
        int source = 0;
        if (IsEqualGUID(header.ProviderId, dxgi) && (id == 42 || id == 55)) {
            if (record.UserDataLength < pointer_size + sizeof(std::uint32_t)) return;
            std::uint32_t flags = 0;
            const auto* data = static_cast<const std::byte*>(record.UserData);
            std::memcpy(&flags, data + pointer_size, sizeof(flags));
            if (flags & 1) return;
            std::memcpy(&swapchain, data, pointer_size);
        } else if (IsEqualGUID(header.ProviderId, d3d9) && id == 1) {
            source = 1;
            if (record.UserDataLength >= pointer_size) std::memcpy(&swapchain, record.UserData, pointer_size);
        } else if (IsEqualGUID(header.ProviderId, dxgkrnl) && id == 184) {
            source = 2;
        } else return;

        const double time = static_cast<double>(header.TimeStamp.QuadPart) / frequency.QuadPart;
        std::scoped_lock lock(mutex);
        auto& chain = chains[{header.ProcessId, source, swapchain}];
        chain.arrival = std::chrono::steady_clock::now();
        if (!chain.timestamps.empty() && time < chain.timestamps.back()) return;
        chain.timestamps.push_back(time);
        while (chain.timestamps.size() > 1 && chain.timestamps.front() < time - 1) chain.timestamps.pop_front();
        while (chain.timestamps.size() > 2000) chain.timestamps.pop_front();
    }

    std::map<DWORD, double> process_rates() {
        std::map<DWORD, std::array<double, 3>> processes;
        const auto now = std::chrono::steady_clock::now();
        std::scoped_lock lock(mutex);
        for (auto it = chains.begin(); it != chains.end();) {
            auto& [key, chain] = *it;
            if (now - chain.arrival > std::chrono::milliseconds(2500)) { it = chains.erase(it); continue; }
            const auto [owner, source, swapchain] = key;
            (void)swapchain;
            if (owner != 0 && owner != GetCurrentProcessId() && chain.timestamps.size() >= 2) {
                const double elapsed = chain.timestamps.back() - chain.timestamps.front();
                if (elapsed > 0.05) {
                    auto& rates = processes[owner];
                    rates[source] = std::max(rates[source], (chain.timestamps.size() - 1) / elapsed);
                }
            }
            ++it;
        }
        std::map<DWORD, double> result;
        for (const auto& [pid, rates] : processes) {
            const double directx = std::max(rates[0], rates[1]);
            const double fps = directx > 0 && directx >= rates[2] / 2 ? directx : rates[2];
            if (fps > 0) result.emplace(pid, fps);
        }
        return result;
    }

    const Candidate& candidate(DWORD pid) {
        auto found = candidates.find(pid);
        if (found == candidates.end()) found = candidates.emplace(pid, inspect_process(pid)).first;
        return found->second;
    }

    bool recognized(DWORD pid, HWND window = nullptr) {
        const auto& info = candidate(pid);
        return is_game(info.path, info.name, window_title(window), info.registered, fills_monitor(window));
    }

    Reading game_reading(double fps) {
        const auto& info = candidate(game);
        auto source = std::wstring(L"ETW");
        if (!info.name.empty()) source += L" · " + std::filesystem::path(info.name).stem().wstring();
        return measured(Metric::fps, fps, std::move(source));
    }

    Reading read() {
        if (failure != Unavailable::none) return {std::nullopt, failure, L"ETW"};
        if (trace_stopped) return {std::nullopt, Unavailable::read_failed, L"ETW"};
        HWND foreground = GetForegroundWindow();
        DWORD pid = 0;
        GetWindowThreadProcessId(foreground, &pid);
        const auto rates = process_rates();
        std::erase_if(candidates, [&rates, pid](const auto& entry) { return entry.first != pid && !rates.contains(entry.first); });
        if (rates.contains(pid) && recognized(pid, foreground)) game = pid;
        if (const auto selected = rates.find(game); selected != rates.end()) return game_reading(selected->second);

        // The widget or launcher may have focus when capture starts. Select an independently recognized
        // game that is actually presenting frames, without requiring a full-screen foreground window.
        game = 0;
        double best_rate = 0;
        for (const auto& [process, fps] : rates) {
            if (fps > best_rate && recognized(process)) { game = process; best_rate = fps; }
        }
        if (game != 0) return game_reading(best_rate);
        if (pid && pid != GetCurrentProcessId() && recognized(pid, foreground)) {
            const auto& info = candidate(pid);
            auto source = std::wstring(L"ETW");
            if (!info.name.empty()) source += L" · " + std::filesystem::path(info.name).stem().wstring();
            return {std::nullopt, Unavailable::no_frames, std::move(source)};
        }
        return {std::nullopt, Unavailable::no_game, L"ETW"};
    }
};

FrameReader::FrameReader() : impl_(std::make_unique<Impl>()) {}
FrameReader::~FrameReader() = default;
Reading FrameReader::read() { return impl_->read(); }

} // namespace hw
