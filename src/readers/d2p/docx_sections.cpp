#include <pugixml.hpp>
#include <string>
#include <vector>
#include <map>
#include <utility>
#include <filesystem>

#include "docx_internal.h"

using namespace CoreLogic;

namespace DocumentReaders {
namespace internal {

    namespace {

        CoreLogic::HeaderFooterReference::ReferenceType parseHeaderFooterReferenceType(const std::string& type_value) {
            if (type_value == "first") {
                return CoreLogic::HeaderFooterReference::ReferenceType::First;
            }
            if (type_value == "even") {
                return CoreLogic::HeaderFooterReference::ReferenceType::Even;
            }
            return CoreLogic::HeaderFooterReference::ReferenceType::Default;
        }

    } // Kết thúc không gian tên ẩn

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

} // namespace internal
} // namespace DocumentReaders
