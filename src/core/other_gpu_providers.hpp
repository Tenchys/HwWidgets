#pragma once

#include "core/adlx_provider.hpp"

namespace hw {

class OtherGpuProviders {
public:
    OtherGpuProviders();
    ~OtherGpuProviders();
    std::vector<GpuDevice> devices() const;
    bool read(Snapshot& sample, std::wstring_view id);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace hw
