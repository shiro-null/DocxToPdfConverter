#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <variant>
#include <filesystem>
#include <exception>
#include <memory>

#include "core/DocumentData.h"
#include "readers/IDocumentReader.h"
#include "readers/DocxUnzipper.h"
#include "core/LayoutEngine.h"
#include "writers/PdfWriter.h"

namespace fs = std::filesystem;

// RAII Guard đảm bảo tự động dọn dẹp thư mục tạm khi thoát chương trình (dù có lỗi xảy ra)
struct TempDirectoryGuard {
    fs::path dir_path;
    bool keep_files = false; // Bật true nếu muốn giữ lại file để debug

    ~TempDirectoryGuard() {
        if (!keep_files && !dir_path.empty() && fs::exists(dir_path)) {
            std::error_code ec;
            fs::remove_all(dir_path, ec);
        }
    }
};

int main(int argument_count, char* argument_values[]) {
    // ---------------------------------------------------------------------------
    // KIỂM TRA THAM SỐ ĐẦU VÀO
    // ---------------------------------------------------------------------------
    if (argument_count < 2) {
        std::cerr << "[Error] Incorrect usage!\n";
        std::cerr << "Usage: DocxToPdfConverter <path_to_docx_file> [--keep-temp]\n";
        return 1;
    }

    fs::path docx_file_path = argument_values[1];
    bool keep_temp = (argument_count >= 3 && std::string(argument_values[2]) == "--keep-temp");

    std::error_code ec;
    if (!fs::exists(docx_file_path, ec) || !fs::is_regular_file(docx_file_path, ec)) {
        std::cerr << "[Error] Input file does not exist or is invalid: " << docx_file_path << "\n";
        return 1;
    }

    if (docx_file_path.extension() != ".docx" && docx_file_path.extension() != ".DOCX") {
        std::cerr << "[Warning] Input file does not have a .docx extension: " << docx_file_path << "\n";
    }

    // ---------------------------------------------------------------------------
    // THIẾT LẬP ĐƯỜNG DẪN TẠM THỜI VÀ ĐẦU RA
    // ---------------------------------------------------------------------------
    fs::path parent_directory = docx_file_path.parent_path();
    std::string file_stem = docx_file_path.stem().string();

    // Tạo thư mục tạm độc lập theo timestamp/process để tránh xung đột khi chạy đa tiến trình
    fs::path temp_base_dir = fs::temp_directory_path(ec) / "DocxToPdf_Temp";
    fs::path extracted_data_directory = temp_base_dir / file_stem;
    
    fs::path xml_file_path = extracted_data_directory / "word" / "document.xml";
    fs::path output_pdf_path = parent_directory / (file_stem + ".pdf");

    // Đăng ký RAII dọn dẹp thư mục tạm
    TempDirectoryGuard temp_guard{extracted_data_directory, keep_temp};

    // ---------------------------------------------------------------------------
    // PHASE 1: GIẢI NÉN FILE DOCX
    // ---------------------------------------------------------------------------
    std::cout << "==================================================\n";
    std::cout << "PHASE 1: EXTRACTING DOCX PACKAGE\n";
    std::cout << "==================================================\n";

    if (!extract_docx(docx_file_path, extracted_data_directory)) {
        std::cerr << "[Critical Error] Failed to extract DOCX archive!\n";
        return 1;
    }
    std::cout << "[Success] Extracted to temp directory: " << extracted_data_directory << "\n\n";

    // ---------------------------------------------------------------------------
    // PHASE 2: ĐỌC & PARSE DỮ LIỆU XML
    // ---------------------------------------------------------------------------
    std::cout << "==================================================\n";
    std::cout << "PHASE 2: READING & PARSING XML STRUCTURE\n";
    std::cout << "==================================================\n";

    std::ifstream xml_file_stream(xml_file_path, std::ios::in | std::ios::binary);
    if (!xml_file_stream.is_open()) {
        std::cerr << "[Critical Error] Cannot open document.xml at: " << xml_file_path << "\n";
        return 1;
    }

    std::ostringstream data_buffer;
    data_buffer << xml_file_stream.rdbuf();
    std::string xml_content_string = data_buffer.str();
    xml_file_stream.close();

    // Gọi hàm parseWordDocument (Nếu hàm parse của bạn hỗ trợ truyền base_path để load ảnh, hãy truyền extracted_data_directory)
    DocumentDataInput input_document_data = parseWordDocument(xml_content_string);
    
    if (input_document_data.blocks.empty()) {
        std::cerr << "[Warning] No content blocks parsed from the document.\n";
    }

    // In kiểm tra thông tin các khối dữ liệu
    size_t block_counter = 0;
    for (const auto& current_block : input_document_data.blocks) {
        block_counter++;
        std::cout << " Block [" << block_counter << "]: ";

        if (auto* text_paragraph = std::get_if<InputParagraph>(&current_block.element)) {
            std::cout << "[PARAGRAPH] ";
            for (const auto& run : text_paragraph->runs) {
                std::cout << run.text;
            }
        } 
        else if (std::holds_alternative<InputImage>(current_block.element)) {
            std::cout << "[IMAGE]";
        } 
        else if (std::holds_alternative<InputTable>(current_block.element)) {
            std::cout << "[TABLE]";
        }
        std::cout << "\n";
    }

    std::cout << "--------------------------------------------------\n";
    std::cout << "[Success] Parsed " << input_document_data.blocks.size() << " data blocks.\n\n";

    // ---------------------------------------------------------------------------
    // PHASE 3 & 4: TÍNH TOÁN LAYOUT VÀ XUẤT PDF
    // ---------------------------------------------------------------------------
    try {
        std::cout << "==================================================\n";
        std::cout << "PHASE 3: CALCULATING LAYOUT COORDINATES\n";
        std::cout << "==================================================\n";

        LayoutEngine document_layout_calculator;
        DocumentDataOutput final_layout_output = document_layout_calculator.calculate_document_layout(input_document_data);

        // In kiểm tra tọa độ kết quả
        size_t page_counter = 0;
        for (const auto& current_page : final_layout_output.pages) {
            page_counter++;
            std::cout << "--- Page " << page_counter << " ---\n";
            for (const auto& text_block : current_page.texts) {
                std::cout << "  (X: " << text_block.x << ", Y: " << text_block.y << ")"
                          << " | Size: " << text_block.font_size
                          << " | Text: [" << text_block.text << "]\n";
            }
        }

        std::cout << "\n==================================================\n";
        std::cout << "PHASE 4: GENERATING PDF OUTPUT\n";
        std::cout << "==================================================\n";

        PdfWriter pdf_writer;
        if (!pdf_writer.write(final_layout_output, output_pdf_path.string())) {
            std::cerr << "[Critical Error] Phase 4 failed: Could not write PDF to " << output_pdf_path << "\n";
            return 1;
        }

        std::cout << "[Success] PDF output saved to: " << output_pdf_path << "\n";
        std::cout << "--------------------------------------------------\n";
        std::cout << "Program finished successfully!\n";

    } 
    catch (const std::exception& error_message) {
        std::cerr << "[Critical Error] Runtime exception: " << error_message.what() << "\n";
        return 1;
    } 
    catch (...) {
        std::cerr << "[Critical Error] Unknown fatal error occurred!\n";
        return 1;
    }

    return 0;
}