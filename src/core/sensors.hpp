#pragma once

#include "core/adlx_provider.hpp"
#include "core/pawnio_provider.hpp"
#include "core/other_gpu_providers.hpp"
#include <cstdint>

namespace hw {

class SensorReader {
public:
    explicit SensorReader(bool demo = false);
    Snapshot read(std::wstring_view preferred_gpu = {});
    std::vector<GpuDevice> gpus() const;
private:
    struct CpuTimes { std::uint64_t idle, kernel, user; };
    std::optional<CpuTimes> cpu_times_;
    std::wstring cpu_name_;
    bool demo_;
    unsigned demo_sample_ = 0;
    std::unique_ptr<AdlxProvider> adlx_;
    std::unique_ptr<OtherGpuProviders> other_gpus_;
    std::unique_ptr<PawnIoTemperature> pawnio_;
};

} // namespace hw
