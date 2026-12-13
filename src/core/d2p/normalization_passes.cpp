#include "core/d2p/INormalizationPass.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <sstream>
#include <unordered_set>

namespace CoreLogic {
namespace {

    std::string to_lowercase_ascii(const std::string& input_string) {
        std::string result_string = input_string;
        for (char& character : result_string) {
            character = static_cast<char>(std::tolower(static_cast<unsigned char>(character)));
        }
        return result_string;
    }

    std::string to_uppercase_ascii(const std::string& input_string) {
        std::string result_string = input_string;
        for (char& character : result_string) {
            character = static_cast<char>(std::toupper(static_cast<unsigned char>(character)));
        }
        return result_string;
    }

    std::string trim_ascii_whitespace(const std::string& input_string) {
        std::size_t start_index = 0;
        while (start_index < input_string.size() &&
               std::isspace(static_cast<unsigned char>(input_string[start_index])) != 0) {
            ++start_index;
        }
        std::size_t end_index = input_string.size();
        while (end_index > start_index &&
               std::isspace(static_cast<unsigned char>(input_string[end_index - 1])) != 0) {
            --end_index;
        }
        return input_string.substr(start_index, end_index - start_index);
    }

    bool is_hexadecimal_digit(char character) {
        return std::isxdigit(static_cast<unsigned char>(character)) != 0;
    }

    std::string validate_and_sanitize_color(
        const std::string& raw_color_value,
        const std::string& field_description,
        const std::string& context_location,
        NormalizationContext& normalization_context
    ) {
        if (raw_color_value.empty()) {
            return "";
        }

        if (to_lowercase_ascii(raw_color_value) == "auto") {
            return raw_color_value;
        }

        const std::size_t hex_start_index = (raw_color_value[0] == '#') ? 1U : 0U;
        const std::size_t hex_length = raw_color_value.size() - hex_start_index;
        bool is_valid_six_digit_hex = (hex_length == 6U);
        if (is_valid_six_digit_hex) {
            for (std::size_t index = hex_start_index; index < raw_color_value.size(); ++index) {
                if (!is_hexadecimal_digit(raw_color_value[index])) {
                    is_valid_six_digit_hex = false;
                    break;
                }
            }
        }

        if (!is_valid_six_digit_hex) {
            normalization_context.record_diagnostic(
                DiagnosticSeverityLevel::Warning,
                "BlockConversionAndAuditNormalizationPass",
                context_location + ": Color value '" + raw_color_value + "' for " +
                    field_description + " has an invalid format (expected 'auto' or RRGGBB); cleared."
            );
            return "";
        }

        return raw_color_value;
    }

    float sanitize_finite_float(
        float raw_value,
        const std::string& field_name,
        const std::string& context_location,
        NormalizationContext& normalization_context,
        bool& validity_flag
    ) {
        if (!std::isfinite(raw_value)) {
            normalization_context.record_diagnostic(
                DiagnosticSeverityLevel::Error,
                "BlockConversionAndAuditNormalizationPass",
                context_location + ": Value '" + field_name + "' is not finite (NaN/Inf); clamped to 0.0f."
            );
            validity_flag = false;
            return 0.0f;
        }
        return raw_value;
    }

    float clamp_non_negative_float(
        float finite_value,
        const std::string& field_name,
        const std::string& context_location,
        NormalizationContext& normalization_context
    ) {
        if (finite_value < 0.0f) {
            normalization_context.record_diagnostic(
                DiagnosticSeverityLevel::Error,
                "BlockConversionAndAuditNormalizationPass",
                context_location + ": Value '" + field_name + "' is negative (" +
                    std::to_string(finite_value) + "); clamped to 0.0f."
            );
            return 0.0f;
        }
        return finite_value;
    }

    bool contains_visible_characters(const std::string& text_content) {
        for (char character : text_content) {
            if (character != '\n' && character != '\t') {
                return true;
            }
        }
        return false;
    }

    NormalizedParagraph normalize_paragraph(
        const InputParagraph& input_paragraph,
        float available_container_width_in_points,
        const std::string& context_location,
        NormalizationContext& normalization_context
    ) {
        NormalizedParagraph normalized_paragraph;
        const ParagraphFormat& source_format = input_paragraph.paragraph_format;

        normalized_paragraph.alignment_type = source_format.alignment_type;
        normalized_paragraph.line_spacing_rule = source_format.line_spacing_rule;
        normalized_paragraph.style_identifier = source_format.style_identifier;
        normalized_paragraph.contextual_spacing = source_format.contextual_spacing;
        normalized_paragraph.outline_level = source_format.outline_level;
        normalized_paragraph.shading_fill = validate_and_sanitize_color(
            source_format.shading_fill,
            "ParagraphFormat.shading_fill",
            context_location,
            normalization_context
        );
        normalized_paragraph.extension_attributes.merge_from_map(source_format.extension_attributes);

        bool paragraph_numbers_valid = true;

        float line_spacing_multiplier = sanitize_finite_float(
            source_format.line_spacing_multiplier,
            "line_spacing_multiplier",
            context_location,
            normalization_context,
            paragraph_numbers_valid
        );
        float line_spacing_in_points = sanitize_finite_float(
            source_format.line_spacing_in_points,
            "line_spacing_in_points",
            context_location,
            normalization_context,
            paragraph_numbers_valid
        );
        float space_before = sanitize_finite_float(
            source_format.space_before_in_points,
            "space_before_in_points",
            context_location,
            normalization_context,
            paragraph_numbers_valid
        );
        float space_after = sanitize_finite_float(
            source_format.space_after_in_points,
            "space_after_in_points",
            context_location,
            normalization_context,
            paragraph_numbers_valid
        );
        const float indent_left = sanitize_finite_float(
            source_format.indent_left_in_points,
            "indent_left_in_points",
            context_location,
            normalization_context,
            paragraph_numbers_valid
        );
        const float indent_right = sanitize_finite_float(
            source_format.indent_right_in_points,
            "indent_right_in_points",
            context_location,
            normalization_context,
            paragraph_numbers_valid
        );
        const float indent_first_line = sanitize_finite_float(
            source_format.indent_first_line_in_points,
            "indent_first_line_in_points",
            context_location,
            normalization_context,
            paragraph_numbers_valid
        );
        const float hanging_indent = sanitize_finite_float(
            source_format.hanging_indent_in_points,
            "hanging_indent_in_points",
            context_location,
            normalization_context,
            paragraph_numbers_valid
        );
        const float default_tab_stop = sanitize_finite_float(
            source_format.default_tab_stop_interval_in_points,
            "default_tab_stop_interval_in_points",
            context_location,
            normalization_context,
            paragraph_numbers_valid
        );

        space_before = clamp_non_negative_float(
            space_before, "space_before_in_points", context_location, normalization_context
        );
        space_after = clamp_non_negative_float(
            space_after, "space_after_in_points", context_location, normalization_context
        );

        if (indent_left < 0.0f) {
            normalization_context.record_diagnostic(
                DiagnosticSeverityLevel::Warning,
                "BlockConversionAndAuditNormalizationPass",
                context_location + ": Left indent (indent_left_in_points) is less than 0.0f."
            );
        }
        if (indent_right < 0.0f) {
            normalization_context.record_diagnostic(
                DiagnosticSeverityLevel::Warning,
                "BlockConversionAndAuditNormalizationPass",
                context_location + ": Right indent (indent_right_in_points) is less than 0.0f."
            );
        }

        if (available_container_width_in_points > 0.0f &&
            (indent_left + indent_right) >= available_container_width_in_points) {
            normalization_context.record_diagnostic(
                DiagnosticSeverityLevel::Error,
                "BlockConversionAndAuditNormalizationPass",
                context_location + ": Combined left and right indents (" +
                    std::to_string(indent_left + indent_right) +
                    " pt) are greater than or equal to the container width (" +
                    std::to_string(available_container_width_in_points) + " pt)."
            );
            paragraph_numbers_valid = false;
        }

        if (source_format.line_spacing_rule == ParagraphFormat::LineSpacingRule::Exact ||
            source_format.line_spacing_rule == ParagraphFormat::LineSpacingRule::AtLeast) {
            if (line_spacing_in_points <= 0.0f) {
                normalization_context.record_diagnostic(
                    DiagnosticSeverityLevel::Error,
                    "BlockConversionAndAuditNormalizationPass",
                    context_location + ": Exact/AtLeast line spacing requires line_spacing_in_points > 0.0f."
                );
                paragraph_numbers_valid = false;
            }
        } else {
            if (line_spacing_multiplier < 0.0f) {
                normalization_context.record_diagnostic(
                    DiagnosticSeverityLevel::Error,
                    "BlockConversionAndAuditNormalizationPass",
                    context_location + ": line_spacing_multiplier is negative in Proportional mode; clamped to 0.0f."
                );
                line_spacing_multiplier = 0.0f;
            }
        }

        normalized_paragraph.line_spacing_multiplier = line_spacing_multiplier;
        normalized_paragraph.line_spacing_in_points = line_spacing_in_points;
        normalized_paragraph.indent_left_in_points = indent_left;
        normalized_paragraph.indent_right_in_points = indent_right;
        normalized_paragraph.indent_first_line_in_points = indent_first_line;
        normalized_paragraph.resolved_space_before_in_points = space_before;
        normalized_paragraph.resolved_space_after_in_points = space_after;
        normalized_paragraph.default_tab_stop_interval_in_points = default_tab_stop;
        normalized_paragraph.has_valid_default_tab_stop = (default_tab_stop > 0.0f);

        for (std::size_t tab_index = 0; tab_index < source_format.tab_stops.size(); ++tab_index) {
            const TabStop& source_tab = source_format.tab_stops[tab_index];
            if (!std::isfinite(source_tab.position_in_points) || source_tab.position_in_points < 0.0f) {
                normalization_context.record_diagnostic(
                    DiagnosticSeverityLevel::Error,
                    "BlockConversionAndAuditNormalizationPass",
                    context_location + ": TabStop[" + std::to_string(tab_index) +
                        "] has an invalid position_in_points value; removed."
                );
                continue;
            }
            normalized_paragraph.sorted_tab_stops.push_back(source_tab);
        }
        std::sort(
            normalized_paragraph.sorted_tab_stops.begin(),
            normalized_paragraph.sorted_tab_stops.end(),
            [](const TabStop& first_tab, const TabStop& second_tab) {
                return first_tab.position_in_points < second_tab.position_in_points;
            }
        );

        if (source_format.widow_orphan_control || source_format.page_break_before ||
            source_format.page_break_after || source_format.keep_with_next || source_format.keep_lines) {
            ParagraphPaginationRules pagination_rules;
            pagination_rules.widow_orphan_control = source_format.widow_orphan_control;
            pagination_rules.page_break_before = source_format.page_break_before;
            pagination_rules.page_break_after = source_format.page_break_after;
            pagination_rules.keep_with_next = source_format.keep_with_next;
            pagination_rules.keep_lines = source_format.keep_lines;
            normalized_paragraph.pagination_rules = pagination_rules;
        }

        if (source_format.is_list_item) {
            if (source_format.list_prefix_text.empty()) {
                normalization_context.record_diagnostic(
                    DiagnosticSeverityLevel::Warning,
                    "BlockConversionAndAuditNormalizationPass",
                    context_location + ": Paragraph is marked is_list_item=true but list_prefix_text is empty."
                );
            }
            ParagraphListProperties list_properties;
            list_properties.list_prefix_text = source_format.list_prefix_text;
            list_properties.hanging_indent_in_points = hanging_indent;
            normalized_paragraph.list_properties = list_properties;
        } else if (!source_format.list_prefix_text.empty() || hanging_indent != 0.0f) {
            ParagraphListProperties list_properties;
            list_properties.list_prefix_text = source_format.list_prefix_text;
            list_properties.hanging_indent_in_points = hanging_indent;
            normalized_paragraph.list_properties = list_properties;
        }

        const ParagraphBorders& source_borders = source_format.borders;
        if (source_borders.top.has_border || source_borders.bottom.has_border ||
            source_borders.left.has_border || source_borders.right.has_border) {
            ParagraphBorders sanitized_borders = source_borders;
            auto sanitize_paragraph_border = [&](ParagraphBorder& border_edge, const std::string& side_name) {
                border_edge.thickness_in_points = sanitize_finite_float(
                    border_edge.thickness_in_points,
                    "borders." + side_name + ".thickness_in_points",
                    context_location,
                    normalization_context,
                    paragraph_numbers_valid
                );
                if (border_edge.thickness_in_points < 0.0f) {
                    border_edge.thickness_in_points = clamp_non_negative_float(
                        border_edge.thickness_in_points,
                        "borders." + side_name + ".thickness_in_points",
                        context_location,
                        normalization_context
                    );
                }
                border_edge.color = validate_and_sanitize_color(
                    border_edge.color,
                    "ParagraphFormat.borders." + side_name + ".color",
                    context_location,
                    normalization_context
                );
            };
            sanitize_paragraph_border(sanitized_borders.top, "top");
            sanitize_paragraph_border(sanitized_borders.bottom, "bottom");
            sanitize_paragraph_border(sanitized_borders.left, "left");
            sanitize_paragraph_border(sanitized_borders.right, "right");
            normalized_paragraph.borders = sanitized_borders;
        }

        normalized_paragraph.text_runs.reserve(input_paragraph.text_runs.size());
        for (std::size_t run_index = 0; run_index < input_paragraph.text_runs.size(); ++run_index) {
            const InputTextRun& source_run = input_paragraph.text_runs[run_index];
            const std::string run_location = context_location + "/Run[" + std::to_string(run_index) + "]";

            NormalizedTextRun normalized_run;
            normalized_run.text_content = source_run.text_content;
            normalized_run.font_family = source_run.font_family;
            normalized_run.is_bold = source_run.is_bold;
            normalized_run.is_italic = source_run.is_italic;
            normalized_run.is_underline = source_run.is_underline;
            normalized_run.dynamic_field_type = source_run.dynamic_field_type;
            normalized_run.dynamic_field_instruction = source_run.dynamic_field_instruction;
            normalized_run.extension_attributes.merge_from_map(source_run.extension_attributes);

            if (source_run.text_content.find('\t') != std::string::npos) {
                normalized_paragraph.contains_tab_character = true;
            }

            bool run_numbers_valid = true;
            normalized_run.font_size = sanitize_finite_float(
                source_run.font_size,
                "font_size",
                run_location,
                normalization_context,
                run_numbers_valid
            );

            const float character_spacing = sanitize_finite_float(
                source_run.character_spacing_in_points,
                "character_spacing_in_points",
                run_location,
                normalization_context,
                run_numbers_valid
            );
            const float baseline_shift = sanitize_finite_float(
                source_run.baseline_shift_in_points,
                "baseline_shift_in_points",
                run_location,
                normalization_context,
                run_numbers_valid
            );
            const float kern_points = sanitize_finite_float(
                source_run.kern_in_points,
                "kern_in_points",
                run_location,
                normalization_context,
                run_numbers_valid
            );
            const float complex_script_font_size = sanitize_finite_float(
                source_run.complex_script_font_size,
                "complex_script_font_size",
                run_location,
                normalization_context,
                run_numbers_valid
            );

            normalized_run.text_color = validate_and_sanitize_color(
                source_run.text_color, "InputTextRun.text_color", run_location, normalization_context
            );
            const std::string sanitized_highlight = validate_and_sanitize_color(
                source_run.highlight_color, "InputTextRun.highlight_color", run_location, normalization_context
            );
            const std::string sanitized_shading = validate_and_sanitize_color(
                source_run.shading_fill, "InputTextRun.shading_fill", run_location, normalization_context
            );

            if (!run_numbers_valid) {
                normalized_run.is_run_valid = false;
                normalized_run.diagnostic_error_message =
                    "Run contains a non-finite numeric value (NaN/Inf).";
            }

            if (contains_visible_characters(source_run.text_content)) {
                if (normalized_run.font_family.empty() || normalized_run.font_size <= 0.0f) {
                    const std::string missing_font_message =
                        run_location + ": Visible run is missing a font_family ('" +
                        normalized_run.font_family + "') or has an invalid font_size (" +
                        std::to_string(normalized_run.font_size) + " <= 0.0f); no default font will be assumed.";
                    normalization_context.record_diagnostic(
                        DiagnosticSeverityLevel::Error,
                        "BlockConversionAndAuditNormalizationPass",
                        missing_font_message
                    );
                    normalized_run.is_run_valid = false;
                    normalized_run.diagnostic_error_message = missing_font_message;
                }
            }

            if (source_run.underline_style != UnderlineStyle::None ||
                source_run.is_strikethrough || source_run.is_small_caps || source_run.is_all_caps ||
                !sanitized_highlight.empty() || !sanitized_shading.empty() ||
                source_run.vertical_alignment != VerticalAlignment::Baseline ||
                baseline_shift != 0.0f || character_spacing != 0.0f || kern_points != 0.0f) {
                TextRunDecorationProperties decoration_properties;
                decoration_properties.underline_style = source_run.underline_style;
                decoration_properties.is_strikethrough = source_run.is_strikethrough;
                decoration_properties.is_small_caps = source_run.is_small_caps;
                decoration_properties.is_all_caps = source_run.is_all_caps;
                decoration_properties.highlight_color = sanitized_highlight;
                decoration_properties.shading_fill = sanitized_shading;
                decoration_properties.vertical_alignment = source_run.vertical_alignment;
                decoration_properties.baseline_shift_in_points = baseline_shift;
                decoration_properties.character_spacing_in_points = character_spacing;
                decoration_properties.kern_in_points = kern_points;
                normalized_run.decoration_properties = decoration_properties;
            }

            if (!source_run.complex_script_font.empty() ||
                complex_script_font_size != 0.0f || !source_run.language.empty()) {
                TextRunComplexScriptProperties complex_script_properties;
                complex_script_properties.complex_script_font = source_run.complex_script_font;
                complex_script_properties.complex_script_font_size = complex_script_font_size;
                complex_script_properties.language = source_run.language;
                normalized_run.complex_script_properties = complex_script_properties;
            }

            normalized_paragraph.text_runs.push_back(std::move(normalized_run));
        }

        if (normalized_paragraph.contains_tab_character &&
            !normalized_paragraph.has_valid_default_tab_stop &&
            normalized_paragraph.sorted_tab_stops.empty()) {
            normalization_context.record_diagnostic(
                DiagnosticSeverityLevel::Error,
                "BlockConversionAndAuditNormalizationPass",
                context_location + ": Paragraph contains a tab character '\\t' but has no valid default_tab_stop_interval_in_points (> 0) or tab stops."
            );
            paragraph_numbers_valid = false;
        }

        normalized_paragraph.is_paragraph_valid = paragraph_numbers_valid;
        return normalized_paragraph;
    }

    NormalizedImage normalize_image(
        const InputImage& input_image,
        const std::string& context_location,
        NormalizationContext& normalization_context
    ) {
        NormalizedImage normalized_image;
        normalized_image.image_file_path = input_image.image_file_path;
        normalized_image.image_alignment = input_image.image_alignment;
        normalized_image.is_floating = input_image.is_floating;
        normalized_image.extension_attributes.merge_from_map(input_image.extension_attributes);

        bool image_numbers_valid = true;
        const float raw_width = sanitize_finite_float(
            input_image.width_in_points, "width_in_points", context_location, normalization_context, image_numbers_valid
        );
        const float raw_height = sanitize_finite_float(
            input_image.height_in_points, "height_in_points", context_location, normalization_context, image_numbers_valid
        );
        float space_before = sanitize_finite_float(
            input_image.space_before_in_points, "space_before_in_points", context_location, normalization_context, image_numbers_valid
        );
        float space_after = sanitize_finite_float(
            input_image.space_after_in_points, "space_after_in_points", context_location, normalization_context, image_numbers_valid
        );
        const float offset_x = sanitize_finite_float(
            input_image.offset_x_in_points, "offset_x_in_points", context_location, normalization_context, image_numbers_valid
        );
        const float offset_y = sanitize_finite_float(
            input_image.offset_y_in_points, "offset_y_in_points", context_location, normalization_context, image_numbers_valid
        );
        const float rotation_degrees = sanitize_finite_float(
            input_image.rotation_degrees, "rotation_degrees", context_location, normalization_context, image_numbers_valid
        );

        space_before = clamp_non_negative_float(
            space_before, "space_before_in_points", context_location, normalization_context
        );
        space_after = clamp_non_negative_float(
            space_after, "space_after_in_points", context_location, normalization_context
        );
        normalized_image.resolved_space_before_in_points = space_before;
        normalized_image.resolved_space_after_in_points = space_after;
        normalized_image.rotation_degrees = rotation_degrees;

        if (!image_numbers_valid) {
            normalized_image.is_layout_valid = false;
        }

        if (input_image.image_file_path.empty()) {
            const std::string message = context_location + ": Image file path is empty.";
            normalization_context.record_diagnostic(
                DiagnosticSeverityLevel::Error,
                "BlockConversionAndAuditNormalizationPass",
                message
            );
            normalized_image.is_image_file_valid = false;
            normalized_image.is_layout_valid = false;
            normalized_image.diagnostic_error_message = message;
        } else {
            bool file_exists = false;
            try {
                file_exists = std::filesystem::exists(std::filesystem::u8path(input_image.image_file_path));
            } catch (const std::exception& filesystem_error) {
                const std::string message = context_location + ": Error checking image file '" +
                                            input_image.image_file_path + "': " + filesystem_error.what();
                normalization_context.record_diagnostic(
                    DiagnosticSeverityLevel::Error,
                    "BlockConversionAndAuditNormalizationPass",
                    message
                );
                normalized_image.is_image_file_valid = false;
                normalized_image.is_layout_valid = false;
                normalized_image.diagnostic_error_message = message;
                file_exists = false;
            } catch (...) {
                const std::string message = context_location + ": Unknown exception while checking image file '" +
                                            input_image.image_file_path + "'.";
                normalization_context.record_diagnostic(
                    DiagnosticSeverityLevel::Error,
                    "BlockConversionAndAuditNormalizationPass",
                    message
                );
                normalized_image.is_image_file_valid = false;
                normalized_image.is_layout_valid = false;
                normalized_image.diagnostic_error_message = message;
                file_exists = false;
            }

            if (normalized_image.is_image_file_valid && !file_exists) {
                const std::string message = context_location + ": Image file does not exist on disk: '" +
                                            input_image.image_file_path + "'.";
                normalization_context.record_diagnostic(
                    DiagnosticSeverityLevel::Error,
                    "BlockConversionAndAuditNormalizationPass",
                    message
                );
                normalized_image.is_image_file_valid = false;
                normalized_image.is_layout_valid = false;
                normalized_image.diagnostic_error_message = message;
            }
        }

        if (raw_width <= 0.0f || raw_height <= 0.0f) {
            const std::string dimension_message =
                context_location + ": Invalid image dimensions (width=" +
                std::to_string(raw_width) + ", height=" + std::to_string(raw_height) + ").";
            normalization_context.record_diagnostic(
                DiagnosticSeverityLevel::Error,
                "BlockConversionAndAuditNormalizationPass",
                dimension_message
            );
            normalized_image.are_dimensions_valid = false;
            normalized_image.is_layout_valid = false;
            normalized_image.resolved_width_in_points = 0.0f;
            normalized_image.resolved_height_in_points = 0.0f;
            if (normalized_image.diagnostic_error_message.empty()) {
                normalized_image.diagnostic_error_message = dimension_message;
            }
        } else {
            normalized_image.are_dimensions_valid = true;
            normalized_image.resolved_width_in_points = raw_width;
            normalized_image.resolved_height_in_points = raw_height;
        }

        if (!input_image.is_floating &&
            (input_image.wrap_type != InputImage::WrapType::None || offset_x != 0.0f || offset_y != 0.0f)) {
            normalization_context.record_diagnostic(
                DiagnosticSeverityLevel::Warning,
                "BlockConversionAndAuditNormalizationPass",
                context_location + ": Xung dot thuoc tinh anh (is_floating=false nhung co wrap_type hoac offset)."
            );
        }

        if (input_image.is_floating || input_image.wrap_type != InputImage::WrapType::None ||
            offset_x != 0.0f || offset_y != 0.0f) {
            FloatingImageProperties floating_properties;
            floating_properties.wrap_type = input_image.wrap_type;
            floating_properties.offset_x_in_points = offset_x;
            floating_properties.offset_y_in_points = offset_y;
            normalized_image.floating_properties = floating_properties;
        }

        return normalized_image;
    }

    NormalizedTable normalize_table(
        const InputTable& input_table,
        float available_container_width_in_points,
        const std::string& context_location,
        NormalizationContext& normalization_context
    );

    void convert_input_block_sequence(
        const std::vector<const DocumentBlock*>& raw_blocks,
        float available_container_width_in_points,
        const std::string& container_label,
        std::vector<NormalizedBlock>& target_normalized_blocks,
        NormalizationContext& normalization_context,
        bool allow_section_break_error_skip
    ) {
        target_normalized_blocks.reserve(raw_blocks.size());
        for (std::size_t block_index = 0; block_index < raw_blocks.size(); ++block_index) {
            const DocumentBlock* current_block = raw_blocks[block_index];
            if (current_block == nullptr) {
                continue;
            }
            const std::string block_location = container_label + "/Block[" + std::to_string(block_index) + "]";

            if (const auto* paragraph_pointer = std::get_if<InputParagraph>(&current_block->block_element)) {
                NormalizedBlock normalized_block;
                normalized_block.block_element = normalize_paragraph(
                    *paragraph_pointer,
                    available_container_width_in_points,
                    block_location + "(Paragraph)",
                    normalization_context
                );
                target_normalized_blocks.push_back(std::move(normalized_block));
            } else if (const auto* image_pointer = std::get_if<InputImage>(&current_block->block_element)) {
                NormalizedBlock normalized_block;
                normalized_block.block_element = normalize_image(
                    *image_pointer,
                    block_location + "(Image)",
                    normalization_context
                );
                target_normalized_blocks.push_back(std::move(normalized_block));
            } else if (const auto* table_pointer = std::get_if<InputTable>(&current_block->block_element)) {
                NormalizedBlock normalized_block;
                normalized_block.block_element = normalize_table(
                    *table_pointer,
                    available_container_width_in_points,
                    block_location + "(Table)",
                    normalization_context
                );
                target_normalized_blocks.push_back(std::move(normalized_block));
            } else if (std::holds_alternative<InputSectionBreak>(current_block->block_element)) {
                if (allow_section_break_error_skip) {
                    normalization_context.record_diagnostic(
                        DiagnosticSeverityLevel::Error,
                        "BlockConversionAndAuditNormalizationPass",
                        block_location + ": InputSectionBreak found in an invalid position inside a nested container; skipped."
                    );
                }
            }
        }
    }

    TableBorders sanitize_table_borders(
        const TableBorders& source_borders,
        const std::string& context_location,
        NormalizationContext& normalization_context,
        bool& validity_flag
    ) {
        TableBorders sanitized_borders = source_borders;
        auto sanitize_edge = [&](TableBorderEdge& edge, const std::string& side_name) {
            edge.thickness_in_points = sanitize_finite_float(
                edge.thickness_in_points,
                "borders." + side_name + ".thickness_in_points",
                context_location,
                normalization_context,
                validity_flag
            );
            if (edge.thickness_in_points < 0.0f) {
                edge.thickness_in_points = clamp_non_negative_float(
                    edge.thickness_in_points,
                    "borders." + side_name + ".thickness_in_points",
                    context_location,
                    normalization_context
                );
            }
            edge.color = validate_and_sanitize_color(
                edge.color,
                "TableBorders." + side_name + ".color",
                context_location,
                normalization_context
            );
        };
        sanitize_edge(sanitized_borders.top, "top");
        sanitize_edge(sanitized_borders.bottom, "bottom");
        sanitize_edge(sanitized_borders.left, "left");
        sanitize_edge(sanitized_borders.right, "right");
        return sanitized_borders;
    }

    NormalizedTable normalize_table(
        const InputTable& input_table,
        float available_container_width_in_points,
        const std::string& context_location,
        NormalizationContext& normalization_context
    ) {
        NormalizedTable normalized_table;
        normalized_table.has_border_lines = input_table.has_border_lines;
        normalized_table.table_alignment = input_table.table_alignment;
        normalized_table.table_style_id = input_table.table_style_id;
        normalized_table.layout_type = input_table.layout_type;
        normalized_table.extension_attributes.merge_from_map(input_table.extension_attributes);

        bool table_valid = true;

        float border_thickness = sanitize_finite_float(
            input_table.border_line_thickness,
            "border_line_thickness",
            context_location,
            normalization_context,
            table_valid
        );
        border_thickness = clamp_non_negative_float(
            border_thickness, "border_line_thickness", context_location, normalization_context
        );
        normalized_table.border_line_thickness = border_thickness;

        float space_before = sanitize_finite_float(
            input_table.space_before_in_points,
            "space_before_in_points",
            context_location,
            normalization_context,
            table_valid
        );
        space_before = clamp_non_negative_float(
            space_before, "space_before_in_points", context_location, normalization_context
        );
        normalized_table.resolved_space_before_in_points = space_before;

        float space_after = sanitize_finite_float(
            input_table.space_after_in_points,
            "space_after_in_points",
            context_location,
            normalization_context,
            table_valid
        );
        space_after = clamp_non_negative_float(
            space_after, "space_after_in_points", context_location, normalization_context
        );
        normalized_table.resolved_space_after_in_points = space_after;

        normalized_table.table_indent_in_points = sanitize_finite_float(
            input_table.table_indent_in_points,
            "table_indent_in_points",
            context_location,
            normalization_context,
            table_valid
        );

        float cell_spacing = sanitize_finite_float(
            input_table.cell_spacing,
            "cell_spacing",
            context_location,
            normalization_context,
            table_valid
        );
        cell_spacing = clamp_non_negative_float(
            cell_spacing, "cell_spacing", context_location, normalization_context
        );
        normalized_table.resolved_cell_spacing_in_points = cell_spacing;

        normalized_table.borders = sanitize_table_borders(
            input_table.borders, context_location, normalization_context, table_valid
        );

        normalized_table.grid_column_widths.reserve(input_table.grid_column_widths.size());
        for (std::size_t col_index = 0; col_index < input_table.grid_column_widths.size(); ++col_index) {
            const float grid_width = input_table.grid_column_widths[col_index];
            if (!std::isfinite(grid_width) || grid_width <= 0.0f) {
                normalization_context.record_diagnostic(
                    DiagnosticSeverityLevel::Error,
                    "BlockConversionAndAuditNormalizationPass",
                    context_location + "/grid_column_widths[" + std::to_string(col_index) +
                        "]: Invalid grid column width (" + std::to_string(grid_width) + ")."
                );
            }
            normalized_table.grid_column_widths.push_back(std::isfinite(grid_width) ? grid_width : 0.0f);
        }

        if (input_table.table_rows.empty()) {
            normalization_context.record_diagnostic(
                DiagnosticSeverityLevel::Warning,
                "BlockConversionAndAuditNormalizationPass",
                context_location + ": Table contains no rows (table_rows is empty)."
            );
            normalized_table.is_table_valid = false;
            return normalized_table;
        }

        normalized_table.table_rows.reserve(input_table.table_rows.size());
        for (std::size_t row_index = 0; row_index < input_table.table_rows.size(); ++row_index) {
            const TableRow& source_row = input_table.table_rows[row_index];
            const std::string row_location = context_location + "/Row[" + std::to_string(row_index) + "]";

            NormalizedTableRow normalized_row;
            normalized_row.height_rule = source_row.height_rule;
            normalized_row.is_header_row = source_row.is_header_row;
            normalized_row.cannot_split_across_pages = source_row.cannot_split_across_pages;
            normalized_row.extension_attributes.merge_from_map(source_row.extension_attributes);

            bool row_valid = true;
            normalized_row.height_in_points = sanitize_finite_float(
                source_row.height_in_points,
                "height_in_points",
                row_location,
                normalization_context,
                row_valid
            );

            if (source_row.height_rule == TableRow::HeightRule::Exact ||
                source_row.height_rule == TableRow::HeightRule::AtLeast) {
                if (normalized_row.height_in_points <= 0.0f) {
                    normalization_context.record_diagnostic(
                        DiagnosticSeverityLevel::Error,
                        "BlockConversionAndAuditNormalizationPass",
                        row_location + ": Luat chieu cao hang Exact/AtLeast nhung height_in_points <= 0.0f."
                    );
                    row_valid = false;
                }
            }

            if (source_row.table_cells.empty()) {
                normalization_context.record_diagnostic(
                    DiagnosticSeverityLevel::Warning,
                    "BlockConversionAndAuditNormalizationPass",
                    row_location + ": Table row contains no cells (table_cells is empty)."
                );
                row_valid = false;
            }

            float row_total_width_in_points = 0.0f;
            std::size_t current_grid_column_index = 0;

            normalized_row.table_cells.reserve(source_row.table_cells.size());
            for (std::size_t cell_index = 0; cell_index < source_row.table_cells.size(); ++cell_index) {
                const TableCell& source_cell = source_row.table_cells[cell_index];
                const std::string cell_location = row_location + "/Cell[" + std::to_string(cell_index) + "]";

                NormalizedTableCell normalized_cell;
                normalized_cell.vertical_alignment = source_cell.vertical_alignment;
                normalized_cell.shading_fill = validate_and_sanitize_color(
                    source_cell.shading_fill, "TableCell.shading_fill", cell_location, normalization_context
                );
                normalized_cell.extension_attributes.merge_from_map(source_cell.extension_attributes);

                bool cell_valid = true;

                int resolved_column_span = source_cell.column_span;
                if (resolved_column_span < 1) {
                    normalization_context.record_diagnostic(
                        DiagnosticSeverityLevel::Error,
                        "BlockConversionAndAuditNormalizationPass",
                        cell_location + ": column_span < 1 (" + std::to_string(resolved_column_span) + "); clamped to 1."
                    );
                    resolved_column_span = 1;
                }
                normalized_cell.column_span = resolved_column_span;

                int resolved_row_span = source_cell.row_span;
                if (resolved_row_span < 0) {
                    normalization_context.record_diagnostic(
                        DiagnosticSeverityLevel::Error,
                        "BlockConversionAndAuditNormalizationPass",
                        cell_location + ": row_span < 0 (" + std::to_string(resolved_row_span) + "); clamped to 1."
                    );
                    resolved_row_span = 1;
                } else if (resolved_row_span == 0 && row_index == 0) {
                    normalization_context.record_diagnostic(
                        DiagnosticSeverityLevel::Warning,
                        "BlockConversionAndAuditNormalizationPass",
                        cell_location + ": A vertical merge continuation (row_span == 0) occurs in the first table row; clamped to 1."
                    );
                    resolved_row_span = 1;
                }
                const bool is_vertical_merge_continuation_cell = (resolved_row_span == 0);
                normalized_cell.row_span = resolved_row_span;

                float padding_left = sanitize_finite_float(
                    source_cell.padding_left_in_points, "padding_left_in_points", cell_location, normalization_context, cell_valid
                );
                float padding_right = sanitize_finite_float(
                    source_cell.padding_right_in_points, "padding_right_in_points", cell_location, normalization_context, cell_valid
                );
                float padding_top = sanitize_finite_float(
                    source_cell.padding_top_in_points, "padding_top_in_points", cell_location, normalization_context, cell_valid
                );
                float padding_bottom = sanitize_finite_float(
                    source_cell.padding_bottom_in_points, "padding_bottom_in_points", cell_location, normalization_context, cell_valid
                );

                normalized_cell.padding_left_in_points = clamp_non_negative_float(
                    padding_left, "padding_left_in_points", cell_location, normalization_context
                );
                normalized_cell.padding_right_in_points = clamp_non_negative_float(
                    padding_right, "padding_right_in_points", cell_location, normalization_context
                );
                normalized_cell.padding_top_in_points = clamp_non_negative_float(
                    padding_top, "padding_top_in_points", cell_location, normalization_context
                );
                normalized_cell.padding_bottom_in_points = clamp_non_negative_float(
                    padding_bottom, "padding_bottom_in_points", cell_location, normalization_context
                );

                const float raw_cell_width = sanitize_finite_float(
                    source_cell.width_in_points, "width_in_points", cell_location, normalization_context, cell_valid
                );
                const float raw_width_percent = sanitize_finite_float(
                    source_cell.width_percent, "width_percent", cell_location, normalization_context, cell_valid
                );
                normalized_cell.width_percent = raw_width_percent;

                float resolved_cell_width = 0.0f;
                if (raw_cell_width > 0.0f) {
                    resolved_cell_width = raw_cell_width;
                } else if (raw_width_percent > 0.0f && available_container_width_in_points > 0.0f) {
                    resolved_cell_width = available_container_width_in_points * (raw_width_percent / 100.0f);
                } else if (current_grid_column_index + static_cast<std::size_t>(resolved_column_span) <=
                           normalized_table.grid_column_widths.size()) {
                    float summed_grid_width = 0.0f;
                    bool all_spanned_columns_positive = true;
                    for (int span_offset = 0; span_offset < resolved_column_span; ++span_offset) {
                        const float column_width =
                            normalized_table.grid_column_widths[current_grid_column_index + static_cast<std::size_t>(span_offset)];
                        if (column_width <= 0.0f) {
                            all_spanned_columns_positive = false;
                            break;
                        }
                        summed_grid_width += column_width;
                    }
                    if (all_spanned_columns_positive) {
                        resolved_cell_width = summed_grid_width;
                    }
                }

                current_grid_column_index += static_cast<std::size_t>(resolved_column_span);

                if (resolved_cell_width <= 0.0f) {
                    normalization_context.record_diagnostic(
                        DiagnosticSeverityLevel::Error,
                        "BlockConversionAndAuditNormalizationPass",
                        cell_location + ": Unable to determine a valid table cell width (width_in_points, width_percent, and grid_column_widths are all invalid)."
                    );
                    cell_valid = false;
                    resolved_cell_width = 0.0f;
                } else if (!is_vertical_merge_continuation_cell &&
                           (normalized_cell.padding_left_in_points + normalized_cell.padding_right_in_points) >= resolved_cell_width) {
                    normalization_context.record_diagnostic(
                        DiagnosticSeverityLevel::Warning,
                        "BlockConversionAndAuditNormalizationPass",
                        cell_location + ": Combined left and right padding is greater than or equal to the cell width (" +
                            std::to_string(resolved_cell_width) + " pt)."
                    );
                }

                normalized_cell.resolved_width_in_points = resolved_cell_width;
                row_total_width_in_points += resolved_cell_width;

                normalized_cell.borders = sanitize_table_borders(
                    source_cell.borders, cell_location, normalization_context, cell_valid
                );

                if (is_vertical_merge_continuation_cell) {
                    if (!source_cell.cell_contents.empty()) {
                        normalization_context.record_diagnostic(
                            DiagnosticSeverityLevel::Warning,
                            "BlockConversionAndAuditNormalizationPass",
                            cell_location + ": Vertical merge continuation cell (row_span == 0) contains content; ignored the continuation content."
                        );
                    }
                } else {
                    const float available_cell_inner_width = std::max(
                        0.0f,
                        resolved_cell_width - normalized_cell.padding_left_in_points - normalized_cell.padding_right_in_points
                    );

                    std::vector<const DocumentBlock*> cell_block_pointers;
                    cell_block_pointers.reserve(source_cell.cell_contents.size());
                    for (const DocumentBlock& cell_content_block : source_cell.cell_contents) {
                        cell_block_pointers.push_back(&cell_content_block);
                    }

                    convert_input_block_sequence(
                        cell_block_pointers,
                        available_cell_inner_width,
                        cell_location,
                        normalized_cell.cell_blocks,
                        normalization_context,
                        true
                    );
                }

                normalized_cell.is_cell_valid = cell_valid;
                normalized_row.table_cells.push_back(std::move(normalized_cell));
            }

            if (!source_row.table_cells.empty()) {
                if (row_total_width_in_points <= 0.0f) {
                    normalization_context.record_diagnostic(
                        DiagnosticSeverityLevel::Error,
                        "BlockConversionAndAuditNormalizationPass",
                        row_location + ": Total table cell width is <= 0.0f."
                    );
                    table_valid = false;
                } else if (available_container_width_in_points > 0.0f &&
                           row_total_width_in_points > available_container_width_in_points + 0.01f) {
                    normalization_context.record_diagnostic(
                        DiagnosticSeverityLevel::Warning,
                        "BlockConversionAndAuditNormalizationPass",
                        row_location + ": Total row width (" + std::to_string(row_total_width_in_points) +
                            " pt) exceeds the container width (" + std::to_string(available_container_width_in_points) + " pt)."
                    );
                }
            }

            normalized_row.is_row_valid = row_valid;
            normalized_table.table_rows.push_back(std::move(normalized_row));
        }

        normalized_table.is_table_valid = table_valid;
        return normalized_table;
    }

    // =========================================================================
    // PASS 1: CHIA SECTION VA KIEM DINH PAGESETUP (ZERO-TRUST)
    // =========================================================================
    class SectionPartitionNormalizationPass final : public INormalizationPass {
    public:
        std::string get_pass_name() const override {
            return "SectionPartitionNormalizationPass";
        }

        void execute_pass(
            const DocumentDataInput& raw_input_document,
            NormalizedDocument& target_normalized_document,
            NormalizationContext& normalization_context
        ) override {
            std::vector<const DocumentBlock*> accumulated_blocks;
            std::size_t section_counter = 0;

            for (const DocumentBlock& current_block : raw_input_document.document_blocks) {
                if (const auto* section_break = std::get_if<InputSectionBreak>(&current_block.block_element)) {
                    normalization_context.has_any_section_break = true;
                    SectionInputSlice slice;
                    slice.section_index = section_counter++;
                    slice.section_page_setup = section_break->section_page_setup;
                    slice.raw_body_blocks = std::move(accumulated_blocks);
                    slice.header_part_references = section_break->header_part_references;
                    slice.footer_part_references = section_break->footer_part_references;
                    slice.has_explicit_section_break = true;
                    normalization_context.section_input_slices.push_back(std::move(slice));
                    accumulated_blocks.clear();
                } else {
                    accumulated_blocks.push_back(&current_block);
                }
            }

            if (!accumulated_blocks.empty() || normalization_context.section_input_slices.empty()) {
                SectionInputSlice trailing_slice;
                trailing_slice.section_index = section_counter++;
                trailing_slice.section_page_setup = raw_input_document.page_setup;
                trailing_slice.raw_body_blocks = std::move(accumulated_blocks);
                trailing_slice.has_explicit_section_break = false;
                normalization_context.section_input_slices.push_back(std::move(trailing_slice));
            }

            target_normalized_document.sections.reserve(normalization_context.section_input_slices.size());
            for (const SectionInputSlice& slice : normalization_context.section_input_slices) {
                const PageSetup& page_setup = slice.section_page_setup;
                const std::string section_label = "Section[" + std::to_string(slice.section_index) + "]";

                NormalizedSection normalized_section;
                normalized_section.section_index = slice.section_index;
                normalized_section.page_setup = page_setup;
                normalized_section.extension_attributes.merge_from_map(page_setup.extension_attributes);
                normalized_section.is_section_valid = true;

                const bool width_finite = std::isfinite(page_setup.page_width_in_points);
                const bool height_finite = std::isfinite(page_setup.page_height_in_points);
                if (!width_finite || !height_finite ||
                    page_setup.page_width_in_points <= 0.0f || page_setup.page_height_in_points <= 0.0f) {
                    normalization_context.record_diagnostic(
                        DiagnosticSeverityLevel::Critical,
                        get_pass_name(),
                        section_label + ": Page dimensions are invalid or non-finite (width=" +
                            std::to_string(page_setup.page_width_in_points) + ", height=" +
                            std::to_string(page_setup.page_height_in_points) + "); cam gan A4 mac dinh."
                    );
                    normalized_section.is_section_valid = false;
                }

                auto check_non_negative_finite = [&](float value, const std::string& field_name) -> bool {
                    if (!std::isfinite(value) || value < 0.0f) {
                        normalization_context.record_diagnostic(
                            DiagnosticSeverityLevel::Error,
                            get_pass_name(),
                            section_label + ": Field '" + field_name + "' is invalid (" +
                                std::to_string(value) + " < 0.0f hoac NaN/Inf)."
                        );
                        normalized_section.is_section_valid = false;
                        return false;
                    }
                    return true;
                };

                const bool margin_left_ok = check_non_negative_finite(page_setup.margin_left_in_points, "margin_left_in_points");
                const bool margin_right_ok = check_non_negative_finite(page_setup.margin_right_in_points, "margin_right_in_points");
                const bool margin_top_ok = check_non_negative_finite(page_setup.margin_top_in_points, "margin_top_in_points");
                const bool margin_bottom_ok = check_non_negative_finite(page_setup.margin_bottom_in_points, "margin_bottom_in_points");
                const bool gutter_ok = check_non_negative_finite(page_setup.gutter_in_points, "gutter_in_points");
                const bool header_dist_ok = check_non_negative_finite(page_setup.header_distance_in_points, "header_distance_in_points");
                const bool footer_dist_ok = check_non_negative_finite(page_setup.footer_distance_in_points, "footer_distance_in_points");

                if (page_setup.column_count < 1) {
                    normalization_context.record_diagnostic(
                        DiagnosticSeverityLevel::Error,
                        get_pass_name(),
                        section_label + ": column_count is less than 1 (" + std::to_string(page_setup.column_count) + ")."
                    );
                    normalized_section.is_section_valid = false;
                }

                if (width_finite && margin_left_ok && margin_right_ok && gutter_ok) {
                    normalized_section.content_area_width_in_points =
                        page_setup.page_width_in_points - page_setup.margin_left_in_points -
                        page_setup.margin_right_in_points - page_setup.gutter_in_points;
                }
                if (height_finite && margin_top_ok && margin_bottom_ok) {
                    normalized_section.content_area_height_in_points =
                        page_setup.page_height_in_points - page_setup.margin_top_in_points -
                        page_setup.margin_bottom_in_points;
                }

                if (!std::isfinite(normalized_section.content_area_width_in_points) ||
                    !std::isfinite(normalized_section.content_area_height_in_points) ||
                    normalized_section.content_area_width_in_points <= 0.0f ||
                    normalized_section.content_area_height_in_points <= 0.0f) {
                    normalization_context.record_diagnostic(
                        DiagnosticSeverityLevel::Critical,
                        get_pass_name(),
                        section_label + ": Vung noi dung kha dung <= 0.0f (content_width=" +
                            std::to_string(normalized_section.content_area_width_in_points) + ", content_height=" +
                            std::to_string(normalized_section.content_area_height_in_points) + ")."
                    );
                    normalized_section.is_section_valid = false;
                }

                if (width_finite && height_finite &&
                    page_setup.page_width_in_points > 0.0f && page_setup.page_height_in_points > 0.0f) {
                    if (page_setup.orientation == PageSetup::PageOrientation::Landscape &&
                        page_setup.page_width_in_points < page_setup.page_height_in_points) {
                        normalization_context.record_diagnostic(
                            DiagnosticSeverityLevel::Warning,
                            get_pass_name(),
                            section_label + ": Huong giay Landscape nhung page_width_in_points < page_height_in_points."
                        );
                    } else if (page_setup.orientation == PageSetup::PageOrientation::Portrait &&
                               page_setup.page_width_in_points > page_setup.page_height_in_points) {
                        normalization_context.record_diagnostic(
                            DiagnosticSeverityLevel::Warning,
                            get_pass_name(),
                            section_label + ": Huong giay Portrait nhung page_width_in_points > page_height_in_points."
                        );
                    }
                }

                if (header_dist_ok && margin_top_ok &&
                    page_setup.header_distance_in_points > 0.0f &&
                    page_setup.header_distance_in_points >= page_setup.margin_top_in_points) {
                    normalization_context.record_diagnostic(
                        DiagnosticSeverityLevel::Warning,
                        get_pass_name(),
                        section_label + ": header_distance_in_points >= margin_top_in_points."
                    );
                }
                if (footer_dist_ok && margin_bottom_ok &&
                    page_setup.footer_distance_in_points > 0.0f &&
                    page_setup.footer_distance_in_points >= page_setup.margin_bottom_in_points) {
                    normalization_context.record_diagnostic(
                        DiagnosticSeverityLevel::Warning,
                        get_pass_name(),
                        section_label + ": footer_distance_in_points >= margin_bottom_in_points."
                    );
                }

                target_normalized_document.sections.push_back(std::move(normalized_section));
            }
        }
    };

    // =========================================================================
    // PASS 2: CHUYEN DOI DE QUY VA KIEM DINH DINH DANG TUNG KHOI
    // =========================================================================
    class BlockConversionAndAuditNormalizationPass final : public INormalizationPass {
    public:
        std::string get_pass_name() const override {
            return "BlockConversionAndAuditNormalizationPass";
        }

        void execute_pass(
            const DocumentDataInput& /*raw_input_document*/,
            NormalizedDocument& target_normalized_document,
            NormalizationContext& normalization_context
        ) override {
            for (std::size_t index = 0; index < target_normalized_document.sections.size(); ++index) {
                NormalizedSection& section = target_normalized_document.sections[index];
                const SectionInputSlice& slice = normalization_context.section_input_slices[index];
                const std::string section_label = "Section[" + std::to_string(section.section_index) + "]/Body";

                convert_input_block_sequence(
                    slice.raw_body_blocks,
                    section.content_area_width_in_points,
                    section_label,
                    section.body_blocks,
                    normalization_context,
                    false
                );
            }
        }
    };

    // =========================================================================
    // PASS 3: NOI 6 KHE HEADER/FOOTER THEO TUNG SECTION
    // =========================================================================
    class HeaderFooterBindingNormalizationPass final : public INormalizationPass {
    private:
        static void assign_band_to_slot(
            NormalizedHeaderFooterBand band,
            NormalizedHeaderFooterSlots& slots
        ) {
            if (!band.is_footer) {
                switch (band.reference_type) {
                    case HeaderFooterReference::ReferenceType::Default:
                        slots.default_header = std::move(band);
                        break;
                    case HeaderFooterReference::ReferenceType::First:
                        slots.first_page_header = std::move(band);
                        break;
                    case HeaderFooterReference::ReferenceType::Even:
                        slots.even_page_header = std::move(band);
                        break;
                }
            } else {
                switch (band.reference_type) {
                    case HeaderFooterReference::ReferenceType::Default:
                        slots.default_footer = std::move(band);
                        break;
                    case HeaderFooterReference::ReferenceType::First:
                        slots.first_page_footer = std::move(band);
                        break;
                    case HeaderFooterReference::ReferenceType::Even:
                        slots.even_page_footer = std::move(band);
                        break;
                }
            }
        }

        static NormalizedHeaderFooterBand build_normalized_band(
            const HeaderFooterPart& source_part,
            HeaderFooterReference::ReferenceType effective_reference_type,
            const std::string& effective_relationship_id,
            float content_area_width_in_points,
            const std::string& band_label,
            NormalizationContext& normalization_context
        ) {
            NormalizedHeaderFooterBand band;
            band.part_name = source_part.part_name;
            band.relationship_id = effective_relationship_id.empty()
                ? source_part.relationship_id
                : effective_relationship_id;
            band.reference_type = effective_reference_type;
            band.is_footer = source_part.is_footer;

            std::vector<const DocumentBlock*> block_pointers;
            block_pointers.reserve(source_part.content.size());
            for (const DocumentBlock& content_block : source_part.content) {
                block_pointers.push_back(&content_block);
            }

            convert_input_block_sequence(
                block_pointers,
                content_area_width_in_points,
                band_label,
                band.content_blocks,
                normalization_context,
                true
            );

            return band;
        }

    public:
        std::string get_pass_name() const override {
            return "HeaderFooterBindingNormalizationPass";
        }

        void execute_pass(
            const DocumentDataInput& raw_input_document,
            NormalizedDocument& target_normalized_document,
            NormalizationContext& normalization_context
        ) override {
            for (std::size_t index = 0; index < target_normalized_document.sections.size(); ++index) {
                NormalizedSection& section = target_normalized_document.sections[index];
                const SectionInputSlice& slice = normalization_context.section_input_slices[index];
                const std::string section_label = "Section[" + std::to_string(section.section_index) + "]";

                const bool has_explicit_references =
                    !slice.header_part_references.empty() || !slice.footer_part_references.empty();

                if (has_explicit_references) {
                    auto bind_references = [&](const std::vector<HeaderFooterReference>& references, bool expect_footer) {
                        for (const HeaderFooterReference& reference : references) {
                            const HeaderFooterPart* matched_part = nullptr;
                            for (const HeaderFooterPart& candidate_part : raw_input_document.header_footer_parts) {
                                if (candidate_part.is_footer != expect_footer) {
                                    continue;
                                }
                                if (!candidate_part.relationship_id.empty()) {
                                    if (candidate_part.relationship_id == reference.relationship_id) {
                                        matched_part = &candidate_part;
                                        break;
                                    }
                                } else if (!reference.relationship_id.empty() &&
                                           candidate_part.part_name == reference.relationship_id) {
                                    matched_part = &candidate_part;
                                    break;
                                }
                            }

                            if (matched_part == nullptr) {
                                normalization_context.record_diagnostic(
                                    DiagnosticSeverityLevel::Error,
                                    get_pass_name(),
                                    section_label + ": " + (expect_footer ? "Footer" : "Header") +
                                        " reference with relationship_id='" + reference.relationship_id + "' is broken (not found in header_footer_parts)."
                                );
                                continue;
                            }

                            NormalizedHeaderFooterBand band = build_normalized_band(
                                *matched_part,
                                reference.reference_type,
                                reference.relationship_id,
                                section.content_area_width_in_points,
                                section_label + "/" + (expect_footer ? "Footer(" : "Header(") + reference.relationship_id + ")",
                                normalization_context
                            );
                            assign_band_to_slot(std::move(band), section.header_footer_slots);
                        }
                    };

                    bind_references(slice.header_part_references, false);
                    bind_references(slice.footer_part_references, true);
                } else if (!raw_input_document.header_footer_parts.empty()) {
                    const HeaderFooterReference::ReferenceType reference_types[3] = {
                        HeaderFooterReference::ReferenceType::Default,
                        HeaderFooterReference::ReferenceType::First,
                        HeaderFooterReference::ReferenceType::Even
                    };

                    for (bool expect_footer : { false, true }) {
                        for (HeaderFooterReference::ReferenceType reference_type : reference_types) {
                            std::vector<const HeaderFooterPart*> matching_parts;
                            for (const HeaderFooterPart& candidate_part : raw_input_document.header_footer_parts) {
                                if (candidate_part.is_footer == expect_footer &&
                                    candidate_part.reference_type == reference_type) {
                                    matching_parts.push_back(&candidate_part);
                                }
                            }

                            if (matching_parts.empty()) {
                                continue;
                            }

                            if (matching_parts.size() > 1) {
                                bool all_missing_relationship_id = true;
                                for (const HeaderFooterPart* matching_part : matching_parts) {
                                    if (!matching_part->relationship_id.empty()) {
                                        all_missing_relationship_id = false;
                                        break;
                                    }
                                }
                                if (all_missing_relationship_id) {
                                    normalization_context.record_diagnostic(
                                        DiagnosticSeverityLevel::Warning,
                                        get_pass_name(),
                                        section_label + ": More than one " +
                                            (expect_footer ? "Footer" : "Header") +
                                            " shares the reference_type and has no distinguishing relationship_id; keeping the first part."
                                    );
                                }
                            }

                            const HeaderFooterPart* selected_part = matching_parts.front();
                            NormalizedHeaderFooterBand band = build_normalized_band(
                                *selected_part,
                                selected_part->reference_type,
                                selected_part->relationship_id,
                                section.content_area_width_in_points,
                                section_label + "/" + (expect_footer ? "Footer" : "Header"),
                                normalization_context
                            );
                            assign_band_to_slot(std::move(band), section.header_footer_slots);
                        }
                    }
                }
            }
        }
    };

    // =========================================================================
    // PASS 4: GIAI QUYET KHOANG CACH NGU CANH (CONTEXTUAL SPACING)
    // =========================================================================
    class ContextualSpacingNormalizationPass final : public INormalizationPass {
    private:
        static void process_block_list(
            std::vector<NormalizedBlock>& blocks,
            const std::string& container_label,
            std::unordered_set<const NormalizedParagraph*>& warned_paragraphs,
            NormalizationContext& normalization_context,
            const std::string& pass_name
        ) {
            for (std::size_t index = 0; index < blocks.size(); ++index) {
                if (auto* table_pointer = std::get_if<NormalizedTable>(&blocks[index].block_element)) {
                    for (std::size_t row_index = 0; row_index < table_pointer->table_rows.size(); ++row_index) {
                        NormalizedTableRow& row = table_pointer->table_rows[row_index];
                        for (std::size_t cell_index = 0; cell_index < row.table_cells.size(); ++cell_index) {
                            process_block_list(
                                row.table_cells[cell_index].cell_blocks,
                                container_label + "/Table[" + std::to_string(index) + "]/Row[" +
                                    std::to_string(row_index) + "]/Cell[" + std::to_string(cell_index) + "]",
                                warned_paragraphs,
                                normalization_context,
                                pass_name
                            );
                        }
                    }
                }
            }

            for (std::size_t index = 0; index + 1 < blocks.size(); ++index) {
                auto* upper_paragraph = std::get_if<NormalizedParagraph>(&blocks[index].block_element);
                auto* lower_paragraph = std::get_if<NormalizedParagraph>(&blocks[index + 1].block_element);
                if (upper_paragraph == nullptr || lower_paragraph == nullptr) {
                    continue;
                }
                if (!upper_paragraph->contextual_spacing || !lower_paragraph->contextual_spacing) {
                    continue;
                }

                if (!upper_paragraph->style_identifier.empty() && !lower_paragraph->style_identifier.empty()) {
                    if (upper_paragraph->style_identifier == lower_paragraph->style_identifier) {
                        upper_paragraph->resolved_space_after_in_points = 0.0f;
                        lower_paragraph->resolved_space_before_in_points = 0.0f;
                    }
                } else {
                    auto warn_if_missing_style = [&](const NormalizedParagraph* paragraph_pointer, std::size_t block_position) {
                        if (paragraph_pointer->style_identifier.empty() &&
                            warned_paragraphs.insert(paragraph_pointer).second) {
                            normalization_context.record_diagnostic(
                                DiagnosticSeverityLevel::Warning,
                                pass_name,
                                container_label + "/Block[" + std::to_string(block_position) +
                                    "]: Paragraph enables contextual_spacing but has no style_identifier; preserving the original spacing."
                            );
                        }
                    };
                    warn_if_missing_style(upper_paragraph, index);
                    warn_if_missing_style(lower_paragraph, index + 1);
                }
            }
        }

    public:
        std::string get_pass_name() const override {
            return "ContextualSpacingNormalizationPass";
        }

        void execute_pass(
            const DocumentDataInput& /*raw_input_document*/,
            NormalizedDocument& target_normalized_document,
            NormalizationContext& normalization_context
        ) override {
            std::unordered_set<const NormalizedParagraph*> warned_paragraphs;

            for (NormalizedSection& section : target_normalized_document.sections) {
                const std::string section_label = "Section[" + std::to_string(section.section_index) + "]";
                process_block_list(
                    section.body_blocks,
                    section_label + "/Body",
                    warned_paragraphs,
                    normalization_context,
                    get_pass_name()
                );

                auto process_optional_band = [&](std::optional<NormalizedHeaderFooterBand>& band_slot, const std::string& slot_name) {
                    if (band_slot.has_value()) {
                        process_block_list(
                            band_slot->content_blocks,
                            section_label + "/" + slot_name,
                            warned_paragraphs,
                            normalization_context,
                            get_pass_name()
                        );
                    }
                };
                process_optional_band(section.header_footer_slots.default_header, "DefaultHeader");
                process_optional_band(section.header_footer_slots.first_page_header, "FirstPageHeader");
                process_optional_band(section.header_footer_slots.even_page_header, "EvenPageHeader");
                process_optional_band(section.header_footer_slots.default_footer, "DefaultFooter");
                process_optional_band(section.header_footer_slots.first_page_footer, "FirstPageFooter");
                process_optional_band(section.header_footer_slots.even_page_footer, "EvenPageFooter");
            }
        }
    };

    // =========================================================================
    // PASS 5: PHAN LOAI TRUONG DONG (PAGE / NUMPAGES)
    // =========================================================================
    class DynamicFieldClassificationPass final : public INormalizationPass {
    private:
        static bool instruction_matches_field_type(
            DynamicFieldType field_type,
            const std::string& uppercase_instruction
        ) {
            const bool has_section_pages = uppercase_instruction.find("SECTIONPAGES") != std::string::npos;
            const bool has_num_pages = uppercase_instruction.find("NUMPAGES") != std::string::npos;

            std::string remainder = uppercase_instruction;
            auto erase_keyword = [&remainder](const std::string& keyword) {
                std::size_t pos = 0;
                while ((pos = remainder.find(keyword, pos)) != std::string::npos) {
                    remainder.erase(pos, keyword.size());
                }
            };
            erase_keyword("SECTIONPAGES");
            erase_keyword("NUMPAGES");
            const bool has_standalone_page = remainder.find("PAGE") != std::string::npos;

            switch (field_type) {
                case DynamicFieldType::PageNumber:
                    return has_standalone_page && !has_num_pages && !has_section_pages;
                case DynamicFieldType::TotalPages:
                    return has_num_pages && !has_standalone_page && !has_section_pages;
                case DynamicFieldType::SectionPages:
                    return has_section_pages && !has_standalone_page && !has_num_pages;
                case DynamicFieldType::None:
                    return true;
            }
            return true;
        }

        static void classify_blocks(
            std::vector<NormalizedBlock>& blocks,
            bool is_header_or_footer_band,
            const std::string& container_label,
            NormalizationContext& normalization_context,
            const std::string& pass_name
        ) {
            for (std::size_t block_index = 0; block_index < blocks.size(); ++block_index) {
                if (auto* paragraph_pointer = std::get_if<NormalizedParagraph>(&blocks[block_index].block_element)) {
                    for (std::size_t run_index = 0; run_index < paragraph_pointer->text_runs.size(); ++run_index) {
                        NormalizedTextRun& run = paragraph_pointer->text_runs[run_index];
                        const std::string run_location =
                            container_label + "/Block[" + std::to_string(block_index) + "]/Run[" + std::to_string(run_index) + "]";

                        if (run.dynamic_field_type != DynamicFieldType::None) {
                            if (!run.dynamic_field_instruction.empty()) {
                                const std::string upper_instruction = to_uppercase_ascii(run.dynamic_field_instruction);
                                if (!instruction_matches_field_type(run.dynamic_field_type, upper_instruction)) {
                                    normalization_context.record_diagnostic(
                                        DiagnosticSeverityLevel::Warning,
                                        pass_name,
                                        run_location + ": dynamic_field_type conflicts with dynamic_field_instruction ('" +
                                            run.dynamic_field_instruction + "')."
                                    );
                                }
                            }
                        } else if (is_header_or_footer_band) {
                            const std::string trimmed_text = trim_ascii_whitespace(run.text_content);
                            if (trimmed_text == "PAGE") {
                                run.dynamic_field_type = DynamicFieldType::PageNumber;
                                normalization_context.record_diagnostic(
                                    DiagnosticSeverityLevel::Warning,
                                    pass_name,
                                    run_location + ": Inferred fallback dynamic field 'PAGE' because the Reader did not assign DynamicFieldType metadata."
                                );
                            } else if (trimmed_text == "NUMPAGES") {
                                run.dynamic_field_type = DynamicFieldType::TotalPages;
                                normalization_context.record_diagnostic(
                                    DiagnosticSeverityLevel::Warning,
                                    pass_name,
                                    run_location + ": Inferred fallback dynamic field 'NUMPAGES' because the Reader did not assign DynamicFieldType metadata."
                                );
                            }
                        }
                    }
                } else if (auto* table_pointer = std::get_if<NormalizedTable>(&blocks[block_index].block_element)) {
                    for (std::size_t row_index = 0; row_index < table_pointer->table_rows.size(); ++row_index) {
                        NormalizedTableRow& row = table_pointer->table_rows[row_index];
                        for (std::size_t cell_index = 0; cell_index < row.table_cells.size(); ++cell_index) {
                            classify_blocks(
                                row.table_cells[cell_index].cell_blocks,
                                is_header_or_footer_band,
                                container_label + "/Table[" + std::to_string(block_index) + "]/Row[" +
                                    std::to_string(row_index) + "]/Cell[" + std::to_string(cell_index) + "]",
                                normalization_context,
                                pass_name
                            );
                        }
                    }
                }
            }
        }

    public:
        std::string get_pass_name() const override {
            return "DynamicFieldClassificationPass";
        }

        void execute_pass(
            const DocumentDataInput& /*raw_input_document*/,
            NormalizedDocument& target_normalized_document,
            NormalizationContext& normalization_context
        ) override {
            for (NormalizedSection& section : target_normalized_document.sections) {
                const std::string section_label = "Section[" + std::to_string(section.section_index) + "]";
                classify_blocks(
                    section.body_blocks,
                    false,
                    section_label + "/Body",
                    normalization_context,
                    get_pass_name()
                );

                auto classify_optional_band = [&](std::optional<NormalizedHeaderFooterBand>& band_slot, const std::string& slot_name) {
                    if (band_slot.has_value()) {
                        classify_blocks(
                            band_slot->content_blocks,
                            true,
                            section_label + "/" + slot_name,
                            normalization_context,
                            get_pass_name()
                        );
                    }
                };
                classify_optional_band(section.header_footer_slots.default_header, "DefaultHeader");
                classify_optional_band(section.header_footer_slots.first_page_header, "FirstPageHeader");
                classify_optional_band(section.header_footer_slots.even_page_header, "EvenPageHeader");
                classify_optional_band(section.header_footer_slots.default_footer, "DefaultFooter");
                classify_optional_band(section.header_footer_slots.first_page_footer, "FirstPageFooter");
                classify_optional_band(section.header_footer_slots.even_page_footer, "EvenPageFooter");
            }
        }
    };

    // =========================================================================
    // PASS 6: CHUYEN TIEP THUOC TINH DONG VA GHI TONG KET METRIC
    // =========================================================================
    class ExtensionAttributePassthroughNormalizationPass final : public INormalizationPass {
    private:
        static std::size_t count_blocks_recursively(const std::vector<NormalizedBlock>& blocks) {
            std::size_t total_count = 0;
            for (const NormalizedBlock& block : blocks) {
                ++total_count;
                if (const auto* table_pointer = std::get_if<NormalizedTable>(&block.block_element)) {
                    for (const NormalizedTableRow& row : table_pointer->table_rows) {
                        for (const NormalizedTableCell& cell : row.table_cells) {
                            total_count += count_blocks_recursively(cell.cell_blocks);
                        }
                    }
                }
            }
            return total_count;
        }

    public:
        std::string get_pass_name() const override {
            return "ExtensionAttributePassthroughNormalizationPass";
        }

        void execute_pass(
            const DocumentDataInput& raw_input_document,
            NormalizedDocument& target_normalized_document,
            NormalizationContext& /*normalization_context*/
        ) override {
            target_normalized_document.extension_attributes.merge_from_map(
                raw_input_document.extension_attributes
            );

            std::size_t valid_sections_count = 0;
            std::size_t total_blocks_count = 0;

            for (const NormalizedSection& section : target_normalized_document.sections) {
                if (section.is_section_valid) {
                    ++valid_sections_count;
                }
                total_blocks_count += count_blocks_recursively(section.body_blocks);

                auto count_band = [&](const std::optional<NormalizedHeaderFooterBand>& band_slot) {
                    if (band_slot.has_value()) {
                        total_blocks_count += count_blocks_recursively(band_slot->content_blocks);
                    }
                };
                count_band(section.header_footer_slots.default_header);
                count_band(section.header_footer_slots.first_page_header);
                count_band(section.header_footer_slots.even_page_header);
                count_band(section.header_footer_slots.default_footer);
                count_band(section.header_footer_slots.first_page_footer);
                count_band(section.header_footer_slots.even_page_footer);
            }

            std::size_t information_count = 0;
            std::size_t warning_count = 0;
            std::size_t error_count = 0;
            std::size_t critical_count = 0;

            for (const LayoutDiagnosticRecord& record : target_normalized_document.diagnostic_records) {
                switch (record.severity_level) {
                    case DiagnosticSeverityLevel::Information:
                        ++information_count;
                        break;
                    case DiagnosticSeverityLevel::Warning:
                        ++warning_count;
                        break;
                    case DiagnosticSeverityLevel::Error:
                        ++error_count;
                        break;
                    case DiagnosticSeverityLevel::Critical:
                        ++critical_count;
                        break;
                }
            }

            std::ostringstream metric_payload;
            metric_payload << "TotalSections: " << target_normalized_document.sections.size()
                           << " | ValidSections: " << valid_sections_count
                           << " | TotalBlocks: " << total_blocks_count
                           << " | Diagnostics(Info=" << information_count
                           << ", Warning=" << warning_count
                           << ", Error=" << error_count
                           << ", Critical=" << critical_count << ")";

            LayoutLogger::get_global_logger_instance().log_metric_entry(
                "METRIC_NORMALIZER",
                metric_payload.str()
            );
        }
    };

} // namespace

    void register_standard_normalization_passes(
        std::vector<std::unique_ptr<INormalizationPass>>& target_passes
    ) {
        target_passes.push_back(std::make_unique<SectionPartitionNormalizationPass>());
        target_passes.push_back(std::make_unique<BlockConversionAndAuditNormalizationPass>());
        target_passes.push_back(std::make_unique<HeaderFooterBindingNormalizationPass>());
        target_passes.push_back(std::make_unique<ContextualSpacingNormalizationPass>());
        target_passes.push_back(std::make_unique<DynamicFieldClassificationPass>());
        target_passes.push_back(std::make_unique<ExtensionAttributePassthroughNormalizationPass>());
    }

} // namespace CoreLogic
