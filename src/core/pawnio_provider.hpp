#pragma once

#include "core/metrics.hpp"
#include <memory>

namespace hw {

class PawnIoTemperature {
public:
    explicit PawnIoTemperature(std::wstring cpu_name);
    ~PawnIoTemperature();
    PawnIoTemperature(const PawnIoTemperature&) = delete;
    PawnIoTemperature& operator=(const PawnIoTemperature&) = delete;
    Reading read();
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace hw
