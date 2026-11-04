#pragma once

#include <pugixml.hpp>
#include <filesystem>
#include <string>
#include <vector>
#include <array>
#include <map>
#include <set>

#include "core/d2p/DocumentData.h"

namespace DocumentReaders {
namespace internal {

    // ===================================================================
    // THREAD-SAFE PACKAGE CONTEXT (Replaces Global Memory Cache)
    // ===================================================================
    struct DocxPackageContext {
        std::filesystem::path package_root_directory;
        std::filesystem::path content_directory;
        std::map<std::string, std::string> xml_cache;

        std::string findFile(std::string target_name) const {
            std::transform(target_name.begin(), target_name.end(), target_name.begin(), ::tolower);
            for (auto& c : target_name) if (c == '\\') c = '/';

            for (const auto& [cached_path, content] : xml_cache) {
                std::string lower_path = cached_path;
                std::transform(lower_path.begin(), lower_path.end(), lower_path.begin(), ::tolower);
                for (auto& c : lower_path) if (c == '\\') c = '/';

                if (lower_path.length() >= target_name.length() &&
                    lower_path.compare(lower_path.length() - target_name.length(), target_name.length(), target_name) == 0) {
                    return content;
                }
            }
            return "";
        }
    };

    // ===================================================================
    // PHÔNG CHỮ THEME
    // ===================================================================
    struct ThemeFonts {
        std::string major_latin_font;
        std::string minor_latin_font;
        std::string major_east_asia_font;
        std::string minor_east_asia_font;

        void load(const std::string& theme_xml_content);
        std::string resolve(const std::string& theme_name) const;
    };

    // ===================================================================
    // THÔNG TIN MỘT CẤP DANH SÁCH
    // ===================================================================
    struct NumberingLevel {
        std::string number_format = "decimal";
        std::string level_text = "%1.";
        int start_value = 1;
        float indent_left_in_points = 0.0f;
        float hanging_indent_in_points = 0.0f;
        std::string font_family;
    };

    // ===================================================================
    // ĐỊNH NGHĨA DANH SÁCH
    // ===================================================================
    class NumberingDefinition {
    public:
        void load(const std::string& numbering_xml_content);
        const NumberingLevel* getLevel(int numbering_id, int level_index) const;

    private:
        std::map<int, int> numbering_id_to_abstract_id_;
        std::map<int, std::array<NumberingLevel, 9>> abstract_numbering_levels_;
    };

    // ===================================================================
    // BỘ ĐẾM SỐ THỨ TỰ DANH SÁCH
    // ===================================================================
    class ListNumberingCounters {
    public:
        int get(int numbering_id, int level_index) const;
        void advance(int numbering_id, int level_index, int start_value);

    private:
        std::map<int, std::array<int, 9>> counters_;
    };

    // ===================================================================
    // ĐỊNH NGHĨA STYLE
    // ===================================================================
    struct StyleDefinition {
        std::string style_id;
        std::string style_type;
        std::string based_on;
        pugi::xml_node paragraph_properties_node;
        pugi::xml_node run_properties_node;
    };

    class StylesDefinition {
    public:
        void load(const std::string& styles_xml_content, const std::string& theme_xml_content);
        const ThemeFonts& themeFonts() const;

        void applyParagraphStyleBase(CoreLogic::ParagraphFormat& format, const std::string& paragraph_style_id) const;
        void applyRunDefaults(CoreLogic::InputTextRun& run, const std::string& paragraph_style_id) const;
        void applyCharacterStyleBase(CoreLogic::InputTextRun& run, const std::string& character_style_id) const;

    private:
        std::vector<StyleDefinition> collectStyleChain(const std::string& style_id) const;

        pugi::xml_document styles_document_;
        ThemeFonts theme_fonts_;
        std::map<std::string, StyleDefinition> styles_;
        pugi::xml_node default_run_properties_node_;
        pugi::xml_node default_paragraph_properties_node_;
    };

    // ===================================================================
    // KẾT QUẢ TRÍCH XUẤT ĐOẠN VĂN
    // ===================================================================
    struct ParagraphExtraction {
        std::vector<CoreLogic::InputTextRun> text_runs;
        std::vector<CoreLogic::InputImage> images;
        std::vector<CoreLogic::InputParagraph> floating_paragraphs;
        bool contains_page_break = false;
    };

    // ===================================================================
    // HÀM TIỆN ÍCH DÙNG CHUNG
    // ===================================================================
    std::filesystem::path resolveRelationshipTargetPath(const std::filesystem::path& package_root_directory,
                                                        const std::filesystem::path& content_directory,
                                                        const std::string& target);

    std::string read_text_file_from_context(const DocxPackageContext& ctx, const std::filesystem::path& file_path);

} // namespace internal
} // namespace DocumentReaders