#pragma once

#include <filesystem>
#include <mutex>
#include <string_view>

namespace hw {

class FileLog {
public:
    explicit FileLog(bool enabled = true);
    void write(std::wstring_view message) noexcept;
private:
    std::filesystem::path directory_;
    std::mutex mutex_;
};

} // namespace hw
