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
        std::string num_fmt = "decimal";
        std::string lvl_text = "%1.";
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
        const NumberingLevel* getLevel(int num_id, int ilvl) const;

    private:
        std::map<int, int> num_id_to_abstract_;
        std::map<int, std::array<NumberingLevel, 9>> abstract_levels_;
    };

    // ===================================================================
    // BỘ ĐẾM SỐ THỨ TỰ DANH SÁCH
    // ===================================================================
    class ListNumberingCounters {
    public:
        int get(int num_id, int ilvl) const;
        void advance(int num_id, int ilvl, int start_value);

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
        pugi::xml_node pPr_node;
        pugi::xml_node rPr_node;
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

        pugi::xml_document styles_doc_;
        ThemeFonts theme_fonts_;
        std::map<std::string, StyleDefinition> styles_;
        pugi::xml_node doc_defaults_rpr_node_;
        pugi::xml_node doc_defaults_ppr_node_;
    };

    // ===================================================================
    // KẾT QUẢ TRÍCH XUẤT ĐOẠN VĂN
    // ===================================================================
    struct ParagraphExtraction {
        std::vector<CoreLogic::InputTextRun> text_runs;
        std::vector<CoreLogic::InputImage> images;
        bool contains_page_break = false;
    };

    // ===================================================================
    // KHAI BÁO CÁC HÀM PHÂN TÍCH DÙNG CHUNG
    // ===================================================================
    void extractParagraphProperties(pugi::xml_node p_node, CoreLogic::InputParagraph& para);

    void applyParagraphNumbering(pugi::xml_node p_node, CoreLogic::InputParagraph& para,
                                 const NumberingDefinition& definition,
                                 ListNumberingCounters& counters);

    void parseRunProperties(pugi::xml_node rPr, CoreLogic::InputTextRun& run, const ThemeFonts& theme);

    void parseParagraphPropertiesInto(pugi::xml_node pPr, CoreLogic::ParagraphFormat& format);

    void extractRunsRecursive(pugi::xml_node node, ParagraphExtraction& extraction,
                              const StylesDefinition& styles_definition,
                              const CoreLogic::InputTextRun& style_base_run,
                              const std::map<std::string, std::string>& image_relationships,
                              const std::filesystem::path& package_root_directory,
                              const std::filesystem::path& word_directory);

    CoreLogic::InputTable parseTable(pugi::xml_node tbl_node,
                                     const NumberingDefinition& numbering_definition,
                                     ListNumberingCounters& list_counters,
                                     const StylesDefinition& styles_definition,
                                     const std::map<std::string, std::string>& image_relationships,
                                     const std::filesystem::path& package_root_directory,
                                     const std::filesystem::path& word_directory);

    void parseCellContent(pugi::xml_node tc_node, std::vector<CoreLogic::DocumentBlock>& cell_contents,
                          const NumberingDefinition& numbering_definition,
                          ListNumberingCounters& list_counters,
                          const StylesDefinition& styles_definition,
                          const std::map<std::string, std::string>& image_relationships,
                          const std::filesystem::path& package_root_directory,
                          const std::filesystem::path& word_directory);

    void parsePageSetup(pugi::xml_node sect_pr_node, CoreLogic::PageSetup& page_setup);

    void parseSectionBreakReferences(pugi::xml_node sect_pr_node, CoreLogic::InputSectionBreak& section_break);

    void parseHeaderFooterPart(const std::filesystem::path& package_root_directory,
                               const std::filesystem::path& word_directory,
                               const std::string& relationship_target,
                               const NumberingDefinition& numbering_definition,
                               ListNumberingCounters& list_counters,
                               const StylesDefinition& styles_definition,
                               const std::map<std::string, std::string>& image_relationships,
                               CoreLogic::HeaderFooterPart& header_footer_part);

    void appendBlocksFromContentNode(pugi::xml_node content_node,
                                     std::vector<CoreLogic::DocumentBlock>& blocks,
                                     const NumberingDefinition& numbering_definition,
                                     ListNumberingCounters& list_counters,
                                     const StylesDefinition& styles_definition,
                                     const std::map<std::string, std::string>& image_relationships,
                                     const std::filesystem::path& package_root_directory,
                                     const std::filesystem::path& word_directory);

    std::map<std::string, std::string> parseRelationshipMap(const std::string& rels_xml_content);

    std::filesystem::path resolveRelationshipTargetPath(const std::filesystem::path& package_root_directory,
                                                        const std::filesystem::path& word_directory,
                                                        const std::string& target);

    std::string read_text_file_from_path(const std::filesystem::path& file_path);

} // namespace internal
} // namespace DocumentReaders