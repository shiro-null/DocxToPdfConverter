#include <iostream>
#include <string>
#include <variant>
#include <filesystem>

// Cập nhật thư mục theo đúng quy hoạch kiến trúc
#include "core/d2p/DocumentData.h"
#include "core/d2p/LayoutEngine.h"
#include "readers/d2p/IDocumentReader.h"
#include "readers/d2p/DocxUnzipper.h"
#include "readers/d2p/DocxReader.h"
#include "writers/d2p/PdfWriter.h" 

// Hàm tạo dữ liệu giả lập đầy đủ Chữ, Hình ảnh và Bảng biểu để test Core
CoreLogic::DocumentDataInput generate_mock_document_data() {
    CoreLogic::DocumentDataInput mock_input_data;

    // =========================================================================
    // KHỐI 1: ĐOẠN VĂN TIÊU ĐỀ (TEST CANH GIỮA VÀ CHỮ ĐẬM)
    // =========================================================================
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

    // =========================================================================
    // KHỐI 2: ĐOẠN VĂN THƯỜNG (TEST CHẺ CHỮ VÀ THỤT ĐẦU DÒNG)
    // =========================================================================
    CoreLogic::InputParagraph second_mock_paragraph;
    second_mock_paragraph.paragraph_format.alignment_type = CoreLogic::ParagraphFormat::AlignmentType::Left;
    second_mock_paragraph.paragraph_format.indent_first_line_in_points = 30.0f;
    second_mock_paragraph.paragraph_format.space_after_in_points = 15.0f;
    
    CoreLogic::InputTextRun body_text_run;
    body_text_run.text_content = "Day la doan van ban dai dung de kiem tra tinh nang tu dong ngat dong va tinh toan toa do Y khi chu bi tran qua le phai cua trang giay A4.";
    body_text_run.font_size = 12.0f;
    
    second_mock_paragraph.text_runs.push_back(body_text_run);
    
    CoreLogic::DocumentBlock second_document_block;
    second_document_block.block_element = second_mock_paragraph;
    mock_input_data.document_blocks.push_back(second_document_block);

    // =========================================================================
    // KHỐI 3: HÌNH ẢNH MÔ PHỎNG (TEST IMAGE LAYOUT CALCULATOR)
    // =========================================================================
    CoreLogic::InputImage mock_image;
    mock_image.image_file_path = "assets/sample_diagram.png";
    mock_image.width_in_points = 200.0f;
    mock_image.height_in_points = 100.0f;
    mock_image.image_alignment = CoreLogic::ParagraphFormat::AlignmentType::Center;
    mock_image.space_before_in_points = 10.0f;
    mock_image.space_after_in_points = 15.0f;

    CoreLogic::DocumentBlock third_document_block;
    third_document_block.block_element = mock_image;
    mock_input_data.document_blocks.push_back(third_document_block);

    // =========================================================================
    // KHỐI 4: BẢNG BIỂU MÔ PHỎNG (TEST TABLE LAYOUT CALCULATOR)
    // =========================================================================
    CoreLogic::InputTable mock_table;
    mock_table.has_border_lines = true;
    mock_table.border_line_thickness = 1.0f;
    mock_table.space_before_in_points = 10.0f;
    mock_table.space_after_in_points = 10.0f;

    // Hàng số 1 của Bảng
    CoreLogic::TableRow first_table_row;
    
    CoreLogic::TableCell first_cell;
    first_cell.width_in_points = 150.0f;
    first_table_row.table_cells.push_back(first_cell);

    CoreLogic::TableCell second_cell;
    second_cell.width_in_points = 250.0f;
    first_table_row.table_cells.push_back(second_cell);

    mock_table.table_rows.push_back(first_table_row);

    CoreLogic::DocumentBlock fourth_document_block;
    fourth_document_block.block_element = mock_table;
    mock_input_data.document_blocks.push_back(fourth_document_block);

    return mock_input_data;
}

int main(int argument_count, char* argument_values[]) {
    
    if (argument_count < 2) {
        std::cerr << "Loi: Ban chua cung cap che do chay hoac duong dan!\n";
        std::cerr << "Huong dan su dung tren Terminal:\n";
        std::cerr << "  Chay thu:  DocxToPdfConverter --demo\n";
        std::cerr << "  Chay that: DocxToPdfConverter --real <duong_dan_docx>\n";
        return 1;
    }

    std::string execution_mode = argument_values[1];

    // =========================================================================
    // LUỒNG SỐ 1: CHẠY THỬ NGHIỆM DỮ LIỆU GIẢ CÔ LẬP
    // =========================================================================
    if (execution_mode == "--demo") {
        std::cout << "==================================================\n";
        std::cout << "KICH HOAT CHE DO KHOI CHAY CO LAP CORE\n";
        std::cout << "==================================================\n";
        
        CoreLogic::DocumentDataInput mock_document_data = generate_mock_document_data();
        
        std::cout << "Khoi tao du lieu gia thanh cong! Bat dau Layout Engine...\n\n";
        
        try {
            CoreLogic::LayoutEngine document_layout_calculator;
            CoreLogic::DocumentDataOutput final_layout_output = document_layout_calculator.calculate_document_layout(mock_document_data);

            std::cout << "--- KET QUA TOA DO BAN IN TREN CONSOLE ---\n";
            int page_counter = 0;
            
            for (const auto& current_page : final_layout_output.output_pages) {
                page_counter = page_counter + 1;
                std::cout << "TRANG SO " << page_counter << ":\n";
                
                // 1. In danh sách tọa độ văn bản
                std::cout << "  [1. KHONG GIAN CHU (TEXT BLOCKS)]:\n";
                for (const auto& text_block : current_page.text_blocks) {
                    std::cout << "    -> [X: " << text_block.coordinate_x << ", Y: " << text_block.coordinate_y << "] "
                              << "Kich thuoc: " << text_block.font_size << " | "
                              << "Chu: '" << text_block.text_content << "'\n";
                }

                // 2. In danh sách tọa độ hình ảnh
                std::cout << "  [2. KHONG GIAN HINH ANH (IMAGE BLOCKS)]:\n";
                for (const auto& image_block : current_page.image_blocks) {
                    std::cout << "    -> [X: " << image_block.coordinate_x << ", Y: " << image_block.coordinate_y << "] "
                              << "Rong: " << image_block.width_in_points << ", Cao: " << image_block.height_in_points << " | "
                              << "Path: '" << image_block.image_file_path << "'\n";
                }

                // 3. In danh sách tọa độ đường kẻ khung (Bảng biểu)
                std::cout << "  [3. KHONG GIAN DUONG KE KHUNG (LINE BLOCKS)]:\n";
                for (const auto& line_block : current_page.line_blocks) {
                    std::cout << "    -> Khung: Tu (" << line_block.start_coordinate_x << ", " << line_block.start_coordinate_y << ") "
                              << "Den (" << line_block.end_coordinate_x << ", " << line_block.end_coordinate_y << ") | "
                              << "Do day: " << line_block.line_thickness << "\n";
                }
            }
            std::cout << "-----------------------------------\n";

            const std::filesystem::path demo_output_pdf_path = std::filesystem::current_path() / "demo_output.pdf";
            std::cout << "Ghi file PDF demo qua writer...\n";
            DocumentWriters::PdfWriter pdf_writer;
            if (pdf_writer.write(final_layout_output, demo_output_pdf_path.string()) == false) {
                std::cerr << "Loi: Khong the ghi file PDF demo.\n";
                return 1;
            }

            std::cout << "File PDF demo da duoc luu tai: " << demo_output_pdf_path << "\n";
            std::cout << "Kiem tra Core hoan tat thanh cong!\n";
            
        } catch (const std::exception& error_message) {
            std::cerr << "Loi toan hoc hoac he thong trong Core: " << error_message.what() << "\n";
            return 1;
        }

        return 0;
    }

    // =========================================================================
    // LUỒNG SỐ 2: CHẠY THỰC TẾ (TỪ FILE WORD SANG FILE PDF)
    // =========================================================================
    if (execution_mode == "--real") {
        if (argument_count < 3) {
            std::cerr << "Loi: Ban chua cung cap duong dan file DOCX!\n";
            return 1;
        }

        std::filesystem::path docx_file_path = argument_values[2];
        if (std::filesystem::exists(docx_file_path) == false) {
            std::cerr << "Loi: Khong tim thay file tai duong dan: " << docx_file_path << "\n";
            return 1;
        }

        std::filesystem::path parent_directory = docx_file_path.parent_path();
        std::string file_name_without_extension = docx_file_path.stem().string();
        std::filesystem::path extracted_data_directory = parent_directory / "unzip" / file_name_without_extension;
        std::filesystem::path output_pdf_path = parent_directory / (file_name_without_extension + ".pdf");

        std::cout << "==================================================\n";
        std::cout << "GIAI DOAN 1: GIAI NEN FILE DOCX\n";
        std::cout << "==================================================\n";
        if (DocumentReaders::DocxUnzipper::extract_docx(docx_file_path, extracted_data_directory) == false) {
            std::cerr << "Loi Nghiem Trong: Khong the giai nen file DOCX!\n";
            return 1;
        }

        std::cout << "==================================================\n";
        std::cout << "GIAI DOAN 2: DOC FILE XML SANG DU LIEU\n";
        std::cout << "==================================================\n";

        DocumentReaders::DocxReader docx_reader;
        CoreLogic::DocumentDataInput input_document_data = docx_reader.Parse(extracted_data_directory);

        if (input_document_data.document_blocks.empty()) {
            std::cerr << "Canh bao: Khong doc duoc khoi noi dung nao tu file XML!\n";
        } else {
            std::cout << "Da doc thanh cong " << input_document_data.document_blocks.size() << " khoi noi dung.\n";
        }

        std::cout << "==================================================\n";
        std::cout << "GIAI DOAN 3: TINH TOAN TOA DO BO CUC\n";
        std::cout << "==================================================\n";
        try {
            CoreLogic::LayoutEngine document_layout_calculator;
            CoreLogic::DocumentDataOutput final_layout_output = document_layout_calculator.calculate_document_layout(input_document_data);

            // =========================================================================
            // DEBUG: IN RA KẾT QUẢ TỪ LAYOUT ENGINE ĐỂ KIỂM TRA
            // =========================================================================
            std::cout << "--- [DEBUG] KET QUA TU LAYOUT ENGINE ---\n";
            std::cout << "Tong so trang: " << final_layout_output.output_pages.size() << "\n";
            for (size_t i = 0; i < final_layout_output.output_pages.size(); ++i) {
                const auto& page = final_layout_output.output_pages[i];
                std::cout << "Trang " << i + 1 << " co " << page.text_blocks.size() << " text blocks.\n";
                for (const auto& tb : page.text_blocks) {
                    std::cout << "  -> Text: '" << tb.text_content << "' | X: " << tb.coordinate_x 
                            << " | Y: " << tb.coordinate_y << " | Size: " << tb.font_size << "\n";
                }
            }
            std::cout << "--------------------------------------\n";
            // =========================================================================

            std::cout << "Tien hanh ghi file PDF thuc te...\n";
            DocumentWriters::PdfWriter pdf_writer;
            if (pdf_writer.write(final_layout_output, output_pdf_path.string()) == false) {
                std::cerr << "Loi Giai Doan 4: Khong the tao file PDF.\n";
                return 1;
            }
            std::cout << "File PDF da duoc luu tai: " << output_pdf_path << "\n";
        }
        catch (const std::exception& error_message) {
            std::cerr << "Loi he thong: " << error_message.what() << "\n";
        }

        try {
            if (std::filesystem::exists(extracted_data_directory)) {
                std::filesystem::remove_all(extracted_data_directory);
            }
        }
        catch (const std::filesystem::filesystem_error& file_system_error) {
            std::cerr << "Canh bao xoa thu muc tam: " << file_system_error.what() << "\n";
        }
        return 0;
    }

    std::cerr << "Loi: Che do '" << execution_mode << "' khong ton tai!\n";
    return 1;
}