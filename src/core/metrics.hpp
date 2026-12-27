#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <deque>
#include <optional>
#include <string>
#include <string_view>

namespace hw {

enum class Metric : std::size_t { cpu, cpu_temperature, memory, gpu, gpu_temperature, fps, count };
inline constexpr std::size_t metric_count = static_cast<std::size_t>(Metric::count);

enum class Unavailable { none, starting, missing_device, unsupported, permission, read_failed, no_game, sdk_missing, pawnio_missing, no_frames };
enum class Alert { normal, warning, critical };

struct Reading {
    std::optional<double> value;
    Unavailable reason = Unavailable::unsupported;
    std::wstring source;
};

struct Snapshot {
    std::chrono::steady_clock::time_point time = std::chrono::steady_clock::now();
    std::chrono::steady_clock::time_point frame_time = time;
    std::array<Reading, metric_count> readings;
    std::wstring cpu_name;
    std::wstring gpu_name;
    std::wstring gpu_id;
    std::optional<double> memory_used_gib;
    std::optional<double> memory_total_gib;

    Reading& operator[](Metric metric) { return readings[static_cast<std::size_t>(metric)]; }
    const Reading& operator[](Metric metric) const { return readings[static_cast<std::size_t>(metric)]; }
};

struct Threshold {
    double warning;
    double critical;
    bool enabled = true;
};

struct HistoryPoint {
    std::chrono::steady_clock::time_point time;
    std::optional<double> value;
};

class History {
public:
    explicit History(std::chrono::seconds window = std::chrono::seconds(60)) : window_(window) {}
    void append(HistoryPoint point);
    const std::deque<HistoryPoint>& points() const { return points_; }
private:
    std::chrono::seconds window_;
    std::deque<HistoryPoint> points_;
};

std::optional<double> validate(Metric metric, double value);
Reading measured(Metric metric, double value, std::wstring source);
std::wstring_view name(Metric metric);
std::string_view identifier(Metric metric);
std::wstring_view reason_text(Unavailable reason);
std::wstring format(Metric metric, const Reading& reading, bool fahrenheit = false);
Alert evaluate(std::optional<double> value, const std::optional<Threshold>& threshold, Alert previous = Alert::normal);

} // namespace hw
