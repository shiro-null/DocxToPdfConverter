// Trong tệp tin LayoutEngine này, tôi sẽ viết các hàm nhận chuỗi văn bản thô từ Reader.
// Sau đó, tôi áp dụng công thức chia 20 (PDF_pt = Word_Twips / 20) vào để tính ra tọa độ x, y thực tế.
// Canh chỉnh xem chữ đã chạy tới cuối lề tờ giấy chưa, nếu chạm lề thì tự động cộng tọa độ y để dời xuống dòng.
// Sau khi tính toán xong xuôi thì đưa vào đối tượng DocumentData.

#include "../../include/core/LayoutEngine.h"
#include <podofo/podofo.h>
#include <iostream>

// Hàm phụ trợ: Lưu trữ trang làm việc hiện tại và thiết lập lại các thông số cho một trang mới.
void LayoutEngine::process_new_page_creation() {
    total_document_output.pages.push_back(current_output_page);
    current_output_page.texts.clear();
    current_output_page.images.clear();
    current_output_page.lines.clear();
    
    // Đặt lại tọa độ con trỏ về vị trí góc trên cùng bên trái của trang mới.
    current_coordinate_y = margin_top;
    current_coordinate_x = margin_left;
}

// Phương thức khởi tạo đối tượng xử lý bố cục.
LayoutEngine::LayoutEngine() {
    current_coordinate_x = margin_left;
    current_coordinate_y = margin_top;
}

// Phương thức tính toán tọa độ và định dạng cho toàn bộ tài liệu đầu vào.
DocumentDataOutput LayoutEngine::calculate_document_layout(const DocumentDataInput& input_document_data) {
    
    // Duyệt qua toàn bộ các khối dữ liệu đầu vào.
    for (const auto& current_document_block : input_document_data.blocks) {
        
        // Kiểm tra xem khối dữ liệu hiện tại có phải là một đoạn văn bản hay không.
        if (auto* input_paragraph = std::get_if<InputParagraph>(&current_document_block.element)) {
            
            // Duyệt qua từng thành phần văn bản nhỏ bên trong đoạn văn.
            for (const auto& input_text_run : input_paragraph->runs) {
                
                // Xử lý trường hợp người dùng chủ động ngắt dòng bằng phím Enter.
                if (input_text_run.text == "\n") {
                    current_coordinate_y = current_coordinate_y - (input_text_run.font_size * 1.5f);
                    current_coordinate_x = margin_left;
                    continue;
                }

                // Khởi tạo phông chữ từ thư viện PoDoFo để tiến hành đo lường.
                // 1. Khởi tạo phông chữ thông qua bộ quản lý phông chữ của bản 0.10.x
                PoDoFo::PdfFont* measurement_font = temporary_measurement_document.GetFonts().SearchFont(input_text_run.font_family);

                // Đề phòng trường hợp máy tính không có phông chữ đó, bắt buộc phải lấy Arial để tránh sập chương trình
                if (measurement_font == nullptr) {
                    measurement_font = temporary_measurement_document.GetFonts().SearchFont("Arial");
                }

                // 2. Tạo trạng thái chữ (Text State) để chứa kích thước theo đúng luật của bản mới
                PoDoFo::PdfTextState current_text_state;
                current_text_state.FontSize = input_text_run.font_size;

                // 3. Đo chiều dài chữ bằng hàm GetStringLength kết hợp với trạng thái chữ vừa tạo
                float text_string_width = measurement_font->GetStringLength(input_text_run.text, current_text_state);
                
                // Kiểm tra điều kiện tràn lề phải (Word Wrap).
                if (current_coordinate_x + text_string_width > margin_right) {
                    current_coordinate_y = current_coordinate_y - (input_text_run.font_size * 1.5f);
                    current_coordinate_x = margin_left;
                }

                // Kiểm tra điều kiện tràn lề dưới cùng (Page Break).
                if (current_coordinate_y < margin_bottom) {
                    process_new_page_creation();
                }

                // Khởi tạo đối tượng đầu ra cho khối văn bản đã được xác định tọa độ.
                OutputTextBlock finalized_text_block;
                finalized_text_block.text = input_text_run.text;
                finalized_text_block.font_family = input_text_run.font_family;
                finalized_text_block.font_size = input_text_run.font_size;
                finalized_text_block.is_bold = input_text_run.is_bold;
                finalized_text_block.is_italic = input_text_run.is_italic;
                finalized_text_block.is_underline = input_text_run.is_underline;
                finalized_text_block.x = current_coordinate_x;
                finalized_text_block.y = current_coordinate_y;

                current_output_page.texts.push_back(finalized_text_block);

                // Di chuyển con trỏ sang bên phải để chuẩn bị cho chuỗi văn bản tiếp theo.
                current_coordinate_x = current_coordinate_x + text_string_width;
            }
            
            // Kết thúc một đoạn văn, con trỏ cần được di chuyển xuống dòng mới.
            current_coordinate_y = current_coordinate_y - 20.0f; 
            current_coordinate_x = margin_left;
        }
        // Các nhánh xử lý cho InputImage và InputTable sẽ được mở rộng tại đây trong tương lai.
    }

    // Đảm bảo trang cuối cùng được thêm vào danh sách kết quả tổng thể.
    process_new_page_creation();

    return total_document_output;
}