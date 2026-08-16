#include "readers/d2p/docx_internal.h"

#include <pugixml.hpp>
#include <set>

namespace DocumentReaders {
namespace internal {

// ======================== ThemeFonts ========================
void ThemeFonts::load(const std::string& theme_xml_content) {
    if (theme_xml_content.empty()) return;

    pugi::xml_document doc;
    if (!doc.load_string(theme_xml_content.c_str())) return;

    pugi::xml_node font_scheme_node = doc.child("a:theme").child("a:themeElements").child("a:fontScheme");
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

// ======================== NumberingDefinition ========================
void NumberingDefinition::load(const std::string& numbering_xml_content) {
    if (numbering_xml_content.empty()) return;

    pugi::xml_document doc;
    if (!doc.load_string(numbering_xml_content.c_str())) return;

    pugi::xml_node numbering_node = doc.child("w:numbering");
    if (!numbering_node) return;

    for (pugi::xml_node abstract_node = numbering_node.child("w:abstractNum");
         abstract_node; abstract_node = abstract_node.next_sibling("w:abstractNum")) {
        int abstract_id = abstract_node.attribute("w:abstractNumId").as_int(-1);
        if (abstract_id < 0) continue;

        std::array<NumberingLevel, 9> levels;
        for (pugi::xml_node lvl_node = abstract_node.child("w:lvl");
             lvl_node; lvl_node = lvl_node.next_sibling("w:lvl")) {
            int ilvl = lvl_node.attribute("w:ilvl").as_int(-1);
            if (ilvl < 0 || ilvl >= 9) continue;

            NumberingLevel& level = levels[ilvl];
            pugi::xml_node num_fmt_node = lvl_node.child("w:numFmt");
            if (num_fmt_node) level.num_fmt = num_fmt_node.attribute("w:val").as_string("decimal");
            pugi::xml_node lvl_text_node = lvl_node.child("w:lvlText");
            if (lvl_text_node) level.lvl_text = lvl_text_node.attribute("w:val").as_string("%1.");
            pugi::xml_node start_node = lvl_node.child("w:start");
            if (start_node) level.start_value = start_node.attribute("w:val").as_int(1);

            pugi::xml_node ind_node = lvl_node.child("w:pPr").child("w:ind");
            if (ind_node) {
                level.indent_left_in_points = ind_node.attribute("w:left").as_int() / 20.0f;
                level.hanging_indent_in_points = ind_node.attribute("w:hanging").as_int() / 20.0f;
            }

            pugi::xml_node r_fonts_node = lvl_node.child("w:rPr").child("w:rFonts");
            if (r_fonts_node) level.font_family = r_fonts_node.attribute("w:ascii").as_string();
        }
        abstract_levels_[abstract_id] = levels;
    }

    for (pugi::xml_node num_node = numbering_node.child("w:num");
         num_node; num_node = num_node.next_sibling("w:num")) {
        int num_id = num_node.attribute("w:numId").as_int(-1);
        pugi::xml_node abstract_id_node = num_node.child("w:abstractNumId");
        if (num_id < 0 || !abstract_id_node) continue;
        num_id_to_abstract_[num_id] = abstract_id_node.attribute("w:val").as_int(-1);
    }
}

const NumberingLevel* NumberingDefinition::getLevel(int num_id, int ilvl) const {
    auto num_to_abstract_it = num_id_to_abstract_.find(num_id);
    if (num_to_abstract_it == num_id_to_abstract_.end()) return nullptr;
    auto abstract_it = abstract_levels_.find(num_to_abstract_it->second);
    if (abstract_it == abstract_levels_.end()) return nullptr;
    if (ilvl < 0 || ilvl >= 9) return nullptr;
    return &abstract_it->second[ilvl];
}

// ======================== ListNumberingCounters ========================
int ListNumberingCounters::get(int num_id, int ilvl) const {
    auto it = counters_.find(num_id);
    if (it == counters_.end()) return 0;
    if (ilvl < 0 || ilvl >= 9) return 0;
    return it->second[ilvl];
}

void ListNumberingCounters::advance(int num_id, int ilvl, int start_value) {
    std::array<int, 9>& counters = counters_[num_id];
    counters[ilvl] = (counters[ilvl] == 0) ? start_value : (counters[ilvl] + 1);
    for (int k = ilvl + 1; k < 9; ++k) counters[k] = 0;
}

// ======================== StylesDefinition ========================
void StylesDefinition::load(const std::string& styles_xml_content, const std::string& theme_xml_content) {
    theme_fonts_.load(theme_xml_content);
    if (styles_xml_content.empty()) return;
    if (!styles_doc_.load_string(styles_xml_content.c_str())) return;

    pugi::xml_node styles_node = styles_doc_.child("w:styles");
    if (!styles_node) return;

    pugi::xml_node defaults_node = styles_node.child("w:docDefaults");
    if (defaults_node) {
        doc_defaults_rpr_node_ = defaults_node.child("w:rPrDefault").child("w:rPr");
        doc_defaults_ppr_node_ = defaults_node.child("w:pPrDefault").child("w:pPr");
    }

    for (pugi::xml_node style_node = styles_node.child("w:style");
         style_node; style_node = style_node.next_sibling("w:style")) {
        StyleDefinition definition;
        definition.style_id = style_node.attribute("w:styleId").as_string();
        definition.style_type = style_node.attribute("w:type").as_string();
        pugi::xml_node based_on_node = style_node.child("w:basedOn");
        if (based_on_node) definition.based_on = based_on_node.attribute("w:val").as_string();
        definition.pPr_node = style_node.child("w:pPr");
        definition.rPr_node = style_node.child("w:rPr");
        styles_[definition.style_id] = definition;
    }
}

const ThemeFonts& StylesDefinition::themeFonts() const {
    return theme_fonts_;
}

void StylesDefinition::applyParagraphStyleBase(CoreLogic::ParagraphFormat& format, const std::string& paragraph_style_id) const {
    if (doc_defaults_ppr_node_) {
        parseParagraphPropertiesInto(doc_defaults_ppr_node_, format);
    }
    const std::vector<StyleDefinition> chain = collectStyleChain(paragraph_style_id);
    for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
        parseParagraphPropertiesInto(it->pPr_node, format);
    }
}

void StylesDefinition::applyRunDefaults(CoreLogic::InputTextRun& run, const std::string& paragraph_style_id) const {
    if (doc_defaults_rpr_node_) {
        parseRunProperties(doc_defaults_rpr_node_, run, theme_fonts_);
    }
    const std::vector<StyleDefinition> chain = collectStyleChain(paragraph_style_id);
    for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
        parseRunProperties(it->rPr_node, run, theme_fonts_);
    }
}

void StylesDefinition::applyCharacterStyleBase(CoreLogic::InputTextRun& run, const std::string& character_style_id) const {
    const std::vector<StyleDefinition> chain = collectStyleChain(character_style_id);
    for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
        parseRunProperties(it->rPr_node, run, theme_fonts_);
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

} // namespace internal
} // namespace DocumentReaders