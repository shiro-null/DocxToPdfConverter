#pragma once

#include "core/d2p/DocumentData.h"
#include "core/d2p/NormalizedDocument.h"
#include <cstddef>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace CoreLogic {

    struct MeasuredTextRunFragment {
        std::string rendered_text_content = "";
        std::string original_requested_font_family = "";
        std::string resolved_font_family = "";
        std::string font_file_path = "";
        bool was_font_substituted = false;
        float effective_font_size_in_points = 0.0f;
        bool is_bold = false;
        bool is_italic = false;
        bool is_underline = false;
        bool is_strikethrough = false;
        UnderlineStyle underline_style = UnderlineStyle::None;
        std::string text_color = "";
        std::string highlight_color = "";
        std::string shading_fill = "";
        float character_spacing_in_points = 0.0f;
        float relative_coordinate_x = 0.0f;
        float baseline_offset_y_in_points = 0.0f;
        float measured_width_in_points = 0.0f;
        DynamicFieldType dynamic_field_type = DynamicFieldType::None;
        bool is_list_marker_fragment = false;
        bool is_layout_valid = true;
        std::string diagnostic_error_message = "";
        DynamicAttributeContainer extension_attributes;
    };

    struct MeasuredLine {
        std::vector<MeasuredTextRunFragment> text_fragments;
        float line_content_width_in_points = 0.0f;
        float line_height_in_points = 0.0f;
        float line_ascent_in_points = 0.0f;
        float line_descent_in_points = 0.0f;
        float baseline_offset_from_line_top_in_points = 0.0f;
        bool ends_with_hard_line_break = false;
        bool is_last_line_of_paragraph = false;
        bool is_empty_line = false;
        bool is_line_valid = true;
    };

    struct MeasuredParagraph {
        std::vector<MeasuredLine> measured_lines;
        float container_width_in_points = 0.0f;
        float total_lines_height_in_points = 0.0f;
        float space_before_in_points = 0.0f;
        float space_after_in_points = 0.0f;
        float total_height_including_spacing_in_points = 0.0f;
        ParagraphFormat::AlignmentType alignment_type = ParagraphFormat::AlignmentType::Left;
        std::string shading_fill = "";
        std::optional<ParagraphBorders> borders;
        std::optional<ParagraphPaginationRules> pagination_rules;
        bool is_paragraph_valid = true;
        DynamicAttributeContainer extension_attributes;
    };

    struct MeasuredImage {
        std::string image_file_path = "";
        float relative_coordinate_x = 0.0f;
        float measured_width_in_points = 0.0f;
        float measured_height_in_points = 0.0f;
        float space_before_in_points = 0.0f;
        float space_after_in_points = 0.0f;
        float total_flow_height_in_points = 0.0f;
        float rotation_degrees = 0.0f;
        bool is_floating = false;
        std::optional<FloatingImageProperties> floating_properties;
        bool is_layout_valid = true;
        std::string diagnostic_error_message = "";
        DynamicAttributeContainer extension_attributes;
    };

    struct MeasuredBlock;

    struct MeasuredTableCell {
        std::size_t grid_column_start_index = 0;
        int column_span = 1;
        int row_span = 1;
        float relative_coordinate_x = 0.0f;
        float resolved_width_in_points = 0.0f;
        float padding_left_in_points = 0.0f;
        float padding_right_in_points = 0.0f;
        float padding_top_in_points = 0.0f;
        float padding_bottom_in_points = 0.0f;
        float measured_content_height_in_points = 0.0f;
        float natural_cell_height_in_points = 0.0f;
        float content_vertical_offset_y_in_points = 0.0f;
        TableCell::VerticalAlignment vertical_alignment = TableCell::VerticalAlignment::Top;
        std::string shading_fill = "";
        TableBorders borders;
        std::vector<MeasuredBlock> measured_blocks;
        bool is_cell_valid = true;
        DynamicAttributeContainer extension_attributes;
    };

    struct MeasuredTableRow {
        std::size_t row_index = 0;
        std::vector<MeasuredTableCell> measured_cells;
        float resolved_row_height_in_points = 0.0f;
        TableRow::HeightRule height_rule = TableRow::HeightRule::Auto;
        bool is_header_row = false;
        bool cannot_split_across_pages = false;
        bool has_active_row_span_continuation = false;
        bool is_row_valid = true;
        DynamicAttributeContainer extension_attributes;
    };

    struct MeasuredTable {
        float relative_coordinate_x = 0.0f;
        float total_table_width_in_points = 0.0f;
        float total_table_height_in_points = 0.0f;
        float space_before_in_points = 0.0f;
        float space_after_in_points = 0.0f;
        float resolved_cell_spacing_in_points = 0.0f;
        bool has_border_lines = false;
        float border_line_thickness = 0.0f;
        TableBorders borders;
        std::vector<float> resolved_column_widths;
        std::vector<MeasuredTableRow> measured_rows;
        bool is_table_valid = true;
        DynamicAttributeContainer extension_attributes;
    };

    struct MeasuredBlock {
        std::variant<MeasuredParagraph, MeasuredImage, MeasuredTable> block_element;
    };

    struct MeasuredSection {
        std::size_t section_index = 0;
        PageSetup page_setup;
        float content_area_width_in_points = 0.0f;
        float content_area_height_in_points = 0.0f;
        bool is_section_valid = true;
        NormalizedHeaderFooterSlots header_footer_slots;
        std::vector<MeasuredBlock> measured_body_blocks;
        DynamicAttributeContainer extension_attributes;
    };

    struct MeasuredDocument {
        std::vector<MeasuredSection> sections;
        std::vector<LayoutDiagnosticRecord> diagnostic_records;
        bool has_critical_errors = false;
        DynamicAttributeContainer extension_attributes;
    };

} // namespace CoreLogic
