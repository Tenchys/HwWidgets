#pragma once

#include "core/sensors.hpp"
#include "core/settings.hpp"

#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>

namespace hw {

class Monitor {
public:
    using Callback = std::function<void()>;
    Monitor(bool demo, Settings settings, Callback on_reading);
    ~Monitor();
    void update(Settings settings);
    void reset();
    Snapshot snapshot() const;
    std::vector<GpuDevice> gpus() const;
private:
    void run(std::stop_token stop);
    const bool demo_;
    Callback on_reading_;
    mutable std::mutex mutex_;
    std::condition_variable_any wake_;
    Settings settings_;
    Snapshot snapshot_;
    std::vector<GpuDevice> gpus_;
    bool reset_requested_ = false;
    bool settings_changed_ = false;
    std::jthread thread_;
};

} // namespace hw
