#include "core/sensors.hpp"

#include <Windows.h>
#include <intrin.h>
#include <array>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace hw {
namespace {

std::uint64_t file_time(const FILETIME& time) {
    return (static_cast<std::uint64_t>(time.dwHighDateTime) << 32) | time.dwLowDateTime;
}

std::wstring cpu_name() {
    std::array<int, 4> registers{};
    __cpuid(registers.data(), static_cast<int>(0x80000000u));
    if (static_cast<unsigned>(registers[0]) < 0x80000004u) return L"CPU";
    std::array<char, 49> label{};
    for (unsigned offset = 0; offset < 3; ++offset) {
        __cpuid(registers.data(), static_cast<int>(0x80000002u + offset));
        std::memcpy(label.data() + 16 * offset, registers.data(), 16);
    }
    const std::string text(label.data());
    const auto start = text.find_first_not_of(' ');
    if (start == std::string::npos) return L"CPU";
    const auto end = text.find_last_not_of(' ');
    return std::wstring(text.begin() + start, text.begin() + end + 1);
}

} // namespace

SensorReader::SensorReader(bool demo)
    : cpu_name_(cpu_name()), demo_(demo), adlx_(demo ? nullptr : std::make_unique<AdlxProvider>()),
      other_gpus_(demo ? nullptr : std::make_unique<OtherGpuProviders>()),
      pawnio_(demo ? nullptr : std::make_unique<PawnIoTemperature>(cpu_name_)) {}

std::vector<GpuDevice> SensorReader::gpus() const {
    if (demo_) return {{L"demo", L"AMD Radeon RX 9070 XT", true}};
    auto devices = adlx_->devices();
    auto other = other_gpus_->devices();
    devices.insert(devices.end(), other.begin(), other.end());
    return devices;
}

Snapshot SensorReader::read(std::wstring_view preferred_gpu) {
    Snapshot snapshot;
    snapshot.cpu_name = cpu_name_;
    if (demo_) {
        const double wave = std::sin(++demo_sample_ * 0.25);
        snapshot.cpu_name = L"AMD Ryzen 7 5800X";
        snapshot.gpu_name = L"AMD Radeon RX 9070 XT";
        snapshot.gpu_id = L"demo";
        const std::array<double, metric_count> values = {12 + wave * 4, 48 + wave * 3, 32 + wave * 2, 8 + wave * 5, 46 + wave * 2, 144 + wave * 5};
        for (std::size_t index = 0; index < values.size(); ++index) {
            const auto metric = static_cast<Metric>(index);
            snapshot[metric] = measured(metric, values[index], L"DEMO");
        }
        snapshot.memory_total_gib = 32;
        snapshot.memory_used_gib = values[2] * 0.32;
        return snapshot;
    }

    FILETIME idle{}, kernel{}, user{};
    snapshot[Metric::cpu] = {std::nullopt, Unavailable::starting, L"Win32"};
    if (GetSystemTimes(&idle, &kernel, &user)) {
        const CpuTimes current{file_time(idle), file_time(kernel), file_time(user)};
        if (cpu_times_ && current.idle >= cpu_times_->idle && current.kernel >= cpu_times_->kernel && current.user >= cpu_times_->user) {
            const auto total = current.kernel - cpu_times_->kernel + current.user - cpu_times_->user;
            const auto idle_delta = current.idle - cpu_times_->idle;
            if (total > 0 && idle_delta <= total) snapshot[Metric::cpu] = measured(Metric::cpu, 100.0 * (total - idle_delta) / total, L"Win32");
        }
        cpu_times_ = current;
    } else {
        snapshot[Metric::cpu].reason = Unavailable::read_failed;
    }

    MEMORYSTATUSEX memory{};
    memory.dwLength = sizeof(memory);
    snapshot[Metric::memory] = {std::nullopt, Unavailable::read_failed, L"Win32"};
    if (GlobalMemoryStatusEx(&memory) && memory.ullTotalPhys > 0 && memory.ullAvailPhys <= memory.ullTotalPhys) {
        constexpr double gib = 1024.0 * 1024.0 * 1024.0;
        snapshot.memory_used_gib = (memory.ullTotalPhys - memory.ullAvailPhys) / gib;
        snapshot.memory_total_gib = memory.ullTotalPhys / gib;
        snapshot[Metric::memory] = measured(Metric::memory, 100.0 * *snapshot.memory_used_gib / *snapshot.memory_total_gib, L"Win32");
    }
    snapshot[Metric::cpu_temperature] = pawnio_->read();
    snapshot[Metric::fps] = {std::nullopt, Unavailable::unsupported, L"ETW"};
    const auto devices = gpus();
    auto selected = std::find_if(devices.begin(), devices.end(), [preferred_gpu](const auto& device) { return device.id == preferred_gpu; });
    if (selected == devices.end()) selected = std::find_if(devices.begin(), devices.end(), [](const auto& device) { return device.dedicated; });
    if (selected == devices.end()) selected = devices.begin();
    if (selected == devices.end() || !other_gpus_->read(snapshot, selected->id)) adlx_->read(snapshot, selected == devices.end() ? preferred_gpu : selected->id);
    return snapshot;
}

} // namespace hw
