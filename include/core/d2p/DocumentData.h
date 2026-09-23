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
        enum class PageOrientation { Portrait, Landscape };

        // Kích thước khổ giấy chuẩn A4 tính theo điểm (Points): 595.28 x 841.89 pt
        float page_width_in_points = 595.28f;
        float page_height_in_points = 841.89f;

        // Lề bốn bên của trang giấy (Mặc định 1 inch = 72.0 points)
        float margin_left_in_points = 72.0f;
        float margin_right_in_points = 72.0f;
        float margin_top_in_points = 72.0f;
        float margin_bottom_in_points = 72.0f;

        // ============================================
        // MỚI THÊM VÀO: HƯỚNG TRANG, LỀ GUTTER, KHOẢNG CÁCH ĐẦU/CHÂN TRANG
        // ============================================
        PageOrientation orientation = PageOrientation::Portrait;
        float gutter_in_points = 0.0f;           // w:pgMar w:gutter
        float header_distance_in_points = 0.0f;  // w:pgMar w:header (khoảng cách từ mép tới đầu trang)
        float footer_distance_in_points = 0.0f;  // w:pgMar w:footer
        int column_count = 1;                    // w:cols w:num
    };

    // ============================================
    // MỚI THÊM VÀO: NGẮT PHẦN (SECTION BREAK)
    // Đánh dấu ranh giới giữa hai phần, kèm cấu hình trang của phần mới.
    // ============================================
    struct HeaderFooterReference {
        enum class ReferenceType { Default, First, Even };

        ReferenceType reference_type = ReferenceType::Default;
        std::string relationship_id;
    };

    struct InputSectionBreak {
        PageSetup section_page_setup;
        std::vector<HeaderFooterReference> header_part_references;
        std::vector<HeaderFooterReference> footer_part_references;
    };

    enum class UnderlineStyle {
        None, Single, Double, Thick, Dotted, Dashed, DotDash, DotDotDash, Wave, Words
    };

    enum class VerticalAlignment {
        Baseline, Superscript, Subscript
    };

    struct InputTextRun {
        std::string text_content;
        std::string font_family = "Time New Roman"; // ĐỔI TỪ "Arial" SANG "Helvetica"
        float font_size = 12.0f;
        bool is_bold = false;
        bool is_italic = false;
        bool is_underline = false;

        // ============================================
        // MỚI THÊM VÀO: ĐỊNH DẠNG RUN Ở MỨC KÝ TỰ
        // ============================================
        UnderlineStyle underline_style = UnderlineStyle::None;
        bool is_strikethrough = false;   // w:strike / w:dstrike
        bool is_small_caps = false;      // w:smallCaps
        bool is_all_caps = false;        // w:caps
        std::string text_color;          // Mã hex "#RRGGBB" hoặc rỗng (w:color)
        std::string highlight_color;     // Tên màu đánh dấu (w:highlight) hoặc rỗng
        VerticalAlignment vertical_alignment = VerticalAlignment::Baseline; // w:vertAlign
        float character_spacing_in_points = 0.0f; // w:spacing (twips -> points)
        float baseline_shift_in_points = 0.0f; // w:position (half-points -> points)
        std::string shading_fill; // w:shd @w:fill
        float kern_in_points = 0.0f; // w:kern
        std::string complex_script_font;
        float complex_script_font_size = 0.0f;
        std::string language; // w:lang @w:val
    };

    struct TabStop {
        enum class AlignmentType { Left, Center, Right, Decimal, Bar };
        enum class LeaderType { None, Dot, Hyphen, Underscore, MiddleDot };

        float position_in_points = 0.0f;
        AlignmentType alignment_type = AlignmentType::Left;
        LeaderType leader_type = LeaderType::None;
    };

    struct ParagraphBorder {
        bool has_border = false;
        float thickness_in_points = 0.0f;
        std::string color;
    };

    struct ParagraphBorders {
        ParagraphBorder top;
        ParagraphBorder bottom;
        ParagraphBorder left;
        ParagraphBorder right;
    };

    struct ParagraphFormat {
        enum class AlignmentType { Left, Center, Right, Justify };
        enum class LineSpacingRule { Proportional, Exact, AtLeast };

        AlignmentType alignment_type = AlignmentType::Left;
        float line_spacing_multiplier = 1.0f;
        LineSpacingRule line_spacing_rule = LineSpacingRule::Proportional;
        float line_spacing_in_points = 0.0f;
        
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

        // ============================================
        // MỚI THÊM VÀO: ĐIỀU KHIỂN NGẮT TRANG VÀ GIỮ DÒNG
        // ============================================
        bool page_break_before = false;    // w:pageBreakBefore (bắt đầu trang mới)
        bool page_break_after = false;     // w:br type="page" xuất hiện trong đoạn
        bool keep_with_next = false;       // w:keepNext
        bool keep_lines = true;            // w:keepLines

        // ============================================
        // MỚI THÊM VÀO: TAB STOP
        // ============================================
        std::vector<TabStop> tab_stops;

        std::string shading_fill;
        ParagraphBorders borders;
        int outline_level = -1;
        bool contextual_spacing = false;
    };

    struct InputParagraph {
        ParagraphFormat paragraph_format;
        std::vector<InputTextRun> text_runs;
    };

    // ============================================
    // CẬP NHẬT: BỔ SUNG CĂN LỀ VÀ KHOẢNG HỞ CHO HÌNH ẢNH
    // ============================================
    struct InputImage {
        enum class WrapType { None, Square, Tight, Through, TopBottom };

        std::string image_file_path; 
        float width_in_points = 0.0f;         
        float height_in_points = 0.0f;
        
        ParagraphFormat::AlignmentType image_alignment = ParagraphFormat::AlignmentType::Center;
        float space_before_in_points = 0.0f;
        float space_after_in_points = 0.0f;
        bool is_floating = false;
        WrapType wrap_type = WrapType::None;
        float offset_x_in_points = 0.0f;
        float offset_y_in_points = 0.0f;
        float rotation_degrees = 0.0f;
    };

    struct DocumentBlock; 

    // ============================================
    // CẬP NHẬT: BỔ SUNG GỘP Ô VÀ LỀ ĐỆM CHO Ô BẢNG
    // ============================================
    struct TableBorderEdge {
        bool has_border = false;
        float thickness_in_points = 0.0f;
        std::string color;
    };

    struct TableBorders {
        TableBorderEdge top;
        TableBorderEdge bottom;
        TableBorderEdge left;
        TableBorderEdge right;
    };

    struct TableCell {
        enum class VerticalAlignment { Top, Middle, Bottom };

        std::vector<DocumentBlock> cell_contents; 
        float width_in_points = 0.0f; 
        float width_percent = 0.0f;
        
        // Thuộc tính gộp ô (Merge cells)
        int column_span = 1; 
        int row_span = 1;

        // Khoảng đệm nội bộ ô (Cell Padding)
        float padding_left_in_points = 4.0f;
        float padding_right_in_points = 4.0f;
        float padding_top_in_points = 4.0f;
        float padding_bottom_in_points = 4.0f;
        VerticalAlignment vertical_alignment = VerticalAlignment::Top;
        std::string shading_fill;
        TableBorders borders;
    };

    struct TableRow {
        enum class HeightRule { Auto, AtLeast, Exact };

        std::vector<TableCell> table_cells;
        float height_in_points = 0.0f;
        HeightRule height_rule = HeightRule::Auto;
        bool is_header_row = false;
    };

    // ============================================
    // CẬP NHẬT: BỔ SUNG CĂN LỀ VÀ KHUNG CHO BẢNG
    // ============================================
    struct InputTable {
        enum class LayoutType { Fixed, Autofit };

        std::vector<TableRow> table_rows;
        bool has_border_lines = true;
        float border_line_thickness = 1.0f;
        
        ParagraphFormat::AlignmentType table_alignment = ParagraphFormat::AlignmentType::Center;
        float space_before_in_points = 0.0f;
        float space_after_in_points = 0.0f;

        // ============================================
        // MỚI THÊM VÀO: THỤT LỀ TRÁI CỦA BẢNG
        // w:tblPr/w:tblInd (twips -> points)
        // ============================================
        float table_indent_in_points = 0.0f;
        std::string table_style_id;
        LayoutType layout_type = LayoutType::Fixed;
        std::vector<float> grid_column_widths;
        TableBorders borders;
        float cell_spacing = 0.0f;
    };

    struct DocumentBlock {
        std::variant<InputParagraph, InputImage, InputTable, InputSectionBreak> block_element;
    };

    struct HeaderFooterPart {
        std::string part_name;
        HeaderFooterReference::ReferenceType reference_type = HeaderFooterReference::ReferenceType::Default;
        bool is_footer = false;
        std::vector<DocumentBlock> content;
    };

    struct DocumentDataInput {
        PageSetup page_setup; // Bổ sung cấu hình trang vào dữ liệu đầu vào
        std::vector<DocumentBlock> document_blocks;
        std::vector<HeaderFooterPart> header_footer_parts;
    };

    // ========================================================
    // PHẦN 2: DỮ LIỆU ĐẦU RA (SAU KHI ĐÃ TÍNH TOÁN TỌA ĐỘ)
    // ========================================================

    struct OutputRectangle {
        float coordinate_x;
        float coordinate_y;
        float width_in_points;
        float height_in_points;
        std::string fill_color;
    };

    struct OutputTextBlock {
        std::string text_content;
        std::string font_family;
        float font_size;
        bool is_bold;
        bool is_italic;
        bool is_underline;
        
        // Bắt đầu phần bổ sung dữ liệu theo yêu cầu
        std::string text_color;
        bool is_strikethrough;
        float character_spacing_in_points;
        // Kết thúc phần bổ sung
        
        float coordinate_x;
        float coordinate_y;

        // Bổ sung đường dẫn tập tin phông chữ thực tế từ hệ điều hành
        std::string font_file_path;
    };

    struct OutputImage {
        // coordinate_x/coordinate_y identify the lower-left corner of the image rectangle.
        std::string image_file_path;
        float coordinate_x;
        float coordinate_y;
        float width_in_points;
        float height_in_points;
        // Bắt đầu phần bổ sung dữ liệu theo yêu cầu
        float rotation_degrees;
        bool is_floating;
        // Kết thúc phần bổ sung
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
        // Bắt đầu phần bổ sung dữ liệu theo yêu cầu
        std::vector<OutputRectangle> rectangle_blocks;
        // Kết thúc phần bổ sung
    };

    struct DocumentDataOutput {
        std::vector<OutputPage> output_pages;
    };

} // Kết thúc không gian tên CoreLogic
