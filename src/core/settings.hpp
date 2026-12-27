#pragma once

#include "core/metrics.hpp"

#include <filesystem>
#include <map>

namespace hw {

enum class DisplayMode { compact, separate };
enum class Theme { system, light, dark };

struct WidgetPosition { int x = 0; int y = 0; };

struct Settings {
    std::array<bool, metric_count> visible{true, true, true, true, true, true};
    std::array<std::optional<Threshold>, metric_count> thresholds{
        std::nullopt, Threshold{80, 90}, Threshold{85, 95}, std::nullopt, Threshold{80, 88}, std::nullopt};
    double interval = 1.0;
    double fps_interval = 0.5;
    double scale = 1.0;
    double opacity = 0.92;
    bool fahrenheit = false;
    bool locked = false;
    bool click_through = false;
    bool always_on_top = true;
    bool widgets_visible = true;
    bool first_run_complete = false;
    bool pawnio_declined = false;
    DisplayMode mode = DisplayMode::compact;
    Theme theme = Theme::dark;
    std::wstring gpu_id;
    std::string accent = "#E32636";
    std::map<std::string, WidgetPosition> positions;

    void normalize();
};

std::filesystem::path settings_directory(bool demo = false);
Settings load_settings(const std::filesystem::path& path);
Settings load_or_import_settings(const std::filesystem::path& path, bool demo);
bool save_settings(const std::filesystem::path& path, const Settings& settings);

} // namespace hw
