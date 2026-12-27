#include "core/pawnio_provider.hpp"

#include <Windows.h>
#include <ShlObj.h>
#include <intrin.h>

#include <array>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <vector>

namespace hw {
namespace {

enum class CpuFamily { unsupported, amd_zen, intel_core };

CpuFamily detect_cpu() {
    std::array<int, 4> registers{};
    __cpuid(registers.data(), 0);
    std::array<char, 13> vendor{};
    std::memcpy(vendor.data(), &registers[1], 4);
    std::memcpy(vendor.data() + 4, &registers[3], 4);
    std::memcpy(vendor.data() + 8, &registers[2], 4);
    __cpuid(registers.data(), 1);
    auto family = (static_cast<unsigned>(registers[0]) >> 8) & 0xF;
    if (family == 0xF) family += (static_cast<unsigned>(registers[0]) >> 20) & 0xFF;
    if (std::string_view(vendor.data()) == "AuthenticAMD" && (family == 0x17 || family == 0x19 || family == 0x1A)) return CpuFamily::amd_zen;
    if (std::string_view(vendor.data()) == "GenuineIntel" && family == 6) return CpuFamily::intel_core;
    return CpuFamily::unsupported;
}

std::filesystem::path executable_directory() {
    std::wstring path(32768, L'\0');
    const DWORD length = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
    if (!length || length >= path.size()) return {};
    path.resize(length);
    return std::filesystem::path(path).parent_path();
}

std::filesystem::path installed_library() {
    PWSTR program_files = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_ProgramFiles, 0, nullptr, &program_files))) return {};
    std::filesystem::path path(program_files);
    CoTaskMemFree(program_files);
    return path / L"PawnIO" / L"PawnIOLib.dll";
}

} // namespace

struct PawnIoTemperature::Impl {
    using Open = HRESULT(WINAPI*)(PHANDLE);
    using Load = HRESULT(WINAPI*)(HANDLE, const UCHAR*, SIZE_T);
    using Execute = HRESULT(WINAPI*)(HANDLE, PCSTR, const ULONG64*, SIZE_T, PULONG64, SIZE_T, PSIZE_T);
    using Close = HRESULT(WINAPI*)(HANDLE);

    CpuFamily family = detect_cpu();
    std::wstring cpu_name;
    HMODULE module = nullptr;
    HANDLE executor = nullptr;
    Execute execute = nullptr;
    Close close = nullptr;
    Unavailable reason = Unavailable::unsupported;
    double amd_offset = 0;

    explicit Impl(std::wstring name) : cpu_name(std::move(name)) {
        if (family == CpuFamily::unsupported) return;
        const auto library = installed_library();
        std::error_code error;
        if (library.empty() || !std::filesystem::exists(library, error)) { reason = Unavailable::pawnio_missing; return; }
        module = LoadLibraryExW(library.c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!module) { reason = Unavailable::read_failed; return; }
        const auto open = reinterpret_cast<Open>(GetProcAddress(module, "pawnio_open"));
        const auto load = reinterpret_cast<Load>(GetProcAddress(module, "pawnio_load"));
        execute = reinterpret_cast<Execute>(GetProcAddress(module, "pawnio_execute"));
        close = reinterpret_cast<Close>(GetProcAddress(module, "pawnio_close"));
        if (!open || !load || !execute || !close) { reason = Unavailable::read_failed; return; }
        const auto file = executable_directory() / L"modules" / (family == CpuFamily::amd_zen ? L"AMDFamily17.bin" : L"IntelMSR.bin");
        std::ifstream stream(file, std::ios::binary | std::ios::ate);
        if (!stream || stream.tellg() <= 0 || stream.tellg() > 65536) { reason = Unavailable::sdk_missing; return; }
        std::vector<UCHAR> data(static_cast<std::size_t>(stream.tellg()));
        stream.seekg(0);
        stream.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(data.size()));
        if (!stream) { reason = Unavailable::read_failed; return; }
        auto result = open(&executor);
        if (FAILED(result) || !executor) {
            reason = result == E_ACCESSDENIED ? Unavailable::permission : Unavailable::read_failed;
            return;
        }
        result = load(executor, data.data(), data.size());
        if (FAILED(result)) { reason = Unavailable::read_failed; return; }
        reason = Unavailable::none;
        if (cpu_name.find(L"1600X") != std::wstring::npos || cpu_name.find(L"1700X") != std::wstring::npos || cpu_name.find(L"1800X") != std::wstring::npos) amd_offset = 20;
        else if (cpu_name.find(L"Threadripper 19") != std::wstring::npos || cpu_name.find(L"Threadripper 29") != std::wstring::npos) amd_offset = 27;
        else if (cpu_name.find(L"2700X") != std::wstring::npos) amd_offset = 10;
    }

    ~Impl() {
        if (executor && close) close(executor);
        if (module) FreeLibrary(module);
    }

    std::optional<ULONG64> read_register(const char* function, ULONG64 address) const {
        ULONG64 result = 0;
        SIZE_T returned = 0;
        if (FAILED(execute(executor, function, &address, 1, &result, 1, &returned)) || returned != 1) return std::nullopt;
        return result;
    }

    Reading read() const {
        if (reason != Unavailable::none) return {std::nullopt, reason, L"PawnIO"};
        if (family == CpuFamily::amd_zen) {
            // AMD THM_TCON_CUR_TMP; the signed module restricts supported hardware and read addresses.
            // Thermal decoding references AMD family 17h PPR and Linux drivers/hwmon/k10temp.c.
            const auto raw = read_register("ioctl_read_smn", 0x00059800);
            if (!raw || static_cast<std::uint32_t>(*raw) == 0xffffffffu) return {std::nullopt, Unavailable::read_failed, L"PawnIO"};
            const auto code = static_cast<std::uint32_t>(*raw);
            double value = static_cast<double>(code >> 21) * 0.125 - amd_offset;
            if ((code & 0x80000u) != 0 || (code & 0x30000u) == 0x30000u) value -= 49.0;
            return measured(Metric::cpu_temperature, value, L"PawnIO (Tctl/Tdie)");
        }
        // IA32_TEMPERATURE_TARGET and package thermal digital sensor.
        const auto target = read_register("ioctl_read_msr", 0x1A2);
        auto status = read_register("ioctl_read_msr", 0x1B1);
        if (!status || ((*status & (1ull << 31)) == 0)) status = read_register("ioctl_read_msr", 0x19C);
        if (!target || !status || ((*status & (1ull << 31)) == 0)) return {std::nullopt, Unavailable::read_failed, L"PawnIO"};
        const double maximum = static_cast<double>((*target >> 16) & 0xff);
        const double delta = static_cast<double>((*status >> 16) & 0x7f);
        return measured(Metric::cpu_temperature, maximum - delta, L"PawnIO (DTS)");
    }
};

PawnIoTemperature::PawnIoTemperature(std::wstring name) : impl_(std::make_unique<Impl>(std::move(name))) {}
PawnIoTemperature::~PawnIoTemperature() = default;
Reading PawnIoTemperature::read() { return impl_->read(); }

} // namespace hw
