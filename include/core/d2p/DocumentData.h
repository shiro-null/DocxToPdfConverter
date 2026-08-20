#pragma once
#include <string>
#include <vector>
#include <variant>

namespace CoreLogic {

    // ========================================================
    // PHẦN 1: DỮ LIỆU ĐẦU VÀO (TỪ TRÌNH ĐỌC MÃ XML)
    // ========================================================

    // ============================================
    // MỚI THÊM VÀO: CẤU HÌNH KÍCH THƯỚC VÀ LỀ TRANG
    // ============================================
    struct PageSetup {
        // Kích thước khổ giấy chuẩn A4 tính theo điểm (Points): 595.28 x 841.89 pt
        float page_width_in_points = 595.28f;
        float page_height_in_points = 841.89f;

        // Lề bốn bên của trang giấy (Mặc định 1 inch = 72.0 points)
        float margin_left_in_points = 72.0f;
        float margin_right_in_points = 72.0f;
        float margin_top_in_points = 72.0f;
        float margin_bottom_in_points = 72.0f;
    };

    struct InputTextRun {
        std::string text_content;
        std::string font_family = "Arial"; 
        float font_size = 12.0f;
        bool is_bold = false;
        bool is_italic = false;
        bool is_underline = false;
    };

    struct ParagraphFormat {
        enum class AlignmentType { Left, Center, Right, Justify };
        AlignmentType alignment_type = AlignmentType::Left;
        float line_spacing_multiplier = 1.0f; 
        
        // Khoảng cách đoạn văn (Space Before / Space After)
        float space_before_in_points = 0.0f;
        float space_after_in_points = 0.0f;
        
        // Chống dòng mồ côi
        bool widow_orphan_control = true; 
        
        // Thụt đầu dòng (Indentation)
        float indent_left_in_points = 0.0f;       // Thụt vô nguyên đoạn
        float indent_first_line_in_points = 0.0f; // Thụt vô dòng đầu tiên

        // ============================================
        // MỚI THÊM VÀO: BỔ SUNG CHO DANH SÁCH (BULLETS & NUMBERING)
        // ============================================
        bool is_list_item = false;
        std::string list_prefix_text = "";        // Ký tự nhãn (Ví dụ: "1. ", "• ")
        float hanging_indent_in_points = 0.0f;    // Thụt lề treo cho nhãn
    };

    struct InputParagraph {
        ParagraphFormat paragraph_format;
        std::vector<InputTextRun> text_runs;
    };

    // ============================================
    // CẬP NHẬT: BỔ SUNG CĂN LỀ VÀ KHOẢNG HỞ CHO HÌNH ẢNH
    // ============================================
    struct InputImage {
        std::string image_file_path; 
        float width_in_points = 0.0f;         
        float height_in_points = 0.0f;
        
        ParagraphFormat::AlignmentType image_alignment = ParagraphFormat::AlignmentType::Center;
        float space_before_in_points = 0.0f;
        float space_after_in_points = 0.0f;
    };

    struct DocumentBlock; 

    // ============================================
    // CẬP NHẬT: BỔ SUNG GỘP Ô VÀ LỀ ĐỆM CHO Ô BẢNG
    // ============================================
    struct TableCell {
        std::vector<DocumentBlock> cell_contents; 
        float width_in_points = 0.0f; 
        
        // Thuộc tính gộp ô (Merge cells)
        int column_span = 1; 
        int row_span = 1;

        // Khoảng đệm nội bộ ô (Cell Padding)
        float padding_left_in_points = 4.0f;
        float padding_right_in_points = 4.0f;
        float padding_top_in_points = 4.0f;
        float padding_bottom_in_points = 4.0f;
    };

    struct TableRow {
        std::vector<TableCell> table_cells;
    };

    // ============================================
    // CẬP NHẬT: BỔ SUNG CĂN LỀ VÀ KHUNG CHO BẢNG
    // ============================================
    struct InputTable {
        std::vector<TableRow> table_rows;
        bool has_border_lines = true;
        float border_line_thickness = 1.0f;
        
        ParagraphFormat::AlignmentType table_alignment = ParagraphFormat::AlignmentType::Center;
        float space_before_in_points = 0.0f;
        float space_after_in_points = 0.0f;
    };

    struct DocumentBlock {
        std::variant<InputParagraph, InputImage, InputTable> block_element;
    };

    struct DocumentDataInput {
        PageSetup page_setup; // Bổ sung cấu hình trang vào dữ liệu đầu vào
        std::vector<DocumentBlock> document_blocks;
    };

    // ========================================================
    // PHẦN 2: DỮ LIỆU ĐẦU RA (SAU KHI ĐÃ TÍNH TOÁN TỌA ĐỘ)
    // ========================================================

    struct OutputTextBlock {
        // Coordinates are PDF points in a lower-left-origin space. Y is the text baseline.
        std::string text_content;
        std::string font_family;
        float font_size;
        bool is_bold;
        bool is_italic;
        bool is_underline;
        float coordinate_x;
        float coordinate_y;
    };

    struct OutputImage {
        // coordinate_x/coordinate_y identify the lower-left corner of the image rectangle.
        std::string image_file_path;
        float coordinate_x;
        float coordinate_y;
        float width_in_points;
        float height_in_points;
    };

    struct OutputLine {
        // Both endpoints are expressed in the same lower-left-origin PDF coordinate space.
        float start_coordinate_x;
        float start_coordinate_y;
        float end_coordinate_x;
        float end_coordinate_y;
        float line_thickness = 1.0f; 
    };

    struct OutputPage {
        // Bổ sung thông tin kích thước trang đầu ra để bộ xuất PDF dễ dàng sử dụng
        float page_width_in_points = 595.28f;
        float page_height_in_points = 841.89f;

        std::vector<OutputTextBlock> text_blocks;
        std::vector<OutputImage> image_blocks;
        std::vector<OutputLine> line_blocks; 
    };

    struct DocumentDataOutput {
        std::vector<OutputPage> output_pages;
    };

} // Kết thúc không gian tên CoreLogic
