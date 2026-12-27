#include "core/settings.hpp"

#include <Windows.h>
#include <ShlObj.h>
#include <json.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>

namespace hw {
namespace {

using json = nlohmann::json;
constexpr std::array<std::string_view, metric_count> keys = {"CpuLoad", "CpuTemperature", "Memory", "GpuLoad", "GpuTemperature", "FrameRate"};

std::string to_utf8(std::wstring_view value) {
    if (value.empty()) return {};
    const int count = WideCharToMultiByte(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), nullptr, 0, nullptr, nullptr);
    std::string result(static_cast<std::size_t>(count), '\0');
    WideCharToMultiByte(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), result.data(), count, nullptr, nullptr);
    return result;
}

std::wstring from_utf8(std::string_view value) {
    if (value.empty()) return {};
    const int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(), static_cast<int>(value.size()), nullptr, 0);
    if (count == 0) return {};
    std::wstring result(static_cast<std::size_t>(count), L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(), static_cast<int>(value.size()), result.data(), count);
    return result;
}

double bounded(double value, double low, double high, double fallback) {
    return std::isfinite(value) ? std::clamp(value, low, high) : fallback;
}

} // namespace

void Settings::normalize() {
    interval = bounded(interval, 0.5, 5, 1);
    fps_interval = bounded(fps_interval, 0.5, 5, 0.5);
    opacity = bounded(opacity, 0.6, 1, 0.92);
    scale = bounded(scale, 0.75, 2, 1);
    if (std::none_of(visible.begin(), visible.end(), [](bool value) { return value; })) visible.fill(true);
    if (accent.size() != 7 || accent.front() != '#' || accent.find_first_not_of("0123456789abcdefABCDEF", 1) != std::string::npos) accent = "#E32636";
    for (std::size_t index = 0; index < thresholds.size(); ++index) {
        auto& threshold = thresholds[index];
        if (!threshold) continue;
        const auto metric = static_cast<Metric>(index);
        if (metric == Metric::fps) { threshold.reset(); continue; }
        const double maximum = metric == Metric::cpu_temperature || metric == Metric::gpu_temperature ? 120 : 100;
        threshold->warning = bounded(threshold->warning, 1, maximum, maximum);
        threshold->critical = bounded(threshold->critical, 1, maximum, maximum);
        if (threshold->warning > threshold->critical) std::swap(threshold->warning, threshold->critical);
    }
}

std::filesystem::path settings_directory(bool demo) {
    PWSTR path = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &path))) return {};
    std::filesystem::path directory(path);
    CoTaskMemFree(path);
    return directory / L"HwWidgets-Cplus" / (demo ? L"demo" : L"");
}

Settings load_settings(const std::filesystem::path& path) {
    Settings settings;
    try {
        std::ifstream file(path);
        if (!file) return settings;
        const auto data = json::parse(file, nullptr, true, true);
        if (!data.is_object()) throw std::runtime_error("Settings must be a JSON object.");
        settings.interval = data.value("intervalSeconds", 1.0);
        settings.fps_interval = data.value("frameRateIntervalSeconds", 0.5);
        settings.scale = data.value("scale", 1.0);
        settings.opacity = data.value("opacity", 0.92);
        settings.fahrenheit = data.value("temperatureUnit", std::string("Celsius")) == "Fahrenheit";
        settings.locked = data.value("lockPosition", false);
        settings.click_through = data.value("clickThrough", false);
        settings.always_on_top = data.value("layer", std::string("AlwaysOnTop")) != "BehindOtherWindows";
        settings.widgets_visible = data.value("widgetsVisible", true);
        settings.first_run_complete = data.value("firstRunComplete", false);
        settings.pawnio_declined = data.value("pawnIoDeclined", false);
        settings.mode = data.value("displayMode", std::string("CompactPanel")) == "SeparateWidgets" ? DisplayMode::separate : DisplayMode::compact;
        const auto theme = data.value("theme", std::string("Dark"));
        settings.theme = theme == "Light" ? Theme::light : theme == "System" ? Theme::system : Theme::dark;
        if (data.contains("gpuId") && data["gpuId"].is_string()) settings.gpu_id = from_utf8(data["gpuId"].get<std::string>());
        settings.accent = data.value("accentColor", std::string("#E32636"));
        if (data.contains("visibleMetrics") && data["visibleMetrics"].is_array()) {
            settings.visible.fill(false);
            for (const auto& item : data["visibleMetrics"]) {
                const auto key = item.get<std::string>();
                for (std::size_t index = 0; index < keys.size(); ++index) if (keys[index] == key) settings.visible[index] = true;
            }
        }
        if (data.contains("thresholds") && data["thresholds"].is_object()) {
            for (std::size_t index = 0; index < keys.size(); ++index) {
                const auto key = std::string(keys[index]);
                if (!data["thresholds"].contains(key)) continue;
                const auto& entry = data["thresholds"][key];
                settings.thresholds[index] = Threshold{entry.at("warning").get<double>(), entry.at("critical").get<double>(), entry.value("isEnabled", true)};
            }
        }
        if (data.contains("positions") && data["positions"].is_object()) {
            for (auto entry = data["positions"].begin(); entry != data["positions"].end(); ++entry) {
                settings.positions[entry.key()] = {entry.value().at("x").get<int>(), entry.value().at("y").get<int>()};
            }
        }
        settings.normalize();
        return settings;
    } catch (const std::exception&) {
        std::error_code error;
        const auto stamp = std::chrono::system_clock::now().time_since_epoch().count();
        auto backup = path;
        backup += L".corrupt-" + std::to_wstring(stamp);
        std::filesystem::copy_file(path, backup, error);
        return Settings{};
    }
}

Settings load_or_import_settings(const std::filesystem::path& path, bool demo) {
    std::error_code error;
    if (std::filesystem::exists(path, error) || demo) return load_settings(path);
    PWSTR appdata = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &appdata))) return Settings{};
    const auto original = std::filesystem::path(appdata) / L"HwWidgets" / L"settings.json";
    CoTaskMemFree(appdata);
    if (!std::filesystem::exists(original, error)) return Settings{};
    // Import from a copy, so the C# configuration remains usable independently.
    std::filesystem::create_directories(path.parent_path(), error);
    if (error || !std::filesystem::copy_file(original, path, std::filesystem::copy_options::none, error)) return Settings{};
    return load_settings(path);
}

bool save_settings(const std::filesystem::path& path, const Settings& settings) {
    if (path.empty()) return false;
    try {
        json data = {
            {"intervalSeconds", settings.interval}, {"frameRateIntervalSeconds", settings.fps_interval},
            {"scale", settings.scale}, {"opacity", settings.opacity}, {"temperatureUnit", settings.fahrenheit ? "Fahrenheit" : "Celsius"},
            {"lockPosition", settings.locked}, {"clickThrough", settings.click_through}, {"layer", settings.always_on_top ? "AlwaysOnTop" : "BehindOtherWindows"},
            {"widgetsVisible", settings.widgets_visible}, {"firstRunComplete", settings.first_run_complete}, {"pawnIoDeclined", settings.pawnio_declined},
            {"displayMode", settings.mode == DisplayMode::separate ? "SeparateWidgets" : "CompactPanel"},
            {"theme", settings.theme == Theme::light ? "Light" : settings.theme == Theme::system ? "System" : "Dark"},
            {"gpuId", to_utf8(settings.gpu_id)}, {"accentColor", settings.accent}, {"schemaVersion", 1}
        };
        data["visibleMetrics"] = json::array();
        data["thresholds"] = json::object();
        data["positions"] = json::object();
        for (std::size_t index = 0; index < keys.size(); ++index) {
            if (settings.visible[index]) data["visibleMetrics"].push_back(keys[index]);
            if (settings.thresholds[index]) {
                const auto& threshold = *settings.thresholds[index];
                data["thresholds"][std::string(keys[index])] = {{"warning", threshold.warning}, {"critical", threshold.critical}, {"isEnabled", threshold.enabled}};
            }
        }
        for (const auto& [key, position] : settings.positions) data["positions"][key] = {{"x", position.x}, {"y", position.y}};
        std::filesystem::create_directories(path.parent_path());
        auto temporary = path;
        temporary += L".tmp";
        {
            std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
            file << data.dump(2);
            file.flush();
            if (!file) return false;
        }
        return MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != FALSE;
    } catch (const std::exception&) {
        return false;
    }
}

} // namespace hw
