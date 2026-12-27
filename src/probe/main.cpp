#include "core/sensors.hpp"

#include <chrono>
#include <iostream>
#include <thread>

int wmain(int argc, wchar_t** argv) {
    const bool demo = argc > 1 && std::wstring_view(argv[1]) == L"--demo";
    hw::SensorReader reader(demo);
    reader.read();
    std::this_thread::sleep_for(std::chrono::seconds(1));
    const auto sample = reader.read();
    std::wcout << L"HwWidgets C++ Probe\nCPU: " << sample.cpu_name << L"\nGPU: " << sample.gpu_name << L"\n";
    for (std::size_t index = 0; index < hw::metric_count; ++index) {
        const auto metric = static_cast<hw::Metric>(index);
        const auto& reading = sample[metric];
        std::wcout << hw::name(metric) << L": " << hw::format(metric, reading) << L" [" << reading.source << L"]";
        if (!reading.value) std::wcout << L" - " << hw::reason_text(reading.reason);
        std::wcout << L"\n";
    }
    return 0;
}
