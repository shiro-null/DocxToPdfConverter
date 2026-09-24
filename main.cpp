#include <iostream>
#include <string>
#include <variant>
#include <filesystem>

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#endif

// Cập nhật thư mục theo đúng quy hoạch kiến trúc
#include "core/d2p/DocumentData.h"
#include "core/d2p/DiagnosticLog.h"
#include "core/d2p/LayoutEngine.h"
#include "readers/d2p/IDocumentReader.h"
#include "readers/d2p/DocxReader.h" // Không cần DocxUnzipper.h nữa
#include "writers/d2p/PdfWriter.h" 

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
    CoreLogic::InputParagraph first_mock_paragraph;
    first_mock_paragraph.paragraph_format.alignment_type = CoreLogic::ParagraphFormat::AlignmentType::Center;
    first_mock_paragraph.paragraph_format.space_after_in_points = 20.0f;
    CoreLogic::InputTextRun header_text_run;
    header_text_run.text_content = "BAO CAO THU TIEU CHUAN LAYOUT ENGINE 2D";
    header_text_run.font_size = 18.0f;
    header_text_run.is_bold = true;
    first_mock_paragraph.text_runs.push_back(header_text_run);
    CoreLogic::DocumentBlock first_document_block;
    first_document_block.block_element = first_mock_paragraph;
    mock_input_data.document_blocks.push_back(first_document_block);
    return mock_input_data;
}

int main(int argument_count, char* argument_values[]) {
    CoreLogic::DiagnosticLog::reset();

    if (argument_count < 2) {
        std::cerr << "Loi: Ban chua cung cap che do chay hoac duong dan!\n";
        return 1;
    }

    std::string execution_mode = argument_values[1];

    if (execution_mode == "--demo") {
        CoreLogic::DocumentDataInput mock_document_data = generate_mock_document_data();
        try {
            CoreLogic::LayoutEngine document_layout_calculator;
            CoreLogic::DocumentDataOutput final_layout_output = document_layout_calculator.calculate_document_layout(mock_document_data);
            const std::filesystem::path demo_output_pdf_path = std::filesystem::current_path() / "demo_output.pdf";
            DocumentWriters::PdfWriter pdf_writer;
            if (pdf_writer.write(final_layout_output, convertPathToUtf8String(demo_output_pdf_path)) == false) {
                std::cerr << "Loi: Khong the ghi file PDF demo.\n";
                return 1;
            }
            std::cout << "File PDF demo da duoc luu thanh cong!\n";
        } catch (const std::exception& error_message) {
            std::cerr << "Loi he thong trong Core: " << error_message.what() << "\n";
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
            std::cerr << "Loi: Ban chua cung cap duong dan file DOCX!\n";
            if (wide_argument_values != nullptr) LocalFree(wide_argument_values);
            return 1;
        }
        docx_file_path = wide_argument_values[2];
        LocalFree(wide_argument_values);
#else
        if (argument_count < 3) {
            std::cerr << "Loi: Ban chua cung cap duong dan file DOCX!\n";
            return 1;
        }
        docx_file_path = argument_values[2];
#endif

        if (std::filesystem::exists(docx_file_path) == false) {
            std::cerr << "Loi: Khong tim thay file DOCX tai duong dan vua nhap!\n";
            return 1;
        }

        std::filesystem::path parent_directory = docx_file_path.parent_path();
        std::filesystem::path temp_image_directory = parent_directory / "temp_media_docx";
        std::filesystem::path temp_pdf_path = parent_directory / "temp_output_pdf.pdf";
        
        std::filesystem::path final_output_pdf_path = docx_file_path;
        final_output_pdf_path.replace_extension(".pdf"); 
        
        if (std::filesystem::exists(temp_image_directory)) {
            std::filesystem::remove_all(temp_image_directory);
        }
        
        std::cout << "==================================================\n";
        std::cout << "GIAI DOAN 1 & 2: DOC FILE DOCX TREN RAM\n" << std::flush;
        std::cout << "==================================================\n" << std::flush;

        DocumentReaders::DocxReader docx_reader;
        // Chuyền thẳng đường dẫn file DOCX vô cho nó hút lên RAM
        CoreLogic::DocumentDataInput input_document_data = docx_reader.Parse(docx_file_path);

        if (input_document_data.document_blocks.empty() == true) {
            std::cerr << "Canh bao: Khong doc duoc khoi noi dung nao tu file XML!\n";
        } else {
            std::cout << "Da doc thanh cong " << input_document_data.document_blocks.size() << " khoi noi dung.\n";
        }

        std::cout << "==================================================\n";
        std::cout << "GIAI DOAN 3: TINH TOAN TOA DO BO CUC\n";
        std::cout << "==================================================\n" << std::flush;
        try {
            CoreLogic::LayoutEngine document_layout_calculator;
            CoreLogic::DocumentDataOutput final_layout_output = document_layout_calculator.calculate_document_layout(input_document_data);

            std::cout << "Tien hanh ghi file PDF thuc te...\n" << std::flush;
            DocumentWriters::PdfWriter pdf_writer;
            
            // Lừa thằng PoDoFo bằng file tạm tiếng Anh rồi đổi tên lại sau
            if (pdf_writer.write(final_layout_output, temp_pdf_path.string()) == false) {
                std::cerr << "Loi Giai Doan 4: Khong the tao file PDF.\n";
                return 1;
            }
            
            if (std::filesystem::exists(final_output_pdf_path)) {
                std::filesystem::remove(final_output_pdf_path);
            }
            std::filesystem::rename(temp_pdf_path, final_output_pdf_path);
            
            std::cout << "File PDF da duoc luu thanh cong xuong dia!\n";
        }
        catch (const std::exception& error_message) {
            std::cerr << "Loi he thong: " << error_message.what() << "\n";
        }

        // Dọn dẹp sạch sẽ thư mục hình ảnh tạm (nếu có sinh ra)
        try {
            if (std::filesystem::exists(temp_image_directory) == true) {
                std::filesystem::remove_all(temp_image_directory);
            }
        }
        catch (const std::filesystem::filesystem_error&) {}
        return 0;
    }

    std::cerr << "Loi: Che do khong ton tai!\n";
    return 1;
}