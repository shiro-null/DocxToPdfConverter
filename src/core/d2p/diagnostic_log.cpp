#include "core/d2p/DiagnosticLog.h"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <mutex>
#include <sstream>

namespace CoreLogic {
namespace {

struct DiagnosticLoggerState {
    std::mutex mutex;
    std::ofstream file_stream;
    std::ostream* custom_stream = nullptr;
    std::filesystem::path configured_path;
    LogLevel min_level = LogLevel::Info;
    bool console_enabled = false;
    bool has_initialized_run = false;

    std::filesystem::path get_default_path() {
        if (!configured_path.empty()) {
            return configured_path;
        }
        const std::filesystem::path current_dir = std::filesystem::current_path();
        if (std::filesystem::is_directory(current_dir / "test_data")) {
            return current_dir / "test_data" / "text" / "diagnostics.log";
        }
        return current_dir / ".." / "test_data" / "text" / "diagnostics.log";
    }

    void ensure_stream_open() {
        if (!file_stream.is_open()) {
            const auto path = get_default_path();
            std::filesystem::create_directories(path.parent_path());
            
            // Truncate on first open per program run to replace old .log file
            const auto open_mode = has_initialized_run ? std::ios::app : (std::ios::out | std::ios::trunc);
            file_stream.open(path, open_mode);
            has_initialized_run = true;
        }
    }
};

DiagnosticLoggerState& get_state() {
    static DiagnosticLoggerState state;
    return state;
}

const char* to_string(LogLevel level) {
    switch (level) {
        case LogLevel::Trace:   return "TRACE";
        case LogLevel::Debug:   return "DEBUG";
        case LogLevel::Info:    return "INFO";
        case LogLevel::Warning: return "WARN";
        case LogLevel::Error:   return "ERROR";
    }
    return "UNKNOWN";
}

} // namespace

void DiagnosticLog::set_log_path(const std::filesystem::path& path) {
    auto& state = get_state();
    std::lock_guard<std::mutex> lock(state.mutex);
    if (state.file_stream.is_open()) {
        state.file_stream.close();
    }
    state.configured_path = path;
    state.has_initialized_run = false; // Reset so new file path gets truncated
}

void DiagnosticLog::set_min_level(LogLevel level) {
    auto& state = get_state();
    std::lock_guard<std::mutex> lock(state.mutex);
    state.min_level = level;
}

void DiagnosticLog::enable_console_output(bool enable) {
    auto& state = get_state();
    std::lock_guard<std::mutex> lock(state.mutex);
    state.console_enabled = enable;
}

void DiagnosticLog::set_custom_stream(std::ostream* stream) {
    auto& state = get_state();
    std::lock_guard<std::mutex> lock(state.mutex);
    state.custom_stream = stream;
}

void DiagnosticLog::reset() {
    auto& state = get_state();
    std::lock_guard<std::mutex> lock(state.mutex);
    if (state.file_stream.is_open()) {
        state.file_stream.close();
    }
    const auto path = state.get_default_path();
    std::filesystem::create_directories(path.parent_path());
    state.file_stream.open(path, std::ios::out | std::ios::trunc);
    state.has_initialized_run = true;
}

void DiagnosticLog::log(LogLevel level, std::string_view component, std::string_view message) {
    auto& state = get_state();
    std::lock_guard<std::mutex> lock(state.mutex);

    if (level < state.min_level) return;

    std::ostringstream formatted;
    formatted << "[" << component << "] " << message << "\n";
    const std::string log_str = formatted.str();

    // 1. Output to .log file stream
    state.ensure_stream_open();
    if (state.file_stream.is_open()) {
        state.file_stream << log_str;
        state.file_stream.flush();
    }

    // 2. Output to custom stream if bound
    if (state.custom_stream) {
        *state.custom_stream << log_str;
    }

    // 3. Output to console if enabled
    if (state.console_enabled) {
        if (level >= LogLevel::Warning) {
            std::cerr << log_str;
        } else {
            std::cout << log_str;
        }
    }
}

void DiagnosticLog::log_event(LogLevel level,
                               std::string_view component,
                               std::string_view event_type,
                               std::initializer_list<std::pair<std::string_view, std::string_view>> attributes) {
    std::ostringstream builder;
    builder << "event=" << event_type;
    for (const auto& [key, value] : attributes) {
        builder << " " << key << "=" << value;
    }
    log(level, component, builder.str());
}

// RAII Timer Implementation
ScopedDiagnosticTimer::ScopedDiagnosticTimer(std::string component, std::string operation)
    : component_(std::move(component)), operation_(std::move(operation)), start_time_(std::chrono::high_resolution_clock::now()) {}

ScopedDiagnosticTimer::~ScopedDiagnosticTimer() {
    const auto end_time = std::chrono::high_resolution_clock::now();
    const auto duration_us = std::chrono::duration_cast<std::chrono::microseconds>(end_time - start_time_).count();
    
    std::ostringstream msg;
    msg << "event=timer operation=" << operation_ << " duration_ms=" << (duration_us / 1000.0f);
    DiagnosticLog::log(LogLevel::Debug, component_, msg.str());
}

} // namespace CoreLogic