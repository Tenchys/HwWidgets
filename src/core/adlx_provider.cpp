#include "core/adlx_provider.hpp"

#include <Windows.h>
#include <algorithm>

#ifdef HW_HAS_ADLX
#include <ADLX.h>
#include <IPerformanceMonitoring.h>
#endif

namespace hw {

struct AdlxProvider::Impl {
#ifdef HW_HAS_ADLX
    HMODULE module = nullptr;
    ADLXTerminate_Fn terminate = nullptr;
    bool initialized = false;
    adlx::IADLXSystem* system = nullptr;
    adlx::IADLXPerformanceMonitoringServicesPtr monitoring;
    struct Device {
        GpuDevice info;
        adlx::IADLXGPUPtr gpu;
    };
    std::vector<Device> adapters;

    Impl() {
        module = LoadLibraryExW(ADLX_DLL_NAMEW, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!module) return;
        const auto initialize = reinterpret_cast<ADLXInitialize2_Fn>(GetProcAddress(module, ADLX_INIT2_FUNCTION_NAME));
        terminate = reinterpret_cast<ADLXTerminate_Fn>(GetProcAddress(module, ADLX_TERMINATE_FUNCTION_NAME));
        if (!initialize || !terminate) return;

        adlx::IADLMapping* mapping = nullptr;
        if (!ADLX_SUCCEEDED(initialize(ADLX_FULL_VERSION, &system, &mapping)) || !system) return;
        initialized = true;
        if (!ADLX_SUCCEEDED(system->GetPerformanceMonitoringServices(&monitoring))) return;
        adlx::IADLXGPUListPtr list;
        if (!ADLX_SUCCEEDED(system->GetGPUs(&list))) return;

        for (auto index = list->Begin(); index != list->End(); ++index) {
            adlx::IADLXGPUPtr gpu;
            if (!ADLX_SUCCEEDED(list->At(index, &gpu))) continue;
            const char* label = nullptr;
            adlx_int identifier = 0;
            ADLX_GPU_TYPE type = GPUTYPE_UNDEFINED;
            if (!ADLX_SUCCEEDED(gpu->Name(&label)) || !label ||
                !ADLX_SUCCEEDED(gpu->UniqueId(&identifier))) continue;
            gpu->Type(&type);
            const std::string narrow(label);
            adapters.push_back({{L"adlx:" + std::to_wstring(identifier), std::wstring(narrow.begin(), narrow.end()), type == GPUTYPE_DISCRETE}, gpu});
        }
    }

    ~Impl() {
        adapters.clear();
        monitoring = nullptr;
        if (initialized) terminate();
        if (module) FreeLibrary(module);
    }
#endif
};

AdlxProvider::AdlxProvider() : impl_(std::make_unique<Impl>()) {}
AdlxProvider::~AdlxProvider() = default;

bool AdlxProvider::available() const {
#ifdef HW_HAS_ADLX
    return impl_->initialized && impl_->monitoring && !impl_->adapters.empty();
#else
    return false;
#endif
}

std::vector<GpuDevice> AdlxProvider::devices() const {
    std::vector<GpuDevice> result;
#ifdef HW_HAS_ADLX
    for (const auto& adapter : impl_->adapters) result.push_back(adapter.info);
#endif
    return result;
}

void AdlxProvider::read(Snapshot& snapshot, std::wstring_view preferred_id) {
    snapshot[Metric::gpu] = {std::nullopt, Unavailable::sdk_missing, L"AMD ADLX"};
    snapshot[Metric::gpu_temperature] = snapshot[Metric::gpu];
#ifdef HW_HAS_ADLX
    if (!available()) return;
    const auto& adapters = impl_->adapters;
    auto selected = std::find_if(adapters.begin(), adapters.end(), [preferred_id](const auto& adapter) { return adapter.info.id == preferred_id; });
    if (selected == adapters.end()) selected = std::find_if(adapters.begin(), adapters.end(), [](const auto& adapter) { return adapter.info.dedicated; });
    if (selected == adapters.end()) selected = adapters.begin();
    snapshot.gpu_name = selected->info.name;
    snapshot.gpu_id = selected->info.id;
    adlx::IADLXGPUMetricsPtr metrics;
    if (!ADLX_SUCCEEDED(impl_->monitoring->GetCurrentGPUMetrics(selected->gpu, &metrics))) {
        snapshot[Metric::gpu].reason = Unavailable::read_failed;
        snapshot[Metric::gpu_temperature].reason = Unavailable::read_failed;
        return;
    }

    adlx_double value = 0;
    if (ADLX_SUCCEEDED(metrics->GPUUsage(&value))) snapshot[Metric::gpu] = measured(Metric::gpu, value, L"AMD ADLX");
    else snapshot[Metric::gpu].reason = Unavailable::unsupported;
    if (ADLX_SUCCEEDED(metrics->GPUTemperature(&value))) snapshot[Metric::gpu_temperature] = measured(Metric::gpu_temperature, value, L"AMD ADLX");
    else snapshot[Metric::gpu_temperature].reason = Unavailable::unsupported;
#else
    (void)preferred_id;
#endif
}

} // namespace hw
