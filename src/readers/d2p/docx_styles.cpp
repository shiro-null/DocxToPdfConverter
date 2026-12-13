#include "readers/d2p/docx_styles.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <string>

namespace DocumentReaders {
namespace internal {

namespace {

    bool isFormattingEnabled(pugi::xml_node format_node) {
        if (!format_node) {
            return false;
        }
        pugi::xml_attribute value_attribute = format_node.attribute("w:val");
        if (!value_attribute) {
            return true;
        }
        const std::string value = value_attribute.as_string();
        return !(value == "0" || value == "false" || value == "off" || value == "none");
    }

    std::string toLowercaseAscii(std::string input_text) {
        std::transform(
            input_text.begin(),
            input_text.end(),
            input_text.begin(),
            [](unsigned char character) {
                return static_cast<char>(std::tolower(character));
            }
        );
        return input_text;
    }

    bool isSixDigitHexColor(const std::string& candidate_text) {
        if (candidate_text.size() != 6) {
            return false;
        }
        for (unsigned char character : candidate_text) {
            if (!std::isxdigit(character)) {
                return false;
            }
        }
        return true;
    }

    void resolveParagraphSpacingEdge(
        pugi::xml_node spacing_node,
        const char* explicit_distance_attribute_name,
        const char* autospacing_attribute_name,
        float& target_spacing_in_points
    ) {
        constexpr float HTML_PARAGRAPH_AUTOSPACING_IN_POINTS = 14.0f;
        const pugi::xml_attribute autospacing_attribute =
            spacing_node.attribute(autospacing_attribute_name);
        const pugi::xml_attribute explicit_distance_attribute =
            spacing_node.attribute(explicit_distance_attribute_name);

        if (autospacing_attribute) {
            const std::string autospacing_value =
                toLowercaseAscii(autospacing_attribute.as_string());
            if (autospacing_value.empty() ||
                autospacing_value == "1" ||
                autospacing_value == "true" ||
                autospacing_value == "on") {
                target_spacing_in_points = HTML_PARAGRAPH_AUTOSPACING_IN_POINTS;
                return;
            }
            if (explicit_distance_attribute) {
                target_spacing_in_points = explicit_distance_attribute.as_int() / 20.0f;
                return;
            }
            if (autospacing_value == "0" ||
                autospacing_value == "false" ||
                autospacing_value == "off") {
                target_spacing_in_points = 0.0f;
            }
            return;
        }

        if (explicit_distance_attribute) {
            target_spacing_in_points = explicit_distance_attribute.as_int() / 20.0f;
        }
    }

    std::string normalizeOptionalHexColor(const std::string& raw_color_value) {
        if (raw_color_value.empty()) {
            return "";
        }
        const std::string lowercase_value = toLowercaseAscii(raw_color_value);
        if (lowercase_value == "auto" || lowercase_value == "clear" ||
            lowercase_value == "nil" || lowercase_value == "none") {
            return "";
        }
        if (raw_color_value.size() == 7 && raw_color_value[0] == '#' &&
            isSixDigitHexColor(raw_color_value.substr(1))) {
            return raw_color_value;
        }
        if (isSixDigitHexColor(raw_color_value)) {
            return "#" + raw_color_value;
        }
        return "";
    }

    std::string mapHighlightColorNameToHex(const std::string& raw_highlight_value) {
        const std::string lowercase_value = toLowercaseAscii(raw_highlight_value);
        if (lowercase_value.empty() || lowercase_value == "none" || lowercase_value == "auto") {
            return "";
        }
        if (lowercase_value == "black") return "#000000";
        if (lowercase_value == "blue") return "#0000FF";
        if (lowercase_value == "cyan") return "#00FFFF";
        if (lowercase_value == "darkblue") return "#00008B";
        if (lowercase_value == "darkcyan") return "#008B8B";
        if (lowercase_value == "darkgray") return "#A9A9A9";
        if (lowercase_value == "darkgreen") return "#006400";
        if (lowercase_value == "darkmagenta") return "#8B008B";
        if (lowercase_value == "darkred") return "#8B0000";
        if (lowercase_value == "darkyellow") return "#808000";
        if (lowercase_value == "green") return "#00FF00";
        if (lowercase_value == "lightgray") return "#D3D3D3";
        if (lowercase_value == "magenta") return "#FF00FF";
        if (lowercase_value == "red") return "#FF0000";
        if (lowercase_value == "white") return "#FFFFFF";
        if (lowercase_value == "yellow") return "#FFFF00";
        return normalizeOptionalHexColor(raw_highlight_value);
    }

    CoreLogic::UnderlineStyle parseUnderlineStyle(const std::string& value) {
        if (value == "double") return CoreLogic::UnderlineStyle::Double;
        if (value == "thick") return CoreLogic::UnderlineStyle::Thick;
        if (value == "dotted") return CoreLogic::UnderlineStyle::Dotted;
        if (value == "dash" || value == "dashed") return CoreLogic::UnderlineStyle::Dashed;
        if (value == "dotDash") return CoreLogic::UnderlineStyle::DotDash;
        if (value == "dotDotDash") return CoreLogic::UnderlineStyle::DotDotDash;
        if (value == "wave") return CoreLogic::UnderlineStyle::Wave;
        if (value == "words") return CoreLogic::UnderlineStyle::Words;
        if (value == "none") return CoreLogic::UnderlineStyle::None;
        return CoreLogic::UnderlineStyle::Single;
    }

    void parseParagraphBorderNode(const pugi::xml_node border_node, CoreLogic::ParagraphBorder& border) {
        if (!border_node) {
            return;
        }
        const std::string border_value = border_node.attribute("w:val").as_string();
        if (border_value.empty() || border_value == "none" || border_value == "nil") {
            border.has_border = false;
            border.thickness_in_points = 0.0f;
            border.color.clear();
            return;
        }
        border.has_border = true;
        const int size_value = border_node.attribute("w:sz").as_int();
        if (size_value > 0) {
            border.thickness_in_points = size_value / 8.0f;
        }
        const std::string normalized_color = normalizeOptionalHexColor(border_node.attribute("w:color").as_string());
        if (!normalized_color.empty()) {
            border.color = normalized_color;
        }
    }

    void parseBorderGroup(const pugi::xml_node border_group_node, CoreLogic::ParagraphBorders& borders) {
        if (!border_group_node) {
            return;
        }
        parseParagraphBorderNode(border_group_node.child("w:top"), borders.top);
        parseParagraphBorderNode(border_group_node.child("w:bottom"), borders.bottom);
        parseParagraphBorderNode(border_group_node.child("w:left"), borders.left);
        parseParagraphBorderNode(border_group_node.child("w:right"), borders.right);
    }

} // namespace

// ============================================================
// parseRunProperties
// ============================================================
void parseRunProperties(pugi::xml_node run_properties, CoreLogic::InputTextRun& run, const ThemeFonts& theme) {
    if (!run_properties) {
        return;
    }

    pugi::xml_node fonts_node = run_properties.child("w:rFonts");
    if (fonts_node) {
        std::string ascii_font = fonts_node.attribute("w:ascii").as_string();
        std::string high_ansi_font = fonts_node.attribute("w:hAnsi").as_string();
        std::string east_asia_font = fonts_node.attribute("w:eastAsia").as_string();
        const std::string complex_script_font = fonts_node.attribute("w:cs").as_string();

        if (ascii_font.empty()) {
            ascii_font = theme.resolve(fonts_node.attribute("w:asciiTheme").as_string());
        }
        if (high_ansi_font.empty()) {
            high_ansi_font = theme.resolve(fonts_node.attribute("w:hAnsiTheme").as_string());
        }
        if (east_asia_font.empty()) {
            east_asia_font = theme.resolve(fonts_node.attribute("w:eastAsiaTheme").as_string());
        }

        if (!ascii_font.empty()) {
            run.font_family = ascii_font;
        } else if (!high_ansi_font.empty()) {
            run.font_family = high_ansi_font;
        } else if (!east_asia_font.empty()) {
            run.font_family = east_asia_font;
        }

        if (!complex_script_font.empty()) {
            run.complex_script_font = complex_script_font;
        }
    }

    pugi::xml_node size_node = run_properties.child("w:sz");
    if (size_node) {
        const int size_value = size_node.attribute("w:val").as_int();
        if (size_value > 0) {
            run.font_size = size_value / 2.0f;
        }
    }

    pugi::xml_node complex_script_size_node = run_properties.child("w:szCs");
    if (complex_script_size_node) {
        const int complex_script_size_value = complex_script_size_node.attribute("w:val").as_int();
        if (complex_script_size_value > 0) {
            run.complex_script_font_size = complex_script_size_value / 2.0f;
        }
    }

    if (pugi::xml_node bold_node = run_properties.child("w:b")) {
        run.is_bold = isFormattingEnabled(bold_node);
    }
    if (pugi::xml_node italic_node = run_properties.child("w:i")) {
        run.is_italic = isFormattingEnabled(italic_node);
    }

    pugi::xml_node strike_node = run_properties.child("w:strike");
    pugi::xml_node double_strike_node = run_properties.child("w:dstrike");
    if (strike_node || double_strike_node) {
        run.is_strikethrough = isFormattingEnabled(strike_node) || isFormattingEnabled(double_strike_node);
    }

    if (pugi::xml_node small_caps_node = run_properties.child("w:smallCaps")) {
        run.is_small_caps = isFormattingEnabled(small_caps_node);
    }
    if (pugi::xml_node all_caps_node = run_properties.child("w:caps")) {
        run.is_all_caps = isFormattingEnabled(all_caps_node);
    }

    pugi::xml_node underline_node = run_properties.child("w:u");
    if (underline_node) {
        run.underline_style = parseUnderlineStyle(underline_node.attribute("w:val").as_string());
        run.is_underline = (run.underline_style != CoreLogic::UnderlineStyle::None);
    }

    pugi::xml_node color_node = run_properties.child("w:color");
    if (color_node) {
        const std::string raw_color_value = color_node.attribute("w:val").as_string();
        if (toLowercaseAscii(raw_color_value) == "auto") {
            run.text_color = "auto";
        } else {
            const std::string normalized_color = normalizeOptionalHexColor(raw_color_value);
            if (!normalized_color.empty()) {
                run.text_color = normalized_color;
            }
        }
    }

    pugi::xml_node highlight_node = run_properties.child("w:highlight");
    if (highlight_node) {
        const std::string raw_highlight_value = highlight_node.attribute("w:val").as_string();
        if (toLowercaseAscii(raw_highlight_value) == "none") {
            run.highlight_color.clear();
        } else {
            const std::string mapped_highlight_hex = mapHighlightColorNameToHex(raw_highlight_value);
            if (!mapped_highlight_hex.empty()) {
                run.highlight_color = mapped_highlight_hex;
            }
        }
    }

    pugi::xml_node vertical_alignment_node = run_properties.child("w:vertAlign");
    if (vertical_alignment_node) {
        const std::string alignment_value = vertical_alignment_node.attribute("w:val").as_string();
        if (alignment_value == "superscript") {
            run.vertical_alignment = CoreLogic::VerticalAlignment::Superscript;
        } else if (alignment_value == "subscript") {
            run.vertical_alignment = CoreLogic::VerticalAlignment::Subscript;
        } else if (alignment_value == "baseline") {
            run.vertical_alignment = CoreLogic::VerticalAlignment::Baseline;
        }
    }

    pugi::xml_node character_spacing_node = run_properties.child("w:spacing");
    if (character_spacing_node) {
        const int spacing_value = character_spacing_node.attribute("w:val").as_int();
        run.character_spacing_in_points = spacing_value / 20.0f;
    }

    pugi::xml_node position_node = run_properties.child("w:position");
    if (position_node) {
        const int position_value = position_node.attribute("w:val").as_int();
        run.baseline_shift_in_points = position_value / 2.0f;
    }

    pugi::xml_node shading_node = run_properties.child("w:shd");
    if (shading_node) {
        const std::string raw_shading_fill = shading_node.attribute("w:fill").as_string();
        const std::string normalized_shading_fill = normalizeOptionalHexColor(raw_shading_fill);
        if (!normalized_shading_fill.empty()) {
            run.shading_fill = normalized_shading_fill;
        } else if (toLowercaseAscii(raw_shading_fill) == "clear" || toLowercaseAscii(raw_shading_fill) == "none") {
            run.shading_fill.clear();
        }
    }

    pugi::xml_node kern_node = run_properties.child("w:kern");
    if (kern_node) {
        const int kern_value = kern_node.attribute("w:val").as_int();
        if (kern_value > 0) {
            run.kern_in_points = kern_value / 20.0f;
        }
    }

    pugi::xml_node language_node = run_properties.child("w:lang");
    if (language_node) {
        const std::string language_value = language_node.attribute("w:val").as_string();
        if (!language_value.empty()) {
            run.language = language_value;
        }
    }
}

// ============================================================
// parseParagraphPropertiesInto
// ============================================================
void parseParagraphPropertiesInto(pugi::xml_node paragraph_properties, CoreLogic::ParagraphFormat& format) {
    if (!paragraph_properties) {
        return;
    }

    pugi::xml_node justification_node = paragraph_properties.child("w:jc");
    if (justification_node) {
        const std::string justification_value = justification_node.attribute("w:val").as_string();
        if (justification_value == "center") {
            format.alignment_type = CoreLogic::ParagraphFormat::AlignmentType::Center;
        } else if (justification_value == "right" || justification_value == "end") {
            format.alignment_type = CoreLogic::ParagraphFormat::AlignmentType::Right;
        } else if (justification_value == "both" || justification_value == "distribute") {
            format.alignment_type = CoreLogic::ParagraphFormat::AlignmentType::Justify;
        } else {
            format.alignment_type = CoreLogic::ParagraphFormat::AlignmentType::Left;
        }
    }

    pugi::xml_node spacing_node = paragraph_properties.child("w:spacing");
    if (spacing_node) {
        resolveParagraphSpacingEdge(
            spacing_node,
            "w:before",
            "w:beforeAutospacing",
            format.space_before_in_points
        );
        resolveParagraphSpacingEdge(
            spacing_node,
            "w:after",
            "w:afterAutospacing",
            format.space_after_in_points
        );

        const pugi::xml_attribute line_rule_attribute = spacing_node.attribute("w:lineRule");
        const pugi::xml_attribute line_value_attribute = spacing_node.attribute("w:line");
        if (line_rule_attribute || line_value_attribute) {
            const std::string line_rule = line_rule_attribute.as_string();
            if (line_rule == "exact") {
                format.line_spacing_rule = CoreLogic::ParagraphFormat::LineSpacingRule::Exact;
                format.line_spacing_multiplier = 0.0f;
            } else if (line_rule == "atLeast") {
                format.line_spacing_rule = CoreLogic::ParagraphFormat::LineSpacingRule::AtLeast;
                format.line_spacing_multiplier = 0.0f;
            } else {
                format.line_spacing_rule = CoreLogic::ParagraphFormat::LineSpacingRule::Proportional;
                format.line_spacing_in_points = 0.0f;
            }

            if (line_value_attribute) {
                const int line_value = line_value_attribute.as_int();
                if (line_value > 0) {
                    if (format.line_spacing_rule == CoreLogic::ParagraphFormat::LineSpacingRule::Exact ||
                        format.line_spacing_rule == CoreLogic::ParagraphFormat::LineSpacingRule::AtLeast) {
                        format.line_spacing_in_points = line_value / 20.0f;
                    } else {
                        format.line_spacing_multiplier = line_value / 240.0f;
                    }
                }
            }
        }
    }

    pugi::xml_node indent_node = paragraph_properties.child("w:ind");
    if (indent_node) {
        pugi::xml_attribute left_attribute = indent_node.attribute("w:left");
        if (!left_attribute) {
            left_attribute = indent_node.attribute("w:start");
        }
        if (left_attribute) {
            format.indent_left_in_points = left_attribute.as_int() / 20.0f;
        }
        if (indent_node.attribute("w:firstLine")) {
            format.indent_first_line_in_points = indent_node.attribute("w:firstLine").as_int() / 20.0f;
        }
        if (indent_node.attribute("w:hanging")) {
            format.hanging_indent_in_points = indent_node.attribute("w:hanging").as_int() / 20.0f;
        }

        pugi::xml_attribute right_attribute = indent_node.attribute("w:right");
        if (!right_attribute) {
            right_attribute = indent_node.attribute("w:end");
        }
        if (right_attribute) {
            format.indent_right_in_points = right_attribute.as_int() / 20.0f;
        }
    }

    pugi::xml_node widow_control_node = paragraph_properties.child("w:widowControl");
    if (widow_control_node) {
        format.widow_orphan_control = isFormattingEnabled(widow_control_node);
    }

    if (pugi::xml_node page_break_before_node = paragraph_properties.child("w:pageBreakBefore")) {
        format.page_break_before = isFormattingEnabled(page_break_before_node);
    }
    if (pugi::xml_node keep_next_node = paragraph_properties.child("w:keepNext")) {
        format.keep_with_next = isFormattingEnabled(keep_next_node);
    }
    if (pugi::xml_node keep_lines_node = paragraph_properties.child("w:keepLines")) {
        format.keep_lines = isFormattingEnabled(keep_lines_node);
    }

    pugi::xml_node shading_node = paragraph_properties.child("w:shd");
    if (shading_node) {
        const std::string raw_shading_fill = shading_node.attribute("w:fill").as_string();
        const std::string normalized_shading_fill = normalizeOptionalHexColor(raw_shading_fill);
        if (!normalized_shading_fill.empty()) {
            format.shading_fill = normalized_shading_fill;
        } else if (toLowercaseAscii(raw_shading_fill) == "clear" || toLowercaseAscii(raw_shading_fill) == "none") {
            format.shading_fill.clear();
        }
    }

    pugi::xml_node borders_node = paragraph_properties.child("w:pBdr");
    if (borders_node) {
        parseBorderGroup(borders_node, format.borders);
    }

    pugi::xml_node outline_level_node = paragraph_properties.child("w:outlineLvl");
    if (outline_level_node) {
        format.outline_level = outline_level_node.attribute("w:val").as_int(-1);
    }

    if (pugi::xml_node contextual_spacing_node = paragraph_properties.child("w:contextualSpacing")) {
        format.contextual_spacing = isFormattingEnabled(contextual_spacing_node);
    }

    pugi::xml_node tabs_node = paragraph_properties.child("w:tabs");
    if (tabs_node) {
        for (pugi::xml_node tab_node = tabs_node.child("w:tab");
             tab_node;
             tab_node = tab_node.next_sibling("w:tab")) {
            const std::string tab_value = tab_node.attribute("w:val").as_string("left");
            const float position_in_points = tab_node.attribute("w:pos").as_int() / 20.0f;

            format.tab_stops.erase(
                std::remove_if(
                    format.tab_stops.begin(),
                    format.tab_stops.end(),
                    [position_in_points](const CoreLogic::TabStop& existing_tab_stop) {
                        return std::abs(existing_tab_stop.position_in_points - position_in_points) < 1.0f;
                    }
                ),
                format.tab_stops.end()
            );

            if (tab_value == "clear") {
                continue;
            }

            CoreLogic::TabStop newly_created_tab_stop;
            newly_created_tab_stop.position_in_points = position_in_points;

            if (tab_value == "center") {
                newly_created_tab_stop.alignment_type = CoreLogic::TabStop::AlignmentType::Center;
            } else if (tab_value == "right") {
                newly_created_tab_stop.alignment_type = CoreLogic::TabStop::AlignmentType::Right;
            } else if (tab_value == "decimal") {
                newly_created_tab_stop.alignment_type = CoreLogic::TabStop::AlignmentType::Decimal;
            } else if (tab_value == "bar") {
                newly_created_tab_stop.alignment_type = CoreLogic::TabStop::AlignmentType::Bar;
            } else {
                newly_created_tab_stop.alignment_type = CoreLogic::TabStop::AlignmentType::Left;
            }

            const std::string leader_value = tab_node.attribute("w:leader").as_string();
            if (leader_value == "dot") {
                newly_created_tab_stop.leader_type = CoreLogic::TabStop::LeaderType::Dot;
            } else if (leader_value == "hyphen") {
                newly_created_tab_stop.leader_type = CoreLogic::TabStop::LeaderType::Hyphen;
            } else if (leader_value == "underscore") {
                newly_created_tab_stop.leader_type = CoreLogic::TabStop::LeaderType::Underscore;
            } else if (leader_value == "middleDot") {
                newly_created_tab_stop.leader_type = CoreLogic::TabStop::LeaderType::MiddleDot;
            } else {
                newly_created_tab_stop.leader_type = CoreLogic::TabStop::LeaderType::None;
            }

            format.tab_stops.push_back(newly_created_tab_stop);
        }

        std::sort(
            format.tab_stops.begin(),
            format.tab_stops.end(),
            [](const CoreLogic::TabStop& first_tab_stop, const CoreLogic::TabStop& second_tab_stop) {
                return first_tab_stop.position_in_points < second_tab_stop.position_in_points;
            }
        );
    }
}

// ============================================================
// extractParagraphProperties
// ============================================================
void extractParagraphProperties(pugi::xml_node paragraph_node, CoreLogic::InputParagraph& paragraph) {
    parseParagraphPropertiesInto(paragraph_node.child("w:pPr"), paragraph.paragraph_format);
}

} // namespace internal
} // namespace DocumentReaders