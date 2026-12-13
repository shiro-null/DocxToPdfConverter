#pragma once

#include <algorithm>
#include <array>
#include <cctype>
#include <filesystem>
#include <map>
#include <pugixml.hpp>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "core/d2p/DocumentData.h"

namespace DocumentReaders {
namespace internal {

    // ===================================================================
    // NGỮ CẢNH GÓI DOCX AN TOÀN ĐA LUỒNG
    // ===================================================================
    struct DocxPackageContext {
        std::filesystem::path package_root_directory;
        std::filesystem::path content_directory;
        std::map<std::string, std::string> xml_cache;
        float default_tab_stop_in_points = 0.0f;
        bool even_and_odd_headers = false;
        std::string default_math_font_family = "";
        std::string default_math_justification = "centerGroup";
        std::string integral_limit_location = "subSup";
        std::string nary_limit_location = "undOvr";

        bool tryFindExactFile(
            const std::string& target_path,
            std::string& out_file_content,
            std::string* out_resolved_path = nullptr
        ) const;

        bool tryFindFile(
            const std::string& target_name,
            std::string& out_file_content,
            std::string* out_resolved_path = nullptr
        ) const;

        std::string findFile(std::string target_name) const;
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
        int restart_after_level = -1;
        bool is_legal_numbering = false;
        std::string paragraph_style_id;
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
        bool findNumberingBindingForParagraphStyle(
            const std::string& paragraph_style_id,
            int& out_numbering_id,
            int& out_level_index
        ) const;

    private:
        std::map<int, int> numbering_id_to_abstract_id_;
        std::map<int, std::array<NumberingLevel, 9>> abstract_numbering_levels_;
        std::map<int, std::array<NumberingLevel, 9>> effective_numbering_levels_;
        std::map<std::string, std::pair<int, int>> style_id_to_numbering_binding_;
    };

    // ===================================================================
    // BỘ ĐẾM SỐ THỨ TỰ DANH SÁCH
    // ===================================================================
    class ListNumberingCounters {
    public:
        int get(int numbering_id, int level_index) const;
        bool isInitialized(int numbering_id, int level_index) const;
        void advance(int numbering_id, int level_index, int start_value);
        void advanceWithDefinition(
            int numbering_id,
            int level_index,
            const NumberingDefinition& definition
        );

    private:
        struct NumberingCounterState {
            std::array<int, 9> values{};
            std::array<bool, 9> is_initialized{};
        };

        std::map<int, NumberingCounterState> counters_;
    };

    // ===================================================================
    // ĐỊNH NGHĨA STYLE
    // ===================================================================
    struct StyleDefinition {
        std::string style_id;
        std::string style_name;
        std::string style_type;
        std::string based_on;
        pugi::xml_node paragraph_properties_node;
        pugi::xml_node run_properties_node;
        pugi::xml_node table_properties_node;
        pugi::xml_node table_cell_properties_node;
    };

    class StylesDefinition {
    public:
        void load(const std::string& styles_xml_content, const std::string& theme_xml_content);
        const ThemeFonts& themeFonts() const;
        std::string resolveEffectiveParagraphStyleId(const std::string& requested_style_id) const;
        std::string resolveEffectiveTableStyleId(const std::string& requested_style_id) const;
        bool isCharacterStyleOrAncestorNamed(
            const std::string& style_id,
            const std::string& target_lowercase_name
        ) const;
        bool isParagraphStyleOrAncestorToc(const std::string& style_id) const;
        std::vector<StyleDefinition> collectTableStyleInheritanceChain(const std::string& requested_style_id) const;
        void resolveEffectiveNumberingProperties(
            const std::string& paragraph_style_id,
            int& out_numbering_id,
            int& out_level_index
        ) const;

        void applyParagraphStyleBase(CoreLogic::ParagraphFormat& format, const std::string& paragraph_style_id) const;
        void applyRunDefaults(CoreLogic::InputTextRun& run, const std::string& paragraph_style_id) const;
        void applyCharacterStyleBase(CoreLogic::InputTextRun& run, const std::string& character_style_id) const;

    private:
        std::vector<StyleDefinition> collectStyleChain(const std::string& style_id) const;

        pugi::xml_document styles_document_;
        ThemeFonts theme_fonts_;
        std::map<std::string, StyleDefinition> styles_;
        std::string default_paragraph_style_id_;
        std::string default_table_style_id_;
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
    std::string convertAsciiToLowercase(std::string input_text);

    std::string normalizePackageEntryPath(std::string raw_path);

    bool containsGlossaryDirectorySegment(const std::string& raw_path);

    std::string convertDiskPathToPackageRelative(
        const std::filesystem::path& package_root_directory,
        const std::filesystem::path& disk_path
    );

    std::filesystem::path resolveRelationshipTargetPath(
        const std::filesystem::path& package_root_directory,
        const std::filesystem::path& content_directory,
        const std::string& target_path
    );

    std::string read_text_file_from_context(
        const DocxPackageContext& package_context,
        const std::filesystem::path& file_path
    );

} // namespace internal
} // namespace DocumentReaders