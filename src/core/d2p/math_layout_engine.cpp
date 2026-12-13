#include "core/d2p/MathLayoutEngine.h"

#include <hb.h>
#include <hb-ot.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace CoreLogic {
namespace {

    struct OpenTypeMathTableRatios {
        bool loaded_from_opentype_math_table = false;
        float typo_ascent_ratio = 0.882f;
        float typo_descent_ratio = 0.242f;
        float math_axis_ratio = 0.258f;
        float script_scale_primary = 0.70f;
        float script_scale_nested = 0.55f;
        float fraction_scale_primary = 0.85f;
        float fraction_scale_nested = 0.72f;
        float radical_degree_scale = 0.58f;
        float nary_inline_scale = 1.25f;
        float nary_display_scale = 1.50f;
        float fraction_rule_thickness_ratio = 0.048f;
        float fraction_numerator_gap_ratio = 0.13f;
        float fraction_denominator_gap_ratio = 0.13f;
        float fraction_side_padding_ratio = 0.10f;
        float superscript_shift_up_ratio = 0.40f;
        float superscript_bottom_min_ratio = 0.12f;
        float superscript_baseline_drop_max_ratio = 0.25f;
        float subscript_shift_down_ratio = 0.24f;
        float subscript_top_max_ratio = 0.35f;
        float subscript_baseline_drop_min_ratio = 0.15f;
        float sub_superscript_gap_min_ratio = 0.14f;
        float italic_correction_ratio = 0.05f;
        float radical_rule_thickness_ratio = 0.048f;
        float radical_vertical_gap_ratio = 0.12f;
        float radical_extra_ascender_ratio = 0.06f;
        float radical_left_hook_width_ratio = 0.52f;
        float upper_limit_gap_min_ratio = 0.11f;
        float lower_limit_gap_min_ratio = 0.11f;
        float delimited_subformula_min_height_ratio = 1.45f;
        float operator_spacing_ratio = 0.16f;
        float adjacent_atom_thin_gap_ratio = 0.14f;
        float function_argument_gap_ratio = 0.16f;
        float matrix_column_gap_ratio = 0.55f;
        float matrix_row_gap_ratio = 0.16f;
        float delimiter_overhang_ratio = 0.06f;
        float accent_gap_ratio = 0.08f;
    };

    struct CachedOpenTypeFontResources {
        hb_blob_t* font_blob = nullptr;
        hb_face_t* font_face = nullptr;
        hb_font_t* harfbuzz_font = nullptr;
        unsigned int units_per_em = 1000U;
        OpenTypeMathTableRatios math_table_ratios;

        ~CachedOpenTypeFontResources() {
            if (harfbuzz_font != nullptr) {
                hb_font_destroy(harfbuzz_font);
            }
            if (font_face != nullptr) {
                hb_face_destroy(font_face);
            }
            if (font_blob != nullptr) {
                hb_blob_destroy(font_blob);
            }
        }
    };

    struct FontResourceCacheStore {
        std::mutex cache_mutex;
        std::unordered_map<std::string, std::unique_ptr<CachedOpenTypeFontResources>> entries_by_path;
    };

    FontResourceCacheStore& get_opentype_font_resource_cache_store() {
        static FontResourceCacheStore resource_cache_store;
        return resource_cache_store;
    }

    CachedOpenTypeFontResources* get_or_load_cached_opentype_font_resources_locked(
        const std::string& font_file_path,
        FontResourceCacheStore& cache_store
    ) {
        if (font_file_path.empty()) {
            return nullptr;
        }
        const auto existing_iterator = cache_store.entries_by_path.find(font_file_path);
        if (existing_iterator != cache_store.entries_by_path.end()) {
            return existing_iterator->second.get();
        }

        auto resources = std::make_unique<CachedOpenTypeFontResources>();
        resources->font_blob = hb_blob_create_from_file(font_file_path.c_str());
        if (resources->font_blob != nullptr && hb_blob_get_length(resources->font_blob) > 0U) {
            resources->font_face = hb_face_create(resources->font_blob, 0);
            if (resources->font_face != nullptr) {
                resources->units_per_em = std::max(1U, hb_face_get_upem(resources->font_face));
                resources->harfbuzz_font = hb_font_create(resources->font_face);
                if (resources->harfbuzz_font != nullptr) {
                    hb_font_set_scale(
                        resources->harfbuzz_font,
                        static_cast<int>(resources->units_per_em),
                        static_cast<int>(resources->units_per_em)
                    );
                }

                if (resources->harfbuzz_font != nullptr && hb_ot_math_has_data(resources->font_face)) {
                    const float inverse_upem = 1.0f / static_cast<float>(resources->units_per_em);
                    OpenTypeMathTableRatios& ratios = resources->math_table_ratios;

                    auto read_em_ratio = [&](hb_ot_math_constant_t constant_id, float fallback_ratio) -> float {
                        const hb_position_t raw_value = hb_ot_math_get_constant(resources->harfbuzz_font, constant_id);
                        return (raw_value > 0) ? (static_cast<float>(raw_value) * inverse_upem) : fallback_ratio;
                    };

                    auto read_percent_ratio = [&](hb_ot_math_constant_t constant_id, float fallback_ratio) -> float {
                        const hb_position_t raw_percent = hb_ot_math_get_constant(resources->harfbuzz_font, constant_id);
                        return (raw_percent > 0 && raw_percent <= 100)
                            ? (static_cast<float>(raw_percent) / 100.0f)
                            : fallback_ratio;
                    };

                    ratios.loaded_from_opentype_math_table = true;
                    hb_position_t horizontal_ascender = 0;
                    if (hb_ot_metrics_get_position(
                            resources->harfbuzz_font,
                            HB_OT_METRICS_TAG_HORIZONTAL_ASCENDER,
                            &horizontal_ascender
                        ) && horizontal_ascender > 0) {
                        ratios.typo_ascent_ratio = static_cast<float>(horizontal_ascender) * inverse_upem;
                    }

                    hb_position_t horizontal_descender = 0;
                    if (hb_ot_metrics_get_position(
                            resources->harfbuzz_font,
                            HB_OT_METRICS_TAG_HORIZONTAL_DESCENDER,
                            &horizontal_descender
                        ) && horizontal_descender < 0) {
                        ratios.typo_descent_ratio = static_cast<float>(-horizontal_descender) * inverse_upem;
                    }

                    ratios.math_axis_ratio = read_em_ratio(HB_OT_MATH_CONSTANT_AXIS_HEIGHT, ratios.math_axis_ratio);
                    ratios.script_scale_primary =
                        read_percent_ratio(HB_OT_MATH_CONSTANT_SCRIPT_PERCENT_SCALE_DOWN, ratios.script_scale_primary);
                    ratios.script_scale_nested =
                        read_percent_ratio(HB_OT_MATH_CONSTANT_SCRIPT_SCRIPT_PERCENT_SCALE_DOWN, ratios.script_scale_nested);
                    ratios.fraction_rule_thickness_ratio =
                        read_em_ratio(HB_OT_MATH_CONSTANT_FRACTION_RULE_THICKNESS, ratios.fraction_rule_thickness_ratio);
                    ratios.fraction_numerator_gap_ratio =
                        read_em_ratio(HB_OT_MATH_CONSTANT_FRACTION_NUMERATOR_GAP_MIN, ratios.fraction_numerator_gap_ratio);
                    ratios.fraction_denominator_gap_ratio =
                        read_em_ratio(HB_OT_MATH_CONSTANT_FRACTION_DENOMINATOR_GAP_MIN, ratios.fraction_denominator_gap_ratio);
                    ratios.superscript_shift_up_ratio =
                        read_em_ratio(HB_OT_MATH_CONSTANT_SUPERSCRIPT_SHIFT_UP, ratios.superscript_shift_up_ratio);
                    ratios.superscript_bottom_min_ratio =
                        read_em_ratio(HB_OT_MATH_CONSTANT_SUPERSCRIPT_BOTTOM_MIN, ratios.superscript_bottom_min_ratio);
                    ratios.superscript_baseline_drop_max_ratio =
                        read_em_ratio(HB_OT_MATH_CONSTANT_SUPERSCRIPT_BASELINE_DROP_MAX, ratios.superscript_baseline_drop_max_ratio);
                    ratios.subscript_shift_down_ratio =
                        read_em_ratio(HB_OT_MATH_CONSTANT_SUBSCRIPT_SHIFT_DOWN, ratios.subscript_shift_down_ratio);
                    ratios.subscript_top_max_ratio =
                        read_em_ratio(HB_OT_MATH_CONSTANT_SUBSCRIPT_TOP_MAX, ratios.subscript_top_max_ratio);
                    ratios.subscript_baseline_drop_min_ratio =
                        read_em_ratio(HB_OT_MATH_CONSTANT_SUBSCRIPT_BASELINE_DROP_MIN, ratios.subscript_baseline_drop_min_ratio);
                    ratios.sub_superscript_gap_min_ratio =
                        read_em_ratio(HB_OT_MATH_CONSTANT_SUB_SUPERSCRIPT_GAP_MIN, ratios.sub_superscript_gap_min_ratio);
                    ratios.radical_rule_thickness_ratio =
                        read_em_ratio(HB_OT_MATH_CONSTANT_RADICAL_RULE_THICKNESS, ratios.radical_rule_thickness_ratio);
                    ratios.radical_vertical_gap_ratio =
                        read_em_ratio(HB_OT_MATH_CONSTANT_RADICAL_VERTICAL_GAP, ratios.radical_vertical_gap_ratio);
                    ratios.radical_extra_ascender_ratio =
                        read_em_ratio(HB_OT_MATH_CONSTANT_RADICAL_EXTRA_ASCENDER, ratios.radical_extra_ascender_ratio);
                    ratios.upper_limit_gap_min_ratio =
                        read_em_ratio(HB_OT_MATH_CONSTANT_UPPER_LIMIT_GAP_MIN, ratios.upper_limit_gap_min_ratio);
                    ratios.lower_limit_gap_min_ratio =
                        read_em_ratio(HB_OT_MATH_CONSTANT_LOWER_LIMIT_GAP_MIN, ratios.lower_limit_gap_min_ratio);
                    ratios.delimited_subformula_min_height_ratio =
                        read_em_ratio(
                            HB_OT_MATH_CONSTANT_DELIMITED_SUB_FORMULA_MIN_HEIGHT,
                            ratios.delimited_subformula_min_height_ratio
                        );
                    ratios.accent_gap_ratio =
                        read_em_ratio(HB_OT_MATH_CONSTANT_OVERBAR_VERTICAL_GAP, ratios.accent_gap_ratio);
                }
            }
        }

        CachedOpenTypeFontResources* raw_pointer = resources.get();
        cache_store.entries_by_path.emplace(font_file_path, std::move(resources));
        return raw_pointer;
    }

    OpenTypeMathTableRatios load_opentype_math_ratios_for_font_file(const std::string& font_file_path) {
        if (font_file_path.empty()) {
            return OpenTypeMathTableRatios{};
        }
        FontResourceCacheStore& cache_store = get_opentype_font_resource_cache_store();
        std::lock_guard<std::mutex> lock(cache_store.cache_mutex);
        const CachedOpenTypeFontResources* resources =
            get_or_load_cached_opentype_font_resources_locked(font_file_path, cache_store);
        return (resources != nullptr) ? resources->math_table_ratios : OpenTypeMathTableRatios{};
    }

    struct MathTextInkBoundsResult {
        bool font_loaded_from_disk = false;
        bool has_visible_ink_glyph = false;
        float ink_ascent_in_points = 0.0f;
        float ink_descent_in_points = 0.0f;
    };

    MathTextInkBoundsResult measure_text_ink_bounds_in_points(
        const std::string& utf8_text,
        const std::string& font_file_path,
        float font_size_in_points
    ) {
        MathTextInkBoundsResult ink_result;
        if (utf8_text.empty() || font_file_path.empty() || font_size_in_points <= 0.0f) {
            return ink_result;
        }

        FontResourceCacheStore& cache_store = get_opentype_font_resource_cache_store();
        std::lock_guard<std::mutex> lock(cache_store.cache_mutex);
        CachedOpenTypeFontResources* resources =
            get_or_load_cached_opentype_font_resources_locked(font_file_path, cache_store);
        if (resources == nullptr || resources->harfbuzz_font == nullptr || resources->units_per_em == 0U) {
            return ink_result;
        }

        ink_result.font_loaded_from_disk = true;

        hb_buffer_t* harfbuzz_buffer = hb_buffer_create();
        hb_buffer_add_utf8(
            harfbuzz_buffer,
            utf8_text.c_str(),
            static_cast<int>(utf8_text.size()),
            0,
            static_cast<int>(utf8_text.size())
        );
        hb_buffer_guess_segment_properties(harfbuzz_buffer);
        hb_shape(resources->harfbuzz_font, harfbuzz_buffer, nullptr, 0);

        unsigned int glyph_count = 0U;
        const hb_glyph_info_t* glyph_infos = hb_buffer_get_glyph_infos(harfbuzz_buffer, &glyph_count);
        const hb_glyph_position_t* glyph_positions = hb_buffer_get_glyph_positions(harfbuzz_buffer, &glyph_count);
        const float scale_to_points = font_size_in_points / static_cast<float>(resources->units_per_em);

        float max_top_in_points = 0.0f;
        float max_bottom_depth_in_points = 0.0f;
        for (unsigned int glyph_index = 0U; glyph_index < glyph_count; ++glyph_index) {
            hb_glyph_extents_t glyph_extents{};
            if (!hb_font_get_glyph_extents(
                    resources->harfbuzz_font,
                    glyph_infos[glyph_index].codepoint,
                    &glyph_extents
                )) {
                continue;
            }
            if (glyph_extents.width == 0 && glyph_extents.height == 0) {
                continue;
            }

            ink_result.has_visible_ink_glyph = true;
            const float y_offset_units = static_cast<float>(glyph_positions[glyph_index].y_offset);
            const float top_points =
                (y_offset_units + static_cast<float>(glyph_extents.y_bearing)) * scale_to_points;
            const float bottom_points =
                (y_offset_units + static_cast<float>(glyph_extents.y_bearing) +
                 static_cast<float>(glyph_extents.height)) * scale_to_points;
            max_top_in_points = std::max(max_top_in_points, top_points);
            max_bottom_depth_in_points = std::max(max_bottom_depth_in_points, -bottom_points);
        }

        hb_buffer_destroy(harfbuzz_buffer);

        ink_result.ink_ascent_in_points = max_top_in_points;
        ink_result.ink_descent_in_points = max_bottom_depth_in_points;
        return ink_result;
    }

    enum class ParsedOmmlCategory {
        Sequence = 0,
        Run = 1,
        Fraction = 2,
        Superscript = 3,
        Subscript = 4,
        SubSuperscript = 5,
        PreSubSuperscript = 6,
        Radical = 7,
        NaryOperator = 8,
        Delimiter = 9,
        Matrix = 10,
        Accent = 11,
        Bar = 12,
        FunctionApplication = 13,
        LowerLimit = 14,
        UpperLimit = 15
    };

    struct ParsedOmmlNode {
        ParsedOmmlCategory category = ParsedOmmlCategory::Sequence;
        std::string text_content = "";
        std::string font_family = "";
        float font_size_in_points = 0.0f;
        bool is_bold = false;
        bool is_italic = false;
        std::string text_color = "";
        std::string primary_symbol = "";
        std::string secondary_symbol = "";
        std::string tertiary_symbol = "";
        std::string layout_variant = "";
        bool hide_first_auxiliary = false;
        bool hide_second_auxiliary = false;
        std::vector<ParsedOmmlNode> children;
        std::vector<std::vector<ParsedOmmlNode>> matrix_rows;
    };

    struct PositionedMathTextGlyph {
        std::string text_content = "";
        std::string font_family = "";
        std::string font_file_path = "";
        float font_size_in_points = 0.0f;
        bool is_bold = false;
        bool is_italic = false;
        std::string text_color = "";
        float relative_coordinate_x = 0.0f;
        float relative_baseline_y = 0.0f;
        float width_in_points = 0.0f;
        float height_in_points = 0.0f;
        bool is_layout_valid = true;
    };

    struct PositionedMathVectorLine {
        float start_relative_x = 0.0f;
        float start_relative_y = 0.0f;
        float end_relative_x = 0.0f;
        float end_relative_y = 0.0f;
        float thickness_in_points = 0.5f;
    };

    struct MathBoxLayout {
        float width_in_points = 0.0f;
        float ascent_in_points = 0.0f;
        float descent_in_points = 0.0f;
        bool is_layout_valid = true;
        std::vector<PositionedMathTextGlyph> text_glyphs;
        std::vector<PositionedMathVectorLine> vector_lines;
    };

    struct MathLayoutEnvironment {
        std::string fallback_font_family = "";
        float base_font_size_in_points = 12.0f;
        std::string default_text_color = "";
        bool is_display_math_mode = false;
        int nesting_depth = 0;
        OpenTypeMathTableRatios constants;
        IFontMetricsProvider& font_metrics_provider;
        MissingFontPolicy missing_font_policy;
        LayoutMeasurer::MeasurementDiagnosticTracker& diagnostic_tracker;
    };

    // =========================================================================
    // PHÂN TÍCH CHUỖI AST TỪ TẦNG READER
    // =========================================================================

    bool consume_literal_prefix(
        const std::string& buffer,
        std::size_t& cursor_position,
        const std::string& expected_literal
    ) {
        if (buffer.compare(cursor_position, expected_literal.size(), expected_literal) != 0) {
            return false;
        }
        cursor_position += expected_literal.size();
        return true;
    }

    bool parse_integer_until_delimiter(
        const std::string& buffer,
        std::size_t& cursor_position,
        char delimiter_character,
        long long& output_value
    ) {
        const std::size_t delimiter_position = buffer.find(delimiter_character, cursor_position);
        if (delimiter_position == std::string::npos || delimiter_position == cursor_position) {
            return false;
        }
        const std::string numeric_slice = buffer.substr(cursor_position, delimiter_position - cursor_position);
        char* parse_end_pointer = nullptr;
        output_value = std::strtoll(numeric_slice.c_str(), &parse_end_pointer, 10);
        if (parse_end_pointer != numeric_slice.c_str() + numeric_slice.size()) {
            return false;
        }
        cursor_position = delimiter_position + 1;
        return true;
    }

    bool parse_boolean_until_delimiter(
        const std::string& buffer,
        std::size_t& cursor_position,
        char delimiter_character,
        bool& output_flag
    ) {
        long long numeric_flag = 0;
        if (!parse_integer_until_delimiter(buffer, cursor_position, delimiter_character, numeric_flag)) {
            return false;
        }
        output_flag = (numeric_flag != 0);
        return true;
    }

    bool parse_length_prefixed_string(
        const std::string& buffer,
        std::size_t& cursor_position,
        std::string& output_string
    ) {
        long long byte_length = 0;
        if (!parse_integer_until_delimiter(buffer, cursor_position, ':', byte_length) || byte_length < 0) {
            return false;
        }
        const std::size_t required_bytes = static_cast<std::size_t>(byte_length);
        if (cursor_position + required_bytes >= buffer.size()) {
            return false;
        }
        output_string = buffer.substr(cursor_position, required_bytes);
        cursor_position += required_bytes;
        if (buffer[cursor_position] != ';') {
            return false;
        }
        ++cursor_position;
        return true;
    }

    bool deserialize_omml_node_recursive(
        const std::string& buffer,
        std::size_t& cursor_position,
        ParsedOmmlNode& output_node
    ) {
        if (!consume_literal_prefix(buffer, cursor_position, "N|")) {
            return false;
        }

        long long raw_category = 0;
        if (!parse_integer_until_delimiter(buffer, cursor_position, '|', raw_category)) {
            return false;
        }
        output_node.category = static_cast<ParsedOmmlCategory>(raw_category);

        std::string raw_font_size_text;
        if (!parse_length_prefixed_string(buffer, cursor_position, output_node.text_content) ||
            !parse_length_prefixed_string(buffer, cursor_position, output_node.font_family) ||
            !parse_length_prefixed_string(buffer, cursor_position, raw_font_size_text) ||
            !parse_boolean_until_delimiter(buffer, cursor_position, '|', output_node.is_bold) ||
            !parse_boolean_until_delimiter(buffer, cursor_position, '|', output_node.is_italic) ||
            !parse_length_prefixed_string(buffer, cursor_position, output_node.text_color) ||
            !parse_length_prefixed_string(buffer, cursor_position, output_node.primary_symbol) ||
            !parse_length_prefixed_string(buffer, cursor_position, output_node.secondary_symbol) ||
            !parse_length_prefixed_string(buffer, cursor_position, output_node.tertiary_symbol) ||
            !parse_length_prefixed_string(buffer, cursor_position, output_node.layout_variant) ||
            !parse_boolean_until_delimiter(buffer, cursor_position, '|', output_node.hide_first_auxiliary) ||
            !parse_boolean_until_delimiter(buffer, cursor_position, '|', output_node.hide_second_auxiliary)) {
            return false;
        }

        try {
            output_node.font_size_in_points = std::stof(raw_font_size_text);
        } catch (...) {
            output_node.font_size_in_points = 0.0f;
        }

        long long child_count = 0;
        if (!parse_integer_until_delimiter(buffer, cursor_position, '|', child_count) || child_count < 0) {
            return false;
        }
        output_node.children.resize(static_cast<std::size_t>(child_count));
        for (std::size_t child_index = 0; child_index < output_node.children.size(); ++child_index) {
            if (!deserialize_omml_node_recursive(buffer, cursor_position, output_node.children[child_index])) {
                return false;
            }
        }

        long long matrix_row_count = 0;
        if (!parse_integer_until_delimiter(buffer, cursor_position, '|', matrix_row_count) || matrix_row_count < 0) {
            return false;
        }
        output_node.matrix_rows.resize(static_cast<std::size_t>(matrix_row_count));
        for (std::size_t row_index = 0; row_index < output_node.matrix_rows.size(); ++row_index) {
            long long cell_count = 0;
            if (!parse_integer_until_delimiter(buffer, cursor_position, '|', cell_count) || cell_count < 0) {
                return false;
            }
            output_node.matrix_rows[row_index].resize(static_cast<std::size_t>(cell_count));
            for (std::size_t cell_index = 0; cell_index < output_node.matrix_rows[row_index].size(); ++cell_index) {
                if (!deserialize_omml_node_recursive(
                        buffer,
                        cursor_position,
                        output_node.matrix_rows[row_index][cell_index]
                    )) {
                    return false;
                }
            }
        }

        return true;
    }

    // =========================================================================
    // TIỆN ÍCH HÌNH HỌC HỘP VÀ TÁCH GLYPH UTF-8
    // =========================================================================

    std::size_t get_utf8_sequence_byte_length(unsigned char lead_byte) {
        if (lead_byte < 0x80U) return 1;
        if ((lead_byte & 0xE0U) == 0xC0U) return 2;
        if ((lead_byte & 0xF0U) == 0xE0U) return 3;
        if ((lead_byte & 0xF8U) == 0xF0U) return 4;
        return 1;
    }

    char32_t decode_utf8_codepoint_at(
        const std::string& utf8_text,
        std::size_t byte_index,
        std::size_t& out_sequence_length
    ) {
        const unsigned char lead_byte = static_cast<unsigned char>(utf8_text[byte_index]);
        out_sequence_length = get_utf8_sequence_byte_length(lead_byte);
        if (byte_index + out_sequence_length > utf8_text.size()) {
            out_sequence_length = 1;
            return static_cast<char32_t>(lead_byte);
        }
        if (out_sequence_length == 1) {
            return static_cast<char32_t>(lead_byte);
        }
        if (out_sequence_length == 2) {
            return (static_cast<char32_t>(lead_byte & 0x1FU) << 6) |
                   static_cast<char32_t>(static_cast<unsigned char>(utf8_text[byte_index + 1]) & 0x3FU);
        }
        if (out_sequence_length == 3) {
            return (static_cast<char32_t>(lead_byte & 0x0FU) << 12) |
                   (static_cast<char32_t>(static_cast<unsigned char>(utf8_text[byte_index + 1]) & 0x3FU) << 6) |
                   static_cast<char32_t>(static_cast<unsigned char>(utf8_text[byte_index + 2]) & 0x3FU);
        }
        return (static_cast<char32_t>(lead_byte & 0x07U) << 18) |
               (static_cast<char32_t>(static_cast<unsigned char>(utf8_text[byte_index + 1]) & 0x3FU) << 12) |
               (static_cast<char32_t>(static_cast<unsigned char>(utf8_text[byte_index + 2]) & 0x3FU) << 6) |
               static_cast<char32_t>(static_cast<unsigned char>(utf8_text[byte_index + 3]) & 0x3FU);
    }

    void append_translated_child_box(
        MathBoxLayout& destination_box,
        const MathBoxLayout& source_child_box,
        float offset_x,
        float offset_baseline_y
    ) {
        if (!source_child_box.is_layout_valid) {
            destination_box.is_layout_valid = false;
        }
        destination_box.text_glyphs.reserve(
            destination_box.text_glyphs.size() + source_child_box.text_glyphs.size()
        );
        for (const PositionedMathTextGlyph& glyph : source_child_box.text_glyphs) {
            PositionedMathTextGlyph shifted_glyph = glyph;
            shifted_glyph.relative_coordinate_x += offset_x;
            shifted_glyph.relative_baseline_y += offset_baseline_y;
            destination_box.text_glyphs.push_back(std::move(shifted_glyph));
        }

        destination_box.vector_lines.reserve(
            destination_box.vector_lines.size() + source_child_box.vector_lines.size()
        );
        for (const PositionedMathVectorLine& vector_line : source_child_box.vector_lines) {
            PositionedMathVectorLine shifted_line = vector_line;
            shifted_line.start_relative_x += offset_x;
            shifted_line.start_relative_y += offset_baseline_y;
            shifted_line.end_relative_x += offset_x;
            shifted_line.end_relative_y += offset_baseline_y;
            destination_box.vector_lines.push_back(std::move(shifted_line));
        }
    }

    void append_vector_line_segment(
        MathBoxLayout& target_box,
        float start_coordinate_x,
        float start_coordinate_y,
        float end_coordinate_x,
        float end_coordinate_y,
        float thickness_in_points
    ) {
        PositionedMathVectorLine vector_line;
        vector_line.start_relative_x = start_coordinate_x;
        vector_line.start_relative_y = start_coordinate_y;
        vector_line.end_relative_x = end_coordinate_x;
        vector_line.end_relative_y = end_coordinate_y;
        vector_line.thickness_in_points = std::max(0.35f, thickness_in_points);
        target_box.vector_lines.push_back(vector_line);
    }

    bool is_relational_or_binary_operator_text(const std::string& text_content) {
        if (text_content.empty()) {
            return false;
        }
        static const std::vector<std::string> OPERATOR_TOKENS = {
            "=", "+", "-", "\xE2\x88\x92", "\xC2\xB1", "\xE2\x88\x93",
            "\xC3\x97", "\xC3\xB7", "\xE2\x8B\x85",
            "<", ">", "\xE2\x89\xA4", "\xE2\x89\xA5", "\xE2\x89\xA0", "\xE2\x89\x88", "\xE2\x89\xA1",
            "\xE2\x86\x92", "\xE2\x86\x90", "\xE2\x86\x94", "\xE2\x87\x92", "\xE2\x87\x94",
            "\xE2\x88\x88", "\xE2\x88\x89", "\xE2\x8A\x82", "\xE2\x8A\x86", "\xE2\x88\xAA", "\xE2\x88\xA9"
        };
        for (const std::string& candidate : OPERATOR_TOKENS) {
            if (text_content == candidate) {
                return true;
            }
        }
        return false;
    }

    bool is_punctuation_run_text(const std::string& text_content) {
        return text_content == "," || text_content == ";" ||
               text_content == "." || text_content == ":" ||
               text_content == "!" || text_content == "?";
    }

    bool requires_thin_gap_before_next_atom(
        const ParsedOmmlNode& left_node,
        const ParsedOmmlNode& right_node
    ) {
        if (left_node.category == ParsedOmmlCategory::Run &&
            (is_relational_or_binary_operator_text(left_node.text_content) ||
             is_punctuation_run_text(left_node.text_content))) {
            return false;
        }
        if (right_node.category == ParsedOmmlCategory::Run &&
            (is_relational_or_binary_operator_text(right_node.text_content) ||
             is_punctuation_run_text(right_node.text_content))) {
            return false;
        }
        const bool left_is_complex_atom =
            (left_node.category == ParsedOmmlCategory::Superscript ||
             left_node.category == ParsedOmmlCategory::Subscript ||
             left_node.category == ParsedOmmlCategory::SubSuperscript ||
             left_node.category == ParsedOmmlCategory::Fraction ||
             left_node.category == ParsedOmmlCategory::Radical ||
             left_node.category == ParsedOmmlCategory::Delimiter ||
             left_node.category == ParsedOmmlCategory::FunctionApplication);
        return left_is_complex_atom;
    }

    bool ends_with_italic_glyph(const MathBoxLayout& box_layout) {
        if (box_layout.text_glyphs.empty()) {
            return false;
        }
        return box_layout.text_glyphs.back().is_italic;
    }

    // =========================================================================
    // ĐO CHUỖI LÁ BẰNG PHÔNG CHỮ THẬT TỪ DOCX
    // =========================================================================

    MathBoxLayout measure_styled_math_text(
        const std::string& utf8_text,
        const std::string& requested_font_family,
        float font_size_in_points,
        bool is_bold,
        bool is_italic,
        const std::string& text_color,
        const MathLayoutEnvironment& environment
    ) {
        MathBoxLayout result_box;
        if (utf8_text.empty()) {
            return result_box;
        }

        const std::string effective_font_family = requested_font_family.empty()
            ? environment.fallback_font_family
            : requested_font_family;
        const float effective_font_size = (font_size_in_points > 0.0f)
            ? font_size_in_points
            : environment.base_font_size_in_points;
        const std::string effective_text_color = text_color.empty()
            ? environment.default_text_color
            : text_color;

        if (effective_font_family.empty() || effective_font_size <= 0.0f) {
            result_box.is_layout_valid = false;
            result_box.width_in_points = 6.0f;
            result_box.ascent_in_points = 9.0f;
            result_box.descent_in_points = 2.5f;
            return result_box;
        }

        // Tách theo khả năng hỗ trợ glyph của phông chính để ký hiệu toán đặc thù tự fallback mượt mà
        std::vector<std::string> glyph_chunks;
        if (environment.missing_font_policy == MissingFontPolicy::SubstituteWithWarning) {
            std::string current_chunk;
            bool has_chunk = false;
            bool current_chunk_supported = false;
            std::size_t byte_index = 0;

            while (byte_index < utf8_text.size()) {
                std::size_t sequence_length = 1;
                const char32_t code_point = decode_utf8_codepoint_at(utf8_text, byte_index, sequence_length);
                sequence_length = std::min(sequence_length, utf8_text.size() - byte_index);
                const bool is_supported = environment.font_metrics_provider.does_primary_font_support_code_point(
                    static_cast<std::uint32_t>(code_point),
                    effective_font_family,
                    is_bold,
                    is_italic,
                    environment.missing_font_policy
                );

                if (has_chunk && is_supported != current_chunk_supported) {
                    glyph_chunks.push_back(std::move(current_chunk));
                    current_chunk.clear();
                }
                current_chunk_supported = is_supported;
                has_chunk = true;
                current_chunk.append(utf8_text, byte_index, sequence_length);
                byte_index += sequence_length;
            }
            if (!current_chunk.empty()) {
                glyph_chunks.push_back(std::move(current_chunk));
            }
        } else {
            glyph_chunks.push_back(utf8_text);
        }

        float running_x = 0.0f;
        float max_ascent = 0.0f;
        float max_descent = 0.0f;

        for (const std::string& chunk_text : glyph_chunks) {
            const TextMeasurementResult width_measurement =
                environment.font_metrics_provider.measure_text_width_in_points(
                    chunk_text,
                    effective_font_family,
                    effective_font_size,
                    is_bold,
                    is_italic,
                    0.0f,
                    "",
                    environment.missing_font_policy
                );

            const std::string resolved_family = width_measurement.resolved_font_family.empty()
                ? effective_font_family
                : width_measurement.resolved_font_family;

            const FontVerticalMetrics vertical_metrics =
                environment.font_metrics_provider.get_font_vertical_metrics(
                    resolved_family,
                    effective_font_size,
                    is_bold,
                    is_italic,
                    environment.missing_font_policy
                );

            float chunk_width = width_measurement.is_valid
                ? width_measurement.width_in_points
                : (effective_font_size * 0.5f * static_cast<float>(chunk_text.size()));
            float chunk_ascent = effective_font_size * environment.constants.typo_ascent_ratio;
            float chunk_descent = effective_font_size * environment.constants.typo_descent_ratio;
            if (!environment.constants.loaded_from_opentype_math_table && vertical_metrics.is_valid) {
                chunk_ascent = vertical_metrics.ascent_in_points;
                chunk_descent = std::abs(vertical_metrics.descent_in_points);
            }

            if (width_measurement.is_valid && !width_measurement.resolved_font_file_path.empty()) {
                const MathTextInkBoundsResult ink_bounds = measure_text_ink_bounds_in_points(
                    chunk_text,
                    width_measurement.resolved_font_file_path,
                    effective_font_size
                );
                if (ink_bounds.font_loaded_from_disk) {
                    if (ink_bounds.has_visible_ink_glyph) {
                        chunk_ascent = ink_bounds.ink_ascent_in_points;
                        chunk_descent = ink_bounds.ink_descent_in_points;
                    } else {
                        chunk_ascent = effective_font_size * 0.50f;
                        chunk_descent = 0.0f;
                    }
                }
            }

            if (!width_measurement.is_valid) {
                result_box.is_layout_valid = false;
                environment.diagnostic_tracker.record_once(
                    "MATH_MISSING_FONT|" + effective_font_family,
                    DiagnosticSeverityLevel::Error,
                    "MathLayoutEngine",
                    "Math font '" + effective_font_family + "' was not found: " +
                        width_measurement.diagnostic_error_message
                );
            }

            PositionedMathTextGlyph glyph;
            glyph.text_content = chunk_text;
            glyph.font_family = resolved_family;
            glyph.font_file_path = width_measurement.resolved_font_file_path;
            glyph.font_size_in_points = effective_font_size;
            glyph.is_bold = is_bold;
            glyph.is_italic = is_italic;
            glyph.text_color = effective_text_color;
            glyph.relative_coordinate_x = running_x;
            glyph.relative_baseline_y = 0.0f;
            glyph.width_in_points = chunk_width;
            glyph.height_in_points = std::max(0.1f, chunk_ascent + chunk_descent);
            glyph.is_layout_valid = width_measurement.is_valid;
            result_box.text_glyphs.push_back(std::move(glyph));

            running_x += chunk_width;
            max_ascent = std::max(max_ascent, chunk_ascent);
            max_descent = std::max(max_descent, chunk_descent);
        }

        result_box.width_in_points = running_x;
        result_box.ascent_in_points = max_ascent;
        result_box.descent_in_points = max_descent;
        return result_box;
    }

    MathLayoutEnvironment make_child_environment(
        const MathLayoutEnvironment& parent_environment,
        float scale_multiplier
    ) {
        MathLayoutEnvironment child_environment = parent_environment;
        child_environment.base_font_size_in_points =
            std::max(4.5f, parent_environment.base_font_size_in_points * scale_multiplier);
        child_environment.is_display_math_mode = false;
        child_environment.nesting_depth = parent_environment.nesting_depth + 1;
        return child_environment;
    }

    // =========================================================================
    // BỘ GIẢI HỘP BAO 2D ĐỆ QUY CHO CÁC CẤU TRÚC OMML
    // =========================================================================

    MathBoxLayout layout_omml_node(
        const ParsedOmmlNode& node,
        const MathLayoutEnvironment& environment
    );

    MathBoxLayout layout_sequence_node(
        const ParsedOmmlNode& sequence_node,
        const MathLayoutEnvironment& environment
    ) {
        MathBoxLayout result_box;
        const float operator_padding =
            environment.base_font_size_in_points * environment.constants.operator_spacing_ratio;

        float running_x = 0.0f;
        float max_ascent = sequence_node.children.empty()
            ? (environment.base_font_size_in_points * 0.72f)
            : 0.0f;
        float max_descent = sequence_node.children.empty()
            ? (environment.base_font_size_in_points * 0.20f)
            : 0.0f;

        for (std::size_t child_index = 0; child_index < sequence_node.children.size(); ++child_index) {
            const ParsedOmmlNode& child_node = sequence_node.children[child_index];
            const bool is_operator_run =
                (child_node.category == ParsedOmmlCategory::Run) &&
                is_relational_or_binary_operator_text(child_node.text_content);
            const bool has_preceding_operand = (child_index > 0);
            const bool has_following_operand = (child_index + 1 < sequence_node.children.size());

            if (is_operator_run && has_preceding_operand && has_following_operand) {
                running_x += operator_padding;
            }

            const MathBoxLayout child_box = layout_omml_node(child_node, environment);
            append_translated_child_box(result_box, child_box, running_x, 0.0f);
            running_x += child_box.width_in_points;
            max_ascent = std::max(max_ascent, child_box.ascent_in_points);
            max_descent = std::max(max_descent, child_box.descent_in_points);

            if (is_operator_run && has_preceding_operand && has_following_operand) {
                running_x += operator_padding;
            }

            if (has_following_operand &&
                requires_thin_gap_before_next_atom(child_node, sequence_node.children[child_index + 1])) {
                running_x +=
                    environment.base_font_size_in_points * environment.constants.adjacent_atom_thin_gap_ratio;
            }
        }

        result_box.width_in_points = running_x;
        result_box.ascent_in_points = max_ascent;
        result_box.descent_in_points = max_descent;
        return result_box;
    }

    MathBoxLayout layout_fraction_node(
        const ParsedOmmlNode& fraction_node,
        const MathLayoutEnvironment& environment
    ) {
        if (fraction_node.children.size() < 2) {
            return layout_sequence_node(fraction_node, environment);
        }

        const float scale = (environment.nesting_depth == 0)
            ? environment.constants.fraction_scale_primary
            : environment.constants.fraction_scale_nested;
        const MathLayoutEnvironment child_environment = make_child_environment(environment, scale);

        const MathBoxLayout numerator_box = layout_omml_node(fraction_node.children[0], child_environment);
        const MathBoxLayout denominator_box = layout_omml_node(fraction_node.children[1], child_environment);

        const float font_size = environment.base_font_size_in_points;
        if (fraction_node.layout_variant == "skw" || fraction_node.layout_variant == "lin") {
            MathBoxLayout slash_fraction_box;
            const MathBoxLayout slash_glyph = measure_styled_math_text(
                "/",
                environment.fallback_font_family,
                font_size,
                false,
                false,
                environment.default_text_color,
                environment
            );
            const float lift_up = font_size * 0.22f;
            const float drop_down = font_size * 0.14f;

            float cursor_x = 0.0f;
            append_translated_child_box(slash_fraction_box, numerator_box, cursor_x, lift_up);
            cursor_x += numerator_box.width_in_points;
            append_translated_child_box(slash_fraction_box, slash_glyph, cursor_x, 0.0f);
            cursor_x += slash_glyph.width_in_points;
            append_translated_child_box(slash_fraction_box, denominator_box, cursor_x, -drop_down);
            cursor_x += denominator_box.width_in_points;

            slash_fraction_box.width_in_points = cursor_x;
            slash_fraction_box.ascent_in_points =
                std::max(slash_glyph.ascent_in_points, lift_up + numerator_box.ascent_in_points);
            slash_fraction_box.descent_in_points =
                std::max(slash_glyph.descent_in_points, drop_down + denominator_box.descent_in_points);
            return slash_fraction_box;
        }

        const float axis_height = font_size * environment.constants.math_axis_ratio;
        const float rule_thickness = std::max(0.45f, font_size * environment.constants.fraction_rule_thickness_ratio);
        const float numerator_gap = font_size * environment.constants.fraction_numerator_gap_ratio;
        const float denominator_gap = font_size * environment.constants.fraction_denominator_gap_ratio;
        const float side_padding = font_size * environment.constants.fraction_side_padding_ratio;

        const float inner_width = std::max(numerator_box.width_in_points, denominator_box.width_in_points);
        const float total_width = inner_width + (2.0f * side_padding);

        const float numerator_offset_x = side_padding + ((inner_width - numerator_box.width_in_points) * 0.5f);
        const float denominator_offset_x = side_padding + ((inner_width - denominator_box.width_in_points) * 0.5f);

        const float numerator_baseline_y =
            axis_height + (rule_thickness * 0.5f) + numerator_gap + numerator_box.descent_in_points;
        const float denominator_baseline_y =
            axis_height - (rule_thickness * 0.5f) - denominator_gap - denominator_box.ascent_in_points;

        MathBoxLayout result_box;
        append_translated_child_box(result_box, numerator_box, numerator_offset_x, numerator_baseline_y);
        append_translated_child_box(result_box, denominator_box, denominator_offset_x, denominator_baseline_y);

        if (fraction_node.layout_variant != "noBar") {
            append_vector_line_segment(
                result_box,
                side_padding * 0.5f,
                axis_height,
                total_width - (side_padding * 0.5f),
                axis_height,
                rule_thickness
            );
        }

        result_box.width_in_points = total_width;
        result_box.ascent_in_points = std::max(
            axis_height + rule_thickness,
            numerator_baseline_y + numerator_box.ascent_in_points
        );
        result_box.descent_in_points = std::max(
            std::max(0.0f, (rule_thickness - axis_height)),
            denominator_box.descent_in_points - denominator_baseline_y
        );
        return result_box;
    }

    MathBoxLayout layout_script_attachment_node(
        const ParsedOmmlNode& script_node,
        const MathLayoutEnvironment& environment
    ) {
        if (script_node.children.empty()) {
            return {};
        }

        const MathBoxLayout base_box = layout_omml_node(script_node.children[0], environment);
        const float script_scale = (environment.nesting_depth == 0)
            ? environment.constants.script_scale_primary
            : environment.constants.script_scale_nested;
        const MathLayoutEnvironment script_environment = make_child_environment(environment, script_scale);

        const bool is_pre_script = (script_node.category == ParsedOmmlCategory::PreSubSuperscript);
        const bool has_subscript =
            (script_node.category == ParsedOmmlCategory::Subscript ||
             script_node.category == ParsedOmmlCategory::SubSuperscript ||
             script_node.category == ParsedOmmlCategory::PreSubSuperscript);
        const bool has_superscript =
            (script_node.category == ParsedOmmlCategory::Superscript ||
             script_node.category == ParsedOmmlCategory::SubSuperscript ||
             script_node.category == ParsedOmmlCategory::PreSubSuperscript);

        MathBoxLayout subscript_box;
        MathBoxLayout superscript_box;

        if (script_node.category == ParsedOmmlCategory::Superscript && script_node.children.size() >= 2) {
            superscript_box = layout_omml_node(script_node.children[1], script_environment);
        } else if (script_node.category == ParsedOmmlCategory::Subscript && script_node.children.size() >= 2) {
            subscript_box = layout_omml_node(script_node.children[1], script_environment);
        } else if ((script_node.category == ParsedOmmlCategory::SubSuperscript ||
                    script_node.category == ParsedOmmlCategory::PreSubSuperscript) &&
                   script_node.children.size() >= 3) {
            subscript_box = layout_omml_node(script_node.children[1], script_environment);
            superscript_box = layout_omml_node(script_node.children[2], script_environment);
        }

        const float font_size = environment.base_font_size_in_points;
        const float minimum_clearance = font_size * environment.constants.sub_superscript_gap_min_ratio;
        const float superscript_bottom_min = font_size * environment.constants.superscript_bottom_min_ratio;

        float superscript_baseline_y = std::max({
            font_size * environment.constants.superscript_shift_up_ratio,
            superscript_bottom_min + superscript_box.descent_in_points,
            base_box.ascent_in_points -
                (font_size * environment.constants.superscript_baseline_drop_max_ratio) +
                superscript_box.descent_in_points
        });
        float subscript_baseline_y = -std::max({
            font_size * environment.constants.subscript_shift_down_ratio,
            subscript_box.ascent_in_points - (font_size * environment.constants.subscript_top_max_ratio),
            base_box.descent_in_points - (font_size * environment.constants.subscript_baseline_drop_min_ratio)
        });

        if (has_subscript && has_superscript) {
            const float superscript_bottom_y = superscript_baseline_y - superscript_box.descent_in_points;
            const float subscript_top_y = subscript_baseline_y + subscript_box.ascent_in_points;
            const float current_gap = superscript_bottom_y - subscript_top_y;
            if (current_gap < minimum_clearance) {
                const float half_adjustment = (minimum_clearance - current_gap) * 0.5f;
                superscript_baseline_y += half_adjustment;
                subscript_baseline_y -= half_adjustment;
            }
        }

        const float italic_shift = (!is_pre_script && ends_with_italic_glyph(base_box))
            ? (font_size * environment.constants.italic_correction_ratio)
            : 0.0f;

        const float scripts_column_width = std::max(
            has_subscript ? subscript_box.width_in_points : 0.0f,
            has_superscript ? (superscript_box.width_in_points + italic_shift) : 0.0f
        );

        MathBoxLayout result_box;
        if (is_pre_script) {
            if (has_subscript) {
                append_translated_child_box(
                    result_box,
                    subscript_box,
                    scripts_column_width - subscript_box.width_in_points,
                    subscript_baseline_y
                );
            }
            if (has_superscript) {
                append_translated_child_box(
                    result_box,
                    superscript_box,
                    scripts_column_width - superscript_box.width_in_points,
                    superscript_baseline_y
                );
            }
            append_translated_child_box(result_box, base_box, scripts_column_width, 0.0f);
        } else {
            append_translated_child_box(result_box, base_box, 0.0f, 0.0f);
            if (has_subscript) {
                append_translated_child_box(
                    result_box,
                    subscript_box,
                    base_box.width_in_points,
                    subscript_baseline_y
                );
            }
            if (has_superscript) {
                append_translated_child_box(
                    result_box,
                    superscript_box,
                    base_box.width_in_points + italic_shift,
                    superscript_baseline_y
                );
            }
        }

        result_box.width_in_points = base_box.width_in_points + scripts_column_width;
        result_box.ascent_in_points = has_superscript
            ? std::max(base_box.ascent_in_points, superscript_baseline_y + superscript_box.ascent_in_points)
            : base_box.ascent_in_points;
        result_box.descent_in_points = has_subscript
            ? std::max(base_box.descent_in_points, subscript_box.descent_in_points - subscript_baseline_y)
            : base_box.descent_in_points;
        return result_box;
    }

    MathBoxLayout layout_radical_node(
        const ParsedOmmlNode& radical_node,
        const MathLayoutEnvironment& environment
    ) {
        if (radical_node.children.empty()) {
            return {};
        }

        const MathBoxLayout radicand_box = layout_omml_node(radical_node.children[0], environment);
        const bool has_visible_degree =
            (!radical_node.hide_first_auxiliary) &&
            (radical_node.children.size() >= 2) &&
            (!radical_node.children[1].children.empty() || !radical_node.children[1].text_content.empty());

        MathBoxLayout degree_box;
        if (has_visible_degree) {
            const MathLayoutEnvironment degree_environment =
                make_child_environment(environment, environment.constants.radical_degree_scale);
            degree_box = layout_omml_node(radical_node.children[1], degree_environment);
        }

        const float font_size = environment.base_font_size_in_points;
        const float rule_thickness = std::max(0.45f, font_size * environment.constants.radical_rule_thickness_ratio);
        const float top_clearance = font_size * environment.constants.radical_vertical_gap_ratio;
        const float hook_width = font_size * environment.constants.radical_left_hook_width_ratio;
        const float right_overhang = font_size * 0.10f;

        const float overbar_y = radicand_box.ascent_in_points + top_clearance;
        const float bottom_y = -radicand_box.descent_in_points;
        const float mid_hook_y = bottom_y + ((overbar_y - bottom_y) * 0.42f);

        const float degree_slot_width = has_visible_degree
            ? std::max(0.0f, degree_box.width_in_points - (hook_width * 0.35f))
            : 0.0f;

        const float radical_start_x = degree_slot_width;
        const float valley_x = radical_start_x + (hook_width * 0.45f);
        const float apex_x = radical_start_x + hook_width;
        const float radicand_start_x = apex_x + (font_size * 0.08f);
        const float total_width = radicand_start_x + radicand_box.width_in_points + right_overhang;

        MathBoxLayout result_box;
        float final_ascent = overbar_y + rule_thickness;

        if (has_visible_degree) {
            const float degree_baseline_y = mid_hook_y + (font_size * 0.08f) + degree_box.descent_in_points;
            append_translated_child_box(result_box, degree_box, 0.0f, degree_baseline_y);
            final_ascent = std::max(final_ascent, degree_baseline_y + degree_box.ascent_in_points);
        }

        append_translated_child_box(result_box, radicand_box, radicand_start_x, 0.0f);

        // Vẽ nét móc trái, nét xiên lên đỉnh căn và thanh ngang phủ trên biểu thức
        append_vector_line_segment(
            result_box,
            radical_start_x,
            mid_hook_y - (font_size * 0.08f),
            radical_start_x + (hook_width * 0.22f),
            mid_hook_y,
            rule_thickness
        );
        append_vector_line_segment(
            result_box,
            radical_start_x + (hook_width * 0.22f),
            mid_hook_y,
            valley_x,
            bottom_y,
            rule_thickness * 1.25f
        );
        append_vector_line_segment(
            result_box,
            valley_x,
            bottom_y,
            apex_x,
            overbar_y,
            rule_thickness
        );
        append_vector_line_segment(
            result_box,
            apex_x,
            overbar_y,
            total_width,
            overbar_y,
            rule_thickness
        );

        result_box.width_in_points = total_width;
        result_box.ascent_in_points = final_ascent;
        result_box.descent_in_points = radicand_box.descent_in_points;
        return result_box;
    }

    MathBoxLayout layout_nary_operator_node(
        const ParsedOmmlNode& nary_node,
        const MathLayoutEnvironment& environment
    ) {
        const std::string operator_symbol = nary_node.primary_symbol.empty()
            ? std::string("\xE2\x88\xAB")
            : nary_node.primary_symbol;

        const float operator_scale = environment.is_display_math_mode
            ? environment.constants.nary_display_scale
            : environment.constants.nary_inline_scale;
        const float operator_font_size = environment.base_font_size_in_points * operator_scale;

        const MathBoxLayout raw_operator_box = measure_styled_math_text(
            operator_symbol,
            environment.fallback_font_family,
            operator_font_size,
            false,
            false,
            environment.default_text_color,
            environment
        );

        // Căn giữa ký hiệu toán tử quanh trục toán học
        const float math_axis = environment.base_font_size_in_points * environment.constants.math_axis_ratio;
        const float operator_visual_center =
            (raw_operator_box.ascent_in_points - raw_operator_box.descent_in_points) * 0.5f;
        const float operator_shift_y = math_axis - operator_visual_center;
        const float operator_top_y = operator_shift_y + raw_operator_box.ascent_in_points;
        const float operator_bottom_y = operator_shift_y - raw_operator_box.descent_in_points;

        const MathLayoutEnvironment limit_environment =
            make_child_environment(environment, environment.constants.script_scale_primary);

        const bool has_lower_limit =
            (!nary_node.hide_first_auxiliary) &&
            (nary_node.children.size() >= 2) &&
            (!nary_node.children[1].children.empty() || !nary_node.children[1].text_content.empty());
        const bool has_upper_limit =
            (!nary_node.hide_second_auxiliary) &&
            (nary_node.children.size() >= 3) &&
            (!nary_node.children[2].children.empty() || !nary_node.children[2].text_content.empty());

        const MathBoxLayout lower_limit_box = has_lower_limit
            ? layout_omml_node(nary_node.children[1], limit_environment)
            : MathBoxLayout{};
        const MathBoxLayout upper_limit_box = has_upper_limit
            ? layout_omml_node(nary_node.children[2], limit_environment)
            : MathBoxLayout{};
        const MathBoxLayout operand_box = !nary_node.children.empty()
            ? layout_omml_node(nary_node.children[0], environment)
            : MathBoxLayout{};

        const float font_size = environment.base_font_size_in_points;
        const float limit_gap = font_size * 0.12f;
        const float operand_gap = font_size * 0.20f;

        MathBoxLayout result_box;
        float operator_cluster_width = raw_operator_box.width_in_points;
        float cluster_ascent = operator_top_y;
        float cluster_descent = std::max(0.0f, -operator_bottom_y);

        const bool place_limits_above_below =
            (nary_node.layout_variant == "undOvr") &&
            (environment.is_display_math_mode || operator_symbol != "\xE2\x88\xAB");

        if (place_limits_above_below) {
            operator_cluster_width = std::max({
                raw_operator_box.width_in_points,
                lower_limit_box.width_in_points,
                upper_limit_box.width_in_points
            });

            append_translated_child_box(
                result_box,
                raw_operator_box,
                (operator_cluster_width - raw_operator_box.width_in_points) * 0.5f,
                operator_shift_y
            );

            if (has_upper_limit) {
                const float upper_baseline_y = operator_top_y + limit_gap + upper_limit_box.descent_in_points;
                append_translated_child_box(
                    result_box,
                    upper_limit_box,
                    (operator_cluster_width - upper_limit_box.width_in_points) * 0.5f,
                    upper_baseline_y
                );
                cluster_ascent = std::max(cluster_ascent, upper_baseline_y + upper_limit_box.ascent_in_points);
            }

            if (has_lower_limit) {
                const float lower_baseline_y = operator_bottom_y - limit_gap - lower_limit_box.ascent_in_points;
                append_translated_child_box(
                    result_box,
                    lower_limit_box,
                    (operator_cluster_width - lower_limit_box.width_in_points) * 0.5f,
                    lower_baseline_y
                );
                cluster_descent = std::max(cluster_descent, lower_limit_box.descent_in_points - lower_baseline_y);
            }
        } else {
            append_translated_child_box(result_box, raw_operator_box, 0.0f, operator_shift_y);
            const float side_limit_width = std::max(lower_limit_box.width_in_points, upper_limit_box.width_in_points);
            operator_cluster_width = raw_operator_box.width_in_points + side_limit_width;

            if (has_upper_limit) {
                const float upper_baseline_y = operator_top_y - (0.35f * font_size) + upper_limit_box.descent_in_points;
                append_translated_child_box(
                    result_box,
                    upper_limit_box,
                    raw_operator_box.width_in_points,
                    upper_baseline_y
                );
                cluster_ascent = std::max(cluster_ascent, upper_baseline_y + upper_limit_box.ascent_in_points);
            }

            if (has_lower_limit) {
                const float lower_baseline_y = operator_bottom_y + (0.20f * font_size) - lower_limit_box.ascent_in_points;
                append_translated_child_box(
                    result_box,
                    lower_limit_box,
                    raw_operator_box.width_in_points * 0.85f,
                    lower_baseline_y
                );
                cluster_descent = std::max(cluster_descent, lower_limit_box.descent_in_points - lower_baseline_y);
            }
        }

        const float operand_start_x = operator_cluster_width + operand_gap;
        append_translated_child_box(result_box, operand_box, operand_start_x, 0.0f);

        result_box.width_in_points = operand_start_x + operand_box.width_in_points;
        result_box.ascent_in_points = std::max(cluster_ascent, operand_box.ascent_in_points);
        result_box.descent_in_points = std::max(cluster_descent, operand_box.descent_in_points);
        return result_box;
    }

    MathBoxLayout build_stretchable_delimiter_box(
        const std::string& delimiter_symbol,
        float bottom_y,
        float top_y,
        bool is_closing_delimiter,
        bool allow_grow,
        const MathLayoutEnvironment& environment
    ) {
        MathBoxLayout delimiter_box;
        if (delimiter_symbol.empty()) {
            return delimiter_box;
        }

        const float font_size = environment.base_font_size_in_points;
        const float span_height = top_y - bottom_y;

        // Nếu chiều cao xấp xỉ một dòng bình thường thì dùng thẳng glyph thật của phông
        if (!allow_grow ||
            span_height <= font_size * environment.constants.delimited_subformula_min_height_ratio) {
            return measure_styled_math_text(
                delimiter_symbol,
                environment.fallback_font_family,
                font_size,
                false,
                false,
                environment.default_text_color,
                environment
            );
        }

        const float rule_thickness = std::max(0.55f, font_size * 0.055f);
        const float bracket_width = std::max(4.5f, std::min(10.0f, span_height * 0.16f));
        const float tip_depth = bracket_width * 0.65f;
        const float mid_y = (bottom_y + top_y) * 0.5f;

        if (delimiter_symbol == "|") {
            const float line_x = bracket_width * 0.45f;
            append_vector_line_segment(delimiter_box, line_x, bottom_y, line_x, top_y, rule_thickness);
            delimiter_box.width_in_points = bracket_width * 0.9f;
        } else if (delimiter_symbol == "\xE2\x80\x96" || delimiter_symbol == "||") {
            const float first_x = bracket_width * 0.30f;
            const float second_x = bracket_width * 0.70f;
            append_vector_line_segment(delimiter_box, first_x, bottom_y, first_x, top_y, rule_thickness);
            append_vector_line_segment(delimiter_box, second_x, bottom_y, second_x, top_y, rule_thickness);
            delimiter_box.width_in_points = bracket_width;
        } else if (delimiter_symbol == "[" || delimiter_symbol == "]") {
            const float spine_x = is_closing_delimiter ? (bracket_width * 0.75f) : (bracket_width * 0.25f);
            const float tip_x = is_closing_delimiter ? (bracket_width * 0.20f) : (bracket_width * 0.80f);
            append_vector_line_segment(delimiter_box, spine_x, bottom_y, spine_x, top_y, rule_thickness);
            append_vector_line_segment(delimiter_box, spine_x, top_y, tip_x, top_y, rule_thickness);
            append_vector_line_segment(delimiter_box, spine_x, bottom_y, tip_x, bottom_y, rule_thickness);
            delimiter_box.width_in_points = bracket_width;
        } else if (delimiter_symbol == "{" || delimiter_symbol == "}") {
            const float spine_x = bracket_width * 0.50f;
            const float outer_tip_x = is_closing_delimiter ? (bracket_width * 0.15f) : (bracket_width * 0.85f);
            const float middle_cusp_x = is_closing_delimiter ? (bracket_width * 0.90f) : (bracket_width * 0.10f);
            const float cusp_half_height = std::min(5.0f, span_height * 0.10f);

            append_vector_line_segment(delimiter_box, outer_tip_x, top_y, spine_x, top_y - tip_depth, rule_thickness);
            append_vector_line_segment(delimiter_box, spine_x, top_y - tip_depth, spine_x, mid_y + cusp_half_height, rule_thickness);
            append_vector_line_segment(delimiter_box, spine_x, mid_y + cusp_half_height, middle_cusp_x, mid_y, rule_thickness);
            append_vector_line_segment(delimiter_box, middle_cusp_x, mid_y, spine_x, mid_y - cusp_half_height, rule_thickness);
            append_vector_line_segment(delimiter_box, spine_x, mid_y - cusp_half_height, spine_x, bottom_y + tip_depth, rule_thickness);
            append_vector_line_segment(delimiter_box, spine_x, bottom_y + tip_depth, outer_tip_x, bottom_y, rule_thickness);
            delimiter_box.width_in_points = bracket_width;
        } else if (delimiter_symbol == "\xE2\x9F\xA8" || delimiter_symbol == "\xE2\x9F\xA9" ||
                   delimiter_symbol == "<" || delimiter_symbol == ">") {
            const float apex_x = is_closing_delimiter ? (bracket_width * 0.85f) : (bracket_width * 0.15f);
            const float edge_x = is_closing_delimiter ? (bracket_width * 0.15f) : (bracket_width * 0.85f);
            append_vector_line_segment(delimiter_box, edge_x, top_y, apex_x, mid_y, rule_thickness);
            append_vector_line_segment(delimiter_box, apex_x, mid_y, edge_x, bottom_y, rule_thickness);
            delimiter_box.width_in_points = bracket_width;
        } else {
            // Ngoặc đơn co giãn đa đoạn mượt cho '(' và ')'
            const float edge_x = is_closing_delimiter ? (bracket_width * 0.20f) : (bracket_width * 0.80f);
            const float outer_arc_x = is_closing_delimiter ? (bracket_width * 0.82f) : (bracket_width * 0.18f);
            const float upper_knee_y = top_y - std::min(10.0f, span_height * 0.22f);
            const float lower_knee_y = bottom_y + std::min(10.0f, span_height * 0.22f);

            append_vector_line_segment(delimiter_box, edge_x, top_y, outer_arc_x, upper_knee_y, rule_thickness);
            append_vector_line_segment(delimiter_box, outer_arc_x, upper_knee_y, outer_arc_x, lower_knee_y, rule_thickness);
            append_vector_line_segment(delimiter_box, outer_arc_x, lower_knee_y, edge_x, bottom_y, rule_thickness);
            delimiter_box.width_in_points = bracket_width;
        }

        delimiter_box.ascent_in_points = std::max(0.0f, top_y);
        delimiter_box.descent_in_points = std::max(0.0f, -bottom_y);
        return delimiter_box;
    }

    MathBoxLayout layout_delimiter_node(
        const ParsedOmmlNode& delimiter_node,
        const MathLayoutEnvironment& environment
    ) {
        std::vector<MathBoxLayout> item_boxes;
        item_boxes.reserve(delimiter_node.children.size());

        float content_ascent = delimiter_node.children.empty()
            ? (environment.base_font_size_in_points * 0.75f)
            : 0.0f;
        float content_descent = delimiter_node.children.empty()
            ? (environment.base_font_size_in_points * 0.22f)
            : 0.0f;

        for (const ParsedOmmlNode& child_node : delimiter_node.children) {
            MathBoxLayout item_box = layout_omml_node(child_node, environment);
            content_ascent = std::max(content_ascent, item_box.ascent_in_points);
            content_descent = std::max(content_descent, item_box.descent_in_points);
            item_boxes.push_back(std::move(item_box));
        }

        const bool allow_grow = (delimiter_node.layout_variant.rfind("nogrow:", 0) != 0);
        const bool is_centered_shape = (delimiter_node.layout_variant.find(":match") == std::string::npos);

        const float overhang = environment.base_font_size_in_points * environment.constants.delimiter_overhang_ratio;
        float top_y = content_ascent + overhang;
        float bottom_y = -(content_descent + overhang);

        if (is_centered_shape) {
            const float math_axis = environment.base_font_size_in_points * environment.constants.math_axis_ratio;
            const float half_span = std::max(top_y - math_axis, math_axis - bottom_y);
            top_y = math_axis + half_span;
            bottom_y = math_axis - half_span;
        }

        const MathBoxLayout left_bracket = build_stretchable_delimiter_box(
            delimiter_node.primary_symbol,
            bottom_y,
            top_y,
            false,
            allow_grow,
            environment
        );
        const MathBoxLayout right_bracket = build_stretchable_delimiter_box(
            delimiter_node.secondary_symbol,
            bottom_y,
            top_y,
            true,
            allow_grow,
            environment
        );
        const MathBoxLayout separator_box = (item_boxes.size() > 1 && !delimiter_node.tertiary_symbol.empty())
            ? build_stretchable_delimiter_box(
                delimiter_node.tertiary_symbol,
                bottom_y,
                top_y,
                false,
                allow_grow,
                environment
            )
            : MathBoxLayout{};

        MathBoxLayout result_box;
        float running_x = 0.0f;
        append_translated_child_box(result_box, left_bracket, running_x, 0.0f);
        running_x += left_bracket.width_in_points;

        for (std::size_t item_index = 0; item_index < item_boxes.size(); ++item_index) {
            if (item_index > 0 && separator_box.width_in_points > 0.0f) {
                append_translated_child_box(result_box, separator_box, running_x, 0.0f);
                running_x += separator_box.width_in_points;
            }
            append_translated_child_box(result_box, item_boxes[item_index], running_x, 0.0f);
            running_x += item_boxes[item_index].width_in_points;
        }

        append_translated_child_box(result_box, right_bracket, running_x, 0.0f);
        running_x += right_bracket.width_in_points;

        result_box.width_in_points = running_x;
        result_box.ascent_in_points = std::max({
            content_ascent,
            left_bracket.ascent_in_points,
            right_bracket.ascent_in_points
        });
        result_box.descent_in_points = std::max({
            content_descent,
            left_bracket.descent_in_points,
            right_bracket.descent_in_points
        });
        return result_box;
    }

    MathBoxLayout layout_matrix_node(
        const ParsedOmmlNode& matrix_node,
        const MathLayoutEnvironment& environment
    ) {
        if (matrix_node.matrix_rows.empty()) {
            return {};
        }

        std::size_t maximum_column_count = 0;
        for (const std::vector<ParsedOmmlNode>& row_cells : matrix_node.matrix_rows) {
            maximum_column_count = std::max(maximum_column_count, row_cells.size());
        }
        if (maximum_column_count == 0) {
            return {};
        }

        const std::size_t row_count = matrix_node.matrix_rows.size();
        std::vector<std::vector<MathBoxLayout>> cell_boxes(
            row_count,
            std::vector<MathBoxLayout>(maximum_column_count)
        );
        std::vector<float> column_widths(maximum_column_count, 0.0f);
        std::vector<float> row_ascents(row_count, environment.base_font_size_in_points * 0.70f);
        std::vector<float> row_descents(row_count, environment.base_font_size_in_points * 0.22f);

        for (std::size_t row_index = 0; row_index < row_count; ++row_index) {
            for (std::size_t column_index = 0; column_index < matrix_node.matrix_rows[row_index].size(); ++column_index) {
                MathBoxLayout measured_cell =
                    layout_omml_node(matrix_node.matrix_rows[row_index][column_index], environment);
                column_widths[column_index] = std::max(column_widths[column_index], measured_cell.width_in_points);
                row_ascents[row_index] = std::max(row_ascents[row_index], measured_cell.ascent_in_points);
                row_descents[row_index] = std::max(row_descents[row_index], measured_cell.descent_in_points);
                cell_boxes[row_index][column_index] = std::move(measured_cell);
            }
        }

        const float font_size = environment.base_font_size_in_points;
        const float column_gap = font_size * environment.constants.matrix_column_gap_ratio;
        const float row_gap = font_size * environment.constants.matrix_row_gap_ratio;

        float total_matrix_width = 0.0f;
        for (std::size_t column_index = 0; column_index < maximum_column_count; ++column_index) {
            if (column_index > 0) {
                total_matrix_width += column_gap;
            }
            total_matrix_width += column_widths[column_index];
        }

        float total_matrix_height = 0.0f;
        for (std::size_t row_index = 0; row_index < row_count; ++row_index) {
            if (row_index > 0) {
                total_matrix_height += row_gap;
            }
            total_matrix_height += row_ascents[row_index] + row_descents[row_index];
        }

        const float math_axis = font_size * environment.constants.math_axis_ratio;
        const float top_edge_y = math_axis + (total_matrix_height * 0.5f);
        MathBoxLayout result_box;
        float current_row_top_y = top_edge_y;

        for (std::size_t row_index = 0; row_index < row_count; ++row_index) {
            const float row_baseline_y = current_row_top_y - row_ascents[row_index];
            float current_column_left_x = 0.0f;

            for (std::size_t column_index = 0; column_index < maximum_column_count; ++column_index) {
                const MathBoxLayout& cell_box = cell_boxes[row_index][column_index];
                const char column_align_code =
                    (column_index < matrix_node.tertiary_symbol.size())
                        ? matrix_node.tertiary_symbol[column_index]
                        : 'C';
                float cell_offset_x =
                    current_column_left_x + ((column_widths[column_index] - cell_box.width_in_points) * 0.5f);
                if (column_align_code == 'L') {
                    cell_offset_x = current_column_left_x;
                } else if (column_align_code == 'R') {
                    cell_offset_x = current_column_left_x + (column_widths[column_index] - cell_box.width_in_points);
                }
                append_translated_child_box(result_box, cell_box, cell_offset_x, row_baseline_y);
                current_column_left_x += column_widths[column_index] + column_gap;
            }

            current_row_top_y -= (row_ascents[row_index] + row_descents[row_index] + row_gap);
        }

        result_box.width_in_points = total_matrix_width;
        result_box.ascent_in_points = std::max(0.0f, top_edge_y);
        result_box.descent_in_points = std::max(0.0f, total_matrix_height - top_edge_y);
        return result_box;
    }

    MathBoxLayout layout_accent_or_bar_node(
        const ParsedOmmlNode& node,
        const MathLayoutEnvironment& environment
    ) {
        if (node.children.empty()) {
            return {};
        }

        const MathBoxLayout base_box = layout_omml_node(node.children[0], environment);
        const float font_size = environment.base_font_size_in_points;
        const float rule_thickness = std::max(0.45f, font_size * 0.055f);
        const float gap = font_size * environment.constants.accent_gap_ratio;

        MathBoxLayout result_box;
        append_translated_child_box(result_box, base_box, 0.0f, 0.0f);
        result_box.width_in_points = base_box.width_in_points;
        result_box.ascent_in_points = base_box.ascent_in_points;
        result_box.descent_in_points = base_box.descent_in_points;

        if (node.category == ParsedOmmlCategory::Bar) {
            if (node.layout_variant == "bot") {
                const float bar_y = -(base_box.descent_in_points + gap);
                append_vector_line_segment(result_box, 0.0f, bar_y, base_box.width_in_points, bar_y, rule_thickness);
                result_box.descent_in_points = base_box.descent_in_points + gap + rule_thickness;
            } else {
                const float bar_y = base_box.ascent_in_points + gap;
                append_vector_line_segment(result_box, 0.0f, bar_y, base_box.width_in_points, bar_y, rule_thickness);
                result_box.ascent_in_points = base_box.ascent_in_points + gap + rule_thickness;
            }
            return result_box;
        }

        // Dấu mũ / vector / gạch trên đầu biểu thức (<m:acc>)
        const float accent_y = base_box.ascent_in_points + gap;
        const float center_x = base_box.width_in_points * 0.5f;
        const float half_span = std::max(2.5f, base_box.width_in_points * 0.45f);

        if (node.primary_symbol == "\xE2\x83\x97" || node.primary_symbol == "\xE2\x86\x92") {
            // Mũi tên vector sang phải
            const float arrow_y = accent_y + (font_size * 0.08f);
            append_vector_line_segment(result_box, center_x - half_span, arrow_y, center_x + half_span, arrow_y, rule_thickness);
            append_vector_line_segment(
                result_box,
                center_x + half_span - (font_size * 0.14f),
                arrow_y + (font_size * 0.10f),
                center_x + half_span,
                arrow_y,
                rule_thickness
            );
            append_vector_line_segment(
                result_box,
                center_x + half_span - (font_size * 0.14f),
                arrow_y - (font_size * 0.10f),
                center_x + half_span,
                arrow_y,
                rule_thickness
            );
            result_box.ascent_in_points = arrow_y + (font_size * 0.14f);
        } else if (node.primary_symbol == "\xCC\x82" || node.primary_symbol == "^") {
            // Dấu mũ ^
            const float hat_peak_y = accent_y + (font_size * 0.16f);
            append_vector_line_segment(result_box, center_x - half_span, accent_y, center_x, hat_peak_y, rule_thickness);
            append_vector_line_segment(result_box, center_x, hat_peak_y, center_x + half_span, accent_y, rule_thickness);
            result_box.ascent_in_points = hat_peak_y + rule_thickness;
        } else {
            // Gạch ngang / dấu mũ tổng quát
            append_vector_line_segment(result_box, center_x - half_span, accent_y, center_x + half_span, accent_y, rule_thickness);
            result_box.ascent_in_points = accent_y + rule_thickness;
        }
        return result_box;
    }

    MathBoxLayout layout_function_or_limit_node(
        const ParsedOmmlNode& node,
        const MathLayoutEnvironment& environment
    ) {
        if (node.children.size() < 2) {
            return layout_sequence_node(node, environment);
        }

        if (node.category == ParsedOmmlCategory::FunctionApplication) {
            const MathBoxLayout function_name_box = layout_omml_node(node.children[0], environment);
            const MathBoxLayout argument_box = layout_omml_node(node.children[1], environment);
            const float gap = environment.base_font_size_in_points * environment.constants.function_argument_gap_ratio;

            MathBoxLayout result_box;
            append_translated_child_box(result_box, function_name_box, 0.0f, 0.0f);
            append_translated_child_box(result_box, argument_box, function_name_box.width_in_points + gap, 0.0f);
            result_box.width_in_points = function_name_box.width_in_points + gap + argument_box.width_in_points;
            result_box.ascent_in_points = std::max(function_name_box.ascent_in_points, argument_box.ascent_in_points);
            result_box.descent_in_points = std::max(function_name_box.descent_in_points, argument_box.descent_in_points);
            return result_box;
        }

        const MathBoxLayout base_box = layout_omml_node(node.children[0], environment);
        const MathLayoutEnvironment limit_environment =
            make_child_environment(environment, environment.constants.script_scale_primary);
        const MathBoxLayout limit_box = layout_omml_node(node.children[1], limit_environment);

        const float total_width = std::max(base_box.width_in_points, limit_box.width_in_points);
        const float gap = environment.base_font_size_in_points * 0.10f;

        MathBoxLayout result_box;
        append_translated_child_box(
            result_box,
            base_box,
            (total_width - base_box.width_in_points) * 0.5f,
            0.0f
        );

        if (node.category == ParsedOmmlCategory::LowerLimit) {
            const float limit_baseline_y = -(base_box.descent_in_points + gap + limit_box.ascent_in_points);
            append_translated_child_box(
                result_box,
                limit_box,
                (total_width - limit_box.width_in_points) * 0.5f,
                limit_baseline_y
            );
            result_box.width_in_points = total_width;
            result_box.ascent_in_points = base_box.ascent_in_points;
            result_box.descent_in_points = limit_box.descent_in_points - limit_baseline_y;
        } else {
            const float limit_baseline_y = base_box.ascent_in_points + gap + limit_box.descent_in_points;
            append_translated_child_box(
                result_box,
                limit_box,
                (total_width - limit_box.width_in_points) * 0.5f,
                limit_baseline_y
            );
            result_box.width_in_points = total_width;
            result_box.ascent_in_points = limit_baseline_y + limit_box.ascent_in_points;
            result_box.descent_in_points = base_box.descent_in_points;
        }
        return result_box;
    }

    MathBoxLayout layout_omml_node(
        const ParsedOmmlNode& node,
        const MathLayoutEnvironment& environment
    ) {
        switch (node.category) {
            case ParsedOmmlCategory::Run:
                {
                const float run_font_size =
                    (environment.nesting_depth == 0 && node.font_size_in_points > 0.0f)
                        ? node.font_size_in_points
                        : environment.base_font_size_in_points;
                return measure_styled_math_text(
                    node.text_content,
                    node.font_family,
                    run_font_size,
                    node.is_bold,
                    node.is_italic,
                    node.text_color,
                    environment
                );
                }
            case ParsedOmmlCategory::Sequence:
                return layout_sequence_node(node, environment);
            case ParsedOmmlCategory::Fraction:
                return layout_fraction_node(node, environment);
            case ParsedOmmlCategory::Superscript:
            case ParsedOmmlCategory::Subscript:
            case ParsedOmmlCategory::SubSuperscript:
            case ParsedOmmlCategory::PreSubSuperscript:
                return layout_script_attachment_node(node, environment);
            case ParsedOmmlCategory::Radical:
                return layout_radical_node(node, environment);
            case ParsedOmmlCategory::NaryOperator:
                return layout_nary_operator_node(node, environment);
            case ParsedOmmlCategory::Delimiter:
                return layout_delimiter_node(node, environment);
            case ParsedOmmlCategory::Matrix:
                return layout_matrix_node(node, environment);
            case ParsedOmmlCategory::Accent:
            case ParsedOmmlCategory::Bar:
                return layout_accent_or_bar_node(node, environment);
            case ParsedOmmlCategory::FunctionApplication:
            case ParsedOmmlCategory::LowerLimit:
            case ParsedOmmlCategory::UpperLimit:
                return layout_function_or_limit_node(node, environment);
        }
        return layout_sequence_node(node, environment);
    }

    // =========================================================================
    // TUẦN TỰ HÓA TỌA ĐỘ PHẲNG ĐỂ TRUYỀN QUA PHÂN TRANG ĐẾN EMITTER
    // =========================================================================

    void append_length_prefixed_field(const std::string& field_value, std::string& target_stream) {
        target_stream += std::to_string(field_value.size());
        target_stream.push_back(':');
        target_stream += field_value;
        target_stream.push_back(';');
    }

    std::string serialize_rendered_math_box(const MathBoxLayout& box_layout) {
        std::string output_stream;
        output_stream += "M1|";
        output_stream += std::to_string(box_layout.text_glyphs.size());
        output_stream.push_back('|');
        for (const PositionedMathTextGlyph& glyph : box_layout.text_glyphs) {
            append_length_prefixed_field(glyph.text_content, output_stream);
            append_length_prefixed_field(glyph.font_family, output_stream);
            append_length_prefixed_field(glyph.font_file_path, output_stream);
            append_length_prefixed_field(std::to_string(glyph.font_size_in_points), output_stream);
            output_stream += (glyph.is_bold ? "1|" : "0|");
            output_stream += (glyph.is_italic ? "1|" : "0|");
            append_length_prefixed_field(glyph.text_color, output_stream);
            append_length_prefixed_field(std::to_string(glyph.relative_coordinate_x), output_stream);
            append_length_prefixed_field(std::to_string(glyph.relative_baseline_y), output_stream);
            append_length_prefixed_field(std::to_string(glyph.width_in_points), output_stream);
            append_length_prefixed_field(std::to_string(glyph.height_in_points), output_stream);
            output_stream += (glyph.is_layout_valid ? "1|" : "0|");
        }

        output_stream += std::to_string(box_layout.vector_lines.size());
        output_stream.push_back('|');
        for (const PositionedMathVectorLine& vector_line : box_layout.vector_lines) {
            append_length_prefixed_field(std::to_string(vector_line.start_relative_x), output_stream);
            append_length_prefixed_field(std::to_string(vector_line.start_relative_y), output_stream);
            append_length_prefixed_field(std::to_string(vector_line.end_relative_x), output_stream);
            append_length_prefixed_field(std::to_string(vector_line.end_relative_y), output_stream);
            append_length_prefixed_field(std::to_string(vector_line.thickness_in_points), output_stream);
        }
        return output_stream;
    }

    float parse_float_or_zero(const std::string& numeric_text) {
        try {
            return std::stof(numeric_text);
        } catch (...) {
            return 0.0f;
        }
    }

    void scale_math_box_uniformly(MathBoxLayout& target_box, float scale_factor) {
        if (scale_factor <= 0.0f || std::abs(scale_factor - 1.0f) <= 1e-4f) {
            return;
        }

        target_box.width_in_points *= scale_factor;
        target_box.ascent_in_points *= scale_factor;
        target_box.descent_in_points *= scale_factor;

        for (PositionedMathTextGlyph& glyph : target_box.text_glyphs) {
            glyph.font_size_in_points *= scale_factor;
            glyph.relative_coordinate_x *= scale_factor;
            glyph.relative_baseline_y *= scale_factor;
            glyph.width_in_points *= scale_factor;
            glyph.height_in_points *= scale_factor;
        }

        for (PositionedMathVectorLine& vector_line : target_box.vector_lines) {
            vector_line.start_relative_x *= scale_factor;
            vector_line.start_relative_y *= scale_factor;
            vector_line.end_relative_x *= scale_factor;
            vector_line.end_relative_y *= scale_factor;
            vector_line.thickness_in_points =
                std::max(0.25f, vector_line.thickness_in_points * scale_factor);
        }
    }

    bool is_breakable_top_level_operator_node(const ParsedOmmlNode& node) {
        return node.category == ParsedOmmlCategory::Run &&
               is_relational_or_binary_operator_text(node.text_content);
    }

    std::vector<std::vector<ParsedOmmlNode>> split_sequence_children_into_operator_chunks(
        const std::vector<ParsedOmmlNode>& sequence_children
    ) {
        std::vector<std::vector<ParsedOmmlNode>> chunks;
        if (sequence_children.empty()) {
            return chunks;
        }

        std::vector<ParsedOmmlNode> current_chunk;
        for (std::size_t index = 0; index < sequence_children.size(); ++index) {
            const ParsedOmmlNode& current_node = sequence_children[index];
            const bool is_break_candidate =
                index > 0 &&
                is_breakable_top_level_operator_node(current_node) &&
                !is_breakable_top_level_operator_node(sequence_children[index - 1]);

            if (is_break_candidate && !current_chunk.empty()) {
                chunks.push_back(std::move(current_chunk));
                current_chunk.clear();
            }
            current_chunk.push_back(current_node);
        }

        if (!current_chunk.empty()) {
            chunks.push_back(std::move(current_chunk));
        }
        return chunks;
    }

} // namespace

ConstrainedMathMeasurementResult MathLayoutEngine::measure_and_serialize_constrained_math_box(
    const std::string& serialized_syntax_ast,
    const std::string& fallback_font_family,
    float base_font_size_in_points,
    const std::string& default_text_color,
    bool is_display_math_mode,
    float maximum_available_width_in_points,
    bool enforce_strict_width_constraint,
    IFontMetricsProvider& font_metrics_provider,
    MissingFontPolicy missing_font_policy,
    LayoutMeasurer::MeasurementDiagnosticTracker& diagnostic_tracker
) {
    ConstrainedMathMeasurementResult constrained_result;

    ParsedOmmlNode root_node;
    std::size_t cursor_position = 0;
    if (serialized_syntax_ast.empty() ||
        !deserialize_omml_node_recursive(serialized_syntax_ast, cursor_position, root_node)) {
        diagnostic_tracker.record_always(
            DiagnosticSeverityLevel::Error,
            "MathLayoutEngine",
            "The serialized OMML expression tree is invalid or truncated."
        );
        MathBoxMeasurementResult fallback_segment;
        fallback_segment.is_layout_valid = false;
        fallback_segment.width_in_points = 12.0f;
        fallback_segment.ascent_in_points = 10.0f;
        fallback_segment.descent_in_points = 3.0f;
        constrained_result.is_layout_valid = false;
        constrained_result.line_segments.push_back(std::move(fallback_segment));
        return constrained_result;
    }

    const float effective_base_size = (base_font_size_in_points > 0.0f) ? base_font_size_in_points : 12.0f;
    const FontVerticalMetrics primary_math_metrics = font_metrics_provider.get_font_vertical_metrics(
        fallback_font_family,
        effective_base_size,
        false,
        false,
        missing_font_policy
    );
    const OpenTypeMathTableRatios math_table_ratios =
        load_opentype_math_ratios_for_font_file(primary_math_metrics.resolved_font_file_path);

    MathLayoutEnvironment environment{
        fallback_font_family,
        effective_base_size,
        default_text_color,
        is_display_math_mode,
        0,
        math_table_ratios,
        font_metrics_provider,
        missing_font_policy,
        diagnostic_tracker
    };

    MathBoxLayout full_natural_box = layout_omml_node(root_node, environment);
    const bool has_width_limit = maximum_available_width_in_points > 0.0f;
    const bool exceeds_width_limit =
        has_width_limit &&
        full_natural_box.width_in_points > maximum_available_width_in_points + 0.01f;

    if (!exceeds_width_limit || !enforce_strict_width_constraint) {
        MathBoxMeasurementResult single_segment;
        single_segment.width_in_points = full_natural_box.width_in_points;
        single_segment.ascent_in_points = full_natural_box.ascent_in_points;
        single_segment.descent_in_points = full_natural_box.descent_in_points;
        single_segment.is_layout_valid = full_natural_box.is_layout_valid;
        single_segment.serialized_rendered_layout = serialize_rendered_math_box(full_natural_box);
        constrained_result.is_layout_valid = full_natural_box.is_layout_valid;
        constrained_result.line_segments.push_back(std::move(single_segment));
        return constrained_result;
    }

    std::vector<MathBoxLayout> candidate_line_boxes;
    if (root_node.category == ParsedOmmlCategory::Sequence && root_node.children.size() > 1) {
        const std::vector<std::vector<ParsedOmmlNode>> operator_chunks =
            split_sequence_children_into_operator_chunks(root_node.children);

        if (operator_chunks.size() > 1) {
            ParsedOmmlNode active_sequence_node;
            active_sequence_node.category = ParsedOmmlCategory::Sequence;
            active_sequence_node.children = operator_chunks.front();
            MathBoxLayout active_line_box = layout_sequence_node(active_sequence_node, environment);

            for (std::size_t chunk_index = 1; chunk_index < operator_chunks.size(); ++chunk_index) {
                ParsedOmmlNode merged_sequence_node = active_sequence_node;
                merged_sequence_node.children.insert(
                    merged_sequence_node.children.end(),
                    operator_chunks[chunk_index].begin(),
                    operator_chunks[chunk_index].end()
                );

                MathBoxLayout merged_line_box = layout_sequence_node(merged_sequence_node, environment);
                if (merged_line_box.width_in_points <= maximum_available_width_in_points + 0.01f) {
                    active_sequence_node = std::move(merged_sequence_node);
                    active_line_box = std::move(merged_line_box);
                } else {
                    candidate_line_boxes.push_back(std::move(active_line_box));
                    active_sequence_node = ParsedOmmlNode{};
                    active_sequence_node.category = ParsedOmmlCategory::Sequence;
                    active_sequence_node.children = operator_chunks[chunk_index];
                    active_line_box = layout_sequence_node(active_sequence_node, environment);
                }
            }

            candidate_line_boxes.push_back(std::move(active_line_box));
        }
    }

    if (candidate_line_boxes.empty()) {
        candidate_line_boxes.push_back(std::move(full_natural_box));
    }

    if (candidate_line_boxes.size() > 1) {
        constrained_result.was_wrapped_across_lines = true;
    }

    const float safe_target_width = std::max(1.0f, maximum_available_width_in_points);
    float minimum_applied_scale = 1.0f;

    for (MathBoxLayout& line_box : candidate_line_boxes) {
        if (line_box.width_in_points > safe_target_width + 0.01f) {
            const float original_segment_width = line_box.width_in_points;
            const float scale_factor = std::max(0.05f, safe_target_width / original_segment_width);
            scale_math_box_uniformly(line_box, scale_factor);
            constrained_result.was_scaled_down_to_fit = true;
            minimum_applied_scale = std::min(minimum_applied_scale, scale_factor);

            diagnostic_tracker.record_once(
                "MATH_CELL_SCALE|" + std::to_string(static_cast<int>(original_segment_width)) +
                "|" + std::to_string(static_cast<int>(safe_target_width)),
                DiagnosticSeverityLevel::Warning,
                "MathLayoutEngine",
                "OMML math box width (" + std::to_string(original_segment_width) +
                " pt) exceeded constrained container width (" + std::to_string(safe_target_width) +
                " pt); uniformly scaled by " + std::to_string(scale_factor) + " to prevent column overflow."
            );
        }

        MathBoxMeasurementResult segment_result;
        segment_result.width_in_points = line_box.width_in_points;
        segment_result.ascent_in_points = line_box.ascent_in_points;
        segment_result.descent_in_points = line_box.descent_in_points;
        segment_result.is_layout_valid = line_box.is_layout_valid;
        segment_result.serialized_rendered_layout = serialize_rendered_math_box(line_box);
        if (!segment_result.is_layout_valid) {
            constrained_result.is_layout_valid = false;
        }
        constrained_result.line_segments.push_back(std::move(segment_result));
    }

    constrained_result.applied_scale_factor = minimum_applied_scale;
    return constrained_result;
}

MathBoxMeasurementResult MathLayoutEngine::measure_and_serialize_math_box(
    const std::string& serialized_syntax_ast,
    const std::string& fallback_font_family,
    float base_font_size_in_points,
    const std::string& default_text_color,
    bool is_display_math_mode,
    IFontMetricsProvider& font_metrics_provider,
    MissingFontPolicy missing_font_policy,
    LayoutMeasurer::MeasurementDiagnosticTracker& diagnostic_tracker
) {
    ConstrainedMathMeasurementResult result = measure_and_serialize_constrained_math_box(
        serialized_syntax_ast,
        fallback_font_family,
        base_font_size_in_points,
        default_text_color,
        is_display_math_mode,
        0.0f,
        false,
        font_metrics_provider,
        missing_font_policy,
        diagnostic_tracker
    );
    if (!result.line_segments.empty()) {
        return std::move(result.line_segments.front());
    }
    return MathBoxMeasurementResult{};
}

void MathLayoutEngine::emit_rendered_math_primitives(
    const MeasuredTextRunFragment& math_fragment,
    float origin_coordinate_x,
    float baseline_coordinate_y,
    ContentBlockOrigin block_origin,
    OutputPage& target_output_page
) {
    const std::string serialized_layout =
        math_fragment.extension_attributes.get_string_or("omml_rendered_layout", "");
    if (serialized_layout.empty()) {
        return;
    }

    std::size_t cursor_position = 0;
    if (!consume_literal_prefix(serialized_layout, cursor_position, "M1|")) {
        return;
    }

    long long glyph_count = 0;
    if (!parse_integer_until_delimiter(serialized_layout, cursor_position, '|', glyph_count) || glyph_count < 0) {
        return;
    }

    for (long long glyph_index = 0; glyph_index < glyph_count; ++glyph_index) {
        std::string text_content;
        std::string font_family;
        std::string font_file_path;
        std::string font_size_text;
        bool is_bold = false;
        bool is_italic = false;
        std::string text_color;
        std::string relative_x_text;
        std::string relative_y_text;
        std::string width_text;
        std::string height_text;
        bool is_glyph_valid = true;

        if (!parse_length_prefixed_string(serialized_layout, cursor_position, text_content) ||
            !parse_length_prefixed_string(serialized_layout, cursor_position, font_family) ||
            !parse_length_prefixed_string(serialized_layout, cursor_position, font_file_path) ||
            !parse_length_prefixed_string(serialized_layout, cursor_position, font_size_text) ||
            !parse_boolean_until_delimiter(serialized_layout, cursor_position, '|', is_bold) ||
            !parse_boolean_until_delimiter(serialized_layout, cursor_position, '|', is_italic) ||
            !parse_length_prefixed_string(serialized_layout, cursor_position, text_color) ||
            !parse_length_prefixed_string(serialized_layout, cursor_position, relative_x_text) ||
            !parse_length_prefixed_string(serialized_layout, cursor_position, relative_y_text) ||
            !parse_length_prefixed_string(serialized_layout, cursor_position, width_text) ||
            !parse_length_prefixed_string(serialized_layout, cursor_position, height_text) ||
            !parse_boolean_until_delimiter(serialized_layout, cursor_position, '|', is_glyph_valid)) {
            return;
        }

        OutputTextBlock text_block;
        text_block.text_content = std::move(text_content);
        text_block.font_family = std::move(font_family);
        text_block.font_file_path = std::move(font_file_path);
        text_block.font_size = parse_float_or_zero(font_size_text);
        text_block.is_bold = is_bold;
        text_block.is_italic = is_italic;
        text_block.is_underline = false;
        text_block.text_color = std::move(text_color);
        text_block.is_strikethrough = false;
        text_block.character_spacing_in_points = 0.0f;
        text_block.coordinate_x = origin_coordinate_x + parse_float_or_zero(relative_x_text);
        text_block.coordinate_y = baseline_coordinate_y + parse_float_or_zero(relative_y_text);
        text_block.layout_width_in_points = parse_float_or_zero(width_text);
        text_block.layout_height_in_points = parse_float_or_zero(height_text);
        text_block.block_origin = block_origin;
        text_block.is_layout_valid = is_glyph_valid;
        target_output_page.text_blocks.push_back(std::move(text_block));
    }

    long long line_count = 0;
    if (!parse_integer_until_delimiter(serialized_layout, cursor_position, '|', line_count) || line_count < 0) {
        return;
    }

    for (long long line_index = 0; line_index < line_count; ++line_index) {
        std::string start_x_text;
        std::string start_y_text;
        std::string end_x_text;
        std::string end_y_text;
        std::string thickness_text;

        if (!parse_length_prefixed_string(serialized_layout, cursor_position, start_x_text) ||
            !parse_length_prefixed_string(serialized_layout, cursor_position, start_y_text) ||
            !parse_length_prefixed_string(serialized_layout, cursor_position, end_x_text) ||
            !parse_length_prefixed_string(serialized_layout, cursor_position, end_y_text) ||
            !parse_length_prefixed_string(serialized_layout, cursor_position, thickness_text)) {
            return;
        }

        OutputLine output_line;
        output_line.start_coordinate_x = origin_coordinate_x + parse_float_or_zero(start_x_text);
        output_line.start_coordinate_y = baseline_coordinate_y + parse_float_or_zero(start_y_text);
        output_line.end_coordinate_x = origin_coordinate_x + parse_float_or_zero(end_x_text);
        output_line.end_coordinate_y = baseline_coordinate_y + parse_float_or_zero(end_y_text);
        output_line.line_thickness = parse_float_or_zero(thickness_text);
        target_output_page.line_blocks.push_back(output_line);
    }
}

} // namespace CoreLogic