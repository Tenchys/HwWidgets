#include "core/other_gpu_providers.hpp"

#include <Windows.h>
#include <ShlObj.h>

#define CTL_APIEXPORT
#define CTL_DLLEXPORT
#include <igcl_api.h>

#include <algorithm>
#include <array>
#include <filesystem>

namespace hw {
namespace {

class Library {
public:
    explicit Library(const wchar_t* name) : module_(LoadLibraryExW(name, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32)) {}
    ~Library() { if (module_) FreeLibrary(module_); }
    Library(const Library&) = delete;
    Library& operator=(const Library&) = delete;
    bool loaded() const { return module_ != nullptr; }
    template<class Function> Function function(const char* name) const {
        return module_ ? reinterpret_cast<Function>(GetProcAddress(module_, name)) : nullptr;
    }
private:
    HMODULE module_;
};

std::wstring widen(const char* text) {
    const std::string value(text);
    return std::wstring(value.begin(), value.end());
}

// NVML's public C ABI uses opaque device handles and two unsigned utilization fields.
struct NvmlUtilization { unsigned gpu; unsigned memory; };
using NvmlDevice = void*;
using NvmlInit = int(__cdecl*)();
using NvmlCount = int(__cdecl*)(unsigned*);
using NvmlIndex = int(__cdecl*)(unsigned, NvmlDevice*);
using NvmlLabel = int(__cdecl*)(NvmlDevice, char*, unsigned);
using NvmlUsage = int(__cdecl*)(NvmlDevice, NvmlUtilization*);
using NvmlTemperature = int(__cdecl*)(NvmlDevice, unsigned, unsigned*);

struct Nvidia {
    Library library{L"nvml.dll"};
    NvmlInit shutdown = library.function<NvmlInit>("nvmlShutdown");
    NvmlUsage usage = library.function<NvmlUsage>("nvmlDeviceGetUtilizationRates");
    NvmlTemperature temperature = library.function<NvmlTemperature>("nvmlDeviceGetTemperature");
    bool initialized = false;
    struct Adapter { GpuDevice info; NvmlDevice handle; };
    std::vector<Adapter> adapters;

    Nvidia() {
        const auto init = library.function<NvmlInit>("nvmlInit_v2");
        const auto count = library.function<NvmlCount>("nvmlDeviceGetCount_v2");
        const auto by_index = library.function<NvmlIndex>("nvmlDeviceGetHandleByIndex_v2");
        const auto name = library.function<NvmlLabel>("nvmlDeviceGetName");
        const auto uuid = library.function<NvmlLabel>("nvmlDeviceGetUUID");
        if (!init || !shutdown || !count || !by_index || !name || init() != 0) return;
        initialized = true;
        unsigned total = 0;
        if (count(&total) != 0 || total > 32) return;
        for (unsigned index = 0; index < total; ++index) {
            NvmlDevice device = nullptr;
            std::array<char, 128> label{}, serial{};
            if (by_index(index, &device) != 0 || name(device, label.data(), static_cast<unsigned>(label.size())) != 0) continue;
            const auto id = uuid && uuid(device, serial.data(), static_cast<unsigned>(serial.size())) == 0 ? widen(serial.data()) : std::to_wstring(index);
            adapters.push_back({{L"nvml:" + id, widen(label.data()), true}, device});
        }
    }
    ~Nvidia() { if (initialized) shutdown(); }

    bool read(Snapshot& sample, std::wstring_view id) const {
        const auto found = std::find_if(adapters.begin(), adapters.end(), [id](const auto& adapter) { return adapter.info.id == id; });
        if (found == adapters.end()) return false;
        sample.gpu_id = found->info.id;
        sample.gpu_name = found->info.name;
        sample[Metric::gpu] = {std::nullopt, Unavailable::unsupported, L"NVIDIA NVML"};
        sample[Metric::gpu_temperature] = sample[Metric::gpu];
        NvmlUtilization values{};
        unsigned degrees = 0;
        if (usage && usage(found->handle, &values) == 0) sample[Metric::gpu] = measured(Metric::gpu, values.gpu, L"NVIDIA NVML");
        if (temperature && temperature(found->handle, 0, &degrees) == 0) sample[Metric::gpu_temperature] = measured(Metric::gpu_temperature, degrees, L"NVIDIA NVML");
        return true;
    }
};

struct Intel {
    Library library{L"ControlLib.dll"};
    decltype(&ctlClose) close = library.function<decltype(&ctlClose)>("ctlClose");
    decltype(&ctlPowerTelemetryGet) telemetry = library.function<decltype(&ctlPowerTelemetryGet)>("ctlPowerTelemetryGet");
    ctl_api_handle_t api = nullptr;
    struct Adapter {
        GpuDevice info;
        ctl_device_adapter_handle_t handle;
        std::optional<double> last_time, last_activity;
    };
    std::vector<Adapter> adapters;

    Intel() {
        const auto init = library.function<decltype(&ctlInit)>("ctlInit");
        const auto enumerate = library.function<decltype(&ctlEnumerateDevices)>("ctlEnumerateDevices");
        const auto properties = library.function<decltype(&ctlGetDeviceProperties)>("ctlGetDeviceProperties");
        if (!init || !close || !enumerate || !properties || !telemetry) return;
        ctl_init_args_t arguments{};
        arguments.Size = sizeof(arguments);
        arguments.AppVersion = CTL_IMPL_VERSION;
        arguments.flags = CTL_INIT_FLAG_USE_LEVEL_ZERO;
        if (init(&arguments, &api) != CTL_RESULT_SUCCESS) { api = nullptr; return; }
        uint32_t count = 0;
        if (enumerate(api, &count, nullptr) != CTL_RESULT_SUCCESS || count > 32 || !count) return;
        std::vector<ctl_device_adapter_handle_t> handles(count);
        if (enumerate(api, &count, handles.data()) != CTL_RESULT_SUCCESS) return;
        for (auto handle : handles) {
            LUID luid{};
            ctl_device_adapter_properties_t info{};
            info.Size = sizeof(info);
            info.Version = 2;
            info.pDeviceID = &luid;
            info.device_id_size = sizeof(luid);
            if (properties(handle, &info) != CTL_RESULT_SUCCESS || info.device_type != CTL_DEVICE_TYPE_GRAPHICS || info.pci_vendor_id != 0x8086) continue;
            const auto& bdf = info.adapter_bdf;
            const auto id = L"igcl:" + std::to_wstring(bdf.bus) + L":" + std::to_wstring(bdf.device) + L":" + std::to_wstring(bdf.function);
            adapters.push_back({{id, widen(info.name), (info.graphics_adapter_properties & CTL_ADAPTER_PROPERTIES_FLAG_INTEGRATED) == 0}, handle, {}, {}});
        }
    }
    ~Intel() { if (api) close(api); }

    static std::optional<double> sensor(const ctl_oc_telemetry_item_t& item) {
        return item.bSupported && item.type == CTL_DATA_TYPE_DOUBLE ? std::optional<double>(item.value.datadouble) : std::nullopt;
    }

    bool read(Snapshot& sample, std::wstring_view id) {
        const auto found = std::find_if(adapters.begin(), adapters.end(), [id](const auto& adapter) { return adapter.info.id == id; });
        if (found == adapters.end()) return false;
        sample.gpu_id = found->info.id;
        sample.gpu_name = found->info.name;
        sample[Metric::gpu] = {std::nullopt, Unavailable::unsupported, L"Intel IGCL"};
        sample[Metric::gpu_temperature] = sample[Metric::gpu];
        ctl_power_telemetry_t data{};
        data.Size = sizeof(data);
        if (telemetry(found->handle, &data) != CTL_RESULT_SUCCESS) return true;
        if (const auto temp = sensor(data.gpuCurrentTemperature)) sample[Metric::gpu_temperature] = measured(Metric::gpu_temperature, *temp, L"Intel IGCL");
        const auto time = sensor(data.timeStamp);
        const auto activity = sensor(data.globalActivityCounter);
        if (time && activity) {
            if (found->last_time && found->last_activity && *time > *found->last_time && *activity >= *found->last_activity) {
                sample[Metric::gpu] = measured(Metric::gpu, 100 * (*activity - *found->last_activity) / (*time - *found->last_time), L"Intel IGCL");
            } else sample[Metric::gpu].reason = Unavailable::starting;
            found->last_time = time;
            found->last_activity = activity;
        }
        return true;
    }
};

} // namespace

struct OtherGpuProviders::Impl { Nvidia nvidia; Intel intel; };
OtherGpuProviders::OtherGpuProviders() : impl_(std::make_unique<Impl>()) {}
OtherGpuProviders::~OtherGpuProviders() = default;

std::vector<GpuDevice> OtherGpuProviders::devices() const {
    std::vector<GpuDevice> devices;
    for (const auto& adapter : impl_->nvidia.adapters) devices.push_back(adapter.info);
    for (const auto& adapter : impl_->intel.adapters) devices.push_back(adapter.info);
    return devices;
}

bool OtherGpuProviders::read(Snapshot& sample, std::wstring_view id) {
    return impl_->nvidia.read(sample, id) || impl_->intel.read(sample, id);
}

} // namespace hw
