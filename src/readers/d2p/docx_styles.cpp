#include "readers/d2p/docx_styles.h"
#include <algorithm>
#include <cmath>

namespace DocumentReaders {
namespace internal {

namespace {
    bool isFormattingEnabled(pugi::xml_node format_node) {
        if (!format_node) return false;
        pugi::xml_attribute value_attribute = format_node.attribute("w:val");
        if (!value_attribute) return true;
        std::string value = value_attribute.as_string();
        return !(value == "0" || value == "false" || value == "off" || value == "none");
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
        if (!border_node) return;
        std::string border_value = border_node.attribute("w:val").as_string();
        if (border_value.empty() || border_value == "none" || border_value == "nil") return;
        border.has_border = true;
        int size_value = border_node.attribute("w:sz").as_int();
        if (size_value > 0) border.thickness_in_points = size_value / 8.0f;
        std::string color_value = border_node.attribute("w:color").as_string();
        if (!color_value.empty() && color_value != "auto")
            border.color = color_value[0] == '#' ? color_value : "#" + color_value;
    }

    void parseBorderGroup(const pugi::xml_node border_group_node, CoreLogic::ParagraphBorders& borders) {
        if (!border_group_node) return;
        parseParagraphBorderNode(border_group_node.child("w:top"), borders.top);
        parseParagraphBorderNode(border_group_node.child("w:bottom"), borders.bottom);
        parseParagraphBorderNode(border_group_node.child("w:left"), borders.left);
        parseParagraphBorderNode(border_group_node.child("w:right"), borders.right);
    }
} // anonymous namespace

// ============================================================
// parseRunProperties
// ============================================================
void parseRunProperties(pugi::xml_node run_properties, CoreLogic::InputTextRun& run, const ThemeFonts& theme) {
    if (!run_properties) return;

    pugi::xml_node fonts_node = run_properties.child("w:rFonts");
    if (fonts_node) {
        std::string ascii_font = fonts_node.attribute("w:ascii").as_string();
        std::string h_ansi_font = fonts_node.attribute("w:hAnsi").as_string();
        std::string east_asia_font = fonts_node.attribute("w:eastAsia").as_string();
        std::string complex_script_font = fonts_node.attribute("w:cs").as_string();

        if (ascii_font.empty()) ascii_font = theme.resolve(fonts_node.attribute("w:asciiTheme").as_string());
        if (h_ansi_font.empty()) h_ansi_font = theme.resolve(fonts_node.attribute("w:hAnsiTheme").as_string());
        if (east_asia_font.empty()) east_asia_font = theme.resolve(fonts_node.attribute("w:eastAsiaTheme").as_string());

        if (!ascii_font.empty()) run.font_family = ascii_font;
        else if (!h_ansi_font.empty()) run.font_family = h_ansi_font;
        else if (!east_asia_font.empty()) run.font_family = east_asia_font;

        if (!complex_script_font.empty()) {
            run.complex_script_font = complex_script_font;
        }
    }

    pugi::xml_node size_node = run_properties.child("w:sz");
    if (size_node) {
        int size_value = size_node.attribute("w:val").as_int();
        if (size_value > 0) {
            run.font_size = size_value / 2.0f;
        }
    }

    pugi::xml_node complex_script_size_node = run_properties.child("w:szCs");
    if (complex_script_size_node) {
        int complex_script_size_value = complex_script_size_node.attribute("w:val").as_int();
        if (complex_script_size_value > 0) {
            run.complex_script_font_size = complex_script_size_value / 2.0f;
        }
    }

    run.is_bold = isFormattingEnabled(run_properties.child("w:b"));
    run.is_italic = isFormattingEnabled(run_properties.child("w:i"));
    run.is_strikethrough = isFormattingEnabled(run_properties.child("w:strike")) ||
                           isFormattingEnabled(run_properties.child("w:dstrike"));
    run.is_small_caps = isFormattingEnabled(run_properties.child("w:smallCaps"));
    run.is_all_caps = isFormattingEnabled(run_properties.child("w:caps"));

    pugi::xml_node underline_node = run_properties.child("w:u");
    if (underline_node) {
        run.underline_style = parseUnderlineStyle(underline_node.attribute("w:val").as_string());
    }
    run.is_underline = (run.underline_style != CoreLogic::UnderlineStyle::None);

    pugi::xml_node color_node = run_properties.child("w:color");
    if (color_node) {
        std::string color_value = color_node.attribute("w:val").as_string();
        if (!color_value.empty() && color_value != "auto")
            run.text_color = "#" + color_value;
    }

    pugi::xml_node highlight_node = run_properties.child("w:highlight");
    if (highlight_node) {
        std::string highlight_value = highlight_node.attribute("w:val").as_string();
        if (!highlight_value.empty()) run.highlight_color = highlight_value;
    }

    pugi::xml_node vertical_alignment_node = run_properties.child("w:vertAlign");
    if (vertical_alignment_node) {
        std::string alignment_value = vertical_alignment_node.attribute("w:val").as_string();
        if (alignment_value == "superscript") run.vertical_alignment = CoreLogic::VerticalAlignment::Superscript;
        else if (alignment_value == "subscript") run.vertical_alignment = CoreLogic::VerticalAlignment::Subscript;
    }

    pugi::xml_node character_spacing_node = run_properties.child("w:spacing");
    if (character_spacing_node) {
        int spacing_value = character_spacing_node.attribute("w:val").as_int();
        run.character_spacing_in_points = spacing_value / 20.0f;
    }

    pugi::xml_node position_node = run_properties.child("w:position");
    if (position_node) {
        int position_value = position_node.attribute("w:val").as_int();
        run.baseline_shift_in_points = position_value / 2.0f;
    }

    pugi::xml_node shading_node = run_properties.child("w:shd");
    if (shading_node) {
        std::string shading_fill = shading_node.attribute("w:fill").as_string();
        if (!shading_fill.empty()) run.shading_fill = shading_fill;
    }

    pugi::xml_node kern_node = run_properties.child("w:kern");
    if (kern_node) {
        int kern_value = kern_node.attribute("w:val").as_int();
        if (kern_value > 0) run.kern_in_points = kern_value / 20.0f;
    }

    pugi::xml_node language_node = run_properties.child("w:lang");
    if (language_node) {
        std::string language_value = language_node.attribute("w:val").as_string();
        if (!language_value.empty()) run.language = language_value;
    }
}

// ============================================================
// parseParagraphPropertiesInto
// ============================================================
void parseParagraphPropertiesInto(pugi::xml_node paragraph_properties, CoreLogic::ParagraphFormat& format) {
    if (!paragraph_properties) return;

    pugi::xml_node justification_node = paragraph_properties.child("w:jc");
    if (justification_node) {
        std::string value = justification_node.attribute("w:val").as_string();
        if (value == "center") format.alignment_type = CoreLogic::ParagraphFormat::AlignmentType::Center;
        else if (value == "right") format.alignment_type = CoreLogic::ParagraphFormat::AlignmentType::Right;
        else if (value == "both") format.alignment_type = CoreLogic::ParagraphFormat::AlignmentType::Justify;
        else format.alignment_type = CoreLogic::ParagraphFormat::AlignmentType::Left;
    }

    pugi::xml_node spacing_node = paragraph_properties.child("w:spacing");
    if (spacing_node) {
        if (spacing_node.attribute("w:before"))
            format.space_before_in_points = spacing_node.attribute("w:before").as_int() / 20.0f;
        if (spacing_node.attribute("w:after"))
            format.space_after_in_points = spacing_node.attribute("w:after").as_int() / 20.0f;

        std::string line_rule = spacing_node.attribute("w:lineRule").as_string();
        if (line_rule == "exact") format.line_spacing_rule = CoreLogic::ParagraphFormat::LineSpacingRule::Exact;
        else if (line_rule == "atLeast") format.line_spacing_rule = CoreLogic::ParagraphFormat::LineSpacingRule::AtLeast;
        else format.line_spacing_rule = CoreLogic::ParagraphFormat::LineSpacingRule::Proportional;

        int line_value = spacing_node.attribute("w:line").as_int();
        if (line_value > 0) {
            if (format.line_spacing_rule == CoreLogic::ParagraphFormat::LineSpacingRule::Exact ||
                format.line_spacing_rule == CoreLogic::ParagraphFormat::LineSpacingRule::AtLeast)
                format.line_spacing_in_points = line_value / 20.0f;
            else
                format.line_spacing_multiplier = line_value / 240.0f;
        }
    }

    pugi::xml_node indent_node = paragraph_properties.child("w:ind");
    if (indent_node) {
        if (indent_node.attribute("w:left"))
            format.indent_left_in_points = indent_node.attribute("w:left").as_int() / 20.0f;
        if (indent_node.attribute("w:firstLine"))
            format.indent_first_line_in_points = indent_node.attribute("w:firstLine").as_int() / 20.0f;
        if (indent_node.attribute("w:hanging"))
            format.hanging_indent_in_points = indent_node.attribute("w:hanging").as_int() / 20.0f;

        // Bổ sung bóc tách w:right và w:end (lề phải đoạn văn)
        pugi::xml_attribute right_attr = indent_node.attribute("w:right");
        if (!right_attr) right_attr = indent_node.attribute("w:end");
        if (right_attr)
            format.indent_right_in_points = right_attr.as_int() / 20.0f;
    }

    pugi::xml_node widow_control_node = paragraph_properties.child("w:widowControl");
    if (widow_control_node) {
        std::string value = widow_control_node.attribute("w:val").as_string();
        format.widow_orphan_control = !(value == "0" || value == "false");
    } else {
        format.widow_orphan_control = true;
    }

    if (paragraph_properties.child("w:pageBreakBefore"))
        format.page_break_before = isFormattingEnabled(paragraph_properties.child("w:pageBreakBefore"));
    if (paragraph_properties.child("w:keepNext"))
        format.keep_with_next = isFormattingEnabled(paragraph_properties.child("w:keepNext"));
    if (paragraph_properties.child("w:keepLines"))
        format.keep_lines = isFormattingEnabled(paragraph_properties.child("w:keepLines"));

    pugi::xml_node shading_node = paragraph_properties.child("w:shd");
    if (shading_node) {
        std::string shading_fill = shading_node.attribute("w:fill").as_string();
        if (!shading_fill.empty()) format.shading_fill = shading_fill;
    }

    pugi::xml_node borders_node = paragraph_properties.child("w:pBdr");
    if (borders_node) parseBorderGroup(borders_node, format.borders);

    pugi::xml_node outline_level_node = paragraph_properties.child("w:outlineLvl");
    if (outline_level_node) format.outline_level = outline_level_node.attribute("w:val").as_int(-1);

    if (paragraph_properties.child("w:contextualSpacing"))
        format.contextual_spacing = isFormattingEnabled(paragraph_properties.child("w:contextualSpacing"));

    pugi::xml_node tabs_node = paragraph_properties.child("w:tabs");
    if (tabs_node) {
        for (pugi::xml_node tab_node = tabs_node.child("w:tab"); tab_node; tab_node = tab_node.next_sibling("w:tab")) {
            const std::string tab_value = tab_node.attribute("w:val").as_string("left");
            const float position_in_points = tab_node.attribute("w:pos").as_int() / 20.0f;

            if (tab_value == "clear") {
                format.tab_stops.erase(
                    std::remove_if(format.tab_stops.begin(), format.tab_stops.end(),
                        [position_in_points](const CoreLogic::TabStop& existing_tab_stop) {
                            return std::abs(existing_tab_stop.position_in_points - position_in_points) < 1.0f;
                        }),
                    format.tab_stops.end()
                );
                continue;
            }

            format.tab_stops.erase(
                std::remove_if(format.tab_stops.begin(), format.tab_stops.end(),
                    [position_in_points](const CoreLogic::TabStop& existing_tab_stop) {
                        return std::abs(existing_tab_stop.position_in_points - position_in_points) < 1.0f;
                    }),
                format.tab_stops.end()
            );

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

        std::sort(format.tab_stops.begin(), format.tab_stops.end(),
            [](const CoreLogic::TabStop& first_tab_stop, const CoreLogic::TabStop& second_tab_stop) {
                return first_tab_stop.position_in_points < second_tab_stop.position_in_points;
            });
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