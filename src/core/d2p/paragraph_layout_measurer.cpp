#include "core/d2p/LayoutMeasurer.h"
#include "core/d2p/MathLayoutEngine.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace CoreLogic {
namespace {

    std::size_t utf8_sequence_length(unsigned char lead_byte) {
        if (lead_byte < 0x80) return 1;
        if ((lead_byte & 0xE0) == 0xC0) return 2;
        if ((lead_byte & 0xF0) == 0xE0) return 3;
        if ((lead_byte & 0xF8) == 0xF0) return 4;
        return 1;
    }

    char32_t decode_utf8_codepoint(
        const std::string& input_text,
        std::size_t byte_index,
        std::size_t& output_sequence_length
    ) {
        const unsigned char lead_byte = static_cast<unsigned char>(input_text[byte_index]);
        output_sequence_length = utf8_sequence_length(lead_byte);
        if (byte_index + output_sequence_length > input_text.size()) {
            output_sequence_length = 1;
            return static_cast<char32_t>(lead_byte);
        }

        if (output_sequence_length == 1) {
            return static_cast<char32_t>(lead_byte);
        }
        if (output_sequence_length == 2) {
            return (static_cast<char32_t>(lead_byte & 0x1F) << 6) |
                   static_cast<char32_t>(static_cast<unsigned char>(input_text[byte_index + 1]) & 0x3F);
        }
        if (output_sequence_length == 3) {
            return (static_cast<char32_t>(lead_byte & 0x0F) << 12) |
                   (static_cast<char32_t>(static_cast<unsigned char>(input_text[byte_index + 1]) & 0x3F) << 6) |
                   static_cast<char32_t>(static_cast<unsigned char>(input_text[byte_index + 2]) & 0x3F);
        }
        return (static_cast<char32_t>(lead_byte & 0x07) << 18) |
               (static_cast<char32_t>(static_cast<unsigned char>(input_text[byte_index + 1]) & 0x3F) << 12) |
               (static_cast<char32_t>(static_cast<unsigned char>(input_text[byte_index + 2]) & 0x3F) << 6) |
               static_cast<char32_t>(static_cast<unsigned char>(input_text[byte_index + 3]) & 0x3F);
    }

    void append_utf8_codepoint(char32_t codepoint, std::string& target_string) {
        if (codepoint <= 0x7F) {
            target_string.push_back(static_cast<char>(codepoint));
        } else if (codepoint <= 0x7FF) {
            target_string.push_back(static_cast<char>(0xC0 | ((codepoint >> 6) & 0x1F)));
            target_string.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
        } else if (codepoint <= 0xFFFF) {
            target_string.push_back(static_cast<char>(0xE0 | ((codepoint >> 12) & 0x0F)));
            target_string.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
            target_string.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
        } else {
            target_string.push_back(static_cast<char>(0xF0 | ((codepoint >> 18) & 0x07)));
            target_string.push_back(static_cast<char>(0x80 | ((codepoint >> 12) & 0x3F)));
            target_string.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
            target_string.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
        }
    }

    std::size_t count_utf8_codepoints(const std::string& utf8_text) {
        std::size_t codepoint_count = 0;
        std::size_t byte_index = 0;
        while (byte_index < utf8_text.size()) {
            const std::size_t sequence_length =
                utf8_sequence_length(static_cast<unsigned char>(utf8_text[byte_index]));
            byte_index += std::min(sequence_length, utf8_text.size() - byte_index);
            ++codepoint_count;
        }
        return codepoint_count;
    }

    bool is_lowercase_unicode_letter(char32_t codepoint) {
        if (codepoint >= U'a' && codepoint <= U'z') return true;
        if ((codepoint >= 0x00E0 && codepoint <= 0x00F6) ||
            (codepoint >= 0x00F8 && codepoint <= 0x00FE) ||
            codepoint == 0x00FF) {
            return true;
        }
        if (codepoint >= 0x0100 && codepoint <= 0x012F) return (codepoint % 2 == 1);
        if (codepoint >= 0x0132 && codepoint <= 0x0137) return (codepoint % 2 == 1);
        if (codepoint >= 0x0139 && codepoint <= 0x0148) return (codepoint % 2 == 0);
        if (codepoint >= 0x014A && codepoint <= 0x0177) return (codepoint % 2 == 1);
        if (codepoint >= 0x0179 && codepoint <= 0x017E) return (codepoint % 2 == 0);
        if (codepoint == 0x01A1 || codepoint == 0x01B0) return true; // ơ, ư
        if (codepoint >= 0x1EA0 && codepoint <= 0x1EF9) return (codepoint % 2 == 1);
        return false;
    }

    char32_t convert_codepoint_to_uppercase(char32_t codepoint) {
        if (codepoint >= U'a' && codepoint <= U'z') return codepoint - 0x20;
        if ((codepoint >= 0x00E0 && codepoint <= 0x00F6) ||
            (codepoint >= 0x00F8 && codepoint <= 0x00FE)) {
            return codepoint - 0x20;
        }
        if (codepoint == 0x00FF) return 0x0178;
        if (codepoint >= 0x0100 && codepoint <= 0x012F && (codepoint % 2 == 1)) return codepoint - 1;
        if (codepoint >= 0x0132 && codepoint <= 0x0137 && (codepoint % 2 == 1)) return codepoint - 1;
        if (codepoint >= 0x0139 && codepoint <= 0x0148 && (codepoint % 2 == 0)) return codepoint - 1;
        if (codepoint >= 0x014A && codepoint <= 0x0177 && (codepoint % 2 == 1)) return codepoint - 1;
        if (codepoint >= 0x0179 && codepoint <= 0x017E && (codepoint % 2 == 0)) return codepoint - 1;
        if (codepoint == 0x01A1 || codepoint == 0x01B0) return codepoint - 1; // ơ -> Ơ, ư -> Ư
        if (codepoint >= 0x1EA0 && codepoint <= 0x1EF9 && (codepoint % 2 == 1)) return codepoint - 1;
        return codepoint;
    }

    std::string convert_utf8_to_uppercase(const std::string& input_text) {
        std::string output_text;
        output_text.reserve(input_text.size());
        std::size_t byte_index = 0;
        while (byte_index < input_text.size()) {
            std::size_t sequence_length = 1;
            const char32_t codepoint = decode_utf8_codepoint(input_text, byte_index, sequence_length);
            append_utf8_codepoint(convert_codepoint_to_uppercase(codepoint), output_text);
            byte_index += sequence_length;
        }
        return output_text;
    }

    bool is_complex_script_codepoint(char32_t codepoint) {
        if (codepoint >= 0x0590 && codepoint <= 0x05FF) return true;
        if (codepoint >= 0x0600 && codepoint <= 0x08FF) return true;
        if (codepoint >= 0x0900 && codepoint <= 0x097F) return true;
        if (codepoint >= 0x0E00 && codepoint <= 0x0E7F) return true;
        return false;
    }

    bool contains_complex_script_characters(const std::string& input_text) {
        std::size_t byte_index = 0;
        while (byte_index < input_text.size()) {
            std::size_t sequence_length = 1;
            const char32_t codepoint = decode_utf8_codepoint(input_text, byte_index, sequence_length);
            if (is_complex_script_codepoint(codepoint)) {
                return true;
            }
            byte_index += sequence_length;
        }
        return false;
    }

    bool is_opening_bracket_or_quote_codepoint(char32_t codepoint) {
        switch (codepoint) {
            case U'(':
            case U'[':
            case U'{':
            case 0x00AB: // «
            case 0x2039: // ‹
            case 0x201C: // “
            case 0x2018: // ‘
            case 0xFF08: // （
            case 0xFF3B: // ［
            case 0xFF5B: // ｛
            case 0x300C: // 「
            case 0x300E: // 『
            case 0x3010: // 【
            case 0x3014: // 〔
            case 0x3008: // 〈
            case 0x300A: // 《
                return true;
            default:
                return false;
        }
    }

    bool is_pure_opening_punctuation_token(const std::string& utf8_text) {
        if (utf8_text.empty()) {
            return false;
        }
        std::size_t byte_index = 0;
        while (byte_index < utf8_text.size()) {
            std::size_t sequence_length = 1;
            const char32_t codepoint = decode_utf8_codepoint(utf8_text, byte_index, sequence_length);
            if (!is_opening_bracket_or_quote_codepoint(codepoint)) {
                return false;
            }
            byte_index += std::min(sequence_length, utf8_text.size() - byte_index);
        }
        return true;
    }

    bool is_closing_or_trailing_punctuation_codepoint(char32_t codepoint) {
        switch (codepoint) {
            case U')':
            case U']':
            case U'}':
            case U'.':
            case U',':
            case U';':
            case U':':
            case U'!':
            case U'?':
            case U'%':
            case 0x00BB: // »
            case 0x203A: // ›
            case 0x201D: // ”
            case 0x2019: // ’
            case 0x2026: // …
            case 0x2030: // ‰
            case 0xFF09: // ）
            case 0xFF3D: // ］
            case 0xFF5D: // ｝
            case 0x300D: // 」
            case 0x300F: // 』
            case 0x3011: // 】
            case 0x3015: // 〕
            case 0x3009: // 〉
            case 0x300B: // 》
            case 0x3002: // 。
            case 0x3001: // 、
            case 0xFF0C: // ，
            case 0xFF1B: // ；
            case 0xFF1A: // ：
            case 0xFF01: // ！
            case 0xFF1F: // ？
                return true;
            default:
                return false;
        }
    }

    bool starts_with_closing_punctuation_token(const std::string& utf8_text) {
        if (utf8_text.empty()) {
            return false;
        }
        std::size_t sequence_length = 1;
        const char32_t first_codepoint = decode_utf8_codepoint(utf8_text, 0, sequence_length);
        return is_closing_or_trailing_punctuation_codepoint(first_codepoint);
    }

    enum class TokenKind {
        Word,
        Space,
        Tab,
        HardLineBreak
    };

    struct PreparedTextRunPiece {
        std::string text_content = "";
        std::string requested_font_family = "";
        float effective_font_size = 0.0f;
        float baseline_offset_y_in_points = 0.0f;
        bool is_bold = false;
        bool is_italic = false;
        bool is_underline = false;
        bool is_strikethrough = false;
        UnderlineStyle underline_style = UnderlineStyle::None;
        std::string text_color = "";
        std::string highlight_color = "";
        std::string shading_fill = "";
        float character_spacing_in_points = 0.0f;
        std::string language_tag = "";
        DynamicFieldType dynamic_field_type = DynamicFieldType::None;
        bool is_run_valid = true;
        std::string run_diagnostic_error_message = "";
        DynamicAttributeContainer extension_attributes;
        bool is_omml_math = false;
        bool is_omml_display_math = false;
        std::string omml_display_alignment = "";
        std::string omml_serialized_ast = "";
    };

    struct MeasuredToken {
        TokenKind token_kind = TokenKind::Word;
        std::string rendered_text = "";
        std::string original_requested_font_family = "";
        std::string resolved_font_family = "";
        std::string font_file_path = "";
        bool was_font_substituted = false;
        bool can_break_line_before = true;
        bool is_chopped_oversized_continuation = false;
        float effective_font_size = 0.0f;
        bool is_bold = false;
        bool is_italic = false;
        bool is_underline = false;
        bool is_strikethrough = false;
        UnderlineStyle underline_style = UnderlineStyle::None;
        std::string text_color = "";
        std::string highlight_color = "";
        std::string shading_fill = "";
        float character_spacing_in_points = 0.0f;
        float baseline_offset_y_in_points = 0.0f;
        float width_in_points = 0.0f;
        DynamicFieldType dynamic_field_type = DynamicFieldType::None;
        bool is_list_marker_fragment = false;
        bool is_layout_valid = true;
        std::string diagnostic_error_message = "";
        DynamicAttributeContainer extension_attributes;
        bool is_omml_math = false;
        bool is_omml_display_math = false;
        std::string omml_display_alignment = "";
        float math_ascent_in_points = 0.0f;
        float math_descent_in_points = 0.0f;
    };

    std::vector<PreparedTextRunPiece> prepare_run_pieces(const NormalizedTextRun& source_run) {
        std::vector<PreparedTextRunPiece> pieces;

        std::string effective_font_family = source_run.font_family;
        float base_font_size = source_run.font_size;
        std::string language_tag;

        if (source_run.complex_script_properties.has_value()) {
            language_tag = source_run.complex_script_properties->language;
            if (contains_complex_script_characters(source_run.text_content)) {
                if (!source_run.complex_script_properties->complex_script_font.empty()) {
                    effective_font_family = source_run.complex_script_properties->complex_script_font;
                }
                if (source_run.complex_script_properties->complex_script_font_size > 0.0f) {
                    base_font_size = source_run.complex_script_properties->complex_script_font_size;
                }
            }
        }

        VerticalAlignment vertical_alignment = VerticalAlignment::Baseline;
        float baseline_shift = 0.0f;
        bool is_all_caps = false;
        bool is_small_caps = false;
        bool is_strikethrough = false;
        UnderlineStyle underline_style = source_run.is_underline ? UnderlineStyle::Single : UnderlineStyle::None;
        std::string highlight_color;
        std::string shading_fill;
        float character_spacing = 0.0f;

        if (source_run.decoration_properties.has_value()) {
            const TextRunDecorationProperties& decor = *source_run.decoration_properties;
            vertical_alignment = decor.vertical_alignment;
            baseline_shift = decor.baseline_shift_in_points;
            is_all_caps = decor.is_all_caps;
            is_small_caps = decor.is_small_caps;
            is_strikethrough = decor.is_strikethrough;
            underline_style = decor.underline_style;
            highlight_color = decor.highlight_color;
            shading_fill = decor.shading_fill;
            character_spacing = decor.character_spacing_in_points;
        }

        float size_scale = 1.0f;
        float vertical_offset = baseline_shift;
        if (vertical_alignment == VerticalAlignment::Superscript) {
            size_scale = 0.58f;
            vertical_offset += 0.35f * base_font_size;
        } else if (vertical_alignment == VerticalAlignment::Subscript) {
            size_scale = 0.58f;
            vertical_offset -= 0.14f * base_font_size;
        }

        auto make_base_piece = [&](const std::string& text, float extra_scale) -> PreparedTextRunPiece {
            PreparedTextRunPiece piece;
            piece.text_content = text;
            piece.requested_font_family = effective_font_family;
            piece.effective_font_size = base_font_size * size_scale * extra_scale;
            piece.baseline_offset_y_in_points = vertical_offset;
            piece.is_bold = source_run.is_bold;
            piece.is_italic = source_run.is_italic;
            piece.is_underline = source_run.is_underline || (underline_style != UnderlineStyle::None);
            piece.is_strikethrough = is_strikethrough;
            piece.underline_style = underline_style;
            piece.text_color = source_run.text_color;
            piece.highlight_color = highlight_color;
            piece.shading_fill = shading_fill;
            piece.character_spacing_in_points = character_spacing;
            piece.language_tag = language_tag;
            piece.dynamic_field_type = source_run.dynamic_field_type;
            piece.is_run_valid = source_run.is_run_valid;
            piece.run_diagnostic_error_message = source_run.diagnostic_error_message;
            piece.extension_attributes = source_run.extension_attributes;
            return piece;
        };

        if (source_run.extension_attributes.get_boolean_or("is_omml_math", false)) {
            PreparedTextRunPiece math_piece = make_base_piece(source_run.text_content, 1.0f);
            math_piece.is_omml_math = true;
            math_piece.is_omml_display_math =
                source_run.extension_attributes.get_boolean_or("is_omml_display_math", false);
            math_piece.omml_display_alignment =
                source_run.extension_attributes.get_string_or("omml_display_alignment", "center");
            math_piece.omml_serialized_ast =
                source_run.extension_attributes.get_string_or("omml_serialized_ast", "");
            pieces.push_back(std::move(math_piece));
            return pieces;
        }

        if (source_run.text_content.empty()) {
            pieces.push_back(make_base_piece("", 1.0f));
            return pieces;
        }

        if (is_all_caps) {
            pieces.push_back(make_base_piece(convert_utf8_to_uppercase(source_run.text_content), 1.0f));
            return pieces;
        }

        if (is_small_caps) {
            std::string current_segment;
            bool current_segment_is_lowercase = false;
            bool has_active_segment = false;
            std::size_t byte_index = 0;

            while (byte_index < source_run.text_content.size()) {
                std::size_t sequence_length = 1;
                const char32_t codepoint =
                    decode_utf8_codepoint(source_run.text_content, byte_index, sequence_length);
                const bool is_control_separator =
                    (codepoint == U' ' || codepoint == U'\t' || codepoint == U'\n');
                const bool char_is_lowercase = !is_control_separator && is_lowercase_unicode_letter(codepoint);

                if (has_active_segment && !is_control_separator &&
                    char_is_lowercase != current_segment_is_lowercase) {
                    pieces.push_back(make_base_piece(
                        current_segment,
                        current_segment_is_lowercase ? 0.8f : 1.0f
                    ));
                    current_segment.clear();
                }

                if (!has_active_segment || !is_control_separator) {
                    current_segment_is_lowercase = char_is_lowercase;
                    has_active_segment = true;
                }

                if (char_is_lowercase) {
                    append_utf8_codepoint(convert_codepoint_to_uppercase(codepoint), current_segment);
                } else {
                    current_segment.append(source_run.text_content, byte_index, sequence_length);
                }
                byte_index += sequence_length;
            }

            if (!current_segment.empty()) {
                pieces.push_back(make_base_piece(
                    current_segment,
                    current_segment_is_lowercase ? 0.8f : 1.0f
                ));
            }
            return pieces;
        }

        pieces.push_back(make_base_piece(source_run.text_content, 1.0f));
        return pieces;
    }

    std::vector<std::pair<TokenKind, std::string>> split_piece_into_raw_tokens(const std::string& input_text) {
        std::vector<std::pair<TokenKind, std::string>> tokens;
        std::string current_word;

        auto flush_word = [&]() {
            if (!current_word.empty()) {
                tokens.emplace_back(TokenKind::Word, std::move(current_word));
                current_word.clear();
            }
        };

        for (char character : input_text) {
            if (character == ' ') {
                flush_word();
                tokens.emplace_back(TokenKind::Space, " ");
            } else if (character == '\t') {
                flush_word();
                tokens.emplace_back(TokenKind::Tab, "\t");
            } else if (character == '\n') {
                flush_word();
                tokens.emplace_back(TokenKind::HardLineBreak, "\n");
            } else {
                current_word.push_back(character);
            }
        }
        flush_word();
        return tokens;
    }

    MeasuredToken measure_single_token(
        TokenKind token_kind,
        const std::string& token_text,
        const PreparedTextRunPiece& piece,
        IFontMetricsProvider& font_metrics_provider,
        MissingFontPolicy missing_font_policy,
        LayoutMeasurer::MeasurementDiagnosticTracker& diagnostic_tracker
    ) {
        MeasuredToken token;
        token.token_kind = token_kind;
        token.rendered_text = token_text;
        token.original_requested_font_family = piece.requested_font_family;
        token.effective_font_size = piece.effective_font_size;
        token.is_bold = piece.is_bold;
        token.is_italic = piece.is_italic;
        token.is_underline = piece.is_underline;
        token.is_strikethrough = piece.is_strikethrough;
        token.underline_style = piece.underline_style;
        token.text_color = piece.text_color;
        token.highlight_color = piece.highlight_color;
        token.shading_fill = piece.shading_fill;
        token.character_spacing_in_points = piece.character_spacing_in_points;
        token.baseline_offset_y_in_points = piece.baseline_offset_y_in_points;
        token.dynamic_field_type = piece.dynamic_field_type;
        token.extension_attributes = piece.extension_attributes;

        if (token_kind == TokenKind::HardLineBreak || token_kind == TokenKind::Tab) {
            token.width_in_points = 0.0f;
            token.is_layout_valid = piece.is_run_valid;
            token.resolved_font_family = piece.requested_font_family;
            return token;
        }

        const std::size_t codepoint_count = count_utf8_codepoints(token_text);
        const float fallback_width =
            piece.effective_font_size * 0.5f * static_cast<float>(codepoint_count);

        if (!piece.is_run_valid || piece.requested_font_family.empty() || piece.effective_font_size <= 0.0f) {
            token.is_layout_valid = false;
            token.width_in_points = fallback_width;
            token.resolved_font_family = piece.requested_font_family;
            token.diagnostic_error_message = piece.run_diagnostic_error_message.empty()
                ? "A valid font family and font size are required for text measurement."
                : piece.run_diagnostic_error_message;
            return token;
        }

        const TextMeasurementResult measurement = font_metrics_provider.measure_text_width_in_points(
            token_text,
            piece.requested_font_family,
            piece.effective_font_size,
            piece.is_bold,
            piece.is_italic,
            piece.character_spacing_in_points,
            piece.language_tag,
            missing_font_policy
        );

        if (!measurement.is_valid) {
            token.is_layout_valid = false;
            token.width_in_points = fallback_width;
            token.resolved_font_family = piece.requested_font_family;
            token.diagnostic_error_message = measurement.diagnostic_error_message;

            const std::string dedup_key =
                "MISSING|" + piece.requested_font_family + "|" +
                (piece.is_bold ? "1" : "0") + "|" + (piece.is_italic ? "1" : "0");
            diagnostic_tracker.record_once(
                dedup_key,
                DiagnosticSeverityLevel::Error,
                "ParagraphLayoutMeasurer",
                "Font '" + piece.requested_font_family + "' was not found: " +
                    measurement.diagnostic_error_message + " (reserving fallback space)."
            );
            return token;
        }

        token.is_layout_valid = true;
        token.width_in_points = measurement.width_in_points;
        token.resolved_font_family = measurement.resolved_font_family;
        token.font_file_path = measurement.resolved_font_file_path;

        if (measurement.resolution_status == FontResolutionStatus::MetricCompatibleSubstitute ||
            measurement.resolution_status == FontResolutionStatus::FallbackDefault) {
            token.was_font_substituted = true;
            const std::string dedup_key =
                "SUB|" + piece.requested_font_family + "->" + measurement.resolved_font_family +
                "|" + (piece.is_bold ? "1" : "0") + "|" + (piece.is_italic ? "1" : "0");
            diagnostic_tracker.record_once(
                dedup_key,
                DiagnosticSeverityLevel::Warning,
                "ParagraphLayoutMeasurer",
                "Font '" + piece.requested_font_family + "' was temporarily substituted with '" +
                    measurement.resolved_font_family + "'."
            );
        }

        return token;
    }

    std::vector<MeasuredToken> split_word_by_primary_glyph_coverage(
        const std::string& word_text,
        const PreparedTextRunPiece& piece,
        IFontMetricsProvider& font_metrics_provider,
        MissingFontPolicy missing_font_policy,
        LayoutMeasurer::MeasurementDiagnosticTracker& diagnostic_tracker
    ) {
        std::vector<MeasuredToken> fragments;
        std::string current_fragment_text;
        bool has_current_fragment = false;
        bool current_fragment_supported = false;
        bool can_break_before_current_fragment = true;

        const auto flush_current_fragment = [&]() {
            if (!has_current_fragment) {
                return;
            }
            MeasuredToken fragment = measure_single_token(
                TokenKind::Word,
                current_fragment_text,
                piece,
                font_metrics_provider,
                missing_font_policy,
                diagnostic_tracker
            );
            fragment.can_break_line_before = can_break_before_current_fragment;
            fragments.push_back(std::move(fragment));
            current_fragment_text.clear();
            has_current_fragment = false;
            can_break_before_current_fragment = false;
        };

        std::size_t byte_index = 0;
        while (byte_index < word_text.size()) {
            std::size_t sequence_length = 1;
            const char32_t code_point = decode_utf8_codepoint(word_text, byte_index, sequence_length);
            sequence_length = std::min(sequence_length, word_text.size() - byte_index);
            const bool is_supported_by_primary_font =
                font_metrics_provider.does_primary_font_support_code_point(
                    static_cast<std::uint32_t>(code_point),
                    piece.requested_font_family,
                    piece.is_bold,
                    piece.is_italic,
                    missing_font_policy
                );

            if (has_current_fragment && is_supported_by_primary_font != current_fragment_supported) {
                flush_current_fragment();
            }
            if (!has_current_fragment || current_fragment_text.empty()) {
                current_fragment_supported = is_supported_by_primary_font;
                has_current_fragment = true;
            }
            current_fragment_text.append(word_text, byte_index, sequence_length);
            byte_index += sequence_length;
        }
        flush_current_fragment();
        return fragments;
    }

    std::vector<MeasuredToken> split_oversized_word_preserving_validity(
        const MeasuredToken& oversized_token,
        const PreparedTextRunPiece& piece,
        float maximum_line_width_in_points,
        IFontMetricsProvider& font_metrics_provider,
        MissingFontPolicy missing_font_policy,
        LayoutMeasurer::MeasurementDiagnosticTracker& diagnostic_tracker
    ) {
        std::vector<MeasuredToken> chopped_tokens;
        const std::string& full_text = oversized_token.rendered_text;
        const float effective_limit = std::max(1.0f, maximum_line_width_in_points);

        std::string current_chunk;
        float current_chunk_width = 0.0f;
        std::size_t byte_index = 0;

        auto push_chopped_chunk = [&](const std::string& chunk_text) {
            MeasuredToken piece_token = oversized_token;
            piece_token.rendered_text = chunk_text;
            piece_token.can_break_line_before =
                chopped_tokens.empty() ? oversized_token.can_break_line_before : true;
            piece_token.is_chopped_oversized_continuation = !chopped_tokens.empty();

            if (oversized_token.is_layout_valid) {
                const MeasuredToken remeasured = measure_single_token(
                    TokenKind::Word,
                    chunk_text,
                    piece,
                    font_metrics_provider,
                    missing_font_policy,
                    diagnostic_tracker
                );
                piece_token.width_in_points = remeasured.width_in_points;
                piece_token.is_layout_valid = remeasured.is_layout_valid;
            } else {
                piece_token.width_in_points =
                    piece.effective_font_size * 0.5f * static_cast<float>(count_utf8_codepoints(chunk_text));
                piece_token.is_layout_valid = false;
            }
            chopped_tokens.push_back(std::move(piece_token));
        };

        while (byte_index < full_text.size()) {
            const std::size_t sequence_length = std::min(
                utf8_sequence_length(static_cast<unsigned char>(full_text[byte_index])),
                full_text.size() - byte_index
            );
            const std::string single_char_utf8 = full_text.substr(byte_index, sequence_length);
            byte_index += sequence_length;

            float single_char_width = 0.0f;
            if (oversized_token.is_layout_valid) {
                const TextMeasurementResult char_measurement = font_metrics_provider.measure_text_width_in_points(
                    single_char_utf8,
                    piece.requested_font_family,
                    piece.effective_font_size,
                    piece.is_bold,
                    piece.is_italic,
                    piece.character_spacing_in_points,
                    piece.language_tag,
                    missing_font_policy
                );
                single_char_width = char_measurement.is_valid
                    ? char_measurement.width_in_points
                    : (piece.effective_font_size * 0.5f);
            } else {
                single_char_width = piece.effective_font_size * 0.5f;
            }

            if (!current_chunk.empty() && current_chunk_width + single_char_width > effective_limit) {
                push_chopped_chunk(current_chunk);
                current_chunk = single_char_utf8;
                current_chunk_width = single_char_width;
            } else {
                current_chunk += single_char_utf8;
                current_chunk_width += single_char_width;
            }
        }

        if (!current_chunk.empty()) {
            push_chopped_chunk(current_chunk);
        }

        return chopped_tokens;
    }

    MeasuredTextRunFragment token_to_fragment(const MeasuredToken& token, float relative_x) {
        MeasuredTextRunFragment fragment;
        fragment.rendered_text_content = token.rendered_text;
        fragment.original_requested_font_family = token.original_requested_font_family;
        fragment.resolved_font_family = token.resolved_font_family;
        fragment.font_file_path = token.font_file_path;
        fragment.was_font_substituted = token.was_font_substituted;
        fragment.effective_font_size_in_points = token.effective_font_size;
        fragment.is_bold = token.is_bold;
        fragment.is_italic = token.is_italic;
        fragment.is_underline = token.is_underline;
        fragment.is_strikethrough = token.is_strikethrough;
        fragment.underline_style = token.underline_style;
        fragment.text_color = token.text_color;
        fragment.highlight_color = token.highlight_color;
        fragment.shading_fill = token.shading_fill;
        fragment.character_spacing_in_points = token.character_spacing_in_points;
        fragment.relative_coordinate_x = relative_x;
        fragment.baseline_offset_y_in_points = token.baseline_offset_y_in_points;
        fragment.measured_width_in_points = token.width_in_points;
        fragment.dynamic_field_type = token.dynamic_field_type;
        fragment.is_list_marker_fragment = token.is_list_marker_fragment;
        fragment.is_layout_valid = token.is_layout_valid;
        fragment.diagnostic_error_message = token.diagnostic_error_message;
        fragment.extension_attributes = token.extension_attributes;
        return fragment;
    }

    struct PendingLineState {
        std::vector<MeasuredToken> placed_tokens;
        std::vector<float> placed_x_positions;
        float line_start_x = 0.0f;
        float cursor_x = 0.0f;
        bool has_tab = false;
        bool has_explicit_display_math_alignment = false;
        bool ends_with_hard_line_break = false;
        bool line_valid = true;
        std::vector<MeasuredToken> reference_tokens_for_empty_line;

        bool has_non_marker_content() const {
            for (const MeasuredToken& token : placed_tokens) {
                if (!token.is_list_marker_fragment) {
                    return true;
                }
            }
            return false;
        }
    };

    float calculate_decimal_prefix_width(
        const std::vector<MeasuredToken>& segment_tokens,
        IFontMetricsProvider& font_metrics_provider,
        MissingFontPolicy missing_font_policy
    ) {
        float accumulated_width = 0.0f;
        for (const MeasuredToken& token : segment_tokens) {
            const std::size_t dot_position = token.rendered_text.find('.');
            if (dot_position == std::string::npos) {
                accumulated_width += token.width_in_points;
                continue;
            }
            if (dot_position == 0) {
                return accumulated_width;
            }
            const std::string before_dot = token.rendered_text.substr(0, dot_position);
            if (!token.is_layout_valid) {
                accumulated_width +=
                    token.effective_font_size * 0.5f * static_cast<float>(count_utf8_codepoints(before_dot));
                return accumulated_width;
            }
            const TextMeasurementResult prefix_measurement = font_metrics_provider.measure_text_width_in_points(
                before_dot,
                token.original_requested_font_family,
                token.effective_font_size,
                token.is_bold,
                token.is_italic,
                token.character_spacing_in_points,
                "",
                missing_font_policy
            );
            accumulated_width += prefix_measurement.is_valid
                ? prefix_measurement.width_in_points
                : (token.effective_font_size * 0.5f * static_cast<float>(count_utf8_codepoints(before_dot)));
            return accumulated_width;
        }
        return accumulated_width;
    }

    void finalize_line(
        PendingLineState& pending_line,
        const std::vector<MeasuredToken>& fallback_paragraph_tokens,
        const NormalizedParagraph& normalized_paragraph,
        float right_margin_limit_x,
        bool is_last_line_of_paragraph,
        IFontMetricsProvider& font_metrics_provider,
        MissingFontPolicy missing_font_policy,
        std::vector<MeasuredLine>& output_lines
    ) {
        while (!pending_line.placed_tokens.empty() &&
               !pending_line.placed_tokens.back().is_list_marker_fragment &&
               pending_line.placed_tokens.back().token_kind == TokenKind::Space) {
            pending_line.placed_tokens.pop_back();
            pending_line.placed_x_positions.pop_back();
        }

        MeasuredLine measured_line;
        measured_line.ends_with_hard_line_break = pending_line.ends_with_hard_line_break;
        measured_line.is_last_line_of_paragraph = is_last_line_of_paragraph;
        measured_line.is_line_valid = pending_line.line_valid;

        bool has_any_visible_non_space = false;
        for (const MeasuredToken& token : pending_line.placed_tokens) {
            if (!token.rendered_text.empty() && token.token_kind != TokenKind::HardLineBreak) {
                has_any_visible_non_space = true;
                break;
            }
        }
        measured_line.is_empty_line = !has_any_visible_non_space;

        float max_right_edge = pending_line.line_start_x;
        float first_non_marker_x = pending_line.line_start_x;
        bool found_non_marker = false;
        for (std::size_t index = 0; index < pending_line.placed_tokens.size(); ++index) {
            const MeasuredToken& token = pending_line.placed_tokens[index];
            const float x_pos = pending_line.placed_x_positions[index];
            if (!token.is_list_marker_fragment && !found_non_marker) {
                first_non_marker_x = x_pos;
                found_non_marker = true;
            }
            if (!token.is_list_marker_fragment) {
                max_right_edge = std::max(max_right_edge, x_pos + token.width_in_points);
            }
        }
        if (!found_non_marker && !pending_line.placed_tokens.empty()) {
            max_right_edge = pending_line.placed_x_positions.back() +
                             pending_line.placed_tokens.back().width_in_points;
        }
        measured_line.line_content_width_in_points =
            found_non_marker ? std::max(0.0f, max_right_edge - first_non_marker_x) : 0.0f;

        const float available_line_width = std::max(0.0f, right_margin_limit_x - pending_line.line_start_x);
        const float extra_space = available_line_width - measured_line.line_content_width_in_points;

        if (!pending_line.has_tab && !pending_line.has_explicit_display_math_alignment &&
            found_non_marker && extra_space > 0.0f) {
            if (normalized_paragraph.alignment_type == ParagraphFormat::AlignmentType::Center) {
                const float shift = extra_space * 0.5f;
                for (std::size_t index = 0; index < pending_line.placed_tokens.size(); ++index) {
                    if (!pending_line.placed_tokens[index].is_list_marker_fragment) {
                        pending_line.placed_x_positions[index] += shift;
                    }
                }
            } else if (normalized_paragraph.alignment_type == ParagraphFormat::AlignmentType::Right) {
                for (std::size_t index = 0; index < pending_line.placed_tokens.size(); ++index) {
                    if (!pending_line.placed_tokens[index].is_list_marker_fragment) {
                        pending_line.placed_x_positions[index] += extra_space;
                    }
                }
            } else if (normalized_paragraph.alignment_type == ParagraphFormat::AlignmentType::Justify &&
                       !is_last_line_of_paragraph &&
                       !pending_line.ends_with_hard_line_break) {
                std::size_t space_gap_count = 0;
                for (const MeasuredToken& token : pending_line.placed_tokens) {
                    if (!token.is_list_marker_fragment && token.token_kind == TokenKind::Space) {
                        ++space_gap_count;
                    }
                }
                if (space_gap_count > 0) {
                    const float added_per_space = extra_space / static_cast<float>(space_gap_count);
                    float accumulated_shift = 0.0f;
                    for (std::size_t index = 0; index < pending_line.placed_tokens.size(); ++index) {
                        if (!pending_line.placed_tokens[index].is_list_marker_fragment) {
                            pending_line.placed_x_positions[index] += accumulated_shift;
                            if (pending_line.placed_tokens[index].token_kind == TokenKind::Space) {
                                accumulated_shift += added_per_space;
                            }
                        }
                    }
                    measured_line.line_content_width_in_points = available_line_width;
                }
            }
        }

        measured_line.text_fragments.reserve(pending_line.placed_tokens.size());
        for (std::size_t index = 0; index < pending_line.placed_tokens.size(); ++index) {
            const MeasuredToken& token = pending_line.placed_tokens[index];
            if (token.token_kind == TokenKind::Space) {
                continue;
            }
            measured_line.text_fragments.push_back(
                token_to_fragment(token, pending_line.placed_x_positions[index])
            );
        }

        float max_ascent = 0.0f;
        float min_descent = 0.0f;
        float max_natural_line_spacing = 0.0f;
        float text_max_ascent = 0.0f;
        float text_min_descent = 0.0f;
        float text_max_natural_line_spacing = 0.0f;
        float math_max_ascent = 0.0f;
        float math_min_descent = 0.0f;
        bool has_any_math_token = false;
        std::string math_baseline_font_family;
        float math_baseline_font_size = 0.0f;
        bool math_baseline_is_bold = false;
        bool math_baseline_is_italic = false;
        float max_font_size_in_line = 0.0f;
        std::string fallback_reference_font_family;
        bool fallback_reference_is_bold = false;
        bool fallback_reference_is_italic = false;
        bool has_valid_vertical_metrics = false;

        auto inspect_vertical_metrics = [&](const MeasuredToken& token) {
            if (token.effective_font_size > max_font_size_in_line) {
                max_font_size_in_line = token.effective_font_size;
                fallback_reference_font_family = token.original_requested_font_family;
                fallback_reference_is_bold = token.is_bold;
                fallback_reference_is_italic = token.is_italic;
            }
            if (token.is_omml_math) {
                has_valid_vertical_metrics = true;
                if (!has_any_math_token) {
                    math_max_ascent = token.math_ascent_in_points;
                    math_min_descent = token.math_descent_in_points;
                    has_any_math_token = true;
                } else {
                    math_max_ascent = std::max(math_max_ascent, token.math_ascent_in_points);
                    math_min_descent = std::min(math_min_descent, token.math_descent_in_points);
                }
                if (token.effective_font_size > math_baseline_font_size) {
                    math_baseline_font_size = token.effective_font_size;
                    const std::string paragraph_text_font =
                        token.extension_attributes.get_string_or("omml_paragraph_font_family", "");
                    math_baseline_font_family = paragraph_text_font.empty()
                        ? token.original_requested_font_family
                        : paragraph_text_font;
                    math_baseline_is_bold = token.is_bold;
                    math_baseline_is_italic = token.is_italic;
                }
                return;
            }
            if (!token.is_layout_valid || token.original_requested_font_family.empty() ||
                token.effective_font_size <= 0.0f) {
                return;
            }
            const std::string& effective_metrics_font_family =
                (token.was_font_substituted && !token.resolved_font_family.empty())
                    ? token.resolved_font_family
                    : token.original_requested_font_family;
            const FontVerticalMetrics metrics = font_metrics_provider.get_font_vertical_metrics(
                effective_metrics_font_family,
                token.effective_font_size,
                token.is_bold,
                token.is_italic,
                missing_font_policy
            );
            if (metrics.is_valid) {
                has_valid_vertical_metrics = true;
                text_max_ascent = std::max(text_max_ascent, metrics.ascent_in_points);
                text_min_descent = std::min(text_min_descent, metrics.descent_in_points);
                text_max_natural_line_spacing =
                    std::max(text_max_natural_line_spacing, metrics.line_spacing_in_points);
                max_ascent = std::max(max_ascent, metrics.ascent_in_points);
                min_descent = std::min(min_descent, metrics.descent_in_points);
                max_natural_line_spacing = std::max(max_natural_line_spacing, metrics.line_spacing_in_points);
            }
        };

        for (const MeasuredToken& token : pending_line.placed_tokens) {
            inspect_vertical_metrics(token);
        }
        if (pending_line.placed_tokens.empty()) {
            if (!pending_line.reference_tokens_for_empty_line.empty()) {
                for (const MeasuredToken& reference_token : pending_line.reference_tokens_for_empty_line) {
                    inspect_vertical_metrics(reference_token);
                }
            } else {
                for (const MeasuredToken& fallback_token : fallback_paragraph_tokens) {
                    inspect_vertical_metrics(fallback_token);
                }
            }
        }

        if (has_any_math_token && text_max_natural_line_spacing <= 0.0f &&
            !math_baseline_font_family.empty() && math_baseline_font_size > 0.0f) {
            const FontVerticalMetrics baseline_reference_metrics =
                font_metrics_provider.get_font_vertical_metrics(
                    math_baseline_font_family,
                    math_baseline_font_size,
                    math_baseline_is_bold,
                    math_baseline_is_italic,
                    missing_font_policy
                );
            if (baseline_reference_metrics.is_valid && baseline_reference_metrics.line_spacing_in_points > 0.0f) {
                text_max_ascent = baseline_reference_metrics.ascent_in_points;
                text_min_descent = baseline_reference_metrics.descent_in_points;
                text_max_natural_line_spacing = baseline_reference_metrics.line_spacing_in_points;
            }
        }

        float natural_line_height = max_natural_line_spacing;
        if (has_any_math_token && text_max_natural_line_spacing <= 0.0f) {
            natural_line_height = math_max_ascent - math_min_descent;
        }
        if (!has_valid_vertical_metrics || natural_line_height <= 0.0f) {
            if (max_font_size_in_line <= 0.0f) {
                max_font_size_in_line = 12.0f;
            }

            bool loaded_substitute_vertical_metrics = false;
            const std::string probe_font_family = fallback_reference_font_family.empty()
                ? std::string("Noto Sans")
                : fallback_reference_font_family;
            const FontVerticalMetrics substitute_vertical_metrics = font_metrics_provider.get_font_vertical_metrics(
                probe_font_family,
                max_font_size_in_line,
                fallback_reference_is_bold,
                fallback_reference_is_italic,
                MissingFontPolicy::SubstituteWithWarning
            );
            if (substitute_vertical_metrics.is_valid && substitute_vertical_metrics.line_spacing_in_points > 0.0f) {
                max_ascent = substitute_vertical_metrics.ascent_in_points;
                min_descent = substitute_vertical_metrics.descent_in_points;
                natural_line_height = substitute_vertical_metrics.line_spacing_in_points;
                loaded_substitute_vertical_metrics = true;
            }

            if (!loaded_substitute_vertical_metrics) {
                max_ascent = max_font_size_in_line * 1.07f;
                min_descent = -max_font_size_in_line * 0.29f;
                natural_line_height = max_ascent - min_descent;
            }

            if (!pending_line.placed_tokens.empty() || !pending_line.reference_tokens_for_empty_line.empty()) {
                measured_line.is_line_valid = false;
            }
        }

        const float multiplier = (normalized_paragraph.line_spacing_multiplier > 0.0f)
            ? normalized_paragraph.line_spacing_multiplier
            : 1.0f;

        if (has_any_math_token && text_max_natural_line_spacing > 0.0f) {
            const float extra_top_protrusion = std::max(0.0f, math_max_ascent - text_max_ascent);
            const float extra_bottom_protrusion = std::max(0.0f, text_min_descent - math_min_descent);
            max_ascent = text_max_ascent + extra_top_protrusion;
            min_descent = text_min_descent - extra_bottom_protrusion;
            natural_line_height =
                text_max_natural_line_spacing + extra_top_protrusion + extra_bottom_protrusion;
        } else if (has_any_math_token && text_max_natural_line_spacing <= 0.0f) {
            max_ascent = math_max_ascent;
            min_descent = math_min_descent;
            natural_line_height = math_max_ascent - math_min_descent;
        }

        float final_line_height = natural_line_height;
        if (normalized_paragraph.line_spacing_rule == ParagraphFormat::LineSpacingRule::Exact) {
            final_line_height = (normalized_paragraph.line_spacing_in_points > 0.0f)
                ? normalized_paragraph.line_spacing_in_points
                : natural_line_height;
        } else if (normalized_paragraph.line_spacing_rule == ParagraphFormat::LineSpacingRule::AtLeast) {
            final_line_height = std::max(normalized_paragraph.line_spacing_in_points, natural_line_height);
        } else if (has_any_math_token && text_max_natural_line_spacing > 0.0f) {
            const float extra_top_protrusion = std::max(0.0f, math_max_ascent - text_max_ascent);
            const float extra_bottom_protrusion = std::max(0.0f, text_min_descent - math_min_descent);
            final_line_height = (text_max_natural_line_spacing * multiplier) +
                                extra_top_protrusion + extra_bottom_protrusion;
        } else {
            final_line_height = natural_line_height * multiplier;
        }

        measured_line.line_ascent_in_points = max_ascent;
        measured_line.line_descent_in_points = min_descent;
        measured_line.line_height_in_points = final_line_height;
        measured_line.baseline_offset_from_line_top_in_points = max_ascent;

        output_lines.push_back(std::move(measured_line));
    }

    std::string get_tab_leader_unit_utf8(TabStop::LeaderType leader_type) {
        switch (leader_type) {
            case TabStop::LeaderType::Dot:
                return ".";
            case TabStop::LeaderType::MiddleDot:
                return "\xC2\xB7";
            case TabStop::LeaderType::Hyphen:
                return "-";
            case TabStop::LeaderType::Underscore:
                return "_";
            case TabStop::LeaderType::None:
                return "";
        }
        return "";
    }

    void append_tab_leader_if_needed(
        PendingLineState& current_line,
        TabStop::LeaderType leader_type,
        float leader_start_x,
        float leader_end_x,
        const MeasuredToken& reference_style_token,
        IFontMetricsProvider& font_metrics_provider,
        MissingFontPolicy missing_font_policy,
        LayoutMeasurer::MeasurementDiagnosticTracker& diagnostic_tracker
    ) {
        const std::string leader_unit_utf8 = get_tab_leader_unit_utf8(leader_type);
        const float available_leader_span = leader_end_x - leader_start_x;
        if (leader_unit_utf8.empty() || available_leader_span <= 1.0f) {
            return;
        }

        PreparedTextRunPiece leader_piece;
        leader_piece.text_content = leader_unit_utf8;
        leader_piece.requested_font_family = reference_style_token.original_requested_font_family;
        leader_piece.effective_font_size = reference_style_token.effective_font_size;
        leader_piece.baseline_offset_y_in_points = reference_style_token.baseline_offset_y_in_points;
        leader_piece.is_bold = false;
        leader_piece.is_italic = false;
        leader_piece.is_underline = false;
        leader_piece.is_strikethrough = false;
        leader_piece.underline_style = UnderlineStyle::None;
        leader_piece.text_color = reference_style_token.text_color;
        leader_piece.character_spacing_in_points = 0.0f;
        leader_piece.is_run_valid = reference_style_token.is_layout_valid;

        const MeasuredToken unit_measurement = measure_single_token(
            TokenKind::Word,
            leader_unit_utf8,
            leader_piece,
            font_metrics_provider,
            missing_font_policy,
            diagnostic_tracker
        );
        if (unit_measurement.width_in_points <= 0.05f) {
            return;
        }

        const int repeat_count =
            static_cast<int>(std::floor(available_leader_span / unit_measurement.width_in_points));
        if (repeat_count <= 0) {
            return;
        }

        std::string repeated_leader_text;
        repeated_leader_text.reserve(leader_unit_utf8.size() * static_cast<std::size_t>(repeat_count));
        for (int index = 0; index < repeat_count; ++index) {
            repeated_leader_text += leader_unit_utf8;
        }

        MeasuredToken leader_token = measure_single_token(
            TokenKind::Word,
            repeated_leader_text,
            leader_piece,
            font_metrics_provider,
            missing_font_policy,
            diagnostic_tracker
        );
        leader_token.can_break_line_before = false;
        leader_token.extension_attributes.set_attribute("is_tab_leader_fragment", true);

        const float placed_leader_x = std::max(
            leader_start_x,
            leader_end_x - leader_token.width_in_points
        );
        current_line.placed_tokens.push_back(std::move(leader_token));
        current_line.placed_x_positions.push_back(placed_leader_x);
    }

} // namespace

    MeasuredParagraph LayoutMeasurer::measure_paragraph_internal(
        const NormalizedParagraph& normalized_paragraph,
        float available_width_in_points,
        MeasurementDiagnosticTracker& diagnostic_tracker,
        const LayoutViewportSandbox& viewport_sandbox
    ) const {
        float effective_available_width_in_points = available_width_in_points;
        if (viewport_sandbox.is_table_cell_viewport &&
            viewport_sandbox.maximum_available_width_in_points > 0.0f) {
            effective_available_width_in_points = std::min(
                effective_available_width_in_points,
                viewport_sandbox.maximum_available_width_in_points
            );
        }

        MeasuredParagraph measured_paragraph;
        measured_paragraph.container_width_in_points = std::max(0.0f, effective_available_width_in_points);
        measured_paragraph.space_before_in_points = normalized_paragraph.resolved_space_before_in_points;
        measured_paragraph.space_after_in_points = normalized_paragraph.resolved_space_after_in_points;
        measured_paragraph.alignment_type = normalized_paragraph.alignment_type;
        measured_paragraph.shading_fill = normalized_paragraph.shading_fill;
        measured_paragraph.borders = normalized_paragraph.borders;
        measured_paragraph.pagination_rules = normalized_paragraph.pagination_rules;
        measured_paragraph.is_paragraph_valid = normalized_paragraph.is_paragraph_valid;
        measured_paragraph.extension_attributes = normalized_paragraph.extension_attributes;

        const float indent_left = viewport_sandbox.clamp_negative_horizontal_indents
            ? std::max(0.0f, normalized_paragraph.indent_left_in_points)
            : normalized_paragraph.indent_left_in_points;
        const float indent_right = viewport_sandbox.clamp_negative_horizontal_indents
            ? std::max(0.0f, normalized_paragraph.indent_right_in_points)
            : normalized_paragraph.indent_right_in_points;

        auto compute_paragraph_edge_padding = [](
            const std::optional<ParagraphBorders>& borders,
            const ParagraphBorder* edge,
            bool has_paragraph_shading
        ) -> float {
            if (borders.has_value() && edge != nullptr && edge->has_border) {
                return std::max(0.0f, edge->thickness_in_points) * 0.5f + 2.5f;
            }
            if (has_paragraph_shading) {
                return 2.0f;
            }
            return 0.0f;
        };

        const bool has_paragraph_shading = !normalized_paragraph.shading_fill.empty();
        float border_padding_left = compute_paragraph_edge_padding(
            normalized_paragraph.borders,
            normalized_paragraph.borders.has_value() ? &normalized_paragraph.borders->left : nullptr,
            has_paragraph_shading
        );
        float border_padding_right = compute_paragraph_edge_padding(
            normalized_paragraph.borders,
            normalized_paragraph.borders.has_value() ? &normalized_paragraph.borders->right : nullptr,
            has_paragraph_shading
        );
        const float border_padding_top = compute_paragraph_edge_padding(
            normalized_paragraph.borders,
            normalized_paragraph.borders.has_value() ? &normalized_paragraph.borders->top : nullptr,
            has_paragraph_shading
        );
        const float border_padding_bottom = compute_paragraph_edge_padding(
            normalized_paragraph.borders,
            normalized_paragraph.borders.has_value() ? &normalized_paragraph.borders->bottom : nullptr,
            has_paragraph_shading
        );

        if (effective_available_width_in_points <= border_padding_left + border_padding_right + 4.0f) {
            border_padding_left = 0.0f;
            border_padding_right = 0.0f;
        }

        const float effective_indent_left = indent_left + border_padding_left;
        const float right_margin_limit_x = std::max(
            effective_indent_left,
            effective_available_width_in_points - indent_right - border_padding_right
        );
        const float continuation_line_start_x = std::max(0.0f, effective_indent_left);

        bool has_list_marker = false;
        MeasuredToken list_marker_token;
        float list_marker_x = 0.0f;
        float first_line_start_x = std::clamp(
            effective_indent_left + normalized_paragraph.indent_first_line_in_points,
            border_padding_left,
            right_margin_limit_x
        );

        if (normalized_paragraph.list_properties.has_value() &&
            !normalized_paragraph.list_properties->list_prefix_text.empty()) {
            has_list_marker = true;
            PreparedTextRunPiece marker_piece;
            marker_piece.text_content = normalized_paragraph.list_properties->list_prefix_text;
            if (!normalized_paragraph.text_runs.empty()) {
                const auto first_pieces = prepare_run_pieces(normalized_paragraph.text_runs.front());
                if (!first_pieces.empty()) {
                    marker_piece = first_pieces.front();
                    marker_piece.text_content = normalized_paragraph.list_properties->list_prefix_text;
                }
            }
            list_marker_token = measure_single_token(
                TokenKind::Word,
                normalized_paragraph.list_properties->list_prefix_text,
                marker_piece,
                font_metrics_provider_reference,
                missing_font_policy,
                diagnostic_tracker
            );
            list_marker_token.is_list_marker_fragment = true;

            const MeasuredToken marker_space = measure_single_token(
                TokenKind::Space,
                " ",
                marker_piece,
                font_metrics_provider_reference,
                missing_font_policy,
                diagnostic_tracker
            );

            list_marker_x = std::max(
                border_padding_left,
                effective_indent_left - normalized_paragraph.list_properties->hanging_indent_in_points
            );
            first_line_start_x = std::clamp(
                list_marker_x + list_marker_token.width_in_points + marker_space.width_in_points,
                effective_indent_left,
                right_margin_limit_x
            );
        }

        const float max_line_content_width = std::max(1.0f, right_margin_limit_x - continuation_line_start_x);

        std::vector<MeasuredToken> all_tokens;
        for (const NormalizedTextRun& source_run : normalized_paragraph.text_runs) {
            const std::vector<PreparedTextRunPiece> pieces = prepare_run_pieces(source_run);
            for (const PreparedTextRunPiece& piece : pieces) {
                if (piece.is_omml_math) {
                    const ConstrainedMathMeasurementResult constrained_math =
                        MathLayoutEngine::measure_and_serialize_constrained_math_box(
                            piece.omml_serialized_ast,
                            piece.requested_font_family,
                            piece.effective_font_size,
                            piece.text_color,
                            piece.is_omml_display_math,
                            max_line_content_width,
                            viewport_sandbox.is_table_cell_viewport,
                            font_metrics_provider_reference,
                            missing_font_policy,
                            diagnostic_tracker
                        );

                    auto build_math_token_from_segment = [&](const MathBoxMeasurementResult& segment) {
                        MeasuredToken math_token;
                        math_token.token_kind = TokenKind::Word;
                        math_token.rendered_text = piece.text_content;
                        math_token.original_requested_font_family = piece.requested_font_family;
                        math_token.resolved_font_family = piece.requested_font_family;
                        math_token.effective_font_size = piece.effective_font_size;
                        math_token.text_color = piece.text_color;
                        math_token.baseline_offset_y_in_points = piece.baseline_offset_y_in_points;
                        math_token.width_in_points = segment.width_in_points;
                        math_token.is_omml_math = true;
                        math_token.is_omml_display_math = piece.is_omml_display_math;
                        math_token.omml_display_alignment = piece.omml_display_alignment;
                        math_token.math_ascent_in_points = segment.ascent_in_points;
                        math_token.math_descent_in_points = -segment.descent_in_points;
                        math_token.is_layout_valid = piece.is_run_valid && segment.is_layout_valid;
                        math_token.extension_attributes = piece.extension_attributes;
                        math_token.extension_attributes.set_attribute("is_omml_math", true);
                        math_token.extension_attributes.set_attribute(
                            "omml_rendered_layout",
                            segment.serialized_rendered_layout
                        );
                        return math_token;
                    };

                    if (piece.is_omml_display_math) {
                        std::size_t line_segment_start_index = all_tokens.size();
                        bool has_non_space_before_display_math = false;
                        while (line_segment_start_index > 0) {
                            const MeasuredToken& previous_token = all_tokens[line_segment_start_index - 1];
                            if (previous_token.token_kind == TokenKind::HardLineBreak) {
                                break;
                            }
                            if (previous_token.token_kind != TokenKind::Space) {
                                has_non_space_before_display_math = true;
                            }
                            --line_segment_start_index;
                        }

                        if (has_non_space_before_display_math) {
                            MeasuredToken leading_break;
                            leading_break.token_kind = TokenKind::HardLineBreak;
                            leading_break.rendered_text = "\n";
                            all_tokens.push_back(std::move(leading_break));
                        } else {
                            while (all_tokens.size() > line_segment_start_index &&
                                   all_tokens.back().token_kind == TokenKind::Space) {
                                all_tokens.pop_back();
                            }
                        }

                        for (std::size_t segment_index = 0;
                             segment_index < constrained_math.line_segments.size();
                             ++segment_index) {
                            if (segment_index > 0) {
                                MeasuredToken internal_math_break;
                                internal_math_break.token_kind = TokenKind::HardLineBreak;
                                internal_math_break.rendered_text = "\n";
                                internal_math_break.extension_attributes.set_attribute("is_omml_auto_break", true);
                                all_tokens.push_back(std::move(internal_math_break));
                            }
                            all_tokens.push_back(
                                build_math_token_from_segment(constrained_math.line_segments[segment_index])
                            );
                        }

                        MeasuredToken trailing_break;
                        trailing_break.token_kind = TokenKind::HardLineBreak;
                        trailing_break.rendered_text = "\n";
                        trailing_break.extension_attributes.set_attribute("is_omml_auto_break", true);
                        all_tokens.push_back(std::move(trailing_break));
                    } else {
                        for (std::size_t segment_index = 0;
                             segment_index < constrained_math.line_segments.size();
                             ++segment_index) {
                            if (segment_index > 0) {
                                MeasuredToken internal_math_break;
                                internal_math_break.token_kind = TokenKind::HardLineBreak;
                                internal_math_break.rendered_text = "\n";
                                internal_math_break.extension_attributes.set_attribute("is_omml_auto_break", true);
                                all_tokens.push_back(std::move(internal_math_break));
                            }
                            all_tokens.push_back(
                                build_math_token_from_segment(constrained_math.line_segments[segment_index])
                            );
                        }
                    }
                    continue;
                }

                if (piece.text_content.empty()) {
                    MeasuredToken empty_ref_token = measure_single_token(
                        TokenKind::HardLineBreak,
                        "",
                        piece,
                        font_metrics_provider_reference,
                        missing_font_policy,
                        diagnostic_tracker
                    );
                    empty_ref_token.rendered_text = "";
                    all_tokens.push_back(std::move(empty_ref_token));
                    continue;
                }

                const auto raw_tokens = split_piece_into_raw_tokens(piece.text_content);
                for (const auto& [token_kind, token_text] : raw_tokens) {
                    std::vector<MeasuredToken> candidate_tokens;
                    if (token_kind == TokenKind::Word &&
                        missing_font_policy == MissingFontPolicy::SubstituteWithWarning) {
                        candidate_tokens = split_word_by_primary_glyph_coverage(
                            token_text,
                            piece,
                            font_metrics_provider_reference,
                            missing_font_policy,
                            diagnostic_tracker
                        );
                    }
                    if (candidate_tokens.empty()) {
                        candidate_tokens.push_back(measure_single_token(
                            token_kind,
                            token_text,
                            piece,
                            font_metrics_provider_reference,
                            missing_font_policy,
                            diagnostic_tracker
                        ));
                    }

                    std::vector<MeasuredToken> sized_tokens;
                    sized_tokens.reserve(candidate_tokens.size());
                    for (MeasuredToken& candidate_token : candidate_tokens) {
                        if (candidate_token.token_kind == TokenKind::Word &&
                            candidate_token.width_in_points > max_line_content_width) {
                            std::vector<MeasuredToken> chopped_pieces =
                                split_oversized_word_preserving_validity(
                                    candidate_token,
                                    piece,
                                    max_line_content_width,
                                    font_metrics_provider_reference,
                                    missing_font_policy,
                                    diagnostic_tracker
                                );
                            for (MeasuredToken& chopped_piece : chopped_pieces) {
                                sized_tokens.push_back(std::move(chopped_piece));
                            }
                        } else {
                            sized_tokens.push_back(std::move(candidate_token));
                        }
                    }

                    // Nếu tổng bề rộng một nhóm mảnh liền nhau vượt khổ dòng thì cho phép ngắt giữa các mảnh
                    if (sized_tokens.size() > 1 && token_kind == TokenKind::Word) {
                        float accumulated_group_width = 0.0f;
                        for (std::size_t sized_index = 0; sized_index < sized_tokens.size(); ++sized_index) {
                            MeasuredToken& sized_token = sized_tokens[sized_index];
                            if (sized_index == 0 || sized_token.can_break_line_before) {
                                accumulated_group_width = sized_token.width_in_points;
                            } else if (accumulated_group_width + sized_token.width_in_points > max_line_content_width) {
                                sized_token.can_break_line_before = true;
                                accumulated_group_width = sized_token.width_in_points;
                            } else {
                                accumulated_group_width += sized_token.width_in_points;
                            }
                        }
                    }

                    for (MeasuredToken& sized_token : sized_tokens) {
                        all_tokens.push_back(std::move(sized_token));
                    }
                }
            }
        }

        {
            std::vector<MeasuredToken> filtered_tokens;
            filtered_tokens.reserve(all_tokens.size());
            for (std::size_t index = 0; index < all_tokens.size(); ++index) {
                const MeasuredToken& current_token = all_tokens[index];
                if (current_token.token_kind == TokenKind::HardLineBreak &&
                    current_token.extension_attributes.get_boolean_or("is_omml_auto_break", false)) {
                    bool has_non_space_content_after_break = false;
                    std::size_t scan_index = index + 1;
                    while (scan_index < all_tokens.size() &&
                           all_tokens[scan_index].token_kind != TokenKind::HardLineBreak) {
                        if (all_tokens[scan_index].token_kind != TokenKind::Space) {
                            has_non_space_content_after_break = true;
                            break;
                        }
                        ++scan_index;
                    }
                    if (!has_non_space_content_after_break) {
                        while (index + 1 < all_tokens.size() &&
                               all_tokens[index + 1].token_kind == TokenKind::Space) {
                            ++index;
                        }
                        continue;
                    }
                }
                filtered_tokens.push_back(current_token);
            }
            all_tokens = std::move(filtered_tokens);
        }

        // Giữ liền dấu ngoặc/nháy mở với từ liền sau và dấu đóng/chấm câu với từ liền trước xuyên ranh giới run
        auto compute_connected_group_width_ending_at = [&](std::size_t end_index) -> float {
            if (end_index >= all_tokens.size() || all_tokens[end_index].token_kind != TokenKind::Word) {
                return 0.0f;
            }
            float connected_group_width_in_points = 0.0f;
            std::size_t cursor_index = end_index;
            while (all_tokens[cursor_index].token_kind == TokenKind::Word) {
                connected_group_width_in_points += all_tokens[cursor_index].width_in_points;
                if (all_tokens[cursor_index].can_break_line_before || cursor_index == 0) {
                    break;
                }
                --cursor_index;
            }
            return connected_group_width_in_points;
        };

        auto compute_connected_group_width_starting_at = [&](std::size_t start_index) -> float {
            if (start_index >= all_tokens.size() || all_tokens[start_index].token_kind != TokenKind::Word) {
                return 0.0f;
            }
            float connected_group_width_in_points = all_tokens[start_index].width_in_points;
            std::size_t cursor_index = start_index + 1;
            while (cursor_index < all_tokens.size() &&
                   all_tokens[cursor_index].token_kind == TokenKind::Word &&
                   !all_tokens[cursor_index].can_break_line_before) {
                connected_group_width_in_points += all_tokens[cursor_index].width_in_points;
                ++cursor_index;
            }
            return connected_group_width_in_points;
        };

        for (std::size_t index = 0; index < all_tokens.size(); ++index) {
            if (all_tokens[index].token_kind != TokenKind::Word) {
                continue;
            }
            if (index + 1 < all_tokens.size() &&
                all_tokens[index + 1].token_kind == TokenKind::Word &&
                !all_tokens[index + 1].is_chopped_oversized_continuation &&
                all_tokens[index + 1].can_break_line_before &&
                is_pure_opening_punctuation_token(all_tokens[index].rendered_text)) {
                const float combined_group_width_in_points =
                    compute_connected_group_width_ending_at(index) +
                    compute_connected_group_width_starting_at(index + 1);
                if (combined_group_width_in_points <= max_line_content_width + 0.01f) {
                    all_tokens[index + 1].can_break_line_before = false;
                }
            }
            if (index > 0 &&
                all_tokens[index - 1].token_kind == TokenKind::Word &&
                !all_tokens[index].is_chopped_oversized_continuation &&
                all_tokens[index].can_break_line_before &&
                starts_with_closing_punctuation_token(all_tokens[index].rendered_text)) {
                const float combined_group_width_in_points =
                    compute_connected_group_width_ending_at(index - 1) +
                    compute_connected_group_width_starting_at(index);
                if (combined_group_width_in_points <= max_line_content_width + 0.01f) {
                    all_tokens[index].can_break_line_before = false;
                }
            }
        }

        std::vector<PendingLineState> pending_lines;
        PendingLineState current_line;
        current_line.line_start_x = first_line_start_x;
        current_line.cursor_x = first_line_start_x;

        if (has_list_marker) {
            current_line.placed_tokens.push_back(list_marker_token);
            current_line.placed_x_positions.push_back(list_marker_x);
        }

        auto start_new_pending_line = [&]() {
            pending_lines.push_back(std::move(current_line));
            current_line = PendingLineState();
            current_line.line_start_x = continuation_line_start_x;
            current_line.cursor_x = continuation_line_start_x;
        };

        bool reported_missing_tab_interval_error = false;
        std::size_t token_index = 0;

        while (token_index < all_tokens.size()) {
            const MeasuredToken& token = all_tokens[token_index];

            if (token.token_kind == TokenKind::HardLineBreak && token.rendered_text.empty()) {
                current_line.reference_tokens_for_empty_line.push_back(token);
                ++token_index;
                continue;
            }

            if (token.token_kind == TokenKind::HardLineBreak) {
                current_line.reference_tokens_for_empty_line.push_back(token);
                current_line.ends_with_hard_line_break = true;
                start_new_pending_line();
                ++token_index;
                continue;
            }

            if (token.token_kind == TokenKind::Tab) {
                current_line.has_tab = true;

                const bool is_toc_paragraph =
                    normalized_paragraph.extension_attributes.get_boolean_or("is_toc_paragraph", false) ||
                    (normalized_paragraph.style_identifier.rfind("TOC", 0) == 0 ||
                     normalized_paragraph.style_identifier.rfind("toc", 0) == 0);

                float resolved_tab_x = -1.0f;
                TabStop::AlignmentType resolved_tab_alignment = TabStop::AlignmentType::Left;
                TabStop::LeaderType resolved_tab_leader = TabStop::LeaderType::None;
                for (const TabStop& candidate_tab : normalized_paragraph.sorted_tab_stops) {
                    if (candidate_tab.position_in_points > current_line.cursor_x + 0.5f) {
                        if (is_toc_paragraph &&
                            !current_line.has_non_marker_content() &&
                            candidate_tab.alignment_type == TabStop::AlignmentType::Left &&
                            candidate_tab.leader_type == TabStop::LeaderType::None) {
                            continue;
                        }
                        resolved_tab_x = candidate_tab.position_in_points;
                        resolved_tab_alignment = candidate_tab.alignment_type;
                        resolved_tab_leader = candidate_tab.leader_type;
                        break;
                    }
                }

                if (resolved_tab_x < 0.0f) {
                    if (normalized_paragraph.has_valid_default_tab_stop) {
                        const float interval = normalized_paragraph.default_tab_stop_interval_in_points;
                        resolved_tab_x = (std::floor((current_line.cursor_x + 0.5f) / interval) + 1.0f) * interval;
                        resolved_tab_alignment = TabStop::AlignmentType::Left;
                        resolved_tab_leader = TabStop::LeaderType::None;
                    } else {
                        if (!reported_missing_tab_interval_error) {
                            reported_missing_tab_interval_error = true;
                            diagnostic_tracker.record_always(
                                DiagnosticSeverityLevel::Error,
                                "ParagraphLayoutMeasurer",
                                "Encountered a tab character '\\t' with has_valid_default_tab_stop=false and no sorted tab stops; reported an error and used the 36.0f fallback tab interval."
                            );
                        }
                        current_line.line_valid = false;
                        constexpr float FALLBACK_TAB_INTERVAL_IN_POINTS = 36.0f;
                        resolved_tab_x = (std::floor((current_line.cursor_x + 1e-4f) / FALLBACK_TAB_INTERVAL_IN_POINTS) + 1.0f)
                            * FALLBACK_TAB_INTERVAL_IN_POINTS;
                        resolved_tab_alignment = TabStop::AlignmentType::Left;
                        resolved_tab_leader = TabStop::LeaderType::None;
                    }
                }

                if (resolved_tab_alignment == TabStop::AlignmentType::Center ||
                    resolved_tab_alignment == TabStop::AlignmentType::Right ||
                    resolved_tab_alignment == TabStop::AlignmentType::Decimal) {
                    std::size_t segment_end_index = token_index + 1;
                    std::vector<MeasuredToken> segment_tokens;
                    float segment_width = 0.0f;

                    while (segment_end_index < all_tokens.size() &&
                           all_tokens[segment_end_index].token_kind != TokenKind::Tab &&
                           all_tokens[segment_end_index].token_kind != TokenKind::HardLineBreak) {
                        if (!(all_tokens[segment_end_index].token_kind == TokenKind::HardLineBreak &&
                              all_tokens[segment_end_index].rendered_text.empty())) {
                            segment_tokens.push_back(all_tokens[segment_end_index]);
                            segment_width += all_tokens[segment_end_index].width_in_points;
                        }
                        ++segment_end_index;
                    }

                    while (!segment_tokens.empty() && segment_tokens.back().token_kind == TokenKind::Space) {
                        segment_width -= segment_tokens.back().width_in_points;
                        segment_tokens.pop_back();
                    }

                    float segment_start_x = resolved_tab_x;
                    if (resolved_tab_alignment == TabStop::AlignmentType::Center) {
                        segment_start_x = std::max(current_line.cursor_x, resolved_tab_x - (segment_width * 0.5f));
                    } else if (resolved_tab_alignment == TabStop::AlignmentType::Right) {
                        segment_start_x = std::max(current_line.cursor_x, resolved_tab_x - segment_width);
                    } else {
                        const float decimal_prefix_width = calculate_decimal_prefix_width(
                            segment_tokens,
                            font_metrics_provider_reference,
                            missing_font_policy
                        );
                        segment_start_x = std::max(current_line.cursor_x, resolved_tab_x - decimal_prefix_width);
                    }

                    if (segment_start_x + segment_width > right_margin_limit_x + 0.01f &&
                        current_line.has_non_marker_content()) {
                        start_new_pending_line();
                        continue;
                    }

                    const MeasuredToken& leader_style_token =
                        !segment_tokens.empty() ? segment_tokens.front() : token;
                    append_tab_leader_if_needed(
                        current_line,
                        resolved_tab_leader,
                        current_line.cursor_x,
                        segment_start_x,
                        leader_style_token,
                        font_metrics_provider_reference,
                        missing_font_policy,
                        diagnostic_tracker
                    );

                    float running_x = segment_start_x;
                    for (const MeasuredToken& segment_token : segment_tokens) {
                        current_line.placed_tokens.push_back(segment_token);
                        current_line.placed_x_positions.push_back(running_x);
                        running_x += segment_token.width_in_points;
                    }
                    current_line.cursor_x = running_x;
                    token_index = segment_end_index;
                    continue;
                }

                if (resolved_tab_x >= right_margin_limit_x && current_line.has_non_marker_content()) {
                    start_new_pending_line();
                    ++token_index;
                    continue;
                }

                append_tab_leader_if_needed(
                    current_line,
                    resolved_tab_leader,
                    current_line.cursor_x,
                    resolved_tab_x,
                    token,
                    font_metrics_provider_reference,
                    missing_font_policy,
                    diagnostic_tracker
                );

                current_line.cursor_x = resolved_tab_x;
                ++token_index;
                continue;
            }

            float width_to_fit = token.width_in_points;
            if (token.token_kind == TokenKind::Word && token.can_break_line_before) {
                std::size_t connected_group_end = token_index + 1;
                while (connected_group_end < all_tokens.size() &&
                       all_tokens[connected_group_end].token_kind == TokenKind::Word &&
                       !all_tokens[connected_group_end].can_break_line_before) {
                    width_to_fit += all_tokens[connected_group_end].width_in_points;
                    ++connected_group_end;
                }
            }

            const bool is_connected_word_continuation =
                token.token_kind == TokenKind::Word && !token.can_break_line_before;
            if (!is_connected_word_continuation &&
                current_line.cursor_x + width_to_fit > right_margin_limit_x + 0.01f) {
                if (token.token_kind == TokenKind::Space) {
                    if (current_line.has_non_marker_content()) {
                        start_new_pending_line();
                        ++token_index;
                        continue;
                    }
                } else if (current_line.has_non_marker_content()) {
                    start_new_pending_line();
                    continue;
                }
            }

            if (token.is_omml_display_math && !current_line.has_non_marker_content()) {
                current_line.has_explicit_display_math_alignment = true;
                const float line_available_width =
                    std::max(0.0f, right_margin_limit_x - current_line.line_start_x);
                const float remaining_horizontal_space = line_available_width - token.width_in_points;
                if (remaining_horizontal_space > 0.0f) {
                    if (token.omml_display_alignment == "right") {
                        current_line.cursor_x = current_line.line_start_x + remaining_horizontal_space;
                    } else if (token.omml_display_alignment != "left") {
                        current_line.cursor_x =
                            current_line.line_start_x + (remaining_horizontal_space * 0.5f);
                    }
                }
            }

            current_line.placed_tokens.push_back(token);
            current_line.placed_x_positions.push_back(current_line.cursor_x);
            current_line.cursor_x += token.width_in_points;
            ++token_index;
        }

        pending_lines.push_back(std::move(current_line));

        measured_paragraph.measured_lines.reserve(pending_lines.size());
        for (std::size_t line_index = 0; line_index < pending_lines.size(); ++line_index) {
            const bool is_last_line = (line_index + 1 == pending_lines.size());
            finalize_line(
                pending_lines[line_index],
                all_tokens,
                normalized_paragraph,
                right_margin_limit_x,
                is_last_line,
                font_metrics_provider_reference,
                missing_font_policy,
                measured_paragraph.measured_lines
            );
        }

        if (!measured_paragraph.measured_lines.empty()) {
            if (border_padding_top > 0.0f) {
                measured_paragraph.measured_lines.front().baseline_offset_from_line_top_in_points += border_padding_top;
                measured_paragraph.measured_lines.front().line_height_in_points += border_padding_top;
            }
            if (border_padding_bottom > 0.0f) {
                measured_paragraph.measured_lines.back().line_height_in_points += border_padding_bottom;
            }
        }

        float total_lines_height = 0.0f;
        for (const MeasuredLine& line : measured_paragraph.measured_lines) {
            total_lines_height += line.line_height_in_points;
        }
        measured_paragraph.total_lines_height_in_points = total_lines_height;
        measured_paragraph.total_height_including_spacing_in_points =
            measured_paragraph.space_before_in_points +
            total_lines_height +
            measured_paragraph.space_after_in_points;

        return measured_paragraph;
    }

} // namespace CoreLogic