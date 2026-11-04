#include "readers/d2p/docx_internal.h"
#include "readers/d2p/docx_styles.h"

#include <pugixml.hpp>
#include <set>
#include <algorithm>
#include <filesystem>
#include <fstream>

namespace DocumentReaders {
namespace internal {

// ============================================================
// ThemeFonts
// ============================================================
void ThemeFonts::load(const std::string& theme_xml_content) {
    if (theme_xml_content.empty()) return;

    pugi::xml_document document;
    if (!document.load_string(theme_xml_content.c_str())) return;

    pugi::xml_node font_scheme_node = document.child("a:theme").child("a:themeElements").child("a:fontScheme");
    if (!font_scheme_node) return;

    pugi::xml_node major_font_node = font_scheme_node.child("a:majorFont");
    if (major_font_node) {
        major_latin_font = major_font_node.child("a:latin").attribute("typeface").as_string();
        major_east_asia_font = major_font_node.child("a:ea").attribute("typeface").as_string();
    }

    pugi::xml_node minor_font_node = font_scheme_node.child("a:minorFont");
    if (minor_font_node) {
        minor_latin_font = minor_font_node.child("a:latin").attribute("typeface").as_string();
        minor_east_asia_font = minor_font_node.child("a:ea").attribute("typeface").as_string();
    }
}

std::string ThemeFonts::resolve(const std::string& theme_name) const {
    if (theme_name == "majorHAnsi" || theme_name == "majorAscii") return major_latin_font;
    if (theme_name == "minorHAnsi" || theme_name == "minorAscii") return minor_latin_font;
    if (theme_name == "majorEastAsia") return major_east_asia_font;
    if (theme_name == "minorEastAsia") return minor_east_asia_font;
    return "";
}

// ============================================================
// NumberingDefinition
// ============================================================
void NumberingDefinition::load(const std::string& numbering_xml_content) {
    if (numbering_xml_content.empty()) return;

    pugi::xml_document document;
    if (!document.load_string(numbering_xml_content.c_str())) return;

    pugi::xml_node numbering_node = document.child("w:numbering");
    if (!numbering_node) return;

    for (pugi::xml_node abstract_node = numbering_node.child("w:abstractNum");
         abstract_node; abstract_node = abstract_node.next_sibling("w:abstractNum")) {
        int abstract_id = abstract_node.attribute("w:abstractNumId").as_int(-1);
        if (abstract_id < 0) continue;

        std::array<NumberingLevel, 9> levels;
        for (pugi::xml_node level_node = abstract_node.child("w:lvl");
             level_node; level_node = level_node.next_sibling("w:lvl")) {
            int level_index = level_node.attribute("w:ilvl").as_int(-1);
            if (level_index < 0 || level_index >= 9) continue;

            NumberingLevel& current_level = levels[level_index];
            pugi::xml_node number_format_node = level_node.child("w:numFmt");
            if (number_format_node) {
                current_level.number_format = number_format_node.attribute("w:val").as_string("decimal");
            }
            pugi::xml_node level_text_node = level_node.child("w:lvlText");
            if (level_text_node) {
                current_level.level_text = level_text_node.attribute("w:val").as_string("%1.");
            }
            pugi::xml_node start_node = level_node.child("w:start");
            if (start_node) {
                current_level.start_value = start_node.attribute("w:val").as_int(1);
            }

            pugi::xml_node indent_node = level_node.child("w:pPr").child("w:ind");
            if (indent_node) {
                current_level.indent_left_in_points = indent_node.attribute("w:left").as_int() / 20.0f;
                current_level.hanging_indent_in_points = indent_node.attribute("w:hanging").as_int() / 20.0f;
            }

            pugi::xml_node fonts_node = level_node.child("w:rPr").child("w:rFonts");
            if (fonts_node) {
                current_level.font_family = fonts_node.attribute("w:ascii").as_string();
            }
        }
        abstract_numbering_levels_[abstract_id] = levels;
    }

    for (pugi::xml_node number_node = numbering_node.child("w:num");
         number_node; number_node = number_node.next_sibling("w:num")) {
        int numbering_id = number_node.attribute("w:numId").as_int(-1);
        pugi::xml_node abstract_id_node = number_node.child("w:abstractNumId");
        if (numbering_id < 0 || !abstract_id_node) continue;
        numbering_id_to_abstract_id_[numbering_id] = abstract_id_node.attribute("w:val").as_int(-1);
    }
}

const NumberingLevel* NumberingDefinition::getLevel(int numbering_id, int level_index) const {
    auto it = numbering_id_to_abstract_id_.find(numbering_id);
    if (it == numbering_id_to_abstract_id_.end()) return nullptr;
    auto abstract_it = abstract_numbering_levels_.find(it->second);
    if (abstract_it == abstract_numbering_levels_.end()) return nullptr;
    if (level_index < 0 || level_index >= 9) return nullptr;
    return &abstract_it->second[level_index];
}

// ============================================================
// ListNumberingCounters
// ============================================================
int ListNumberingCounters::get(int numbering_id, int level_index) const {
    auto it = counters_.find(numbering_id);
    if (it == counters_.end()) return 0;
    if (level_index < 0 || level_index >= 9) return 0;
    return it->second[level_index];
}

void ListNumberingCounters::advance(int numbering_id, int level_index, int start_value) {
    std::array<int, 9>& counters = counters_[numbering_id];
    counters[level_index] = (counters[level_index] == 0) ? start_value : (counters[level_index] + 1);
    for (int k = level_index + 1; k < 9; ++k) {
        counters[k] = 0;
    }
}

// ============================================================
// StylesDefinition
// ============================================================
void StylesDefinition::load(const std::string& styles_xml_content, const std::string& theme_xml_content) {
    theme_fonts_.load(theme_xml_content);
    if (styles_xml_content.empty()) return;
    if (!styles_document_.load_string(styles_xml_content.c_str())) return;

    pugi::xml_node styles_node = styles_document_.child("w:styles");
    if (!styles_node) return;

    pugi::xml_node defaults_node = styles_node.child("w:docDefaults");
    if (defaults_node) {
        default_run_properties_node_ = defaults_node.child("w:rPrDefault").child("w:rPr");
        default_paragraph_properties_node_ = defaults_node.child("w:pPrDefault").child("w:pPr");
    }

    for (pugi::xml_node style_node = styles_node.child("w:style");
         style_node; style_node = style_node.next_sibling("w:style")) {
        StyleDefinition definition;
        definition.style_id = style_node.attribute("w:styleId").as_string();
        definition.style_type = style_node.attribute("w:type").as_string();
        pugi::xml_node based_on_node = style_node.child("w:basedOn");
        if (based_on_node) {
            definition.based_on = based_on_node.attribute("w:val").as_string();
        }
        definition.paragraph_properties_node = style_node.child("w:pPr");
        definition.run_properties_node = style_node.child("w:rPr");
        styles_[definition.style_id] = definition;
    }
}

const ThemeFonts& StylesDefinition::themeFonts() const {
    return theme_fonts_;
}

void StylesDefinition::applyParagraphStyleBase(CoreLogic::ParagraphFormat& format, const std::string& paragraph_style_id) const {
    if (default_paragraph_properties_node_) {
        parseParagraphPropertiesInto(default_paragraph_properties_node_, format);
    }
    const std::vector<StyleDefinition> chain = collectStyleChain(paragraph_style_id);
    for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
        parseParagraphPropertiesInto(it->paragraph_properties_node, format);
    }
}

void StylesDefinition::applyRunDefaults(CoreLogic::InputTextRun& run, const std::string& paragraph_style_id) const {
    if (default_run_properties_node_) {
        parseRunProperties(default_run_properties_node_, run, theme_fonts_);
    }
    const std::vector<StyleDefinition> chain = collectStyleChain(paragraph_style_id);
    for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
        parseRunProperties(it->run_properties_node, run, theme_fonts_);
    }
}

void StylesDefinition::applyCharacterStyleBase(CoreLogic::InputTextRun& run, const std::string& character_style_id) const {
    const std::vector<StyleDefinition> chain = collectStyleChain(character_style_id);
    for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
        parseRunProperties(it->run_properties_node, run, theme_fonts_);
    }
}

std::vector<StyleDefinition> StylesDefinition::collectStyleChain(const std::string& style_id) const {
    std::vector<StyleDefinition> chain;
    std::string current_id = style_id;
    std::set<std::string> visited_styles;
    while (!current_id.empty()) {
        if (!visited_styles.insert(current_id).second) break;
        auto it = styles_.find(current_id);
        if (it == styles_.end()) break;
        chain.push_back(it->second);
        current_id = it->second.based_on;
    }
    return chain;
}

std::string read_text_file_from_context(const DocxPackageContext& ctx, const std::filesystem::path& file_path) {
    // 1. Direct lookup by generic string
    std::string raw_path = file_path.generic_string();
    std::string content = ctx.findFile(raw_path);
    if (!content.empty()) {
        return content;
    }

    // 2. Normalize package-part path relative to package root directory
    std::error_code ec;
    std::filesystem::path rel_path = std::filesystem::relative(file_path, ctx.package_root_directory, ec);
    if (!ec && !rel_path.empty()) {
        std::string rel_str = rel_path.generic_string();
        if (rel_str.rfind("./", 0) == 0) {
            rel_str = rel_str.substr(2);
        }
        content = ctx.findFile(rel_str);
        if (!content.empty()) {
            return content;
        }
    }

    // 3. Fallback disk lookup
    if (std::filesystem::exists(file_path, ec)) {
        std::ifstream file(file_path, std::ios::binary);
        if (file.is_open()) {
            return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        }
    }

    return "";
}

} // namespace internal
} // namespace DocumentReaders