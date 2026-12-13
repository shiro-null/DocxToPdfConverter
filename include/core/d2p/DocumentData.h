#pragma once
#include <string>
#include <vector>
#include <variant>
#include <unordered_map>
#include <cstddef>

namespace CoreLogic {

    // ========================================================
    // PHẦN 1: HỆ THỐNG NHẬT KÝ VÀ CHẨN ĐOÁN LỖI LAYOUT
    // ========================================================

    enum class DiagnosticSeverityLevel {
        Information,
        Warning,
        Error,
        Critical
    };

    struct LayoutDiagnosticRecord {
        DiagnosticSeverityLevel severity_level = DiagnosticSeverityLevel::Information;
        std::string component_name = "";
        std::string error_message = "";
        std::size_t page_index = 0;
        float coordinate_x = 0.0f;
        float coordinate_y = 0.0f;
    };

    // ========================================================
    // PHẦN 2: DỮ LIỆU ĐẦU VÀO TỪ BỘ BÓC TÁCH XML (DOCX READER)
    // ========================================================

    using DynamicAttributeValue = std::variant<bool, int, float, std::string>;
    using DynamicAttributeMap = std::unordered_map<std::string, DynamicAttributeValue>;

    struct PageBorderEdge {
        bool has_border = false;
        bool is_double_line = false;
        float thickness_in_points = 0.0f;
        float space_in_points = 0.0f;
        std::string color = "";
    };

    struct PageBorders {
        enum class OffsetFrom {
            Text,
            Page
        };

        enum class DisplayMode {
            AllPages,
            FirstPage,
            NotFirstPage
        };

        OffsetFrom offset_from = OffsetFrom::Text;
        DisplayMode display_mode = DisplayMode::AllPages;
        bool z_order_back = false;
        PageBorderEdge top;
        PageBorderEdge bottom;
        PageBorderEdge left;
        PageBorderEdge right;
    };

    struct PageSetup {
        enum class PageOrientation { 
            Portrait, 
            Landscape 
        };

        // Kích thước khổ giấy tính theo điểm (Points). Bằng 0.0f bắt buộc Reader phải nạp từ XML.
        float page_width_in_points = 0.0f;
        float page_height_in_points = 0.0f;

        // Lề bốn bên của trang giấy tính theo điểm. Bằng 0.0f bắt buộc Reader phải nạp từ XML.
        float margin_left_in_points = 0.0f;
        float margin_right_in_points = 0.0f;
        float margin_top_in_points = 0.0f;
        float margin_bottom_in_points = 0.0f;

        PageOrientation orientation = PageOrientation::Portrait;
        float gutter_in_points = 0.0f;
        float header_distance_in_points = 0.0f;
        float footer_distance_in_points = 0.0f;
        int column_count = 1;
        PageBorders borders;
        DynamicAttributeMap extension_attributes;
    };

    struct HeaderFooterReference {
        enum class ReferenceType { 
            Default, 
            First, 
            Even 
        };

        ReferenceType reference_type = ReferenceType::Default;
        std::string relationship_id = "";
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

    enum class DynamicFieldType {
        None,
        PageNumber,
        TotalPages,
        SectionPages
    };

    struct InputTextRun {
        std::string text_content = "";
        
        // Tuyệt đối không gán phông chữ mặc định. Phải nạp từ rFonts hoặc Stylesheet.
        std::string font_family = "";
        
        // Kích thước phông chữ tính theo điểm. Bằng 0.0f nếu XML thiếu thẻ w:sz.
        float font_size = 0.0f;
        
        bool is_bold = false;
        bool is_italic = false;
        bool is_underline = false;

        UnderlineStyle underline_style = UnderlineStyle::None;
        bool is_strikethrough = false;
        bool is_small_caps = false;
        bool is_all_caps = false;
        std::string text_color = "";
        std::string highlight_color = "";
        VerticalAlignment vertical_alignment = VerticalAlignment::Baseline;
        float character_spacing_in_points = 0.0f;
        float baseline_shift_in_points = 0.0f;
        std::string shading_fill = "";
        float kern_in_points = 0.0f;
        std::string complex_script_font = "";
        float complex_script_font_size = 0.0f;
        std::string language = "";
        DynamicFieldType dynamic_field_type = DynamicFieldType::None;
        std::string dynamic_field_instruction = "";
        DynamicAttributeMap extension_attributes;
    };

    struct TabStop {
        enum class AlignmentType { 
            Left, 
            Center, 
            Right, 
            Decimal, 
            Bar 
        };
        
        enum class LeaderType { 
            None, 
            Dot, 
            Hyphen, 
            Underscore, 
            MiddleDot 
        };

        float position_in_points = 0.0f;
        AlignmentType alignment_type = AlignmentType::Left;
        LeaderType leader_type = LeaderType::None;
    };

    struct ParagraphBorder {
        bool has_border = false;
        float thickness_in_points = 0.0f;
        std::string color = "";
    };

    struct ParagraphBorders {
        ParagraphBorder top;
        ParagraphBorder bottom;
        ParagraphBorder left;
        ParagraphBorder right;
    };

    struct ParagraphFormat {
        enum class AlignmentType { 
            Left, 
            Center, 
            Right, 
            Justify 
        };
        
        enum class LineSpacingRule { 
            Proportional, 
            Exact, 
            AtLeast 
        };

        AlignmentType alignment_type = AlignmentType::Left;
        
        // Hệ số dãn dòng nạp từ w:spacing. Bằng 0.0f nghĩa là không có cấu hình từ file.
        float line_spacing_multiplier = 0.0f;
        LineSpacingRule line_spacing_rule = LineSpacingRule::Proportional;
        float line_spacing_in_points = 0.0f;
        
        float space_before_in_points = 0.0f;
        float space_after_in_points = 0.0f;
        
        bool widow_orphan_control = false; 
        
        float indent_left_in_points = 0.0f;
        float indent_first_line_in_points = 0.0f;

        bool is_list_item = false;
        std::string list_prefix_text = "";
        float hanging_indent_in_points = 0.0f;

        bool page_break_before = false;
        bool page_break_after = false;
        bool keep_with_next = false;
        bool keep_lines = false;

        std::vector<TabStop> tab_stops;

        // Khoảng cách Tab mặc định nạp từ word/settings.xml (w:defaultTabStop).
        // Bằng 0.0f nghĩa là tài liệu không khai báo, Core sẽ báo lỗi thay vì bịa số 36pt.
        float default_tab_stop_interval_in_points = 0.0f;

        std::string shading_fill = "";
        ParagraphBorders borders;
        int outline_level = -1;
        bool contextual_spacing = false;
        float indent_right_in_points = 0.0f;
        std::string style_identifier = "";
        DynamicAttributeMap extension_attributes;
    };

    struct InputParagraph {
        ParagraphFormat paragraph_format;
        std::vector<InputTextRun> text_runs;
    };

    struct InputImage {
        enum class WrapType { 
            None, 
            Square, 
            Tight, 
            Through, 
            TopBottom 
        };

        std::string image_file_path = ""; 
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
        DynamicAttributeMap extension_attributes;
    };

    struct DocumentBlock; 

    struct TableBorderEdge {
        bool has_border = false;
        float thickness_in_points = 0.0f;
        std::string color = "";
    };

    struct TableBorders {
        TableBorderEdge top;
        TableBorderEdge bottom;
        TableBorderEdge left;
        TableBorderEdge right;
    };

    struct TableCell {
        enum class VerticalAlignment { 
            Top, 
            Middle, 
            Bottom 
        };

        std::vector<DocumentBlock> cell_contents; 
        float width_in_points = 0.0f; 
        float width_percent = 0.0f;
        
        int column_span = 1; 
        int row_span = 1;

        // Khoảng đệm nội bộ ô nạp từ w:tcMar hoặc w:tblCellMar. Bằng 0.0f nếu không có cấu hình.
        float padding_left_in_points = 0.0f;
        float padding_right_in_points = 0.0f;
        float padding_top_in_points = 0.0f;
        float padding_bottom_in_points = 0.0f;
        
        VerticalAlignment vertical_alignment = VerticalAlignment::Top;
        std::string shading_fill = "";
        TableBorders borders;
        DynamicAttributeMap extension_attributes;
    };

    struct TableRow {
        enum class HeightRule { 
            Auto, 
            AtLeast, 
            Exact 
        };

        std::vector<TableCell> table_cells;
        float height_in_points = 0.0f;
        HeightRule height_rule = HeightRule::Auto;
        bool is_header_row = false;
        bool cannot_split_across_pages = false;
        DynamicAttributeMap extension_attributes;
    };

    struct InputTable {
        enum class LayoutType { 
            Fixed, 
            Autofit 
        };

        std::vector<TableRow> table_rows;
        bool has_border_lines = false;
        float border_line_thickness = 0.0f;
        
        ParagraphFormat::AlignmentType table_alignment = ParagraphFormat::AlignmentType::Center;
        float space_before_in_points = 0.0f;
        float space_after_in_points = 0.0f;

        float table_indent_in_points = 0.0f;
        std::string table_style_id = "";
        LayoutType layout_type = LayoutType::Fixed;
        std::vector<float> grid_column_widths;
        TableBorders borders;
        float cell_spacing = 0.0f;
        DynamicAttributeMap extension_attributes;
    };

    struct DocumentBlock {
        std::variant<InputParagraph, InputImage, InputTable, InputSectionBreak> block_element;
    };

    struct HeaderFooterPart {
        std::string part_name = "";
        HeaderFooterReference::ReferenceType reference_type = HeaderFooterReference::ReferenceType::Default;
        bool is_footer = false;
        std::vector<DocumentBlock> content;
        std::string relationship_id = "";
    };

    struct DocumentDataInput {
        PageSetup page_setup;
        std::vector<DocumentBlock> document_blocks;
        std::vector<HeaderFooterPart> header_footer_parts;
        DynamicAttributeMap extension_attributes;
    };

    // ========================================================
    // PHẦN 3: DỮ LIỆU ĐẦU RA CHO BỘ XUẤT TẬP TIN PDF (WRITER)
    // ========================================================

    enum class ContentBlockOrigin {
        DocumentBody,
        HeaderBand,
        FooterBand
    };

    struct OutputRectangle {
        float coordinate_x = 0.0f;
        float coordinate_y = 0.0f;
        float width_in_points = 0.0f;
        float height_in_points = 0.0f;
        std::string fill_color = "";
    };

    struct OutputTextBlock {
        std::string text_content = "";
        std::string font_family = "";
        float font_size = 0.0f;
        bool is_bold = false;
        bool is_italic = false;
        bool is_underline = false;
        
        std::string text_color = "";
        bool is_strikethrough = false;
        float character_spacing_in_points = 0.0f;
        
        // Toạ độ đường chân chữ (Baseline)
        float coordinate_x = 0.0f;
        float coordinate_y = 0.0f;

        // KÍCH THƯỚC CHIẾM DỤNG BẮT BUỘC: Dùng để chừa chỗ trống khi gặp lỗi
        float layout_width_in_points = 0.0f;
        float layout_height_in_points = 0.0f;

        std::string font_file_path = "";
        
        // Xuất xứ khối chữ để phân loại rõ ràng, cấm tuyệt đối đoán mò toạ độ Y
        ContentBlockOrigin block_origin = ContentBlockOrigin::DocumentBody;

        // CỜ BÁO CHO WRITER: false = KHÔNG VẼ GLYPH, GIỮ NGUYÊN KHOẢNG TRỐNG TẠI TOẠ ĐỘ NÀY
        bool is_layout_valid = true;
        std::string diagnostic_error_message = "";
    };

    struct OutputImage {
        std::string image_file_path = "";
        float coordinate_x = 0.0f;
        float coordinate_y = 0.0f;
        float width_in_points = 0.0f;
        float height_in_points = 0.0f;
        float rotation_degrees = 0.0f;
        bool is_floating = false;

        // CỜ BÁO CHO WRITER KHI HÌNH ẢNH LỖI ĐỊNH DẠNG HOẶC MẤT TẬP TIN
        bool is_layout_valid = true;
        std::string diagnostic_error_message = "";
    };

    struct OutputLine {
        float start_coordinate_x = 0.0f;
        float start_coordinate_y = 0.0f;
        float end_coordinate_x = 0.0f;
        float end_coordinate_y = 0.0f;
        float line_thickness = 0.0f; 
    };

    struct OutputPage {
        float page_width_in_points = 0.0f;
        float page_height_in_points = 0.0f;

        std::vector<OutputTextBlock> text_blocks;
        std::vector<OutputImage> image_blocks;
        std::vector<OutputLine> line_blocks; 
        std::vector<OutputRectangle> rectangle_blocks;
    };

    struct DocumentDataOutput {
        std::vector<OutputPage> output_pages;
        
        // DANH SÁCH TOÀN BỘ CẢNH BÁO VÀ LỖI ĐƯỢC THU THẬP TỪ CORE ĐỂ WRITER/CLI HIỂN THỊ
        std::vector<LayoutDiagnosticRecord> diagnostic_records;
    };

} // Kết thúc không gian tên CoreLogic