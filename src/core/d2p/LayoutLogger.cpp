#include "core/d2p/LayoutLogger.h"
#include <chrono>
#include <iomanip>
#include <sstream>

namespace CoreLogic {

    LayoutLogger::~LayoutLogger() {
        std::lock_guard<std::mutex> lock_guard_instance(logging_mutex);
        if (log_file_stream.is_open() == true) {
            log_file_stream.flush();
            log_file_stream.close();
        }
    }

    LayoutLogger& LayoutLogger::get_global_logger_instance() {
        static LayoutLogger global_logger_instance;
        return global_logger_instance;
    }

    std::string LayoutLogger::get_current_timestamp_string() {
        const auto current_system_time = std::chrono::system_clock::now();
        const std::time_t current_time_t = std::chrono::system_clock::to_time_t(current_system_time);
        const auto current_milliseconds = std::chrono::duration_cast<std::chrono::milliseconds>(
            current_system_time.time_since_epoch()
        ) % 1000;

        std::stringstream timestamp_string_stream;
        std::tm local_time_structure;

#ifdef _WIN32
        localtime_s(&local_time_structure, &current_time_t);
#else
        localtime_r(&current_time_t, &local_time_structure);
#endif

        timestamp_string_stream << std::put_time(&local_time_structure, "%Y-%m-%d %H:%M:%S")
                                << '.' << std::setfill('0') << std::setw(3) << current_milliseconds.count();

        return timestamp_string_stream.str();
    }

    void LayoutLogger::initialize_logger(
        LogLevel input_log_level,
        bool enable_console,
        bool enable_file,
        const std::string& custom_log_directory
    ) {
        std::lock_guard<std::mutex> lock_guard_instance(logging_mutex);

        current_log_level = input_log_level;
        is_console_output_enabled = enable_console;
        is_file_output_enabled = enable_file;
        log_directory_path = custom_log_directory;

        if (is_file_output_enabled == true) {
            try {
                if (std::filesystem::exists(log_directory_path) == false) {
                    std::filesystem::create_directories(log_directory_path);
                }

                log_file_path = log_directory_path / "core_layout.log";

                if (log_file_stream.is_open() == true) {
                    log_file_stream.close();
                }

                log_file_stream.open(log_file_path, std::ios::out | std::ios::app);
                if (log_file_stream.is_open() == true) {
                    log_file_stream << "\n=======================================================\n"
                                    << "[" << get_current_timestamp_string() << "] === PHIÊN LÀM VIỆC DÀN TRANG MỚI ===\n"
                                    << "=======================================================\n";
                    log_file_stream.flush();
                }
            } catch (const std::exception& exception_instance) {
                std::cerr << "[LayoutLogger Error] Khong the khoi tao thu muc hoac tap tin log: " 
                          << exception_instance.what() << "\n";
            }
        }
    }

    void LayoutLogger::set_log_level(LogLevel new_log_level) {
        std::lock_guard<std::mutex> lock_guard_instance(logging_mutex);
        current_log_level = new_log_level;
    }

    void LayoutLogger::enable_console_output(bool enable_flag) {
        std::lock_guard<std::mutex> lock_guard_instance(logging_mutex);
        is_console_output_enabled = enable_flag;
    }

    void LayoutLogger::enable_file_output(bool enable_flag) {
        std::lock_guard<std::mutex> lock_guard_instance(logging_mutex);
        is_file_output_enabled = enable_flag;
    }

    void LayoutLogger::write_log_entry(
        LogLevel message_level, 
        const std::string& prefix_tag, 
        const std::string& message_content
    ) {
        if (current_log_level == LogLevel::Off || message_level > current_log_level) {
            return;
        }

        std::lock_guard<std::mutex> lock_guard_instance(logging_mutex);
        const std::string formatted_entry_string = "[" + get_current_timestamp_string() + "] [" + prefix_tag + "] " + message_content + "\n";

        if (is_console_output_enabled == true) {
            std::cerr << formatted_entry_string;
        }

        if (is_file_output_enabled == true && log_file_stream.is_open() == true) {
            log_file_stream << formatted_entry_string;
            log_file_stream.flush();
        }
    }

    void LayoutLogger::log_critical(const std::string& component_name, const std::string& message) {
        write_log_entry(LogLevel::Error, "CRITICAL - " + component_name, message);
    }

    void LayoutLogger::log_error(const std::string& component_name, const std::string& message) {
        write_log_entry(LogLevel::Error, "ERROR - " + component_name, message);
    }

    void LayoutLogger::log_warning(const std::string& component_name, const std::string& message) {
        write_log_entry(LogLevel::Warning, "WARN - " + component_name, message);
    }

    void LayoutLogger::log_info(const std::string& component_name, const std::string& message) {
        write_log_entry(LogLevel::Info, "INFO - " + component_name, message);
    }

    void LayoutLogger::log_debug(const std::string& component_name, const std::string& message) {
        write_log_entry(LogLevel::Debug, "DEBUG - " + component_name, message);
    }

    void LayoutLogger::log_metric_entry(const std::string& metric_category, const std::string& structured_payload) {
        write_log_entry(LogLevel::Info, metric_category, structured_payload);
    }

} // Kết thúc không gian tên CoreLogic