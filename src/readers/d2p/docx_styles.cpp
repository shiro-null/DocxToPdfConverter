#include <pugixml.hpp>
#include <string>
#include <vector>

#include "docx_internal.h"

using namespace CoreLogic;

namespace DocumentReaders {
namespace internal {

    // Đúng nếu thẻ định dạng được BẬT (không có w:val hoặc w:val khác 0/false/off/none)
    bool isFormattingEnabled(pugi::xml_node format_node) {
        if (!format_node) return false;
        pugi::xml_attribute val_attribute = format_node.attribute("w:val");
        if (!val_attribute) return true;
        std::string val = val_attribute.as_string();
        return !(val == "0" || val == "false" || val == "off" || val == "none");
    }

    UnderlineStyle parseUnderlineStyle(const std::string& val) {
        if (val == "double") return UnderlineStyle::Double;
        if (val == "thick") return UnderlineStyle::Thick;
        if (val == "dotted") return UnderlineStyle::Dotted;
        if (val == "dash" || val == "dashed") return UnderlineStyle::Dashed;
        if (val == "dotDash") return UnderlineStyle::DotDash;
        if (val == "dotDotDash") return UnderlineStyle::DotDotDash;
        if (val == "wave") return UnderlineStyle::Wave;
        if (val == "words") return UnderlineStyle::Words;
        if (val == "none") return UnderlineStyle::None;
        return UnderlineStyle::Single;
    }

    void parseParagraphBorderNode(const pugi::xml_node border_node, ParagraphBorder& border) {
        if (!border_node) {
            return;
        }

        std::string border_val = border_node.attribute("w:val").as_string();
        if (border_val.empty() || border_val == "none" || border_val == "nil") {
            return;
        }

        border.has_border = true;
        int sz_val = border_node.attribute("w:sz").as_int();
        if (sz_val > 0) {
            border.thickness_in_points = sz_val / 8.0f;
        }
        std::string color_val = border_node.attribute("w:color").as_string();
        if (!color_val.empty() && color_val != "auto") {
            border.color = color_val[0] == '#' ? color_val : "#" + color_val;
        }
    }

    void parseBorderGroup(const pugi::xml_node border_group_node, ParagraphBorders& borders) {
        if (!border_group_node) {
            return;
        }

        parseParagraphBorderNode(border_group_node.child("w:top"), borders.top);
        parseParagraphBorderNode(border_group_node.child("w:bottom"), borders.bottom);
        parseParagraphBorderNode(border_group_node.child("w:left"), borders.left);
        parseParagraphBorderNode(border_group_node.child("w:right"), borders.right);
    }

    // Phân tích thuộc tính run trực tiếp; run được KHỞI TẠO trước đó từ
    // docDefaults + chuỗi style (xem StylesDefinition) nên không đặt lại
    // giá trị mặc định tại đây. theme dùng để giải w:asciiTheme/w:hAnsiTheme.
    void parseRunProperties(pugi::xml_node rPr, InputTextRun& run, const ThemeFonts& theme) {
        if (!rPr) return;

        // Tên phông chữ: w:rFonts (ưu tiên ascii -> hAnsi -> eastAsia, có giải theme)
        pugi::xml_node rFonts_node = rPr.child("w:rFonts");
        if (rFonts_node) {
            std::string ascii_font = rFonts_node.attribute("w:ascii").as_string();
            std::string h_ansi_font = rFonts_node.attribute("w:hAnsi").as_string();
            std::string east_asia_font = rFonts_node.attribute("w:eastAsia").as_string();

            if (ascii_font.empty()) {
                ascii_font = theme.resolve(rFonts_node.attribute("w:asciiTheme").as_string());
            }
            if (h_ansi_font.empty()) {
                h_ansi_font = theme.resolve(rFonts_node.attribute("w:hAnsiTheme").as_string());
            }
            if (east_asia_font.empty()) {
                east_asia_font = theme.resolve(rFonts_node.attribute("w:eastAsiaTheme").as_string());
            }

            if (!ascii_font.empty()) {
                run.font_family = ascii_font;
            } else if (!h_ansi_font.empty()) {
                run.font_family = h_ansi_font;
            } else if (!east_asia_font.empty()) {
                run.font_family = east_asia_font;
            }
        }

        // Cỡ chữ: w:sz dùng đơn vị nửa điểm (half-points): 26 = 13pt
        pugi::xml_node sz_node = rPr.child("w:sz");
        if (sz_node) {
            int sz_val = sz_node.attribute("w:val").as_int();
            if (sz_val > 0) {
                run.font_size = sz_val / 2.0f;
            }
        }

        run.is_bold = isFormattingEnabled(rPr.child("w:b"));
        run.is_italic = isFormattingEnabled(rPr.child("w:i"));
        run.is_strikethrough = isFormattingEnabled(rPr.child("w:strike"))
                            || isFormattingEnabled(rPr.child("w:dstrike"));
        run.is_small_caps = isFormattingEnabled(rPr.child("w:smallCaps"));
        run.is_all_caps = isFormattingEnabled(rPr.child("w:caps"));

        // Gạch chân: w:u (kèm kiểu gạch chân)
        pugi::xml_node u_node = rPr.child("w:u");
        if (u_node) {
            run.underline_style = parseUnderlineStyle(u_node.attribute("w:val").as_string());
        }
        run.is_underline = (run.underline_style != UnderlineStyle::None);

        // Màu chữ: w:color (mã hex 6 ký tự)
        pugi::xml_node color_node = rPr.child("w:color");
        if (color_node) {
            std::string color_val = color_node.attribute("w:val").as_string();
            if (!color_val.empty() && color_val != "auto") {
                run.text_color = "#" + color_val;
            }
        }

        // Tô highlight: w:highlight
        pugi::xml_node highlight_node = rPr.child("w:highlight");
        if (highlight_node) {
            std::string highlight_val = highlight_node.attribute("w:val").as_string();
            if (!highlight_val.empty()) {
                run.highlight_color = highlight_val;
            }
        }

        // Chỉ số trên/dưới: w:vertAlign
        pugi::xml_node vert_align_node = rPr.child("w:vertAlign");
        if (vert_align_node) {
            std::string vert_align_val = vert_align_node.attribute("w:val").as_string();
            if (vert_align_val == "superscript") {
                run.vertical_alignment = VerticalAlignment::Superscript;
            } else if (vert_align_val == "subscript") {
                run.vertical_alignment = VerticalAlignment::Subscript;
            }
        }

        // Giãn cách ký tự: w:spacing (đơn vị twips -> points)
        pugi::xml_node character_spacing_node = rPr.child("w:spacing");
        if (character_spacing_node) {
            int spacing_val = character_spacing_node.attribute("w:val").as_int();
            run.character_spacing_in_points = spacing_val / 20.0f;
        }

        pugi::xml_node position_node = rPr.child("w:position");
        if (position_node) {
            int position_val = position_node.attribute("w:val").as_int();
            run.baseline_shift_in_points = position_val / 2.0f;
        }

        pugi::xml_node shading_node = rPr.child("w:shd");
        if (shading_node) {
            std::string shading_fill = shading_node.attribute("w:fill").as_string();
            if (!shading_fill.empty()) {
                run.shading_fill = shading_fill;
            }
        }

        pugi::xml_node kern_node = rPr.child("w:kern");
        if (kern_node) {
            int kern_val = kern_node.attribute("w:val").as_int();
            if (kern_val > 0) {
                run.kern_in_points = kern_val / 20.0f;
            }
        }

        pugi::xml_node r_fonts_node = rPr.child("w:rFonts");
        if (r_fonts_node) {
            run.complex_script_font = r_fonts_node.attribute("w:cs").as_string();
        }

        pugi::xml_node sz_cs_node = rPr.child("w:szCs");
        if (sz_cs_node) {
            int sz_cs_val = sz_cs_node.attribute("w:val").as_int();
            if (sz_cs_val > 0) {
                run.complex_script_font_size = sz_cs_val / 2.0f;
            }
        }

        pugi::xml_node lang_node = rPr.child("w:lang");
        if (lang_node) {
            std::string language_val = lang_node.attribute("w:val").as_string();
            if (!language_val.empty()) {
                run.language = language_val;
            }
        }
    }

    // Phân tích thuộc tính đoạn văn TRỰC TIẾP (từ w:pPr) và GỘP vào format.
    // Không đặt lại giá trị mặc định: format đã được khởi tạo từ docDefaults
    // và chuỗi style (xem StylesDefinition).
    void parseParagraphPropertiesInto(pugi::xml_node pPr, ParagraphFormat& format) {
        if (!pPr) return;

        pugi::xml_node jc = pPr.child("w:jc");
        if (jc) {
            std::string val = jc.attribute("w:val").as_string();
            if (val == "center") {
                format.alignment_type = ParagraphFormat::AlignmentType::Center;
            } else if (val == "right") {
                format.alignment_type = ParagraphFormat::AlignmentType::Right;
            } else if (val == "both") {
                format.alignment_type = ParagraphFormat::AlignmentType::Justify;
            } else {
                format.alignment_type = ParagraphFormat::AlignmentType::Left;
            }
        }

        pugi::xml_node spacing = pPr.child("w:spacing");
        if (spacing) {
            if (spacing.attribute("w:before")) {
                format.space_before_in_points = spacing.attribute("w:before").as_int() / 20.0f;
            }
            if (spacing.attribute("w:after")) {
                format.space_after_in_points = spacing.attribute("w:after").as_int() / 20.0f;
            }

            std::string line_rule = spacing.attribute("w:lineRule").as_string();
            if (line_rule == "exact") {
                format.line_spacing_rule = ParagraphFormat::LineSpacingRule::Exact;
            } else if (line_rule == "atLeast") {
                format.line_spacing_rule = ParagraphFormat::LineSpacingRule::AtLeast;
            } else {
                format.line_spacing_rule = ParagraphFormat::LineSpacingRule::Proportional;
            }

            int line_val = spacing.attribute("w:line").as_int();
            if (line_val > 0) {
                if (format.line_spacing_rule == ParagraphFormat::LineSpacingRule::Exact ||
                    format.line_spacing_rule == ParagraphFormat::LineSpacingRule::AtLeast) {
                    format.line_spacing_in_points = line_val / 20.0f;
                } else {
                    format.line_spacing_multiplier = line_val / 240.0f;
                }
            }
        }

        pugi::xml_node ind = pPr.child("w:ind");
        if (ind) {
            if (ind.attribute("w:left")) {
                format.indent_left_in_points = ind.attribute("w:left").as_int() / 20.0f;
            }
            if (ind.attribute("w:firstLine")) {
                format.indent_first_line_in_points = ind.attribute("w:firstLine").as_int() / 20.0f;
            }
            if (ind.attribute("w:hanging")) {
                format.hanging_indent_in_points = ind.attribute("w:hanging").as_int() / 20.0f;
            }
        }

        pugi::xml_node widowControl = pPr.child("w:widowControl");
        if (widowControl) {
            std::string val = widowControl.attribute("w:val").as_string();
            if (val == "0" || val == "false") {
                format.widow_orphan_control = false;
            } else {
                format.widow_orphan_control = true;
            }
        }

        // Ngắt trang trước đoạn: w:pageBreakBefore
        if (pPr.child("w:pageBreakBefore")) {
            format.page_break_before = isFormattingEnabled(pPr.child("w:pageBreakBefore"));
        }

        // Giữ cùng trang / giữ các dòng: w:keepNext / w:keepLines
        if (pPr.child("w:keepNext")) {
            format.keep_with_next = isFormattingEnabled(pPr.child("w:keepNext"));
        }
        if (pPr.child("w:keepLines")) {
            format.keep_lines = isFormattingEnabled(pPr.child("w:keepLines"));
        }

        pugi::xml_node shading_node = pPr.child("w:shd");
        if (shading_node) {
            std::string shading_fill = shading_node.attribute("w:fill").as_string();
            if (!shading_fill.empty()) {
                format.shading_fill = shading_fill;
            }
        }

        pugi::xml_node p_borders_node = pPr.child("w:pBdr");
        if (p_borders_node) {
            parseBorderGroup(p_borders_node, format.borders);
        }

        pugi::xml_node outline_level_node = pPr.child("w:outlineLvl");
        if (outline_level_node) {
            format.outline_level = outline_level_node.attribute("w:val").as_int(-1);
        }

        if (pPr.child("w:contextualSpacing")) {
            format.contextual_spacing = isFormattingEnabled(pPr.child("w:contextualSpacing"));
        }

        // Tab stop: w:tabs/w:tab
        pugi::xml_node tabs_node = pPr.child("w:tabs");
        if (tabs_node) {
            for (pugi::xml_node tab_node = tabs_node.child("w:tab"); tab_node; tab_node = tab_node.next_sibling("w:tab")) {
                TabStop tab_stop;
                tab_stop.position_in_points = tab_node.attribute("w:pos").as_int() / 20.0f;

                std::string tab_val = tab_node.attribute("w:val").as_string();
                if (tab_val == "center") {
                    tab_stop.alignment_type = TabStop::AlignmentType::Center;
                } else if (tab_val == "right") {
                    tab_stop.alignment_type = TabStop::AlignmentType::Right;
                } else if (tab_val == "decimal") {
                    tab_stop.alignment_type = TabStop::AlignmentType::Decimal;
                } else if (tab_val == "bar") {
                    tab_stop.alignment_type = TabStop::AlignmentType::Bar;
                }

                std::string leader_val = tab_node.attribute("w:leader").as_string();
                if (leader_val == "dot") {
                    tab_stop.leader_type = TabStop::LeaderType::Dot;
                } else if (leader_val == "hyphen") {
                    tab_stop.leader_type = TabStop::LeaderType::Hyphen;
                } else if (leader_val == "underscore") {
                    tab_stop.leader_type = TabStop::LeaderType::Underscore;
                } else if (leader_val == "middleDot") {
                    tab_stop.leader_type = TabStop::LeaderType::MiddleDot;
                }

                format.tab_stops.push_back(tab_stop);
            }
        }
    }

    void extractParagraphProperties(pugi::xml_node p_node, InputParagraph& para) {
        parseParagraphPropertiesInto(p_node.child("w:pPr"), para.paragraph_format);
    }

} // namespace internal
} // namespace DocumentReaders
