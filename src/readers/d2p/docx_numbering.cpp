#include "readers/d2p/docx_numbering.h"
#include <algorithm>
#include <cctype>

namespace DocumentReaders {
namespace internal {

namespace {
    std::string toRomanNumerals(int value, bool upper_case) {
        static const char* units[] = {"", "I", "II", "III", "IV", "V", "VI", "VII", "VIII", "IX"};
        static const char* tens[] = {"", "X", "XX", "XXX", "XL", "L", "LX", "LXX", "LXXX", "XC"};
        static const char* hundreds[] = {"", "C", "CC", "CCC", "CD", "D", "DC", "DCC", "DCCC", "CM"};

        if (value <= 0) return "";
        std::string result;
        if (value >= 1000) {
            result.append(value / 1000, 'M');
            value %= 1000;
        }
        result += hundreds[value / 100];
        value %= 100;
        result += tens[value / 10];
        value %= 10;
        result += units[value];
        if (!upper_case) {
            std::transform(result.begin(), result.end(), result.begin(),
                           [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
        }
        return result;
    }

    std::string toLetters(int value, bool upper_case) {
        std::string result;
        while (value > 0) {
            --value;
            char ch = static_cast<char>('A' + (value % 26));
            result.insert(result.begin(), ch);
            value /= 26;
        }
        if (!upper_case) {
            std::transform(result.begin(), result.end(), result.begin(),
                           [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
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

    void replaceAllOccurrences(std::string& text, const std::string& token, const std::string& replacement) {
        if (token.empty()) return;
        std::size_t pos = 0;
        while ((pos = text.find(token, pos)) != std::string::npos) {
            text.replace(pos, token.size(), replacement);
            pos += replacement.size();
        }
    }

    std::string generateListLabel(const NumberingDefinition& definition,
                                  const ListNumberingCounters& counters,
                                  int numbering_id, int level_index) {
        const NumberingLevel* level = definition.getLevel(numbering_id, level_index);
        if (!level) return "";
        if (level->number_format == "bullet") return level->level_text + " ";

        std::string label = level->level_text;
        for (int n = 9; n >= 1; --n) {
            std::string token = "%" + std::to_string(n);
            std::string replacement;
            const NumberingLevel* nth_level = definition.getLevel(numbering_id, n - 1);
            if (nth_level && nth_level->number_format == "bullet") {
                replacement = nth_level->level_text;
            } else {
                int value = counters.get(numbering_id, n - 1);
                replacement = formatNumberValue(value, nth_level ? nth_level->number_format : "decimal");
            }
            replaceAllOccurrences(label, token, replacement);
        }
        return label + " ";
    }
} // anonymous namespace

// ============================================================
// applyParagraphNumbering
// ============================================================
void applyParagraphNumbering(pugi::xml_node paragraph_node, CoreLogic::InputParagraph& paragraph,
                             const NumberingDefinition& definition,
                             ListNumberingCounters& counters) {
    pugi::xml_node paragraph_properties = paragraph_node.child("w:pPr");
    if (!paragraph_properties) return;
    pugi::xml_node numbering_properties = paragraph_properties.child("w:numPr");
    if (!numbering_properties) return;

    pugi::xml_node numbering_id_node = numbering_properties.child("w:numId");
    pugi::xml_node level_index_node = numbering_properties.child("w:ilvl");
    int numbering_id = numbering_id_node ? numbering_id_node.attribute("w:val").as_int(0) : 0;
    int level_index = level_index_node ? level_index_node.attribute("w:val").as_int(0) : 0;
    if (numbering_id <= 0) return;

    const NumberingLevel* level = definition.getLevel(numbering_id, level_index);
    if (!level) return;

    counters.advance(numbering_id, level_index, level->start_value);

    paragraph.paragraph_format.is_list_item = true;
    paragraph.paragraph_format.list_prefix_text = generateListLabel(definition, counters, numbering_id, level_index);

    if (paragraph.paragraph_format.indent_left_in_points == 0.0f && level->indent_left_in_points > 0.0f) {
        paragraph.paragraph_format.indent_left_in_points = level->indent_left_in_points;
    }
    if (paragraph.paragraph_format.hanging_indent_in_points == 0.0f && level->hanging_indent_in_points > 0.0f) {
        paragraph.paragraph_format.hanging_indent_in_points = level->hanging_indent_in_points;
    }
}

} // namespace internal
} // namespace DocumentReaders