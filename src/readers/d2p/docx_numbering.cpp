#include "readers/d2p/docx_numbering.h"
#include "readers/d2p/LegacySymbolEncodingTable.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <string>

namespace DocumentReaders {
namespace internal {

namespace {

    std::string toRomanNumerals(int value, bool is_uppercase) {
        static const char* units[] = { "", "I", "II", "III", "IV", "V", "VI", "VII", "VIII", "IX" };
        static const char* tens[] = { "", "X", "XX", "XXX", "XL", "L", "LX", "LXX", "LXXX", "XC" };
        static const char* hundreds[] = { "", "C", "CC", "CCC", "CD", "D", "DC", "DCC", "DCCC", "CM" };

        if (value <= 0) {
            return "";
        }
        std::string result;
        if (value >= 1000) {
            result.append(static_cast<std::size_t>(value / 1000), 'M');
            value %= 1000;
        }
        result += hundreds[value / 100];
        value %= 100;
        result += tens[value / 10];
        value %= 10;
        result += units[value];
        if (!is_uppercase) {
            std::transform(
                result.begin(),
                result.end(),
                result.begin(),
                [](unsigned char character) {
                    return static_cast<char>(std::tolower(character));
                }
            );
        }
        return result;
    }

    std::string toLetters(int value, bool is_uppercase) {
        std::string result;
        while (value > 0) {
            --value;
            const char letter_character = static_cast<char>('A' + (value % 26));
            result.insert(result.begin(), letter_character);
            value /= 26;
        }
        if (!is_uppercase) {
            std::transform(
                result.begin(),
                result.end(),
                result.begin(),
                [](unsigned char character) {
                    return static_cast<char>(std::tolower(character));
                }
            );
        }
        return result;
    }

    std::string formatNumberValue(int value, const std::string& number_format) {
        if (number_format == "upperRoman") return toRomanNumerals(value, true);
        if (number_format == "lowerRoman") return toRomanNumerals(value, false);
        if (number_format == "upperLetter") return toLetters(value, true);
        if (number_format == "lowerLetter") return toLetters(value, false);
        if (number_format == "none") return "";
        return std::to_string(value);
    }

    void replaceAllOccurrences(std::string& target_text, const std::string& token, const std::string& replacement) {
        if (token.empty()) {
            return;
        }
        std::size_t match_position = 0;
        while ((match_position = target_text.find(token, match_position)) != std::string::npos) {
            target_text.replace(match_position, token.size(), replacement);
            match_position += replacement.size();
        }
    }

    std::string generateListLabel(
        const NumberingDefinition& definition,
        const ListNumberingCounters& counters,
        int numbering_id,
        int level_index
    ) {
        const NumberingLevel* level = definition.getLevel(numbering_id, level_index);
        if (level == nullptr) {
            return "";
        }
        if (level->number_format == "bullet") {
            const std::string fallback_font_family =
                level->font_family.empty() ? "Symbol" : level->font_family;
            const LegacySymbolNormalizationResult normalized_bullet =
                normalize_legacy_symbol_utf8_text(level->level_text, fallback_font_family);
            return normalized_bullet.normalized_utf8_text + " ";
        }

        std::string label = level->level_text;
        for (int placeholder_index = 9; placeholder_index >= 1; --placeholder_index) {
            const int placeholder_level_index = placeholder_index - 1;
            const std::string token = "%" + std::to_string(placeholder_index);
            std::string replacement;
            const NumberingLevel* referenced_level = definition.getLevel(numbering_id, placeholder_level_index);
            if (referenced_level != nullptr && referenced_level->number_format == "bullet") {
                const std::string fallback_font_family =
                    referenced_level->font_family.empty() ? "Symbol" : referenced_level->font_family;
                const LegacySymbolNormalizationResult normalized_bullet =
                    normalize_legacy_symbol_utf8_text(referenced_level->level_text, fallback_font_family);
                replacement = normalized_bullet.normalized_utf8_text;
            } else {
                const int counter_value = counters.isInitialized(numbering_id, placeholder_level_index)
                    ? counters.get(numbering_id, placeholder_level_index)
                    : ((referenced_level != nullptr) ? referenced_level->start_value : 1);

                std::string effective_number_format =
                    (referenced_level != nullptr) ? referenced_level->number_format : "decimal";
                if (level->is_legal_numbering && placeholder_level_index < level_index) {
                    effective_number_format = "decimal";
                }

                replacement = formatNumberValue(counter_value, effective_number_format);
            }
            replaceAllOccurrences(label, token, replacement);
        }
        const LegacySymbolNormalizationResult normalized_label =
            normalize_legacy_symbol_utf8_text(label, level->font_family);
        return normalized_label.normalized_utf8_text + " ";
    }

} // namespace

// ============================================================
// applyParagraphNumbering
// ============================================================
void applyParagraphNumbering(
    pugi::xml_node paragraph_node,
    CoreLogic::InputParagraph& paragraph,
    const NumberingDefinition& definition,
    ListNumberingCounters& counters,
    const StylesDefinition* styles_definition,
    const std::string& paragraph_style_id
) {
    int effective_numbering_id = -1;
    int effective_level_index = -1;

    std::string effective_paragraph_style_id = paragraph_style_id;
    if (effective_paragraph_style_id.empty()) {
        pugi::xml_node paragraph_properties = paragraph_node.child("w:pPr");
        if (paragraph_properties) {
            pugi::xml_node style_node = paragraph_properties.child("w:pStyle");
            if (style_node) {
                effective_paragraph_style_id = style_node.attribute("w:val").as_string();
            }
        }
    }

    if (styles_definition != nullptr) {
        const std::string resolved_style_id =
            styles_definition->resolveEffectiveParagraphStyleId(effective_paragraph_style_id);
        definition.findNumberingBindingForParagraphStyle(
            resolved_style_id,
            effective_numbering_id,
            effective_level_index
        );
        styles_definition->resolveEffectiveNumberingProperties(
            effective_paragraph_style_id,
            effective_numbering_id,
            effective_level_index
        );
    } else if (!effective_paragraph_style_id.empty()) {
        definition.findNumberingBindingForParagraphStyle(
            effective_paragraph_style_id,
            effective_numbering_id,
            effective_level_index
        );
    }

    pugi::xml_node paragraph_properties = paragraph_node.child("w:pPr");
    if (paragraph_properties) {
        pugi::xml_node numbering_properties = paragraph_properties.child("w:numPr");
        if (numbering_properties) {
            pugi::xml_node numbering_id_node = numbering_properties.child("w:numId");
            if (numbering_id_node && numbering_id_node.attribute("w:val")) {
                effective_numbering_id = numbering_id_node.attribute("w:val").as_int(0);
            }
            pugi::xml_node level_index_node = numbering_properties.child("w:ilvl");
            if (level_index_node && level_index_node.attribute("w:val")) {
                effective_level_index = level_index_node.attribute("w:val").as_int(0);
            }
        }
    }

    if (effective_numbering_id <= 0) {
        return;
    }
    if (effective_level_index < 0) {
        effective_level_index = 0;
    } else if (effective_level_index > 8) {
        effective_level_index = 8;
    }

    const NumberingLevel* level = definition.getLevel(effective_numbering_id, effective_level_index);
    if (level == nullptr) {
        return;
    }

    counters.advanceWithDefinition(effective_numbering_id, effective_level_index, definition);

    paragraph.paragraph_format.is_list_item = true;
    paragraph.paragraph_format.list_prefix_text =
        generateListLabel(definition, counters, effective_numbering_id, effective_level_index);

    if (paragraph.paragraph_format.indent_left_in_points == 0.0f && level->indent_left_in_points > 0.0f) {
        paragraph.paragraph_format.indent_left_in_points = level->indent_left_in_points;
    }
    if (paragraph.paragraph_format.hanging_indent_in_points == 0.0f && level->hanging_indent_in_points > 0.0f) {
        paragraph.paragraph_format.hanging_indent_in_points = level->hanging_indent_in_points;
    }
}

} // namespace internal
} // namespace DocumentReaders