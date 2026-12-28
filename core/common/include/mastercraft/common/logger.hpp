#pragma once

#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <string_view>

namespace mastercraft::common {

enum class LogLevel {
    Debug,
    Info,
    Warn,
    Error
};

class Logger {
public:
    static Logger& instance();

    void set_level(LogLevel level) noexcept;
    [[nodiscard]] LogLevel level() const noexcept;

    bool set_log_file(const std::filesystem::path& path);
    void log(LogLevel level, std::string_view component, std::string_view message);

    void debug(std::string_view component, std::string_view message) { log(LogLevel::Debug, component, message); }
    void info(std::string_view component, std::string_view message) { log(LogLevel::Info, component, message); }
    void warn(std::string_view component, std::string_view message) { log(LogLevel::Warn, component, message); }
    void error(std::string_view component, std::string_view message) { log(LogLevel::Error, component, message); }

private:
    Logger() = default;
    mutable std::mutex mutex_;
    LogLevel min_level_{LogLevel::Info};
    std::ofstream file_stream_;
};

}  // namespace mastercraft::common
