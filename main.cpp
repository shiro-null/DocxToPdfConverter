#include <iostream>
#include <fstream>
#include <string>
#include <variant>
#include <filesystem>
#include <system_error>

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#endif

#include "core/d2p/DocumentData.h"
#include "core/d2p/LayoutEngine.h"
#include "core/d2p/LayoutLogger.h"
#include "readers/d2p/IDocumentReader.h"
#include "readers/d2p/DocxReader.h"
#include "writers/d2p/PdfWriter.h"

namespace {

    // Lớp quản lý bẻ hướng luồng dữ liệu tự động phục hồi bộ đệm bằng cơ chế RAII
    class StreamRedirectorGuard {
    private:
        std::streambuf* original_standard_output_buffer = nullptr;
        std::streambuf* original_standard_error_buffer = nullptr;
        std::ofstream log_file_stream;

    public:
        explicit StreamRedirectorGuard(const std::filesystem::path& log_file_path) {
            log_file_stream.open(log_file_path, std::ios::out | std::ios::trunc);
            if (log_file_stream.is_open() == true) {
                original_standard_output_buffer = std::cout.rdbuf(log_file_stream.rdbuf());
                original_standard_error_buffer = std::cerr.rdbuf(log_file_stream.rdbuf());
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

        StreamRedirectorGuard(const StreamRedirectorGuard&) = delete;
        StreamRedirectorGuard& operator=(const StreamRedirectorGuard&) = delete;
    };

} // Kết thúc không gian tên ẩn

#ifdef _WIN32
inline std::string convertPathToUtf8String(const std::filesystem::path& input_path) {
    std::wstring wide_string = input_path.wstring();
    if (wide_string.empty() == true) return "";
    int required_buffer_size = WideCharToMultiByte(CP_UTF8, 0, wide_string.data(), static_cast<int>(wide_string.size()), nullptr, 0, nullptr, nullptr);
    std::string utf8_string(required_buffer_size, '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide_string.data(), static_cast<int>(wide_string.size()), &utf8_string[0], required_buffer_size, nullptr, nullptr);
    return utf8_string;
}
#else
inline std::string convertPathToUtf8String(const std::filesystem::path& input_path) {
    return input_path.string();
}
#endif

CoreLogic::DocumentDataInput generate_mock_document_data() {
    CoreLogic::DocumentDataInput mock_input_data;

    // Nạp đầy đủ thông số trang A4 chuẩn (Points) để Core không báo lỗi thiếu kích thước
    mock_input_data.page_setup.page_width_in_points = 595.28f;
    mock_input_data.page_setup.page_height_in_points = 841.89f;
    mock_input_data.page_setup.margin_left_in_points = 72.0f;
    mock_input_data.page_setup.margin_right_in_points = 72.0f;
    mock_input_data.page_setup.margin_top_in_points = 72.0f;
    mock_input_data.page_setup.margin_bottom_in_points = 72.0f;

    CoreLogic::InputParagraph first_mock_paragraph;
    first_mock_paragraph.paragraph_format.alignment_type = CoreLogic::ParagraphFormat::AlignmentType::Center;
    first_mock_paragraph.paragraph_format.space_after_in_points = 20.0f;

    CoreLogic::InputTextRun header_text_run;
    header_text_run.text_content = "BAO CAO THU TIEU CHUAN LAYOUT ENGINE 2D";
    header_text_run.font_family = "Times New Roman";
    header_text_run.font_size = 18.0f;
    header_text_run.is_bold = true;

    first_mock_paragraph.text_runs.push_back(header_text_run);

    CoreLogic::DocumentBlock first_document_block;
    first_document_block.block_element = first_mock_paragraph;
    mock_input_data.document_blocks.push_back(first_document_block);

    return mock_input_data;
}

int main(int argument_count, char* argument_values[]) {
    // Lưu trữ kênh xuất màn hình console gốc trước khi bị bẻ hướng vào tập tin
    std::streambuf* console_stream_buffer = std::cout.rdbuf();
    std::ostream console_output_stream(console_stream_buffer);

    if (argument_count < 2) {
        console_output_stream << "Loi: Ban chua cung cap che do chay hoac duong dan tap tin!\n";
        return 1;
    }

    // Kích hoạt việc bẻ hướng toàn bộ log chi tiết vào tập tin layout_execution.log
    const std::filesystem::path execution_log_file_path = std::filesystem::current_path() / "test_data/log/layout_execution.log";
    std::error_code log_directory_error;
    std::filesystem::create_directories(execution_log_file_path.parent_path(), log_directory_error);

    StreamRedirectorGuard stream_redirector_guard(execution_log_file_path);

    if (stream_redirector_guard.is_redirected_successfully() == true) {
        console_output_stream << "[Thong tin] Toan bo nhat ky tinh toan chi tiet duoc ghi tai: " 
                              << execution_log_file_path.string() << "\n";
    }

    CoreLogic::LayoutLogger::get_global_logger_instance().initialize_logger(
        CoreLogic::LogLevel::Info,
        true,
        false
    );

    std::string execution_mode = argument_values[1];

    if (execution_mode == "--demo") {
        console_output_stream << "Dang chay che do kiem thu ban demo...\n";
        CoreLogic::DocumentDataInput mock_document_data = generate_mock_document_data();
        try {
            CoreLogic::LayoutEngine document_layout_calculator;
            CoreLogic::DocumentDataOutput final_layout_output = document_layout_calculator.calculate_document_layout(mock_document_data);
            const std::filesystem::path demo_output_pdf_path = std::filesystem::current_path() / "demo_output.pdf";
            
            DocumentWriters::PdfWriter pdf_writer;
            if (pdf_writer.write(final_layout_output, convertPathToUtf8String(demo_output_pdf_path)) == false) {
                console_output_stream << "Loi: Khong the ghi tap tin PDF demo xuong dia.\n";
                return 1;
            }
            console_output_stream << "Tap tin PDF demo da duoc luu thanh cong tai: " 
                                  << demo_output_pdf_path.string() << "\n";
        } catch (const std::exception& error_message) {
            console_output_stream << "Loi he thong trong Core: " << error_message.what() << "\n";
            return 1;
        }
        return 0;
    }

    if (execution_mode == "--real") {
        std::filesystem::path docx_file_path;

#ifdef _WIN32
        int wide_argument_count = 0;
        wchar_t** wide_argument_values = CommandLineToArgvW(GetCommandLineW(), &wide_argument_count);
        if (wide_argument_values == nullptr || wide_argument_count < 3) {
            console_output_stream << "Loi: Ban chua cung cap duong dan tap tin DOCX!\n";
            if (wide_argument_values != nullptr) LocalFree(wide_argument_values);
            return 1;
        }
        docx_file_path = wide_argument_values[2];
        LocalFree(wide_argument_values);
#else
        if (argument_count < 3) {
            console_output_stream << "Loi: Ban chua cung cap duong dan tap tin DOCX!\n";
            return 1;
        }
        docx_file_path = argument_values[2];
#endif

        if (std::filesystem::exists(docx_file_path) == false) {
            console_output_stream << "Loi: Khong tim thay tap tin DOCX tai duong dan vua nhap!\n";
            return 1;
        }

        std::filesystem::path parent_directory = docx_file_path.parent_path();
        std::filesystem::path temporary_image_directory = parent_directory / "temp_media_docx";
        std::filesystem::path temporary_pdf_file_path = parent_directory / "temp_output_pdf.pdf";
        
        std::filesystem::path final_output_pdf_path = docx_file_path;
        final_output_pdf_path.replace_extension(".pdf"); 
        
        if (std::filesystem::exists(temporary_image_directory)) {
            std::filesystem::remove_all(temporary_image_directory);
        }
        
        console_output_stream << "==================================================\n";
        console_output_stream << "GIAI DOAN 1 & 2: DOC TIEP NHAN TAP TIN DOCX\n";
        console_output_stream << "==================================================\n";

        DocumentReaders::DocxReader docx_reader;
        CoreLogic::DocumentDataInput input_document_data = docx_reader.Parse(docx_file_path);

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
        try {
            CoreLogic::LayoutEngine document_layout_calculator;
            CoreLogic::DocumentDataOutput final_layout_output = document_layout_calculator.calculate_document_layout(input_document_data);

            console_output_stream << "Tien hanh ghi tap tin PDF thuc te...\n";
            DocumentWriters::PdfWriter pdf_writer;
            
            if (pdf_writer.write(final_layout_output, temporary_pdf_file_path.string()) == false) {
                console_output_stream << "Loi Giai Doan 4: Khong the tao tap tin PDF qua backend PoDoFo.\n";
                return 1;
            }
            
            if (std::filesystem::exists(final_output_pdf_path)) {
                std::filesystem::remove(final_output_pdf_path);
            }
            std::filesystem::rename(temporary_pdf_file_path, final_output_pdf_path);
            
            console_output_stream << "Tap tin PDF da duoc luu thanh cong xuong dia tai: " 
                                  << final_output_pdf_path.string() << "\n";
        }
        catch (const std::exception& error_message) {
            console_output_stream << "Loi he thong: " << error_message.what() << "\n";
        }

        try {
            if (std::filesystem::exists(temporary_image_directory) == true) {
                std::filesystem::remove_all(temporary_image_directory);
            }
        }
        catch (const std::filesystem::filesystem_error&) {}

        return 0;
    }

    console_output_stream << "Loi: Che do thuc thi khong ton tai!\n";
    return 1;
}