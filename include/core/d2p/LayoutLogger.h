#pragma once
#include <string>
#include <fstream>
#include <mutex>
#include <filesystem>
#include <iostream>

namespace CoreLogic {

    enum class LogLevel {
        Off = 0,
        Error = 1,
        Warning = 2,
        Info = 3,
        Debug = 4
    };

    class LayoutLogger {
    private:
        LogLevel current_log_level = LogLevel::Info;
        bool is_console_output_enabled = true;
        bool is_file_output_enabled = true;
        
        std::filesystem::path log_directory_path = "log_runtime";
        std::filesystem::path log_file_path;
        std::ofstream log_file_stream;
        std::mutex logging_mutex;

        LayoutLogger() = default;
        ~LayoutLogger();

    public:
        LayoutLogger(const LayoutLogger&) = delete;
        LayoutLogger& operator=(const LayoutLogger&) = delete;

        static LayoutLogger& get_global_logger_instance();

        // Hàm khởi tạo và điều khiển Logger từ main hoặc Controller toàn hệ thống
        void initialize_logger(
            LogLevel input_log_level = LogLevel::Info,
            bool enable_console = true,
            bool enable_file = true,
            const std::string& custom_log_directory = "log_runtime"
        );

        void set_log_level(LogLevel new_log_level);
        void enable_console_output(bool enable_flag);
        void enable_file_output(bool enable_flag);

        // Các hàm ghi log theo cấp độ
        void log_critical(const std::string& component_name, const std::string& message);
        void log_error(const std::string& component_name, const std::string& message);
        void log_warning(const std::string& component_name, const std::string& message);
        void log_info(const std::string& component_name, const std::string& message);
        void log_debug(const std::string& component_name, const std::string& message);

        // Ghi log thông số Metric dạng chuẩn hóa cho Tester
        void log_metric_entry(const std::string& metric_category, const std::string& structured_payload);

    private:
        void write_log_entry(LogLevel message_level, const std::string& prefix_tag, const std::string& message_content);
        std::string get_current_timestamp_string();
    };

} // Kết thúc không gian tên CoreLogic