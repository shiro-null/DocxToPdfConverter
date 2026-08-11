#include <pugixml.hpp>
#include <iostream>
#include <string>
#include <vector>
#include <array>
#include <map>
#include <set>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <utility>

// Phải gọi đầy đủ tệp tiêu đề và không gian tên
#include "core/d2p/DocumentData.h"
#include "readers/d2p/DocxReader.h"

using namespace CoreLogic;

namespace DocumentReaders {

    namespace {

        // ===================================================================
        // BỐI CẢNH TÀI LIỆU WORD
        // Giữ đường dẫn gốc đã giải nén và cung cấp các tiện ích đọc phần XML.
        // Các bước sau (numbering, styles, rels, footers...) sẽ nạp thêm
        // dữ liệu tại đây để mọi hàm phân tích dùng chung.
        // ===================================================================
        struct WordprocessingContext {
            std::filesystem::path package_root_directory;
            std::filesystem::path word_directory;
            std::string document_xml_content;
            std::string document_relationships_xml_content;
            std::string numbering_xml_content;
            std::string styles_xml_content;
            std::string theme1_xml_content;

            explicit WordprocessingContext(const std::filesystem::path& extracted_docx_directory) {
                package_root_directory = extracted_docx_directory;
                word_directory = package_root_directory / "word";
                document_xml_content = read_text_file(word_directory / "document.xml");
                document_relationships_xml_content = read_text_file(word_directory / "_rels" / "document.xml.rels");
                numbering_xml_content = read_text_file(word_directory / "numbering.xml");
                styles_xml_content = read_text_file(word_directory / "styles.xml");
                theme1_xml_content = read_text_file(word_directory / "theme" / "theme1.xml");
            }

            // Đọc nội dung một phần bất kỳ bên trong gói (tương đối với thư mục gốc)
            std::string read_part(const std::string& relative_part_path) const {
                return read_text_file(package_root_directory / relative_part_path);
            }

            // Đọc nội dung một phần nằm trong thư mục word/ (vd "numbering.xml")
            std::string read_word_part(const std::string& part_file_name) const {
                return read_text_file(word_directory / part_file_name);
            }

        private:
            static std::string read_text_file(const std::filesystem::path& file_path) {
                std::ifstream input_stream(file_path);
                if (!input_stream.is_open()) {
                    return "";
                }
                std::stringstream buffer;
                buffer << input_stream.rdbuf();
                return buffer.str();
            }
        };

        class NumberingDefinition;
        class ListNumberingCounters;
        class StylesDefinition;
        struct ParagraphExtraction;
        using CoreLogic::ParagraphFormat;
        void extractParagraphProperties(pugi::xml_node p_node, InputParagraph& para);
        InputTable parseTable(pugi::xml_node tbl_node,
                              const NumberingDefinition& numbering_definition,
                              ListNumberingCounters& list_counters,
                              const StylesDefinition& styles_definition,
                              const std::map<std::string, std::string>& image_relationships,
                              const std::filesystem::path& package_root_directory,
                              const std::filesystem::path& word_directory);
        void extractRunsRecursive(pugi::xml_node node, ParagraphExtraction& extraction,
                                  const StylesDefinition& styles_definition, const InputTextRun& style_base_run,
                                  const std::map<std::string, std::string>& image_relationships,
                                  const std::filesystem::path& package_root_directory,
                                  const std::filesystem::path& word_directory);

        // ===================================================================
        // PHÔNG CHỮ THEME (theme1.xml)
        // w:rFonts có thể dùng thuộc tính w:asciiTheme="minorHAnsi" thay vì
        // tên phông trực tiếp; cần tra cứu tên thật trong a:fontScheme.
        // ===================================================================
        struct ThemeFonts {
            std::string major_latin_font;
            std::string minor_latin_font;
            std::string major_east_asia_font;
            std::string minor_east_asia_font;

            void load(const std::string& theme_xml_content) {
                if (theme_xml_content.empty()) {
                    return;
                }

                pugi::xml_document doc;
                if (!doc.load_string(theme_xml_content.c_str())) {
                    return;
                }

                pugi::xml_node font_scheme_node = doc.child("a:theme").child("a:themeElements").child("a:fontScheme");
                if (!font_scheme_node) {
                    return;
                }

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

            // Giải tên theme (vd "minorHAnsi") sang tên phông thật
            std::string resolve(const std::string& theme_name) const {
                if (theme_name == "majorHAnsi" || theme_name == "majorAscii") {
                    return major_latin_font;
                }
                if (theme_name == "minorHAnsi" || theme_name == "minorAscii") {
                    return minor_latin_font;
                }
                if (theme_name == "majorEastAsia") {
                    return major_east_asia_font;
                }
                if (theme_name == "minorEastAsia") {
                    return minor_east_asia_font;
                }
                return "";
            }
        };

        // ===================================================================
        // THÔNG TIN MỘT CẤP DANH SÁCH (w:lvl trong w:abstractNum)
        // ===================================================================
        struct NumberingLevel {
            std::string num_fmt = "decimal";      // w:numFmt: bullet, decimal, upperRoman, lowerLetter...
            std::string lvl_text = "%1.";         // w:lvlText: mẫu nhãn, vd "%1.", "%1.%2."
            int start_value = 1;                  // w:start
            float indent_left_in_points = 0.0f;       // w:pPr/w:ind w:left (twips -> points)
            float hanging_indent_in_points = 0.0f;    // w:pPr/w:ind w:hanging
            std::string font_family;              // w:rPr/w:rFonts w:ascii (phông ký tự nhãn)
        };

        // ===================================================================
        // ĐỊNH NGHĨA DANH SÁCH TỪ numbering.xml
        // Ánh xạ: numId -> abstractNumId -> 9 cấp (w:lvl w:ilvl="0".."8")
        // ===================================================================
        class NumberingDefinition {
        public:
            void load(const std::string& numbering_xml_content) {
                if (numbering_xml_content.empty()) {
                    return;
                }

                pugi::xml_document doc;
                if (!doc.load_string(numbering_xml_content.c_str())) {
                    return;
                }

                pugi::xml_node numbering_node = doc.child("w:numbering");
                if (!numbering_node) {
                    return;
                }

                for (pugi::xml_node abstract_node = numbering_node.child("w:abstractNum");
                     abstract_node; abstract_node = abstract_node.next_sibling("w:abstractNum")) {
                    int abstract_id = abstract_node.attribute("w:abstractNumId").as_int(-1);
                    if (abstract_id < 0) {
                        continue;
                    }

                    std::array<NumberingLevel, 9> levels;
                    for (pugi::xml_node lvl_node = abstract_node.child("w:lvl");
                         lvl_node; lvl_node = lvl_node.next_sibling("w:lvl")) {
                        int ilvl = lvl_node.attribute("w:ilvl").as_int(-1);
                        if (ilvl < 0 || ilvl >= 9) {
                            continue;
                        }

                        NumberingLevel& level = levels[ilvl];
                        pugi::xml_node num_fmt_node = lvl_node.child("w:numFmt");
                        if (num_fmt_node) {
                            level.num_fmt = num_fmt_node.attribute("w:val").as_string("decimal");
                        }
                        pugi::xml_node lvl_text_node = lvl_node.child("w:lvlText");
                        if (lvl_text_node) {
                            level.lvl_text = lvl_text_node.attribute("w:val").as_string("%1.");
                        }
                        pugi::xml_node start_node = lvl_node.child("w:start");
                        if (start_node) {
                            level.start_value = start_node.attribute("w:val").as_int(1);
                        }

                        pugi::xml_node ind_node = lvl_node.child("w:pPr").child("w:ind");
                        if (ind_node) {
                            level.indent_left_in_points = ind_node.attribute("w:left").as_int() / 20.0f;
                            level.hanging_indent_in_points = ind_node.attribute("w:hanging").as_int() / 20.0f;
                        }

                        pugi::xml_node r_fonts_node = lvl_node.child("w:rPr").child("w:rFonts");
                        if (r_fonts_node) {
                            level.font_family = r_fonts_node.attribute("w:ascii").as_string();
                        }
                    }

                    abstract_levels_[abstract_id] = levels;
                }

                for (pugi::xml_node num_node = numbering_node.child("w:num");
                     num_node; num_node = num_node.next_sibling("w:num")) {
                    int num_id = num_node.attribute("w:numId").as_int(-1);
                    pugi::xml_node abstract_id_node = num_node.child("w:abstractNumId");
                    if (num_id < 0 || !abstract_id_node) {
                        continue;
                    }
                    num_id_to_abstract_[num_id] = abstract_id_node.attribute("w:val").as_int(-1);
                }
            }

            // Lấy cấp ilvl của numId; trả về nullptr nếu không tồn tại
            const NumberingLevel* getLevel(int num_id, int ilvl) const {
                auto num_to_abstract_it = num_id_to_abstract_.find(num_id);
                if (num_to_abstract_it == num_id_to_abstract_.end()) {
                    return nullptr;
                }
                auto abstract_it = abstract_levels_.find(num_to_abstract_it->second);
                if (abstract_it == abstract_levels_.end()) {
                    return nullptr;
                }
                if (ilvl < 0 || ilvl >= 9) {
                    return nullptr;
                }
                return &abstract_it->second[ilvl];
            }

        private:
            std::map<int, int> num_id_to_abstract_;
            std::map<int, std::array<NumberingLevel, 9>> abstract_levels_;
        };

        // ===================================================================
        // BỘ ĐẾM SỐ THỨ TỰ DANH SÁCH
        // Theo dõi giá trị hiện tại của từng cấp theo numId trong toàn tài liệu
        // ===================================================================
        class ListNumberingCounters {
        public:
            int get(int num_id, int ilvl) const {
                auto it = counters_.find(num_id);
                if (it == counters_.end()) {
                    return 0;
                }
                if (ilvl < 0 || ilvl >= 9) {
                    return 0;
                }
                return it->second[ilvl];
            }

            // Tăng cấp ilvl (bắt đầu từ start_value nếu cấp chưa từng dùng) và
            // đặt lại các cấp sâu hơn (đúng quy tắc restart của Word)
            void advance(int num_id, int ilvl, int start_value) {
                std::array<int, 9>& counters = counters_[num_id];
                counters[ilvl] = (counters[ilvl] == 0) ? start_value : (counters[ilvl] + 1);
                for (int k = ilvl + 1; k < 9; ++k) {
                    counters[k] = 0;
                }
            }

        private:
            std::map<int, std::array<int, 9>> counters_;
        };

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

        // Kết quả trích xuất nội dung của một đoạn văn: chuỗi run và các cờ đặc biệt
        struct ParagraphExtraction {
            std::vector<InputTextRun> text_runs;
            std::vector<InputImage> images;
            bool contains_page_break = false;
        };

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

        std::map<std::string, std::string> parseRelationshipMap(const std::string& rels_xml_content) {
            std::map<std::string, std::string> relationship_map;
            if (rels_xml_content.empty()) {
                return relationship_map;
            }

            pugi::xml_document rels_doc;
            if (!rels_doc.load_string(rels_xml_content.c_str())) {
                return relationship_map;
            }

            pugi::xml_node relationships_node = rels_doc.child("Relationships");
            for (pugi::xml_node rel_node = relationships_node.child("Relationship");
                 rel_node; rel_node = rel_node.next_sibling("Relationship")) {
                std::string rel_id = rel_node.attribute("Id").as_string();
                std::string target = rel_node.attribute("Target").as_string();
                if (!rel_id.empty() && !target.empty()) {
                    relationship_map[rel_id] = target;
                }
            }
            return relationship_map;
        }

        std::filesystem::path resolveRelationshipTargetPath(const std::filesystem::path& package_root_directory,
                                                            const std::filesystem::path& word_directory,
                                                            const std::string& target) {
            if (target.empty()) {
                return {};
            }

            std::filesystem::path normalized_target(target);
            if (target.rfind("/", 0) == 0) {
                return (package_root_directory / target.substr(1)).lexically_normal();
            }
            if (target.rfind("word/", 0) == 0 || target.rfind("word\\", 0) == 0) {
                return (package_root_directory / normalized_target).lexically_normal();
            }
            return (word_directory / normalized_target).lexically_normal();
        }

        pugi::xml_node find_first_descendant(pugi::xml_node node, const std::string& name) {
            for (pugi::xml_node child = node.first_child(); child; child = child.next_sibling()) {
                if (std::string(child.name()) == name) {
                    return child;
                }
                pugi::xml_node descendant = find_first_descendant(child, name);
                if (descendant) {
                    return descendant;
                }
            }
            return {};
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

        void parseTableBorderNode(const pugi::xml_node border_node, TableBorderEdge& border) {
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

        void parseBorderGroup(const pugi::xml_node border_group_node, TableBorders& borders) {
            if (!border_group_node) {
                return;
            }

            parseTableBorderNode(border_group_node.child("w:top"), borders.top);
            parseTableBorderNode(border_group_node.child("w:bottom"), borders.bottom);
            parseTableBorderNode(border_group_node.child("w:left"), borders.left);
            parseTableBorderNode(border_group_node.child("w:right"), borders.right);
        }

        // Đọc kích thước ảnh VML từ thuộc tính style của v:shape
        // (vd "width:144pt;height:90pt"). Trả về 0 nếu không tìm thấy.
        void parseVmlShapeSize(const std::string& style_attribute, float& width_in_points, float& height_in_points) {
            if (style_attribute.empty()) {
                return;
            }

            std::istringstream style_stream(style_attribute);
            std::string token;
            while (std::getline(style_stream, token, ';')) {
                std::string::size_type colon_position = token.find(':');
                if (colon_position == std::string::npos) {
                    continue;
                }
                std::string key = token.substr(0, colon_position);
                std::string value = token.substr(colon_position + 1);
                while (!key.empty() && key.back() == ' ') key.pop_back();
                while (!value.empty() && value.front() == ' ') value.erase(0, 1);

                if (key == "width") {
                    width_in_points = std::stof(value);
                } else if (key == "height") {
                    height_in_points = std::stof(value);
                }
            }
        }

        CoreLogic::HeaderFooterReference::ReferenceType parseHeaderFooterReferenceType(const std::string& type_value) {
            if (type_value == "first") {
                return CoreLogic::HeaderFooterReference::ReferenceType::First;
            }
            if (type_value == "even") {
                return CoreLogic::HeaderFooterReference::ReferenceType::Even;
            }
            return CoreLogic::HeaderFooterReference::ReferenceType::Default;
        }

        void parseSectionBreakReferences(pugi::xml_node sect_pr_node, InputSectionBreak& section_break) {
            if (!sect_pr_node) {
                return;
            }

            for (pugi::xml_node reference_node = sect_pr_node.child("w:headerReference");
                 reference_node; reference_node = reference_node.next_sibling("w:headerReference")) {
                HeaderFooterReference reference;
                reference.reference_type = parseHeaderFooterReferenceType(reference_node.attribute("w:type").as_string());
                reference.relationship_id = reference_node.attribute("r:id").as_string();
                section_break.header_part_references.push_back(reference);
            }

            for (pugi::xml_node reference_node = sect_pr_node.child("w:footerReference");
                 reference_node; reference_node = reference_node.next_sibling("w:footerReference")) {
                HeaderFooterReference reference;
                reference.reference_type = parseHeaderFooterReferenceType(reference_node.attribute("w:type").as_string());
                reference.relationship_id = reference_node.attribute("r:id").as_string();
                section_break.footer_part_references.push_back(reference);
            }
        }

        std::string read_text_file_from_path(const std::filesystem::path& file_path) {
            std::ifstream input_stream(file_path);
            if (!input_stream.is_open()) {
                return "";
            }
            std::stringstream buffer;
            buffer << input_stream.rdbuf();
            return buffer.str();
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

        // ===================================================================
        // ĐỊNH NGHĨA STYLE TỪ styles.xml
        // Một style có thể kế thừa qua w:basedOn. Thứ tự áp dụng (thấp -> cao):
        //   docDefaults -> style gốc -> ... -> style lá -> thuộc tính trực tiếp
        // ===================================================================
        struct StyleDefinition {
            std::string style_id;
            std::string style_type;   // paragraph / character / table / numbering
            std::string based_on;
            pugi::xml_node pPr_node;  // null nếu style không có thuộc tính đoạn văn
            pugi::xml_node rPr_node;  // null nếu style không có thuộc tính run
        };

        class StylesDefinition {
        public:
            void load(const std::string& styles_xml_content, const std::string& theme_xml_content) {
                theme_fonts_.load(theme_xml_content);
                if (styles_xml_content.empty()) {
                    return;
                }
                if (!styles_doc_.load_string(styles_xml_content.c_str())) {
                    return;
                }

                pugi::xml_node styles_node = styles_doc_.child("w:styles");
                if (!styles_node) {
                    return;
                }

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
                    if (based_on_node) {
                        definition.based_on = based_on_node.attribute("w:val").as_string();
                    }
                    definition.pPr_node = style_node.child("w:pPr");
                    definition.rPr_node = style_node.child("w:rPr");
                    styles_[definition.style_id] = definition;
                }
            }

            const ThemeFonts& themeFonts() const {
                return theme_fonts_;
            }

            // Áp dụng docDefaults + chuỗi paragraph style (gốc -> lá) vào format
            void applyParagraphStyleBase(ParagraphFormat& format, const std::string& paragraph_style_id) const {
                if (doc_defaults_ppr_node_) {
                    parseParagraphPropertiesInto(doc_defaults_ppr_node_, format);
                }
                const std::vector<StyleDefinition> chain = collectStyleChain(paragraph_style_id);
                for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
                    parseParagraphPropertiesInto(it->pPr_node, format);
                }
            }

            // Áp dụng docDefaults + chuỗi paragraph style rPr (gốc -> lá) vào run
            void applyRunDefaults(InputTextRun& run, const std::string& paragraph_style_id) const {
                if (doc_defaults_rpr_node_) {
                    parseRunProperties(doc_defaults_rpr_node_, run, theme_fonts_);
                }
                const std::vector<StyleDefinition> chain = collectStyleChain(paragraph_style_id);
                for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
                    parseRunProperties(it->rPr_node, run, theme_fonts_);
                }
            }

            // Áp dụng chuỗi character style (rStyle, gốc -> lá) vào run
            void applyCharacterStyleBase(InputTextRun& run, const std::string& character_style_id) const {
                const std::vector<StyleDefinition> chain = collectStyleChain(character_style_id);
                for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
                    parseRunProperties(it->rPr_node, run, theme_fonts_);
                }
            }

        private:
            // Trả về chuỗi style từ LÁ lên GỐC theo w:basedOn (đã chống vòng lặp)
            std::vector<StyleDefinition> collectStyleChain(const std::string& style_id) const {
                std::vector<StyleDefinition> chain;
                std::string current_id = style_id;
                std::set<std::string> visited_styles;
                while (!current_id.empty()) {
                    if (!visited_styles.insert(current_id).second) {
                        break;
                    }
                    auto it = styles_.find(current_id);
                    if (it == styles_.end()) {
                        break;
                    }
                    chain.push_back(it->second);
                    current_id = it->second.based_on;
                }
                return chain;
            }

            pugi::xml_document styles_doc_;
            ThemeFonts theme_fonts_;
            std::map<std::string, StyleDefinition> styles_;
            pugi::xml_node doc_defaults_rpr_node_;
            pugi::xml_node doc_defaults_ppr_node_;
        };

        void appendBlocksFromContentNode(pugi::xml_node content_node,
                                         std::vector<DocumentBlock>& blocks,
                                         const NumberingDefinition& numbering_definition,
                                         ListNumberingCounters& list_counters,
                                         const StylesDefinition& styles_definition,
                                         const std::map<std::string, std::string>& image_relationships,
                                         const std::filesystem::path& package_root_directory,
                                         const std::filesystem::path& word_directory) {
            if (!content_node) {
                return;
            }

            for (pugi::xml_node child = content_node.first_child(); child; child = child.next_sibling()) {
                std::string name = child.name();

                if (name == "w:p") {
                    InputParagraph para;
                    std::string paragraph_style_id;
                    pugi::xml_node p_style_node = child.child("w:pPr").child("w:pStyle");
                    if (p_style_node) {
                        paragraph_style_id = p_style_node.attribute("w:val").as_string();
                    }
                    styles_definition.applyParagraphStyleBase(para.paragraph_format, paragraph_style_id);
                    extractParagraphProperties(child, para);
                    applyParagraphNumbering(child, para, numbering_definition, list_counters);

                    InputTextRun style_base_run;
                    styles_definition.applyRunDefaults(style_base_run, paragraph_style_id);

                    ParagraphExtraction extraction;
                    extractRunsRecursive(child, extraction, styles_definition, style_base_run,
                                         image_relationships, package_root_directory, word_directory);
                    para.text_runs = std::move(extraction.text_runs);
                    para.paragraph_format.page_break_after = extraction.contains_page_break;

                    if (!para.text_runs.empty()) {
                        DocumentBlock block;
                        block.block_element = para;
                        blocks.push_back(block);
                    }
                    for (const InputImage& image : extraction.images) {
                        DocumentBlock image_block;
                        image_block.block_element = image;
                        blocks.push_back(image_block);
                    }
                }
                else if (name == "w:tbl") {
                    InputTable table = parseTable(child, numbering_definition, list_counters, styles_definition,
                                                  image_relationships, package_root_directory, word_directory);
                    DocumentBlock block;
                    block.block_element = table;
                    blocks.push_back(block);
                }
                else if (name == "w:sdt") {
                    pugi::xml_node sdt_pr_node = child.child("w:sdtPr");
                    if (sdt_pr_node && sdt_pr_node.child("w:placeholder")) {
                        continue;
                    }
                    pugi::xml_node sdt_content_node = child.child("w:sdtContent");
                    if (sdt_content_node) {
                        appendBlocksFromContentNode(sdt_content_node, blocks, numbering_definition,
                                                    list_counters, styles_definition, image_relationships,
                                                    package_root_directory, word_directory);
                    }
                }
            }
        }

        void parseHeaderFooterPart(const std::filesystem::path& package_root_directory,
                                   const std::filesystem::path& word_directory,
                                   const std::string& relationship_target,
                                   const NumberingDefinition& numbering_definition,
                                   ListNumberingCounters& list_counters,
                                   const StylesDefinition& styles_definition,
                                   const std::map<std::string, std::string>& image_relationships,
                                   HeaderFooterPart& header_footer_part) {
            if (relationship_target.empty()) {
                return;
            }

            std::filesystem::path resolved_path = resolveRelationshipTargetPath(package_root_directory, word_directory, relationship_target);
            if (resolved_path.empty()) {
                return;
            }

            std::string part_xml_content = read_text_file_from_path(resolved_path);
            if (part_xml_content.empty()) {
                return;
            }

            pugi::xml_document part_doc;
            if (!part_doc.load_string(part_xml_content.c_str())) {
                return;
            }

            pugi::xml_node content_node = part_doc.child("w:hdr");
            if (!content_node) {
                content_node = part_doc.child("w:ftr");
            }
            if (!content_node) {
                content_node = part_doc.child("w:document").child("w:body");
            }

            appendBlocksFromContentNode(content_node, header_footer_part.content, numbering_definition,
                                        list_counters, styles_definition, image_relationships,
                                        package_root_directory, word_directory);
        }

        void processRunNode(pugi::xml_node r_node, ParagraphExtraction& extraction,
                            const StylesDefinition& styles_definition, const InputTextRun& style_base_run,
                            const std::map<std::string, std::string>& image_relationships,
                            const std::filesystem::path& package_root_directory,
                            const std::filesystem::path& word_directory) {
            // Chú thích (footnote/endnote) chỉ là số tham chiếu ẩn: không xuất ra nội dung.
            if (r_node.child("w:footnoteReference") || r_node.child("w:endnoteReference")) {
                return;
            }

            // Văn bản ẩn (w:vanish) không được xuất ra
            pugi::xml_node rPr_node = r_node.child("w:rPr");
            if (rPr_node && rPr_node.child("w:vanish")) {
                return;
            }

            InputTextRun base_run = style_base_run;
            if (rPr_node && rPr_node.child("w:rStyle")) {
                styles_definition.applyCharacterStyleBase(base_run, rPr_node.child("w:rStyle").attribute("w:val").as_string());
            }
            parseRunProperties(rPr_node, base_run, styles_definition.themeFonts());

            pugi::xml_node drawing_node = r_node.child("w:drawing");
            if (drawing_node) {
                pugi::xml_node blip_node = find_first_descendant(drawing_node, "a:blip");
                if (blip_node) {
                    std::string rel_id = blip_node.attribute("r:embed").as_string();
                    auto relationship_it = image_relationships.find(rel_id);
                    if (relationship_it != image_relationships.end()) {
                        InputImage image;
                        image.image_file_path = resolveRelationshipTargetPath(package_root_directory, word_directory, relationship_it->second).string();
                        pugi::xml_node extent_node = find_first_descendant(drawing_node, "wp:extent");
                        if (extent_node) {
                            image.width_in_points = extent_node.attribute("cx").as_llong() / 12700.0f;
                            image.height_in_points = extent_node.attribute("cy").as_llong() / 12700.0f;
                        }
                        if (find_first_descendant(drawing_node, "wp:anchor")) {
                            image.is_floating = true;
                        }
                        if (find_first_descendant(drawing_node, "wp:wrapSquare")) {
                            image.wrap_type = InputImage::WrapType::Square;
                        } else if (find_first_descendant(drawing_node, "wp:wrapTight")) {
                            image.wrap_type = InputImage::WrapType::Tight;
                        } else if (find_first_descendant(drawing_node, "wp:wrapThrough")) {
                            image.wrap_type = InputImage::WrapType::Through;
                        } else if (find_first_descendant(drawing_node, "wp:wrapTopAndBottom")) {
                            image.wrap_type = InputImage::WrapType::TopBottom;
                        }
                        pugi::xml_node pos_offset_node = find_first_descendant(drawing_node, "wp:posOffset");
                        if (pos_offset_node) {
                            image.offset_x_in_points = pos_offset_node.text().as_int() / 12700.0f;
                        }
                        pugi::xml_node pos_v_node = find_first_descendant(drawing_node, "wp:positionV");
                        if (pos_v_node) {
                            pugi::xml_node pos_offset_v = pos_v_node.child("wp:posOffset");
                            if (pos_offset_v) {
                                image.offset_y_in_points = pos_offset_v.text().as_int() / 12700.0f;
                            }
                        }
                        pugi::xml_node rotation_node = find_first_descendant(drawing_node, "a:rotation");
                        if (rotation_node) {
                            image.rotation_degrees = rotation_node.text().as_float();
                        }
                        extraction.images.push_back(image);
                    }
                }
            }

            // Ảnh kiểu cũ (Word 97-2003 / tài liệu dùng VML): w:pict > v:shape > v:imagedata
            pugi::xml_node pict_node = r_node.child("w:pict");
            if (pict_node) {
                pugi::xml_node imagedata_node = find_first_descendant(pict_node, "v:imagedata");
                if (imagedata_node) {
                    std::string rel_id = imagedata_node.attribute("r:id").as_string();
                    auto relationship_it = image_relationships.find(rel_id);
                    if (relationship_it != image_relationships.end()) {
                        InputImage image;
                        image.image_file_path = resolveRelationshipTargetPath(package_root_directory, word_directory, relationship_it->second).string();
                        pugi::xml_node shape_node = find_first_descendant(pict_node, "v:shape");
                        if (shape_node) {
                            std::string style_attribute = shape_node.attribute("style").as_string();
                            parseVmlShapeSize(style_attribute, image.width_in_points, image.height_in_points);
                            if (style_attribute.find("position:absolute") != std::string::npos) {
                                image.is_floating = true;
                            }
                        }
                        extraction.images.push_back(image);
                    }
                }
            }

            for (pugi::xml_node child = r_node.first_child(); child; child = child.next_sibling()) {
                std::string node_name = child.name();
                InputTextRun run = base_run;

                if (node_name == "w:t") {
                    std::string raw_text = child.text().as_string();
                    if (raw_text.empty()) {
                        continue;
                    }
                    run.text_content = raw_text;
                    extraction.text_runs.push_back(run);
                }
                else if (node_name == "w:br") {
                    // Ngắt trang thủ công: w:br w:type="page"
                    if (child.attribute("w:type").as_string() == std::string("page")) {
                        extraction.contains_page_break = true;
                        continue;
                    }
                    run.text_content = "\n";
                    extraction.text_runs.push_back(run);
                }
                else if (node_name == "w:tab") {
                    run.text_content = "    ";
                    extraction.text_runs.push_back(run);
                }
            }
        }

        void extractRunsRecursive(pugi::xml_node node, ParagraphExtraction& extraction,
                                  const StylesDefinition& styles_definition, const InputTextRun& style_base_run,
                                  const std::map<std::string, std::string>& image_relationships,
                                  const std::filesystem::path& package_root_directory,
                                  const std::filesystem::path& word_directory) {
            if (!node) return;

            if (std::string(node.name()) == "w:r") {
                processRunNode(node, extraction, styles_definition, style_base_run,
                               image_relationships, package_root_directory, word_directory);
                return;
            }

            // Ô nội dung Word (content control / w:sdt): nếu có w:placeholder trong
            // w:sdtPr thì đây là trường đang RỖNG -> bỏ qua phần placeholder (không
            // phải nội dung thật của tài liệu).
            if (std::string(node.name()) == "w:sdt") {
                pugi::xml_node sdt_pr_node = node.child("w:sdtPr");
                if (sdt_pr_node && sdt_pr_node.child("w:placeholder")) {
                    return;
                }
            }

            for (pugi::xml_node child = node.first_child(); child; child = child.next_sibling()) {
                extractRunsRecursive(child, extraction, styles_definition, style_base_run,
                                      image_relationships, package_root_directory, word_directory);
            }
        }

        // Đọc thông số trang từ w:sectPr (pgSz, pgMar, orient, gutter, header/footer)
        void parsePageSetup(pugi::xml_node sect_pr_node, PageSetup& page_setup) {
            if (!sect_pr_node) return;

            pugi::xml_node pg_sz_node = sect_pr_node.child("w:pgSz");
            if (pg_sz_node) {
                int width_twips = pg_sz_node.attribute("w:w").as_int();
                int height_twips = pg_sz_node.attribute("w:h").as_int();
                if (width_twips > 0) {
                    page_setup.page_width_in_points = width_twips / 20.0f;
                }
                if (height_twips > 0) {
                    page_setup.page_height_in_points = height_twips / 20.0f;
                }

                std::string orient = pg_sz_node.attribute("w:orient").as_string();
                if (orient == "landscape") {
                    page_setup.orientation = PageSetup::PageOrientation::Landscape;
                    if (page_setup.page_width_in_points < page_setup.page_height_in_points) {
                        std::swap(page_setup.page_width_in_points, page_setup.page_height_in_points);
                    }
                } else {
                    page_setup.orientation = PageSetup::PageOrientation::Portrait;
                    if (page_setup.page_width_in_points > page_setup.page_height_in_points) {
                        std::swap(page_setup.page_width_in_points, page_setup.page_height_in_points);
                    }
                }
            }

            pugi::xml_node pg_mar_node = sect_pr_node.child("w:pgMar");
            if (pg_mar_node) {
                if (pg_mar_node.attribute("w:top")) {
                    page_setup.margin_top_in_points = pg_mar_node.attribute("w:top").as_int() / 20.0f;
                }
                if (pg_mar_node.attribute("w:right")) {
                    page_setup.margin_right_in_points = pg_mar_node.attribute("w:right").as_int() / 20.0f;
                }
                if (pg_mar_node.attribute("w:bottom")) {
                    page_setup.margin_bottom_in_points = pg_mar_node.attribute("w:bottom").as_int() / 20.0f;
                }
                if (pg_mar_node.attribute("w:left")) {
                    page_setup.margin_left_in_points = pg_mar_node.attribute("w:left").as_int() / 20.0f;
                }
                if (pg_mar_node.attribute("w:gutter")) {
                    page_setup.gutter_in_points = pg_mar_node.attribute("w:gutter").as_int() / 20.0f;
                }
                if (pg_mar_node.attribute("w:header")) {
                    page_setup.header_distance_in_points = pg_mar_node.attribute("w:header").as_int() / 20.0f;
                }
                if (pg_mar_node.attribute("w:footer")) {
                    page_setup.footer_distance_in_points = pg_mar_node.attribute("w:footer").as_int() / 20.0f;
                }
            }

            pugi::xml_node cols_node = sect_pr_node.child("w:cols");
            if (cols_node) {
                int cols_val = cols_node.attribute("w:num").as_int();
                if (cols_val > 0) {
                    page_setup.column_count = cols_val;
                }
            }
        }

        float getCellWidth(pugi::xml_node tc_node) {
            pugi::xml_node tcPr = tc_node.child("w:tcPr");
            if (tcPr) {
                pugi::xml_node tcW = tcPr.child("w:tcW");
                if (tcW) {
                    int w_val = tcW.attribute("w:w").as_int();
                    if (w_val > 0) {
                        return w_val / 20.0f;
                    }
                }
            }
            return 0.0f;
        }

        // Lề đệm mặc định của ô bảng (tính theo twips; -1 = không chỉ định).
        // Lấy từ w:tblPr/w:tblCellMar, ô nào có w:tcPr/w:tcMar sẽ ghi đè.
        struct TableCellMargins {
            int left_twips = -1;
            int right_twips = -1;
            int top_twips = -1;
            int bottom_twips = -1;
        };

        // Đọc lề đệm cho một ô: ưu tiên w:tcPr/w:tcMar, kế đến w:tblCellMar.
        // Cạnh nào không được chỉ định ở cả hai nơi thì giữ nguyên mặc định của model.
        void parseCellMargins(pugi::xml_node tcPr_node, const TableCellMargins& table_default_margins, TableCell& cell) {
            if (!tcPr_node) return;

            int left_twips = table_default_margins.left_twips;
            int right_twips = table_default_margins.right_twips;
            int top_twips = table_default_margins.top_twips;
            int bottom_twips = table_default_margins.bottom_twips;

            pugi::xml_node tc_mar_node = tcPr_node.child("w:tcMar");
            if (tc_mar_node) {
                pugi::xml_node mar_side_node = tc_mar_node.child("w:left");
                if (mar_side_node && mar_side_node.attribute("w:w")) {
                    left_twips = mar_side_node.attribute("w:w").as_int(-1);
                }
                mar_side_node = tc_mar_node.child("w:right");
                if (mar_side_node && mar_side_node.attribute("w:w")) {
                    right_twips = mar_side_node.attribute("w:w").as_int(-1);
                }
                mar_side_node = tc_mar_node.child("w:top");
                if (mar_side_node && mar_side_node.attribute("w:w")) {
                    top_twips = mar_side_node.attribute("w:w").as_int(-1);
                }
                mar_side_node = tc_mar_node.child("w:bottom");
                if (mar_side_node && mar_side_node.attribute("w:w")) {
                    bottom_twips = mar_side_node.attribute("w:w").as_int(-1);
                }
            }

            if (left_twips >= 0) cell.padding_left_in_points = left_twips / 20.0f;
            if (right_twips >= 0) cell.padding_right_in_points = right_twips / 20.0f;
            if (top_twips >= 0) cell.padding_top_in_points = top_twips / 20.0f;
            if (bottom_twips >= 0) cell.padding_bottom_in_points = bottom_twips / 20.0f;
        }

        // Đọc thuộc tính cấp bảng từ w:tblPr: căn lề (w:jc), thụt lề (w:tblInd),
        // khung viền (w:tblBorders) và lề đệm mặc định (w:tblCellMar).
        void parseTableProperties(pugi::xml_node tbl_node, InputTable& table, TableCellMargins& default_margins) {
            pugi::xml_node tblPr = tbl_node.child("w:tblPr");
            if (!tblPr) return;

            pugi::xml_node jc_node = tblPr.child("w:jc");
            if (jc_node) {
                std::string val = jc_node.attribute("w:val").as_string();
                if (val == "center") {
                    table.table_alignment = ParagraphFormat::AlignmentType::Center;
                } else if (val == "right" || val == "end") {
                    table.table_alignment = ParagraphFormat::AlignmentType::Right;
                } else {
                    table.table_alignment = ParagraphFormat::AlignmentType::Left;
                }
            }

            pugi::xml_node tbl_ind_node = tblPr.child("w:tblInd");
            if (tbl_ind_node && tbl_ind_node.attribute("w:w")) {
                table.table_indent_in_points = tbl_ind_node.attribute("w:w").as_int() / 20.0f;
            }

            pugi::xml_node tbl_style_node = tblPr.child("w:tblStyle");
            if (tbl_style_node) {
                table.table_style_id = tbl_style_node.attribute("w:val").as_string();
            }

            pugi::xml_node tbl_layout_node = tblPr.child("w:tblLayout");
            if (tbl_layout_node) {
                std::string layout_type = tbl_layout_node.attribute("w:type").as_string();
                if (layout_type == "autofit") {
                    table.layout_type = InputTable::LayoutType::Autofit;
                }
            }

            pugi::xml_node tbl_grid_node = tbl_node.child("w:tblGrid");
            if (tbl_grid_node) {
                for (pugi::xml_node grid_col_node = tbl_grid_node.child("w:gridCol");
                     grid_col_node; grid_col_node = grid_col_node.next_sibling("w:gridCol")) {
                    int width_twips = grid_col_node.attribute("w:w").as_int();
                    if (width_twips > 0) {
                        table.grid_column_widths.push_back(width_twips / 20.0f);
                    }
                }
            }

            pugi::xml_node tbl_borders_node = tblPr.child("w:tblBorders");
            if (tbl_borders_node) {
                parseBorderGroup(tbl_borders_node, table.borders);
                bool has_any_border = false;
                float maximum_border_thickness = table.border_line_thickness;
                for (pugi::xml_node side_node = tbl_borders_node.first_child();
                     side_node; side_node = side_node.next_sibling()) {
                    std::string border_val = side_node.attribute("w:val").as_string();
                    if (border_val.empty() || border_val == "none" || border_val == "nil") {
                        continue;
                    }
                    has_any_border = true;
                    int sz_val = side_node.attribute("w:sz").as_int();
                    if (sz_val > 0) {
                        maximum_border_thickness = std::max(maximum_border_thickness, sz_val / 8.0f);
                    }
                }
                table.has_border_lines = has_any_border;
                table.border_line_thickness = maximum_border_thickness;
            }

            pugi::xml_node tbl_cell_spacing_node = tblPr.child("w:tblCellSpacing");
            if (tbl_cell_spacing_node && tbl_cell_spacing_node.attribute("w:w")) {
                table.cell_spacing = tbl_cell_spacing_node.attribute("w:w").as_int() / 20.0f;
            }

            pugi::xml_node tbl_cell_mar_node = tblPr.child("w:tblCellMar");
            if (tbl_cell_mar_node) {
                pugi::xml_node mar_side_node = tbl_cell_mar_node.child("w:left");
                if (mar_side_node && mar_side_node.attribute("w:w")) {
                    default_margins.left_twips = mar_side_node.attribute("w:w").as_int(-1);
                }
                mar_side_node = tbl_cell_mar_node.child("w:right");
                if (mar_side_node && mar_side_node.attribute("w:w")) {
                    default_margins.right_twips = mar_side_node.attribute("w:w").as_int(-1);
                }
                mar_side_node = tbl_cell_mar_node.child("w:top");
                if (mar_side_node && mar_side_node.attribute("w:w")) {
                    default_margins.top_twips = mar_side_node.attribute("w:w").as_int(-1);
                }
                mar_side_node = tbl_cell_mar_node.child("w:bottom");
                if (mar_side_node && mar_side_node.attribute("w:w")) {
                    default_margins.bottom_twips = mar_side_node.attribute("w:w").as_int(-1);
                }
            }
        }

        void parseRowProperties(pugi::xml_node trPr, TableRow& row) {
            if (!trPr) {
                return;
            }

            pugi::xml_node tr_height_node = trPr.child("w:trHeight");
            if (tr_height_node) {
                row.height_in_points = tr_height_node.attribute("w:val").as_int() / 20.0f;
                std::string height_rule = tr_height_node.attribute("w:hRule").as_string();
                if (height_rule == "atLeast") {
                    row.height_rule = TableRow::HeightRule::AtLeast;
                } else if (height_rule == "exact") {
                    row.height_rule = TableRow::HeightRule::Exact;
                } else {
                    row.height_rule = TableRow::HeightRule::Auto;
                }
            }

            if (trPr.child("w:tblHeader")) {
                row.is_header_row = true;
            }
        }

        void parseCellProperties(pugi::xml_node tcPr, TableCell& cell) {
            if (!tcPr) {
                return;
            }

            pugi::xml_node v_align_node = tcPr.child("w:vAlign");
            if (v_align_node) {
                std::string align_val = v_align_node.attribute("w:val").as_string();
                if (align_val == "center") {
                    cell.vertical_alignment = TableCell::VerticalAlignment::Middle;
                } else if (align_val == "bottom") {
                    cell.vertical_alignment = TableCell::VerticalAlignment::Bottom;
                } else {
                    cell.vertical_alignment = TableCell::VerticalAlignment::Top;
                }
            }

            pugi::xml_node shading_node = tcPr.child("w:shd");
            if (shading_node) {
                std::string shading_fill = shading_node.attribute("w:fill").as_string();
                if (!shading_fill.empty()) {
                    cell.shading_fill = shading_fill;
                }
            }

            pugi::xml_node tc_borders_node = tcPr.child("w:tcBorders");
            if (tc_borders_node) {
                parseBorderGroup(tc_borders_node, cell.borders);
            }

            pugi::xml_node tc_w_node = tcPr.child("w:tcW");
            if (tc_w_node) {
                std::string width_type = tc_w_node.attribute("w:type").as_string();
                if (width_type == "pct") {
                    cell.width_percent = tc_w_node.attribute("w:w").as_float();
                }
            }
        }

        InputTable parseTable(pugi::xml_node tbl_node,
                              const NumberingDefinition& numbering_definition,
                              ListNumberingCounters& list_counters,
                              const StylesDefinition& styles_definition,
                              const std::map<std::string, std::string>& image_relationships,
                              const std::filesystem::path& package_root_directory,
                              const std::filesystem::path& word_directory);

        void parseCellContent(pugi::xml_node tc_node, std::vector<DocumentBlock>& cell_contents,
                              const NumberingDefinition& numbering_definition,
                              ListNumberingCounters& list_counters,
                              const StylesDefinition& styles_definition,
                              const std::map<std::string, std::string>& image_relationships,
                              const std::filesystem::path& package_root_directory,
                              const std::filesystem::path& word_directory) {
            for (pugi::xml_node child = tc_node.first_child(); child; child = child.next_sibling()) {
                std::string name = child.name();

                if (name == "w:p") {
                    InputParagraph para;
                    std::string paragraph_style_id;
                    pugi::xml_node p_style_node = child.child("w:pPr").child("w:pStyle");
                    if (p_style_node) {
                        paragraph_style_id = p_style_node.attribute("w:val").as_string();
                    }
                    styles_definition.applyParagraphStyleBase(para.paragraph_format, paragraph_style_id);
                    extractParagraphProperties(child, para);
                    applyParagraphNumbering(child, para, numbering_definition, list_counters);

                    InputTextRun style_base_run;
                    styles_definition.applyRunDefaults(style_base_run, paragraph_style_id);

                    ParagraphExtraction extraction;
                    extractRunsRecursive(child, extraction, styles_definition, style_base_run,
                                         image_relationships, package_root_directory, word_directory);
                    para.text_runs = std::move(extraction.text_runs);
                    para.paragraph_format.page_break_after = extraction.contains_page_break;

                    if (!para.text_runs.empty()) {
                        DocumentBlock block;
                        block.block_element = para;
                        cell_contents.push_back(block);
                    }
                    for (const InputImage& image : extraction.images) {
                        DocumentBlock image_block;
                        image_block.block_element = image;
                        cell_contents.push_back(image_block);
                    }
                }
                else if (name == "w:tbl") {
                    InputTable nested_table = parseTable(child, numbering_definition, list_counters, styles_definition,
                                                         image_relationships, package_root_directory, word_directory);

                    DocumentBlock block;
                    block.block_element = nested_table;
                    cell_contents.push_back(block);
                }
            }
        }

        InputTable parseTable(pugi::xml_node tbl_node,
                              const NumberingDefinition& numbering_definition,
                              ListNumberingCounters& list_counters,
                              const StylesDefinition& styles_definition,
                              const std::map<std::string, std::string>& image_relationships,
                              const std::filesystem::path& package_root_directory,
                              const std::filesystem::path& word_directory) {
            InputTable table;
            TableCellMargins table_default_margins;
            parseTableProperties(tbl_node, table, table_default_margins);

            // Lưu thông tin hỗ trợ (chỉ mục cột lưới, trạng thái vMerge) để
            // tính row_span sau khi đã duyệt toàn bộ các hàng (hai lượt).
            struct RowBuildData {
                TableRow row;
                std::vector<int> grid_column_indices;
                std::vector<int> vmerge_states; // 0 = không gộp, 1 = restart, 2 = continue
            };
            std::vector<RowBuildData> built_rows;

            // LƯỢT 1: Duyệt các hàng và ô, đọc width, gridSpan, vMerge, tcMar
            for (pugi::xml_node tr_node = tbl_node.child("w:tr"); tr_node; tr_node = tr_node.next_sibling("w:tr")) {
                RowBuildData row_data;
                int grid_column_index = 0;
                parseRowProperties(tr_node.child("w:trPr"), row_data.row);

                for (pugi::xml_node tc_node = tr_node.child("w:tc"); tc_node; tc_node = tc_node.next_sibling("w:tc")) {
                    TableCell cell;
                    pugi::xml_node tcPr = tc_node.child("w:tcPr");

                    cell.width_in_points = getCellWidth(tc_node);

                    // Gộp ngang: w:gridSpan (số cột lưới mà ô trải rộng)
                    int grid_span = 1;
                    pugi::xml_node grid_span_node = tcPr.child("w:gridSpan");
                    if (grid_span_node && grid_span_node.attribute("w:val")) {
                        grid_span = std::max(1, grid_span_node.attribute("w:val").as_int(1));
                    }
                    cell.column_span = grid_span;

                    // Gộp dọc: w:vMerge (restart đánh dấu ô bắt đầu, continue là ô nối tiếp)
                    int vmerge_state = 0;
                    pugi::xml_node v_merge_node = tcPr.child("w:vMerge");
                    if (v_merge_node) {
                        std::string v_merge_val = v_merge_node.attribute("w:val").as_string();
                        vmerge_state = (v_merge_val == "restart") ? 1 : 2;
                    }

                    parseCellMargins(tcPr, table_default_margins, cell);
                    parseCellProperties(tcPr, cell);
                    parseCellContent(tc_node, cell.cell_contents, numbering_definition, list_counters, styles_definition,
                                     image_relationships, package_root_directory, word_directory);

                    row_data.row.table_cells.push_back(cell);
                    row_data.grid_column_indices.push_back(grid_column_index);
                    row_data.vmerge_states.push_back(vmerge_state);
                    grid_column_index += grid_span;
                }
                built_rows.push_back(std::move(row_data));
            }

            // LƯỢT 2: Tính row_span cho các ô vMerge dựa trên các hàng phía sau
            for (std::size_t row_index = 0; row_index < built_rows.size(); ++row_index) {
                RowBuildData& current_row = built_rows[row_index];
                for (std::size_t cell_index = 0; cell_index < current_row.row.table_cells.size(); ++cell_index) {
                    if (current_row.vmerge_states[cell_index] == 2) {
                        // Ô nối tiếp (continue): không hiển thị nội dung riêng
                        current_row.row.table_cells[cell_index].row_span = 0;
                        continue;
                    }
                    if (current_row.vmerge_states[cell_index] != 1) {
                        continue;
                    }

                    int target_grid_column = current_row.grid_column_indices[cell_index];
                    int span_count = 1;
                    for (std::size_t next_row_index = row_index + 1; next_row_index < built_rows.size(); ++next_row_index) {
                        const RowBuildData& next_row = built_rows[next_row_index];
                        bool found_continuation = false;
                        for (std::size_t next_cell_index = 0; next_cell_index < next_row.row.table_cells.size(); ++next_cell_index) {
                            if (next_row.grid_column_indices[next_cell_index] == target_grid_column) {
                                found_continuation = (next_row.vmerge_states[next_cell_index] == 2);
                                break;
                            }
                        }
                        if (found_continuation) {
                            ++span_count;
                        } else {
                            break;
                        }
                    }
                    current_row.row.table_cells[cell_index].row_span = span_count;
                }
            }

            for (RowBuildData& row_data : built_rows) {
                table.table_rows.push_back(std::move(row_data.row));
            }

            return table;
        }

    } // Kết thúc không gian tên ẩn

    DocumentDataInput parseWordDocument(const std::filesystem::path& extracted_docx_directory) {
        DocumentDataInput output;

        WordprocessingContext context(extracted_docx_directory);
        if (context.document_xml_content.empty()) {
            std::cerr << "Khong tim thay hoac khong the doc word/document.xml trong: "
                      << extracted_docx_directory << "\n";
            return output;
        }

        // Nạp định nghĩa danh sách (numbering.xml) và bộ đếm để đánh số liên tục
        NumberingDefinition numbering_definition;
        numbering_definition.load(context.numbering_xml_content);
        ListNumberingCounters list_counters;

        // Nạp định nghĩa style (styles.xml) và phông theme (theme1.xml)
        StylesDefinition styles_definition;
        styles_definition.load(context.styles_xml_content, context.theme1_xml_content);

        std::map<std::string, std::string> image_relationships = parseRelationshipMap(context.document_relationships_xml_content);

        pugi::xml_document doc;
        pugi::xml_parse_result result = doc.load_string(context.document_xml_content.c_str());

        if (!result) {
            std::cerr << "Parse XML fail: " << result.description() << "\n";
            return output;
        }

        pugi::xml_node body = doc.child("w:document").child("w:body");
        if (!body) {
            std::cerr << "Khong tim thay the <w:body> nao het!\n";
            return output;
        }

        for (pugi::xml_node child = body.first_child(); child; child = child.next_sibling()) {
            std::string name = child.name();

            if (name == "w:p") {
                InputParagraph para;
                std::string paragraph_style_id;
                pugi::xml_node p_style_node = child.child("w:pPr").child("w:pStyle");
                if (p_style_node) {
                    paragraph_style_id = p_style_node.attribute("w:val").as_string();
                }
                styles_definition.applyParagraphStyleBase(para.paragraph_format, paragraph_style_id);
                extractParagraphProperties(child, para);
                applyParagraphNumbering(child, para, numbering_definition, list_counters);

                // Ngắt phần (section break) nằm trong w:pPr/w:sectPr
                pugi::xml_node paragraph_sect_pr = child.child("w:pPr").child("w:sectPr");
                if (paragraph_sect_pr) {
                    InputSectionBreak section_break;
                    parsePageSetup(paragraph_sect_pr, section_break.section_page_setup);
                    parseSectionBreakReferences(paragraph_sect_pr, section_break);

                    DocumentBlock section_break_block;
                    section_break_block.block_element = section_break;
                    output.document_blocks.push_back(section_break_block);
                }

                InputTextRun style_base_run;
                styles_definition.applyRunDefaults(style_base_run, paragraph_style_id);

                ParagraphExtraction extraction;
                extractRunsRecursive(child, extraction, styles_definition, style_base_run,
                                     image_relationships, context.package_root_directory, context.word_directory);
                para.text_runs = std::move(extraction.text_runs);
                para.paragraph_format.page_break_after = extraction.contains_page_break;

                if (!para.text_runs.empty()) {
                    DocumentBlock block;
                    block.block_element = para;
                    output.document_blocks.push_back(block);
                }
                for (const InputImage& image : extraction.images) {
                    DocumentBlock image_block;
                    image_block.block_element = image;
                    output.document_blocks.push_back(image_block);
                }
            }
            else if (name == "w:tbl") {
                InputTable table = parseTable(child, numbering_definition, list_counters, styles_definition,
                                              image_relationships, context.package_root_directory, context.word_directory);

                DocumentBlock block;
                block.block_element = table;
                output.document_blocks.push_back(block);
            }
        }

        // Phần cuối cùng của tài liệu: w:sectPr là con trực tiếp của w:body.
        // Lưu page setup cho toàn tài liệu và tạo một InputSectionBreak để các
        // tham chiếu đầu/ chân trang (w:headerReference/w:footerReference) của
        // phần cuối được xử lý giống như mọi phần khác.
        pugi::xml_node body_sect_pr = body.child("w:sectPr");
        if (body_sect_pr) {
            InputSectionBreak section_break;
            parsePageSetup(body_sect_pr, section_break.section_page_setup);
            parseSectionBreakReferences(body_sect_pr, section_break);
            output.page_setup = section_break.section_page_setup;

            DocumentBlock section_break_block;
            section_break_block.block_element = section_break;
            output.document_blocks.push_back(section_break_block);
        }

        std::set<std::string> seen_header_footer_parts;
        for (const DocumentBlock& block : output.document_blocks) {
            if (std::holds_alternative<InputSectionBreak>(block.block_element)) {
                InputSectionBreak section_break = std::get<InputSectionBreak>(block.block_element);
                for (const HeaderFooterReference& header_reference : section_break.header_part_references) {
                    if (header_reference.relationship_id.empty()) {
                        continue;
                    }
                    std::string resolved_target = image_relationships.count(header_reference.relationship_id) > 0
                        ? image_relationships.at(header_reference.relationship_id)
                        : "";
                    if (resolved_target.empty() || seen_header_footer_parts.count(resolved_target) > 0) {
                        continue;
                    }
                    HeaderFooterPart part;
                    part.part_name = resolved_target;
                    parseHeaderFooterPart(context.package_root_directory, context.word_directory, resolved_target,
                                          numbering_definition, list_counters, styles_definition,
                                          image_relationships, part);
                    if (!part.content.empty()) {
                        output.header_footer_parts.push_back(part);
                        seen_header_footer_parts.insert(resolved_target);
                    }
                }
                for (const HeaderFooterReference& footer_reference : section_break.footer_part_references) {
                    if (footer_reference.relationship_id.empty()) {
                        continue;
                    }
                    std::string resolved_target = image_relationships.count(footer_reference.relationship_id) > 0
                        ? image_relationships.at(footer_reference.relationship_id)
                        : "";
                    if (resolved_target.empty() || seen_header_footer_parts.count(resolved_target) > 0) {
                        continue;
                    }
                    HeaderFooterPart part;
                    part.part_name = resolved_target;
                    parseHeaderFooterPart(context.package_root_directory, context.word_directory, resolved_target,
                                          numbering_definition, list_counters, styles_definition,
                                          image_relationships, part);
                    if (!part.content.empty()) {
                        output.header_footer_parts.push_back(part);
                        seen_header_footer_parts.insert(resolved_target);
                    }
                }
            }
        }

        return output;
    }

    CoreLogic::DocumentDataInput DocxReader::Parse(const std::filesystem::path& extracted_docx_directory) {
        return parseWordDocument(extracted_docx_directory);
    }

} // Kết thúc không gian tên DocumentReaders
