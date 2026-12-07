#pragma once

#include "core/d2p/DocumentData.h"
#include <cstddef>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace CoreLogic {

    class DynamicAttributeContainer {
    private:
        DynamicAttributeMap attributes_storage;

    public:
        DynamicAttributeContainer() = default;
        ~DynamicAttributeContainer() = default;

        void set_attribute(const std::string& attribute_key, const DynamicAttributeValue& attribute_value) {
            attributes_storage[attribute_key] = attribute_value;
        }

        bool has_attribute(const std::string& attribute_key) const {
            return attributes_storage.find(attribute_key) != attributes_storage.end();
        }

        bool get_boolean_or(const std::string& attribute_key, bool default_value) const {
            const auto iterator = attributes_storage.find(attribute_key);
            if (iterator == attributes_storage.end()) {
                return default_value;
            }
            if (const bool* stored_boolean = std::get_if<bool>(&iterator->second)) {
                return *stored_boolean;
            }
            return default_value;
        }

        int get_integer_or(const std::string& attribute_key, int default_value) const {
            const auto iterator = attributes_storage.find(attribute_key);
            if (iterator == attributes_storage.end()) {
                return default_value;
            }
            if (const int* stored_integer = std::get_if<int>(&iterator->second)) {
                return *stored_integer;
            }
            return default_value;
        }

        float get_float_or(const std::string& attribute_key, float default_value) const {
            const auto iterator = attributes_storage.find(attribute_key);
            if (iterator == attributes_storage.end()) {
                return default_value;
            }
            if (const float* stored_float = std::get_if<float>(&iterator->second)) {
                return *stored_float;
            }
            return default_value;
        }

        std::string get_string_or(const std::string& attribute_key, const std::string& default_value) const {
            const auto iterator = attributes_storage.find(attribute_key);
            if (iterator == attributes_storage.end()) {
                return default_value;
            }
            if (const std::string* stored_string = std::get_if<std::string>(&iterator->second)) {
                return *stored_string;
            }
            return default_value;
        }

        const DynamicAttributeMap& get_all_attributes() const {
            return attributes_storage;
        }

        void merge_from_map(const DynamicAttributeMap& source_attributes) {
            for (const auto& [attribute_key, attribute_value] : source_attributes) {
                attributes_storage[attribute_key] = attribute_value;
            }
        }
    };

    struct TextRunDecorationProperties {
        UnderlineStyle underline_style = UnderlineStyle::None;
        bool is_strikethrough = false;
        bool is_small_caps = false;
        bool is_all_caps = false;
        std::string highlight_color = "";
        std::string shading_fill = "";
        VerticalAlignment vertical_alignment = VerticalAlignment::Baseline;
        float baseline_shift_in_points = 0.0f;
        float character_spacing_in_points = 0.0f;
        float kern_in_points = 0.0f;
    };

    struct TextRunComplexScriptProperties {
        std::string complex_script_font = "";
        float complex_script_font_size = 0.0f;
        std::string language = "";
    };

    struct ParagraphPaginationRules {
        bool widow_orphan_control = false;
        bool page_break_before = false;
        bool page_break_after = false;
        bool keep_with_next = false;
        bool keep_lines = false;
    };

    struct ParagraphListProperties {
        std::string list_prefix_text = "";
        float hanging_indent_in_points = 0.0f;
    };

    struct FloatingImageProperties {
        InputImage::WrapType wrap_type = InputImage::WrapType::None;
        float offset_x_in_points = 0.0f;
        float offset_y_in_points = 0.0f;
    };

    struct NormalizedBlock;

    struct NormalizedTextRun {
        std::string text_content = "";
        std::string font_family = "";
        float font_size = 0.0f;
        bool is_bold = false;
        bool is_italic = false;
        bool is_underline = false;
        std::string text_color = "";
        DynamicFieldType dynamic_field_type = DynamicFieldType::None;
        std::string dynamic_field_instruction = "";
        std::optional<TextRunDecorationProperties> decoration_properties;
        std::optional<TextRunComplexScriptProperties> complex_script_properties;
        bool is_run_valid = true;
        std::string diagnostic_error_message = "";
        DynamicAttributeContainer extension_attributes;
    };

    struct NormalizedParagraph {
        ParagraphFormat::AlignmentType alignment_type = ParagraphFormat::AlignmentType::Left;
        float line_spacing_multiplier = 0.0f;
        ParagraphFormat::LineSpacingRule line_spacing_rule = ParagraphFormat::LineSpacingRule::Proportional;
        float line_spacing_in_points = 0.0f;
        float indent_left_in_points = 0.0f;
        float indent_right_in_points = 0.0f;
        float indent_first_line_in_points = 0.0f;
        float resolved_space_before_in_points = 0.0f;
        float resolved_space_after_in_points = 0.0f;
        std::string style_identifier = "";
        bool contextual_spacing = false;
        int outline_level = -1;
        std::string shading_fill = "";
        float default_tab_stop_interval_in_points = 0.0f;
        bool has_valid_default_tab_stop = false;
        bool contains_tab_character = false;
        std::vector<TabStop> sorted_tab_stops;
        std::optional<ParagraphPaginationRules> pagination_rules;
        std::optional<ParagraphListProperties> list_properties;
        std::optional<ParagraphBorders> borders;
        std::vector<NormalizedTextRun> text_runs;
        bool is_paragraph_valid = true;
        DynamicAttributeContainer extension_attributes;
    };

    struct NormalizedImage {
        std::string image_file_path = "";
        float resolved_width_in_points = 0.0f;
        float resolved_height_in_points = 0.0f;
        ParagraphFormat::AlignmentType image_alignment = ParagraphFormat::AlignmentType::Center;
        float resolved_space_before_in_points = 0.0f;
        float resolved_space_after_in_points = 0.0f;
        float rotation_degrees = 0.0f;
        bool is_floating = false;
        std::optional<FloatingImageProperties> floating_properties;
        bool is_image_file_valid = true;
        bool are_dimensions_valid = true;
        bool is_layout_valid = true;
        std::string diagnostic_error_message = "";
        DynamicAttributeContainer extension_attributes;
    };

    struct NormalizedTableCell {
        std::vector<NormalizedBlock> cell_blocks;
        float resolved_width_in_points = 0.0f;
        float width_percent = 0.0f;
        int column_span = 1;
        int row_span = 1;
        float padding_left_in_points = 0.0f;
        float padding_right_in_points = 0.0f;
        float padding_top_in_points = 0.0f;
        float padding_bottom_in_points = 0.0f;
        TableCell::VerticalAlignment vertical_alignment = TableCell::VerticalAlignment::Top;
        std::string shading_fill = "";
        TableBorders borders;
        bool is_cell_valid = true;
        DynamicAttributeContainer extension_attributes;
    };

    struct NormalizedTableRow {
        std::vector<NormalizedTableCell> table_cells;
        float height_in_points = 0.0f;
        TableRow::HeightRule height_rule = TableRow::HeightRule::Auto;
        bool is_header_row = false;
        bool cannot_split_across_pages = false;
        bool is_row_valid = true;
        DynamicAttributeContainer extension_attributes;
    };

    struct NormalizedTable {
        std::vector<NormalizedTableRow> table_rows;
        bool has_border_lines = false;
        float border_line_thickness = 0.0f;
        ParagraphFormat::AlignmentType table_alignment = ParagraphFormat::AlignmentType::Center;
        float resolved_space_before_in_points = 0.0f;
        float resolved_space_after_in_points = 0.0f;
        float table_indent_in_points = 0.0f;
        std::string table_style_id = "";
        InputTable::LayoutType layout_type = InputTable::LayoutType::Fixed;
        std::vector<float> grid_column_widths;
        TableBorders borders;
        float resolved_cell_spacing_in_points = 0.0f;
        bool is_table_valid = true;
        DynamicAttributeContainer extension_attributes;
    };

    struct NormalizedBlock {
        std::variant<NormalizedParagraph, NormalizedImage, NormalizedTable> block_element;
    };

    struct NormalizedHeaderFooterBand {
        std::string part_name = "";
        std::string relationship_id = "";
        HeaderFooterReference::ReferenceType reference_type = HeaderFooterReference::ReferenceType::Default;
        bool is_footer = false;
        std::vector<NormalizedBlock> content_blocks;
    };

    struct NormalizedHeaderFooterSlots {
        std::optional<NormalizedHeaderFooterBand> default_header;
        std::optional<NormalizedHeaderFooterBand> first_page_header;
        std::optional<NormalizedHeaderFooterBand> even_page_header;
        std::optional<NormalizedHeaderFooterBand> default_footer;
        std::optional<NormalizedHeaderFooterBand> first_page_footer;
        std::optional<NormalizedHeaderFooterBand> even_page_footer;
    };

    struct NormalizedSection {
        std::size_t section_index = 0;
        PageSetup page_setup;
        float content_area_width_in_points = 0.0f;
        float content_area_height_in_points = 0.0f;
        bool is_section_valid = true;
        NormalizedHeaderFooterSlots header_footer_slots;
        std::vector<NormalizedBlock> body_blocks;
        DynamicAttributeContainer extension_attributes;
    };

    struct NormalizedDocument {
        std::vector<NormalizedSection> sections;
        std::vector<LayoutDiagnosticRecord> diagnostic_records;
        bool has_critical_errors = false;
        DynamicAttributeContainer extension_attributes;
    };

} // namespace CoreLogic
