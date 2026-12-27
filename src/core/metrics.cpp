#include "core/metrics.hpp"

#include <algorithm>
#include <cmath>

namespace hw {

std::optional<double> validate(Metric metric, double value) {
    if (!std::isfinite(value)) return std::nullopt;
    switch (metric) {
    case Metric::cpu_temperature:
    case Metric::gpu_temperature:
        if (value <= 0 || value > 150) return std::nullopt;
        return value;
    case Metric::fps:
        if (value < 0) return std::nullopt;
        return value;
    default:
        if (value < 0) return std::nullopt;
        return std::min(value, 100.0);
    }
}

Reading measured(Metric metric, double value, std::wstring source) {
    const auto accepted = validate(metric, value);
    return {accepted, accepted ? Unavailable::none : Unavailable::read_failed, std::move(source)};
}

std::wstring_view name(Metric metric) {
    constexpr std::array<std::wstring_view, metric_count> names = {L"CPU", L"Temp. CPU", L"RAM", L"GPU", L"Temp. GPU", L"FPS"};
    return names.at(static_cast<std::size_t>(metric));
}

std::string_view identifier(Metric metric) {
    constexpr std::array<std::string_view, metric_count> names = {"CpuLoad", "CpuTemperature", "Memory", "GpuLoad", "GpuTemperature", "FrameRate"};
    return names.at(static_cast<std::size_t>(metric));
}

std::wstring_view reason_text(Unavailable reason) {
    switch (reason) {
    case Unavailable::none: return L"Disponible";
    case Unavailable::starting: return L"Iniciando lectura";
    case Unavailable::missing_device: return L"Dispositivo no detectado";
    case Unavailable::permission: return L"Permisos insuficientes";
    case Unavailable::read_failed: return L"Error de lectura";
    case Unavailable::no_game: return L"Sin juego activo";
    case Unavailable::no_frames: return L"Juego detectado, sin eventos de FPS";
    case Unavailable::sdk_missing: return L"Proveedor no disponible";
    case Unavailable::pawnio_missing: return L"PawnIO no instalado";
    default: return L"Sensor no compatible";
    }
}

std::wstring format(Metric metric, const Reading& reading, bool fahrenheit) {
    if (!reading.value) return L"N/D";
    double value = *reading.value;
    std::wstring suffix = L" %";
    if (metric == Metric::cpu_temperature || metric == Metric::gpu_temperature) {
        if (fahrenheit) value = value * 1.8 + 32.0;
        suffix = fahrenheit ? L" \u00B0F" : L" \u00B0C";
    } else if (metric == Metric::fps) {
        suffix.clear();
    }
    return std::to_wstring(std::lround(value)) + suffix;
}

void History::append(HistoryPoint point) {
    if (!points_.empty() && point.time < points_.back().time) points_.clear();
    points_.push_back(point);
    while (!points_.empty() && points_.front().time < point.time - window_) points_.pop_front();
    // Sampling at the supported 0.5 s cadence needs at most 121 points; bound even a faulty producer.
    while (points_.size() > 512) points_.pop_front();
}

Alert evaluate(std::optional<double> value, const std::optional<Threshold>& threshold, Alert previous) {
    if (!value || !threshold || !threshold->enabled) return Alert::normal;
    constexpr double hysteresis = 1.5;
    const double critical = threshold->critical - (previous == Alert::critical ? hysteresis : 0.0);
    const double warning = threshold->warning - (previous != Alert::normal ? hysteresis : 0.0);
    if (*value >= critical) return Alert::critical;
    return *value >= warning ? Alert::warning : Alert::normal;
}

} // namespace hw
