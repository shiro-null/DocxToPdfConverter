#include "core/d2p/DiagnosticLog.h"

#include <filesystem>
#include <fstream>
#include <mutex>

namespace CoreLogic {
namespace {

std::mutex diagnostic_log_mutex;
std::filesystem::path diagnostic_log_path() {
    const std::filesystem::path current_directory = std::filesystem::current_path();
    if (std::filesystem::is_directory(current_directory / "test_data")) {
        return current_directory / "test_data" / "text" / "diagnostics.txt";
    }
    return current_directory / ".." / "test_data" / "text" / "diagnostics.txt";
}

} // namespace

void DiagnosticLog::reset() {
    std::lock_guard<std::mutex> lock(diagnostic_log_mutex);
    const std::filesystem::path log_path = diagnostic_log_path();
    std::filesystem::create_directories(log_path.parent_path());
    std::ofstream output_stream(log_path, std::ios::trunc);
}

void DiagnosticLog::append(const std::string& component, const std::string& message) {
    std::lock_guard<std::mutex> lock(diagnostic_log_mutex);
    const std::filesystem::path log_path = diagnostic_log_path();
    std::filesystem::create_directories(log_path.parent_path());
    std::ofstream output_stream(log_path, std::ios::app);
    output_stream << "[" << component << "] " << message << '\n';
}

} // namespace CoreLogic