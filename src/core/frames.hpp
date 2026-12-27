#pragma once

#include "core/metrics.hpp"
#include <memory>

namespace hw {

class FrameReader {
public:
    FrameReader();
    ~FrameReader();
    FrameReader(const FrameReader&) = delete;
    FrameReader& operator=(const FrameReader&) = delete;
    Reading read();
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace hw
