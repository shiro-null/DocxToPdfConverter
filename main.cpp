#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <system_error>
#include <variant>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#endif

#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif

#include "core/d2p/DocumentData.h"
#include "core/d2p/LayoutEngine.h"
#include "core/d2p/LayoutLogger.h"
#include "readers/d2p/DocxReader.h"
#include "writers/d2p/PdfWriter.h"

namespace {

    struct CommandLineArgumentItem {
        std::string utf8_text;
        std::filesystem::path filesystem_path;
    };

    class StreamRedirectorGuard {
    private:
        std::streambuf* original_standard_output_buffer = nullptr;
        std::streambuf* original_standard_error_buffer = nullptr;
        std::ofstream log_file_stream;
        std::filesystem::path active_log_file_path_;

    public:
        explicit StreamRedirectorGuard(const std::vector<std::filesystem::path>& candidate_log_paths) {
            for (const std::filesystem::path& candidate_path : candidate_log_paths) {
                if (candidate_path.empty()) {
                    continue;
                }
                std::error_code directory_error;
                if (candidate_path.has_parent_path()) {
                    std::filesystem::create_directories(candidate_path.parent_path(), directory_error);
                }
                log_file_stream.clear();
                log_file_stream.open(candidate_path, std::ios::out | std::ios::trunc);
                if (log_file_stream.is_open() == true) {
                    active_log_file_path_ = candidate_path;
                    original_standard_output_buffer = std::cout.rdbuf(log_file_stream.rdbuf());
                    original_standard_error_buffer = std::cerr.rdbuf(log_file_stream.rdbuf());
                    break;
                }
            }
        }

        ~StreamRedirectorGuard() {
            if (original_standard_output_buffer != nullptr) {
                std::cout.rdbuf(original_standard_output_buffer);
            }
            if (original_standard_error_buffer != nullptr) {
                std::cerr.rdbuf(original_standard_error_buffer);
            }
            if (log_file_stream.is_open() == true) {
                log_file_stream.flush();
                log_file_stream.close();
            }
        }

        bool is_redirected_successfully() const {
            return log_file_stream.is_open();
        }

        const std::filesystem::path& active_log_file_path() const {
            return active_log_file_path_;
        }

        StreamRedirectorGuard(const StreamRedirectorGuard&) = delete;
        StreamRedirectorGuard& operator=(const StreamRedirectorGuard&) = delete;
    };

    std::filesystem::path get_current_executable_directory_path() {
#ifdef _WIN32
        std::vector<wchar_t> executable_path_buffer(1024, L'\0');
        while (true) {
            const DWORD copied_length = GetModuleFileNameW(
                nullptr,
                executable_path_buffer.data(),
                static_cast<DWORD>(executable_path_buffer.size())
            );
            if (copied_length == 0) {
                return {};
            }
            if (copied_length < static_cast<DWORD>(executable_path_buffer.size())) {
                const std::filesystem::path executable_path(
                    std::wstring(executable_path_buffer.data(), copied_length)
                );
                return executable_path.parent_path();
            }
            if (executable_path_buffer.size() >= 32768U) {
                return {};
            }
            executable_path_buffer.resize(executable_path_buffer.size() * 2U, L'\0');
        }
#elif defined(__APPLE__)
        std::uint32_t required_buffer_size = 0;
        _NSGetExecutablePath(nullptr, &required_buffer_size);
        if (required_buffer_size == 0) {
            return {};
        }
        std::vector<char> executable_path_buffer(required_buffer_size, '\0');
        if (_NSGetExecutablePath(executable_path_buffer.data(), &required_buffer_size) != 0) {
            return {};
        }
        std::error_code canonical_error;
        const std::filesystem::path canonical_executable_path = std::filesystem::canonical(
            std::filesystem::path(executable_path_buffer.data()),
            canonical_error
        );
        if (!canonical_error && !canonical_executable_path.empty()) {
            return canonical_executable_path.parent_path();
        }
        return std::filesystem::path(executable_path_buffer.data()).lexically_normal().parent_path();
#elif defined(__linux__)
        std::error_code symlink_error;
        const std::filesystem::path executable_path =
            std::filesystem::read_symlink("/proc/self/exe", symlink_error);
        if (symlink_error || executable_path.empty()) {
            return {};
        }
        return executable_path.parent_path();
#else
        return {};
#endif
    }

    std::vector<std::filesystem::path> build_default_log_file_candidates() {
        constexpr const char* DEFAULT_LOG_FILE_NAME = "docx_to_pdf_execution.log";
        std::vector<std::filesystem::path> candidates;

        auto append_candidate_directory = [&](const std::filesystem::path& directory_path) {
            if (directory_path.empty()) {
                return;
            }
            const std::filesystem::path candidate_path =
                (directory_path / DEFAULT_LOG_FILE_NAME).lexically_normal();
            if (std::find(candidates.begin(), candidates.end(), candidate_path) == candidates.end()) {
                candidates.push_back(candidate_path);
            }
        };

        append_candidate_directory(get_current_executable_directory_path());

        std::error_code current_path_error;
        const std::filesystem::path current_working_directory =
            std::filesystem::current_path(current_path_error);
        if (!current_path_error) {
            append_candidate_directory(current_working_directory);
        }

        std::error_code temporary_directory_error;
        const std::filesystem::path system_temporary_directory =
            std::filesystem::temp_directory_path(temporary_directory_error);
        if (!temporary_directory_error) {
            append_candidate_directory(system_temporary_directory);
        }

        if (candidates.empty()) {
            candidates.emplace_back(DEFAULT_LOG_FILE_NAME);
        }

        return candidates;
    }

    class TemporaryDirectoryCleanupGuard {
    private:
        std::filesystem::path target_directory_path;

    public:
        explicit TemporaryDirectoryCleanupGuard(std::filesystem::path directory_path)
            : target_directory_path(std::move(directory_path)) {
        }

        ~TemporaryDirectoryCleanupGuard() {
            if (target_directory_path.empty()) {
                return;
            }
            std::error_code remove_error;
            if (std::filesystem::exists(target_directory_path, remove_error)) {
                std::filesystem::remove_all(target_directory_path, remove_error);
            }
        }

        TemporaryDirectoryCleanupGuard(const TemporaryDirectoryCleanupGuard&) = delete;
        TemporaryDirectoryCleanupGuard& operator=(const TemporaryDirectoryCleanupGuard&) = delete;
    };

#ifdef _WIN32
    std::string convert_wide_string_to_utf8(const std::wstring& wide_text) {
        if (wide_text.empty()) {
            return "";
        }
        const int required_size = WideCharToMultiByte(
            CP_UTF8,
            0,
            wide_text.data(),
            static_cast<int>(wide_text.size()),
            nullptr,
            0,
            nullptr,
            nullptr
        );
        if (required_size <= 0) {
            return "";
        }
        std::string utf8_result(static_cast<std::size_t>(required_size), '\0');
        WideCharToMultiByte(
            CP_UTF8,
            0,
            wide_text.data(),
            static_cast<int>(wide_text.size()),
            utf8_result.data(),
            required_size,
            nullptr,
            nullptr
        );
        return utf8_result;
    }

    std::vector<CommandLineArgumentItem> collect_command_line_arguments(int argument_count, char* argument_values[]) {
        std::vector<CommandLineArgumentItem> collected_arguments;
        int wide_argument_count = 0;
        wchar_t** wide_argument_values = CommandLineToArgvW(GetCommandLineW(), &wide_argument_count);
        if (wide_argument_values != nullptr && wide_argument_count > 0) {
            collected_arguments.reserve(static_cast<std::size_t>(wide_argument_count));
            for (int index = 0; index < wide_argument_count; ++index) {
                const std::wstring wide_argument(wide_argument_values[index]);
                CommandLineArgumentItem argument_item;
                argument_item.utf8_text = convert_wide_string_to_utf8(wide_argument);
                argument_item.filesystem_path = std::filesystem::path(wide_argument);
                collected_arguments.push_back(std::move(argument_item));
            }
            LocalFree(wide_argument_values);
            return collected_arguments;
        }

        collected_arguments.reserve(static_cast<std::size_t>(argument_count));
        for (int index = 0; index < argument_count; ++index) {
            CommandLineArgumentItem argument_item;
            argument_item.utf8_text = argument_values[index];
            argument_item.filesystem_path = std::filesystem::u8path(argument_item.utf8_text);
            collected_arguments.push_back(std::move(argument_item));
        }
        return collected_arguments;
    }
#else
    std::vector<CommandLineArgumentItem> collect_command_line_arguments(int argument_count, char* argument_values[]) {
        std::vector<CommandLineArgumentItem> collected_arguments;
        collected_arguments.reserve(static_cast<std::size_t>(argument_count));
        for (int index = 0; index < argument_count; ++index) {
            CommandLineArgumentItem argument_item;
            argument_item.utf8_text = argument_values[index];
            argument_item.filesystem_path = std::filesystem::path(argument_values[index]);
            collected_arguments.push_back(std::move(argument_item));
        }
        return collected_arguments;
    }
#endif

    void print_usage_instructions(std::ostream& output_stream) {
        output_stream
            << "Cach su dung:\n"
            << "  DocxToPdfConverter --real <input.docx> [tuy chon]\n"
            << "  DocxToPdfConverter --demo [tuy chon]\n\n"
            << "Tuy chon:\n"
            << "  -o, --output <output.pdf>                    Duong dan tep PDF dau ra.\n"
            << "  --missing-font-policy <substitute|reserve-blank>\n"
            << "                                               Chinh sach xu ly thieu phong (mac dinh: substitute).\n"
            << "  --log <log_file.log>                         Duong dan tep ghi nhat ky chi tiet.\n"
            << "  -h, --help                                   Hien thi huong dan nay.\n";
    }

    void print_core_diagnostics_summary(
        std::ostream& output_stream,
        const CoreLogic::DocumentDataOutput& layout_output
    ) {
        std::size_t information_count = 0;
        std::size_t warning_count = 0;
        std::size_t error_count = 0;
        std::size_t critical_count = 0;

        for (const CoreLogic::LayoutDiagnosticRecord& diagnostic_record : layout_output.diagnostic_records) {
            if (diagnostic_record.severity_level == CoreLogic::DiagnosticSeverityLevel::Information) {
                ++information_count;
            } else if (diagnostic_record.severity_level == CoreLogic::DiagnosticSeverityLevel::Warning) {
                ++warning_count;
            } else if (diagnostic_record.severity_level == CoreLogic::DiagnosticSeverityLevel::Error) {
                ++error_count;
            } else if (diagnostic_record.severity_level == CoreLogic::DiagnosticSeverityLevel::Critical) {
                ++critical_count;
            }
        }

        output_stream << "[Core] Trang dau ra: " << layout_output.output_pages.size()
                      << " | Chan doan: Info=" << information_count
                      << ", Warning=" << warning_count
                      << ", Error=" << error_count
                      << ", Critical=" << critical_count << "\n";

        constexpr std::size_t MAXIMUM_PRINTED_ERRORS = 20;
        std::size_t printed_error_count = 0;
        for (const CoreLogic::LayoutDiagnosticRecord& diagnostic_record : layout_output.diagnostic_records) {
            if (diagnostic_record.severity_level != CoreLogic::DiagnosticSeverityLevel::Error &&
                diagnostic_record.severity_level != CoreLogic::DiagnosticSeverityLevel::Critical) {
                continue;
            }
            if (printed_error_count >= MAXIMUM_PRINTED_ERRORS) {
                output_stream << "  ... con nhieu loi khac trong tep nhat ky.\n";
                break;
            }
            const char* severity_label =
                (diagnostic_record.severity_level == CoreLogic::DiagnosticSeverityLevel::Critical)
                    ? "CRITICAL"
                    : "ERROR";
            output_stream << "  [" << severity_label << "][" << diagnostic_record.component_name << "] "
                          << diagnostic_record.error_message << "\n";
            ++printed_error_count;
        }
    }

    CoreLogic::DocumentDataInput generate_mock_document_data() {
        CoreLogic::DocumentDataInput mock_input_data;

        mock_input_data.page_setup.page_width_in_points = 595.28f;
        mock_input_data.page_setup.page_height_in_points = 841.89f;
        mock_input_data.page_setup.margin_left_in_points = 72.0f;
        mock_input_data.page_setup.margin_right_in_points = 72.0f;
        mock_input_data.page_setup.margin_top_in_points = 72.0f;
        mock_input_data.page_setup.margin_bottom_in_points = 72.0f;

        CoreLogic::InputParagraph first_mock_paragraph;
        first_mock_paragraph.paragraph_format.alignment_type = CoreLogic::ParagraphFormat::AlignmentType::Center;
        first_mock_paragraph.paragraph_format.line_spacing_multiplier = 1.15f;
        first_mock_paragraph.paragraph_format.space_after_in_points = 20.0f;

        CoreLogic::InputTextRun header_text_run;
        header_text_run.text_content = "BAO CAO THU TIEU CHUAN LAYOUT ENGINE 2D";
        header_text_run.font_family = "Noto Sans";
        header_text_run.font_size = 18.0f;
        header_text_run.is_bold = true;

        first_mock_paragraph.text_runs.push_back(std::move(header_text_run));

        CoreLogic::DocumentBlock first_document_block;
        first_document_block.block_element = std::move(first_mock_paragraph);
        mock_input_data.document_blocks.push_back(std::move(first_document_block));

        return mock_input_data;
    }

    double calculate_elapsed_milliseconds(
        const std::chrono::steady_clock::time_point& start_time_point,
        const std::chrono::steady_clock::time_point& end_time_point
    ) {
        const std::chrono::duration<double, std::milli> elapsed_duration =
            end_time_point - start_time_point;
        return elapsed_duration.count();
    }

    std::string format_milliseconds_value(double elapsed_milliseconds) {
        std::ostringstream formatted_stream;
        formatted_stream << std::fixed << std::setprecision(2) << elapsed_milliseconds << " ms";
        return formatted_stream.str();
    }

    bool get_boolean_extension_attribute_or(
        const CoreLogic::DynamicAttributeMap& extension_attributes,
        const std::string& attribute_key,
        bool default_value
    ) {
        const auto iterator = extension_attributes.find(attribute_key);
        if (iterator == extension_attributes.end()) {
            return default_value;
        }
        if (const bool* stored_boolean = std::get_if<bool>(&iterator->second)) {
            return *stored_boolean;
        }
        return default_value;
    }

    std::string get_string_extension_attribute_or(
        const CoreLogic::DynamicAttributeMap& extension_attributes,
        const std::string& attribute_key,
        const std::string& default_value
    ) {
        const auto iterator = extension_attributes.find(attribute_key);
        if (iterator == extension_attributes.end()) {
            return default_value;
        }
        if (const std::string* stored_string = std::get_if<std::string>(&iterator->second)) {
            return *stored_string;
        }
        return default_value;
    }

} // namespace

int main(int argument_count, char* argument_values[]) {
    std::streambuf* console_stream_buffer = std::cout.rdbuf();
    std::ostream console_output_stream(console_stream_buffer);

    const std::vector<CommandLineArgumentItem> arguments =
        collect_command_line_arguments(argument_count, argument_values);

    if (arguments.size() < 2) {
        console_output_stream << "Loi: Chua cung cap che do chay hoac duong dan tap tin.\n";
        print_usage_instructions(console_output_stream);
        return 1;
    }

    bool is_demo_mode = false;
    bool is_real_mode = false;
    std::filesystem::path input_docx_file_path;
    std::filesystem::path custom_output_pdf_path;
    std::filesystem::path execution_log_file_path;
    CoreLogic::MissingFontPolicy missing_font_policy = CoreLogic::MissingFontPolicy::SubstituteWithWarning;

    for (std::size_t argument_index = 1; argument_index < arguments.size(); ++argument_index) {
        const std::string& current_flag = arguments[argument_index].utf8_text;

        if (current_flag == "-h" || current_flag == "--help") {
            print_usage_instructions(console_output_stream);
            return 0;
        } else if (current_flag == "--demo") {
            is_demo_mode = true;
        } else if (current_flag == "--real") {
            if (argument_index + 1 >= arguments.size()) {
                console_output_stream << "Loi: Thieu duong dan tap tin DOCX sau --real.\n";
                return 1;
            }
            is_real_mode = true;
            input_docx_file_path = arguments[++argument_index].filesystem_path;
        } else if (current_flag == "-o" || current_flag == "--output") {
            if (argument_index + 1 >= arguments.size()) {
                console_output_stream << "Loi: Thieu duong dan PDF sau " << current_flag << ".\n";
                return 1;
            }
            custom_output_pdf_path = arguments[++argument_index].filesystem_path;
        } else if (current_flag == "--log") {
            if (argument_index + 1 >= arguments.size()) {
                console_output_stream << "Loi: Thieu duong dan tep log sau --log.\n";
                return 1;
            }
            execution_log_file_path = arguments[++argument_index].filesystem_path;
        } else if (current_flag == "--missing-font-policy") {
            if (argument_index + 1 >= arguments.size()) {
                console_output_stream << "Loi: Thieu gia tri chinh sach sau --missing-font-policy.\n";
                return 1;
            }
            const std::string& policy_value = arguments[++argument_index].utf8_text;
            if (policy_value == "substitute") {
                missing_font_policy = CoreLogic::MissingFontPolicy::SubstituteWithWarning;
            } else if (policy_value == "reserve-blank") {
                missing_font_policy = CoreLogic::MissingFontPolicy::ReserveBlankSpace;
            } else {
                console_output_stream << "Loi: Gia tri --missing-font-policy khong hop le: " << policy_value
                                      << " (chi ho tro 'substitute' hoac 'reserve-blank').\n";
                return 1;
            }
        } else {
            console_output_stream << "Loi: Tham so khong hop le: " << current_flag << "\n";
            print_usage_instructions(console_output_stream);
            return 1;
        }
    }

    if (is_demo_mode == is_real_mode) {
        console_output_stream << "Loi: Can chon dung mot che do la --demo hoac --real <input.docx>.\n";
        print_usage_instructions(console_output_stream);
        return 1;
    }

    const std::vector<std::filesystem::path> log_file_candidates = execution_log_file_path.empty()
        ? build_default_log_file_candidates()
        : std::vector<std::filesystem::path>{ execution_log_file_path };

    StreamRedirectorGuard stream_redirector_guard(log_file_candidates);
    if (stream_redirector_guard.is_redirected_successfully() == true) {
        execution_log_file_path = stream_redirector_guard.active_log_file_path();
        console_output_stream << "[Thong tin] Nhat ky tinh toan chi tiet duoc ghi tai: "
                              << execution_log_file_path.u8string() << "\n";
    }

    CoreLogic::LayoutLogger::get_global_logger_instance().initialize_logger(
        CoreLogic::LogLevel::Info,
        true,
        false
    );

    if (is_demo_mode == true) {
        const std::chrono::steady_clock::time_point total_start_time_point =
            std::chrono::steady_clock::now();

        console_output_stream << "Dang chay che do kiem thu ban demo...\n";
        const std::filesystem::path demo_output_pdf_path = custom_output_pdf_path.empty()
            ? (std::filesystem::current_path() / "demo_output.pdf")
            : custom_output_pdf_path;

        try {
            const CoreLogic::DocumentDataInput mock_document_data = generate_mock_document_data();

            const std::chrono::steady_clock::time_point layout_start_time_point =
                std::chrono::steady_clock::now();
            CoreLogic::LayoutEngine document_layout_calculator;
            const CoreLogic::DocumentDataOutput final_layout_output =
                document_layout_calculator.calculate_document_layout(mock_document_data, missing_font_policy);
            const std::chrono::steady_clock::time_point layout_end_time_point =
                std::chrono::steady_clock::now();

            print_core_diagnostics_summary(console_output_stream, final_layout_output);

            const std::chrono::steady_clock::time_point writer_start_time_point =
                std::chrono::steady_clock::now();
            DocumentWriters::PdfWriter pdf_writer;
            if (pdf_writer.write(final_layout_output, demo_output_pdf_path) == false) {
                console_output_stream << "Loi: Khong the ghi tap tin PDF demo xuong dia.\n";
                return 1;
            }
            const std::chrono::steady_clock::time_point writer_end_time_point =
                std::chrono::steady_clock::now();

            const double layout_elapsed_milliseconds =
                calculate_elapsed_milliseconds(layout_start_time_point, layout_end_time_point);
            const double writer_elapsed_milliseconds =
                calculate_elapsed_milliseconds(writer_start_time_point, writer_end_time_point);
            const double total_elapsed_milliseconds =
                calculate_elapsed_milliseconds(total_start_time_point, writer_end_time_point);

            console_output_stream << "Tap tin PDF demo da duoc luu thanh cong tai: "
                                  << demo_output_pdf_path.u8string() << "\n";
            console_output_stream << "[Thoi gian] Dan trang Core: "
                                  << format_milliseconds_value(layout_elapsed_milliseconds)
                                  << " | Xuat PDF: "
                                  << format_milliseconds_value(writer_elapsed_milliseconds)
                                  << " | Tong cong: "
                                  << format_milliseconds_value(total_elapsed_milliseconds) << "\n";
            return 0;
        } catch (const std::exception& error_exception) {
            console_output_stream << "Loi he thong trong che do demo: " << error_exception.what() << "\n";
            return 1;
        }
    }

    std::error_code input_exists_error;
    if (!std::filesystem::is_regular_file(input_docx_file_path, input_exists_error)) {
        console_output_stream << "Loi: Khong tim thay tap tin DOCX hop le tai: "
                              << input_docx_file_path.u8string() << "\n";
        return 1;
    }

    std::filesystem::path final_output_pdf_path = custom_output_pdf_path;
    if (final_output_pdf_path.empty()) {
        final_output_pdf_path = input_docx_file_path;
        final_output_pdf_path.replace_extension(".pdf");
    }

    try {
        const std::chrono::steady_clock::time_point total_start_time_point =
            std::chrono::steady_clock::now();

        console_output_stream << "==================================================\n";
        console_output_stream << "GIAI DOAN 1 & 2: DOC TIEP NHAN TAP TIN DOCX\n";
        console_output_stream << "==================================================\n";

        const std::chrono::steady_clock::time_point reader_start_time_point =
            std::chrono::steady_clock::now();
        DocumentReaders::DocxReader docx_reader;
        const CoreLogic::DocumentDataInput input_document_data = docx_reader.Parse(input_docx_file_path);
        const std::chrono::steady_clock::time_point reader_end_time_point =
            std::chrono::steady_clock::now();

        const std::string temporary_media_directory_utf8 = get_string_extension_attribute_or(
            input_document_data.extension_attributes,
            "temporary_media_directory",
            ""
        );
        const std::filesystem::path temporary_media_directory = temporary_media_directory_utf8.empty()
            ? std::filesystem::path{}
            : std::filesystem::u8path(temporary_media_directory_utf8);
        TemporaryDirectoryCleanupGuard temporary_media_cleanup_guard(temporary_media_directory);

        const bool reader_reported_fatal_error = get_boolean_extension_attribute_or(
            input_document_data.extension_attributes,
            "reader_has_fatal_error",
            false
        );
        if (reader_reported_fatal_error == true) {
            console_output_stream << "Loi Giai Doan 1 & 2: Tap tin DOCX dau vao bi hong hoac khong hop le.\n";
            return 1;
        }

        if (input_document_data.document_blocks.empty() == true) {
            console_output_stream << "Canh bao: Khong doc duoc khoi noi dung nao tu tap tin XML!\n";
        } else {
            console_output_stream << "Da tiep nhan thanh cong "
                                  << input_document_data.document_blocks.size()
                                  << " khoi noi dung tu Reader.\n";
        }

        console_output_stream << "==================================================\n";
        console_output_stream << "GIAI DOAN 3: TINH TOAN TOA DO VA DAN TRANG CORE\n";
        console_output_stream << "==================================================\n";

        const std::chrono::steady_clock::time_point layout_start_time_point =
            std::chrono::steady_clock::now();
        CoreLogic::LayoutEngine document_layout_calculator;
        const CoreLogic::DocumentDataOutput final_layout_output =
            document_layout_calculator.calculate_document_layout(input_document_data, missing_font_policy);
        const std::chrono::steady_clock::time_point layout_end_time_point =
            std::chrono::steady_clock::now();

        print_core_diagnostics_summary(console_output_stream, final_layout_output);

        bool core_reported_critical_error = final_layout_output.output_pages.empty();
        for (const CoreLogic::LayoutDiagnosticRecord& diagnostic_record : final_layout_output.diagnostic_records) {
            if (diagnostic_record.severity_level == CoreLogic::DiagnosticSeverityLevel::Critical) {
                core_reported_critical_error = true;
                break;
            }
        }
        if (core_reported_critical_error == true) {
            console_output_stream << "Loi Giai Doan 3: Qua trinh dan trang gap loi nghiem trong, huy xuat PDF.\n";
            return 1;
        }

        console_output_stream << "==================================================\n";
        console_output_stream << "GIAI DOAN 4: KET XUAT TAP TIN PDF (PODOFO)\n";
        console_output_stream << "==================================================\n";

        const std::chrono::steady_clock::time_point writer_start_time_point =
            std::chrono::steady_clock::now();
        DocumentWriters::PdfWriter pdf_writer;
        if (pdf_writer.write(final_layout_output, final_output_pdf_path) == false) {
            console_output_stream << "Loi Giai Doan 4: Khong the tao tap tin PDF qua backend PoDoFo.\n";
            return 1;
        }
        const std::chrono::steady_clock::time_point writer_end_time_point =
            std::chrono::steady_clock::now();

        const double reader_elapsed_milliseconds =
            calculate_elapsed_milliseconds(reader_start_time_point, reader_end_time_point);
        const double layout_elapsed_milliseconds =
            calculate_elapsed_milliseconds(layout_start_time_point, layout_end_time_point);
        const double writer_elapsed_milliseconds =
            calculate_elapsed_milliseconds(writer_start_time_point, writer_end_time_point);
        const double total_elapsed_milliseconds =
            calculate_elapsed_milliseconds(total_start_time_point, writer_end_time_point);

        console_output_stream << "Tap tin PDF da duoc luu thanh cong tai: "
                              << final_output_pdf_path.u8string() << "\n";
        console_output_stream << "[Thoi gian] Doc DOCX: "
                              << format_milliseconds_value(reader_elapsed_milliseconds)
                              << " | Dan trang Core: "
                              << format_milliseconds_value(layout_elapsed_milliseconds)
                              << " | Xuat PDF: "
                              << format_milliseconds_value(writer_elapsed_milliseconds)
                              << " | Tong cong: "
                              << format_milliseconds_value(total_elapsed_milliseconds) << "\n";
        return 0;
    } catch (const std::exception& error_exception) {
        console_output_stream << "Loi he thong: " << error_exception.what() << "\n";
        return 1;
    }
}