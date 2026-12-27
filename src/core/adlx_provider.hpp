#pragma once

#include "core/metrics.hpp"

#include <memory>
#include <vector>

namespace hw {

struct GpuDevice {
    std::wstring id;
    std::wstring name;
    bool dedicated = false;
};

class AdlxProvider {
public:
    AdlxProvider();
    ~AdlxProvider();
    AdlxProvider(const AdlxProvider&) = delete;
    AdlxProvider& operator=(const AdlxProvider&) = delete;
    std::vector<GpuDevice> devices() const;
    void read(Snapshot& snapshot, std::wstring_view preferred_id);
    bool available() const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace hw
