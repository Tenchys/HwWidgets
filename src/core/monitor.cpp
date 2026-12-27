#include "core/monitor.hpp"
#include "core/frames.hpp"
#include <utility>

namespace hw {

Monitor::Monitor(bool demo, Settings settings, Callback on_reading)
    : demo_(demo), on_reading_(std::move(on_reading)), settings_(std::move(settings)),
      thread_([this](std::stop_token stop) { run(stop); }) {}

Monitor::~Monitor() {
    thread_.request_stop();
    wake_.notify_all();
}

void Monitor::update(Settings settings) {
    std::scoped_lock lock(mutex_);
    settings_ = std::move(settings);
    settings_changed_ = true;
    wake_.notify_all();
}

void Monitor::reset() {
    std::scoped_lock lock(mutex_);
    reset_requested_ = true;
    wake_.notify_all();
}

Snapshot Monitor::snapshot() const {
    std::scoped_lock lock(mutex_);
    return snapshot_;
}

std::vector<GpuDevice> Monitor::gpus() const {
    std::scoped_lock lock(mutex_);
    return gpus_;
}

void Monitor::run(std::stop_token stop) {
    auto reader = std::make_unique<SensorReader>(demo_);
    std::unique_ptr<FrameReader> frames;
    auto next_hardware = std::chrono::steady_clock::time_point{};
    auto next_frame = std::chrono::steady_clock::time_point{};
    while (!stop.stop_requested()) {
        Settings settings;
        bool reset = false;
        {
            std::scoped_lock lock(mutex_);
            settings = settings_;
            settings_changed_ = false;
            reset = std::exchange(reset_requested_, false);
        }
        if (reset) {
            reader = std::make_unique<SensorReader>(demo_);
            frames.reset();
            next_hardware = {};
            next_frame = {};
        }
        const auto now = std::chrono::steady_clock::now();
        const bool measure_frames = !demo_ && settings.visible[static_cast<std::size_t>(Metric::fps)];
        if (measure_frames && !frames) frames = std::make_unique<FrameReader>();
        if (!measure_frames) frames.reset();
        if (now >= next_hardware) {
            auto sample = reader->read(settings.gpu_id);
            {
                std::scoped_lock lock(mutex_);
                if (!demo_) {
                    sample[Metric::fps] = snapshot_[Metric::fps];
                    sample.frame_time = snapshot_.frame_time;
                }
                snapshot_ = std::move(sample);
                gpus_ = reader->gpus();
            }
            next_hardware = now + std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<double>(settings.interval));
            on_reading_();
        }
        if (frames && now >= next_frame) {
            auto frame = frames->read();
            {
                std::scoped_lock lock(mutex_);
                snapshot_[Metric::fps] = std::move(frame);
                snapshot_.frame_time = std::chrono::steady_clock::now();
            }
            next_frame = now + std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<double>(settings.fps_interval));
            on_reading_();
        }
        {
            std::unique_lock lock(mutex_);
            const auto next = frames ? std::min(next_hardware, next_frame) : next_hardware;
            wake_.wait_until(lock, stop, next, [this] { return reset_requested_ || settings_changed_; });
            if (settings_changed_) {
                next_hardware = {};
                next_frame = {};
            }
        }
    }
}

} // namespace hw
