#include "core/file_log.hpp"

#include <Windows.h>
#include <ShlObj.h>
#include <fstream>
#include <string>

namespace hw {

FileLog::FileLog(bool enabled) {
    if (!enabled) return;
    PWSTR path = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &path))) {
        directory_ = std::filesystem::path(path) / L"HwWidgets-Cplus" / L"logs";
        CoTaskMemFree(path);
    }
}

void FileLog::write(std::wstring_view message) noexcept {
    if (directory_.empty()) return;
    try {
        std::scoped_lock lock(mutex_);
        std::filesystem::create_directories(directory_);
        const auto current = directory_ / L"hwwidgets.log";
        std::error_code error;
        if (std::filesystem::file_size(current, error) >= 1024 * 1024 && !error) {
            for (int index = 4; index >= 1; --index) {
                const auto previous = index == 1 ? current : directory_ / (L"hwwidgets." + std::to_wstring(index - 1) + L".log");
                const auto next = directory_ / (L"hwwidgets." + std::to_wstring(index) + L".log");
                if (std::filesystem::exists(previous)) MoveFileExW(previous.c_str(), next.c_str(), MOVEFILE_REPLACE_EXISTING);
            }
        }
        SYSTEMTIME time{};
        GetLocalTime(&time);
        char timestamp[40]{};
        sprintf_s(timestamp, "%04u-%02u-%02u %02u:%02u:%02u ", time.wYear, time.wMonth, time.wDay, time.wHour, time.wMinute, time.wSecond);
        const int length = WideCharToMultiByte(CP_UTF8, 0, message.data(), static_cast<int>(message.size()), nullptr, 0, nullptr, nullptr);
        std::string text(static_cast<std::size_t>(length), '\0');
        if (length) WideCharToMultiByte(CP_UTF8, 0, message.data(), static_cast<int>(message.size()), text.data(), length, nullptr, nullptr);
        std::ofstream file(current, std::ios::binary | std::ios::app);
        file << timestamp << text << '\n';
    } catch (...) {
        // Recording diagnostics must never interrupt monitoring.
    }
}

} // namespace hw
