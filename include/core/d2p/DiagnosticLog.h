#pragma once

#include <chrono>
#include <filesystem>
#include <initializer_list>
#include <ostream>
#include <string>
#include <string_view>
#include <utility>

namespace CoreLogic {

enum class LogLevel {
    Trace = 0,
    Debug,
    Info,
    Warning,
    Error
};

class DiagnosticLog {
public:
    // Configuration API
    static void set_log_path(const std::filesystem::path& path);
    static void set_min_level(LogLevel level);
    static void enable_console_output(bool enable);
    static void set_custom_stream(std::ostream* stream);

    // Core Logging API
    static void reset();
    static void log(LogLevel level, std::string_view component, std::string_view message);

    // Key-Value Structured Event Logging
    static void log_event(LogLevel level, 
                          std::string_view component, 
                          std::string_view event_type,
                          std::initializer_list<std::pair<std::string_view, std::string_view>> attributes);

    // Backward-compatible overload
    static void append(const std::string& component, const std::string& message) {
        log(LogLevel::Info, component, message);
    }
};

// RAII Benchmark Timer
class ScopedDiagnosticTimer {
public:
    ScopedDiagnosticTimer(std::string component, std::string operation);
    ~ScopedDiagnosticTimer();

private:
    std::string component_;
    std::string operation_;
    std::chrono::high_resolution_clock::time_point start_time_;
};

} // namespace CoreLogic