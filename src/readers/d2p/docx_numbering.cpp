#include <pugixml.hpp>
#include <string>
#include <algorithm>
#include <cctype>

#include "docx_internal.h"

using namespace CoreLogic;

namespace DocumentReaders {
namespace internal {

    namespace {

        // Chuyển số nguyên sang chữ số La Mã (hỗ trợ tối đa 3999)
        std::string toRomanNumerals(int value, bool upper_case) {
            static const char* units[] = {"", "I", "II", "III", "IV", "V", "VI", "VII", "VIII", "IX"};
            static const char* tens[] = {"", "X", "XX", "XXX", "XL", "L", "LX", "LXX", "LXXX", "XC"};
            static const char* hundreds[] = {"", "C", "CC", "CCC", "CD", "D", "DC", "DCC", "DCCC", "CM"};

            if (value <= 0) {
                return "";
            }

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

        // Chuyển số nguyên sang ký tự chữ cái: 1->A, 26->Z, 27->AA...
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

        // Định dạng giá trị số theo w:numFmt của một cấp
        std::string formatNumberValue(int value, const std::string& num_fmt) {
            if (num_fmt == "upperRoman") {
                return toRomanNumerals(value, true);
            }
            if (num_fmt == "lowerRoman") {
                return toRomanNumerals(value, false);
            }
            if (num_fmt == "upperLetter") {
                return toLetters(value, true);
            }
            if (num_fmt == "lowerLetter") {
                return toLetters(value, false);
            }
            if (num_fmt == "none") {
                return "";
            }
            return std::to_string(value);
        }

        // Thay toàn bộ các chuỗi con token bằng replacement
        void replaceAllOccurrences(std::string& text, const std::string& token, const std::string& replacement) {
            if (token.empty()) {
                return;
            }
            std::size_t pos = 0;
            while ((pos = text.find(token, pos)) != std::string::npos) {
                text.replace(pos, token.size(), replacement);
                pos += replacement.size();
            }
        }

        // Tạo nhãn (prefix) cho một mục danh sách:
        // - bullet: dùng nguyên ký tự w:lvlText (vd "•", ký tự Wingdings)
        // - số: thay %1..%9 bằng giá trị bộ đếm tương ứng của từng cấp
        std::string generateListLabel(const NumberingDefinition& definition,
                                      const ListNumberingCounters& counters,
                                      int num_id, int ilvl) {
            const NumberingLevel* level = definition.getLevel(num_id, ilvl);
            if (!level) {
                return "";
            }

            if (level->num_fmt == "bullet") {
                return level->lvl_text + " ";
            }

            std::string label = level->lvl_text;
            for (int n = 9; n >= 1; --n) {
                std::string token = "%" + std::to_string(n);
                std::string replacement;
                const NumberingLevel* nth_level = definition.getLevel(num_id, n - 1);
                if (nth_level && nth_level->num_fmt == "bullet") {
                    replacement = nth_level->lvl_text;
                } else {
                    int value = counters.get(num_id, n - 1);
                    replacement = formatNumberValue(value, nth_level ? nth_level->num_fmt : "decimal");
                }
                replaceAllOccurrences(label, token, replacement);
            }
            return label + " ";
        }

    } // Kết thúc không gian tên ẩn

    // ===================================================================
    // ÁP DỤNG ĐÁNH SỐ DANH SÁCH CHO MỘT ĐOẠN VĂN
    // Đọc w:pPr/w:numPr, cập nhật bộ đếm và điền các trường danh sách
    // ===================================================================
    void applyParagraphNumbering(pugi::xml_node p_node, InputParagraph& para,
                                 const NumberingDefinition& definition,
                                 ListNumberingCounters& counters) {
        pugi::xml_node pPr = p_node.child("w:pPr");
        if (!pPr) {
            return;
        }
        pugi::xml_node num_pr = pPr.child("w:numPr");
        if (!num_pr) {
            return;
        }

        pugi::xml_node num_id_node = num_pr.child("w:numId");
        pugi::xml_node ilvl_node = num_pr.child("w:ilvl");
        int num_id = num_id_node ? num_id_node.attribute("w:val").as_int(0) : 0;
        int ilvl = ilvl_node ? ilvl_node.attribute("w:val").as_int(0) : 0;
        if (num_id <= 0) {
            return;
        }

        const NumberingLevel* level = definition.getLevel(num_id, ilvl);
        if (!level) {
            return;
        }

        counters.advance(num_id, ilvl, level->start_value);

        para.paragraph_format.is_list_item = true;
        para.paragraph_format.list_prefix_text = generateListLabel(definition, counters, num_id, ilvl);

        // Lề của cấp danh sách chỉ áp dụng khi đoạn văn không tự đặt lề riêng
        if (para.paragraph_format.indent_left_in_points == 0.0f && level->indent_left_in_points > 0.0f) {
            para.paragraph_format.indent_left_in_points = level->indent_left_in_points;
        }
        if (para.paragraph_format.hanging_indent_in_points == 0.0f && level->hanging_indent_in_points > 0.0f) {
            para.paragraph_format.hanging_indent_in_points = level->hanging_indent_in_points;
        }
    }

} // namespace internal
} // namespace DocumentReaders
