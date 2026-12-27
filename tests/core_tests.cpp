#include "core/sensors.hpp"
#include "core/game_detection.hpp"
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
void check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
}

int main() {
    using namespace hw;
    try {
        check(!validate(Metric::cpu_temperature, 0), "zero temperature is unavailable");
        check(!validate(Metric::gpu_temperature, std::numeric_limits<double>::quiet_NaN()), "NaN temperature is unavailable");
        check(validate(Metric::cpu, 0) == 0, "zero CPU usage is valid");
        check(validate(Metric::cpu, 120) == 100, "CPU usage is bounded");
        check(format(Metric::cpu_temperature, measured(Metric::cpu_temperature, 40, L"test"), true) == L"104 \u00B0F", "temperature conversion");
        check(evaluate(90, Threshold{80, 90}) == Alert::critical, "critical threshold");
        check(evaluate(89, Threshold{80, 90}, Alert::critical) == Alert::critical, "hysteresis avoids flicker");
        check(evaluate(70, Threshold{80, 90}, Alert::critical) == Alert::normal, "alert clears");
        History history;
        const auto now = std::chrono::steady_clock::now();
        history.append({now, 20});
        history.append({now + std::chrono::seconds(60), std::nullopt});
        history.append({now + std::chrono::seconds(61), 30});
        check(history.points().size() == 2 && !history.points().front().value, "history window preserves missing values");
        SensorReader demo(true);
        auto sample = demo.read();
        for (const auto& reading : sample.readings) check(reading.value.has_value(), "demo metric missing");
        check(sample.gpu_name == L"AMD Radeon RX 9070 XT", "demo GPU identity");
        check(is_game(L"C:\\Riot Games\\League of Legends\\Game\\League of Legends.exe", L"", L"", false, false), "League windowed game in the Riot library");
        check(is_game(L"", L"League of Legends.exe", L"", false, false), "League protected process with an inaccessible full path");
        check(is_game(L"", L"", L"League of Legends (TM) Client", false, false), "League game title when process details are unavailable");
        check(!is_game(L"C:\\Riot Games\\League of Legends\\LeagueClientUx.exe", L"", L"League of Legends", true, true), "League launcher excluded");
        check(!is_game(L"", L"RiotClientServices.exe", L"", false, true), "Riot launcher excluded even in fullscreen");
        check(is_game(L"D:\\Games\\OtherGame\\Game.exe", L"", L"", true, false), "registered game in custom folder");
        check(!is_game(L"C:\\Program Files\\Browser\\chrome.exe", L"", L"", true, true), "browser excluded even when fullscreen or registered");
        std::cout << "Core tests passed\n";
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << ex.what() << '\n';
        return 1;
    }
}
