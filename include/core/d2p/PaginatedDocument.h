#pragma once

#include "core/d2p/DocumentData.h"
#include "core/d2p/MeasuredDocument.h"
#include "core/d2p/NormalizedDocument.h"
#include <cstddef>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace CoreLogic {

    struct PlacedContentBlock;

    struct PaginatedParagraphFragment {
        std::vector<MeasuredLine> lines;
        float container_width_in_points = 0.0f;
        float applied_space_before_in_points = 0.0f;
        float fragment_lines_height_in_points = 0.0f;
        float applied_space_after_in_points = 0.0f;
        ParagraphFormat::AlignmentType alignment_type = ParagraphFormat::AlignmentType::Left;
        std::string shading_fill = "";
        std::optional<ParagraphBorders> borders;
        bool is_first_fragment = true;
        bool is_last_fragment = true;
        bool is_paragraph_valid = true;
        DynamicAttributeContainer extension_attributes;
    };

    struct PaginatedImageBlock {
        std::string image_file_path = "";
        float relative_coordinate_x = 0.0f;
        float measured_width_in_points = 0.0f;
        float measured_height_in_points = 0.0f;
        float applied_space_before_in_points = 0.0f;
        float applied_space_after_in_points = 0.0f;
        float rotation_degrees = 0.0f;
        bool is_layout_valid = true;
        std::string diagnostic_error_message = "";
        DynamicAttributeContainer extension_attributes;
    };

    struct PaginatedFloatingImage {
        std::string image_file_path = "";
        float relative_coordinate_x = 0.0f;
        float anchor_offset_from_content_top_in_points = 0.0f;
        float measured_width_in_points = 0.0f;
        float measured_height_in_points = 0.0f;
        float rotation_degrees = 0.0f;
        FloatingImageProperties floating_properties;
        bool is_layout_valid = true;
        std::string diagnostic_error_message = "";
        DynamicAttributeContainer extension_attributes;
    };

    struct PaginatedFloatingTextBoxParagraph {
        PaginatedParagraphFragment paragraph_fragment;
        float anchor_offset_from_content_top_in_points = 0.0f;
        int textbox_group_id = 0;
        float offset_x_in_points = 0.0f;
        float offset_y_in_points = 0.0f;
        float box_width_in_points = 0.0f;
        float box_height_in_points = 0.0f;
        std::string relative_from_horizontal = "column";
        std::string relative_from_vertical = "paragraph";
        float inset_left_in_points = 0.0f;
        float inset_right_in_points = 0.0f;
        float inset_top_in_points = 0.0f;
        float inset_bottom_in_points = 0.0f;
        std::string align_horizontal;
        std::string align_vertical;
    };

    struct PaginatedTableCellFragment {
        std::size_t grid_column_start_index = 0;
        int column_span = 1;
        int row_span = 1;
        float relative_coordinate_x = 0.0f;
        float resolved_width_in_points = 0.0f;
        float applied_padding_left_in_points = 0.0f;
        float applied_padding_right_in_points = 0.0f;
        float applied_padding_top_in_points = 0.0f;
        float applied_padding_bottom_in_points = 0.0f;
        float content_vertical_offset_y_in_points = 0.0f;
        TableCell::VerticalAlignment vertical_alignment = TableCell::VerticalAlignment::Top;
        std::string shading_fill = "";
        TableBorders borders;
        std::vector<PlacedContentBlock> placed_blocks;
        bool is_first_fragment_of_cell = true;
        bool is_last_fragment_of_cell = true;
        bool is_cell_valid = true;
        DynamicAttributeContainer extension_attributes;
    };

    struct PaginatedTableRowFragment {
        std::size_t original_row_index = 0;
        std::vector<PaginatedTableCellFragment> cell_fragments;
        float resolved_row_fragment_height_in_points = 0.0f;
        bool is_repeated_header_row = false;
        bool is_first_fragment_of_row = true;
        bool is_last_fragment_of_row = true;
        bool has_forced_row_span_break_at_top = false;
        bool has_forced_row_span_break_at_bottom = false;
        bool is_row_valid = true;
        DynamicAttributeContainer extension_attributes;
    };

    struct PaginatedTableFragment {
        float relative_coordinate_x = 0.0f;
        float total_table_width_in_points = 0.0f;
        float applied_space_before_in_points = 0.0f;
        float fragment_rows_height_in_points = 0.0f;
        float applied_space_after_in_points = 0.0f;
        float resolved_cell_spacing_in_points = 0.0f;
        bool has_border_lines = false;
        float border_line_thickness = 0.0f;
        TableBorders borders;
        std::vector<float> resolved_column_widths;
        std::vector<PaginatedTableRowFragment> row_fragments;
        bool is_first_fragment_of_table = true;
        bool is_last_fragment_of_table = true;
        bool is_table_valid = true;
        DynamicAttributeContainer extension_attributes;
    };

    struct PlacedContentBlock {
        float offset_from_container_top_in_points = 0.0f;
        float occupied_height_in_points = 0.0f;
        std::variant<
            PaginatedParagraphFragment,
            PaginatedImageBlock,
            PaginatedTableFragment
        > block_fragment;
    };

    struct PaginatedPage {
        std::size_t global_page_number = 0;
        std::size_t section_index = 0;
        std::size_t page_number_within_section = 0;
        std::size_t total_pages_within_section = 0;
        bool is_first_page_of_section = false;
        bool is_even_page = false;
        PageSetup page_setup;
        float content_area_width_in_points = 0.0f;
        float content_area_height_in_points = 0.0f;
        float used_content_height_in_points = 0.0f;
        NormalizedHeaderFooterSlots section_header_footer_slots;
        std::vector<PlacedContentBlock> placed_blocks;
        std::vector<PaginatedFloatingImage> floating_images;
        std::vector<PaginatedFloatingTextBoxParagraph> floating_paragraphs;
        DynamicAttributeContainer section_extension_attributes;
    };

    struct PaginatedDocument {
        std::vector<PaginatedPage> pages;
        std::size_t total_page_count = 0;
        std::vector<LayoutDiagnosticRecord> diagnostic_records;
        bool has_critical_errors = false;
        DynamicAttributeContainer extension_attributes;
    };

} // namespace CoreLogic