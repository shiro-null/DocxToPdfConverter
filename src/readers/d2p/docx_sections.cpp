#include "readers/d2p/docx_sections.h"
#include "readers/d2p/docx_internal.h"
#include "readers/d2p/docx_numbering.h"
#include "readers/d2p/docx_paragraphs.h"
#include "readers/d2p/docx_styles.h"
#include "readers/d2p/docx_tables.h"
#include "core/d2p/DocumentData.h"
#include "core/d2p/LayoutLogger.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <string>
#include <utility>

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

    std::string getLocalNameString(const char* qualified_name) {
        if (qualified_name == nullptr) {
            return "";
        }
        const std::string full_name(qualified_name);
        const std::size_t colon_position = full_name.find(':');
        return (colon_position != std::string::npos) ? full_name.substr(colon_position + 1) : full_name;
    }

    std::string toLowercaseAscii(std::string input_text) {
        std::transform(
            input_text.begin(),
            input_text.end(),
            input_text.begin(),
            [](unsigned char character) {
                return static_cast<char>(std::tolower(character));
            }
        );
        return input_text;
    }

    bool isSectionFlagEnabled(pugi::xml_node flag_node) {
        if (!flag_node) {
            return false;
        }
        pugi::xml_attribute value_attribute = flag_node.attribute("w:val");
        if (!value_attribute) {
            value_attribute = flag_node.attribute("val");
        }
        if (!value_attribute) {
            return true;
        }
        const std::string lowercase_value = toLowercaseAscii(value_attribute.as_string());
        return !(lowercase_value == "0" || lowercase_value == "false" || lowercase_value == "off");
    }

} // namespace

void parseSectionBreakReferences(
    pugi::xml_node section_properties_node,
    CoreLogic::InputSectionBreak& section_break
) {
    if (!section_properties_node) {
        return;
    }

    for (pugi::xml_node child_node = section_properties_node.first_child();
         child_node;
         child_node = child_node.next_sibling()) {
        const std::string local_name = getLocalNameString(child_node.name());

        if (local_name == "headerReference" || local_name == "footerReference") {
            CoreLogic::HeaderFooterReference reference;
            std::string type_value = child_node.attribute("w:type").as_string();
            if (type_value.empty()) {
                type_value = child_node.attribute("type").as_string();
            }
            reference.reference_type = parseHeaderFooterReferenceType(type_value);

            std::string relationship_id;
            for (pugi::xml_attribute attribute : child_node.attributes()) {
                const std::string attribute_local_name = toLowercaseAscii(getLocalNameString(attribute.name()));
                if (attribute_local_name == "id") {
                    relationship_id = attribute.value();
                    break;
                }
            }
            reference.relationship_id = relationship_id;

            if (local_name == "headerReference") {
                section_break.header_part_references.push_back(std::move(reference));
            } else {
                section_break.footer_part_references.push_back(std::move(reference));
            }
        }
    }
}

void parsePageSetup(pugi::xml_node section_properties_node, CoreLogic::PageSetup& page_setup) {
    if (!section_properties_node) {
        return;
    }

    pugi::xml_node page_size_node = section_properties_node.child("w:pgSz");
    if (!page_size_node) {
        for (pugi::xml_node child_node = section_properties_node.first_child();
             child_node;
             child_node = child_node.next_sibling()) {
            if (getLocalNameString(child_node.name()) == "pgSz") {
                page_size_node = child_node;
                break;
            }
        }
    }
    if (page_size_node) {
        int width_twips = page_size_node.attribute("w:w").as_int();
        if (width_twips == 0) {
            width_twips = page_size_node.attribute("w").as_int();
        }
        int height_twips = page_size_node.attribute("w:h").as_int();
        if (height_twips == 0) {
            height_twips = page_size_node.attribute("h").as_int();
        }

        if (width_twips > 0) {
            page_setup.page_width_in_points = width_twips / 20.0f;
        }
        if (height_twips > 0) {
            page_setup.page_height_in_points = height_twips / 20.0f;
        }

        std::string orientation = page_size_node.attribute("w:orient").as_string();
        if (orientation.empty()) {
            orientation = page_size_node.attribute("orient").as_string();
        }
        if (orientation == "landscape") {
            page_setup.orientation = CoreLogic::PageSetup::PageOrientation::Landscape;
            if (page_setup.page_width_in_points < page_setup.page_height_in_points) {
                std::swap(page_setup.page_width_in_points, page_setup.page_height_in_points);
            }
        } else {
            page_setup.orientation = CoreLogic::PageSetup::PageOrientation::Portrait;
            if (page_setup.page_width_in_points > page_setup.page_height_in_points) {
                std::swap(page_setup.page_width_in_points, page_setup.page_height_in_points);
            }
        }
    }

    pugi::xml_node page_margins_node = section_properties_node.child("w:pgMar");
    if (!page_margins_node) {
        for (pugi::xml_node child_node = section_properties_node.first_child();
             child_node;
             child_node = child_node.next_sibling()) {
            if (getLocalNameString(child_node.name()) == "pgMar") {
                page_margins_node = child_node;
                break;
            }
        }
    }
    if (page_margins_node) {
        if (page_margins_node.attribute("w:top")) {
            page_setup.margin_top_in_points = page_margins_node.attribute("w:top").as_int() / 20.0f;
        }
        if (page_margins_node.attribute("w:right")) {
            page_setup.margin_right_in_points = page_margins_node.attribute("w:right").as_int() / 20.0f;
        }
        if (page_margins_node.attribute("w:bottom")) {
            page_setup.margin_bottom_in_points = page_margins_node.attribute("w:bottom").as_int() / 20.0f;
        }
        if (page_margins_node.attribute("w:left")) {
            page_setup.margin_left_in_points = page_margins_node.attribute("w:left").as_int() / 20.0f;
        }
        if (page_margins_node.attribute("w:gutter")) {
            page_setup.gutter_in_points = page_margins_node.attribute("w:gutter").as_int() / 20.0f;
        }
        if (page_margins_node.attribute("w:header")) {
            page_setup.header_distance_in_points = page_margins_node.attribute("w:header").as_int() / 20.0f;
        }
        if (page_margins_node.attribute("w:footer")) {
            page_setup.footer_distance_in_points = page_margins_node.attribute("w:footer").as_int() / 20.0f;
        }
    }

    pugi::xml_node columns_node = section_properties_node.child("w:cols");
    if (columns_node) {
        const int columns_count = columns_node.attribute("w:num").as_int();
        if (columns_count > 0) {
            page_setup.column_count = columns_count;
        }
    }

    pugi::xml_node title_page_node = section_properties_node.child("w:titlePg");
    if (!title_page_node) {
        for (pugi::xml_node child_node = section_properties_node.first_child();
             child_node;
             child_node = child_node.next_sibling()) {
            if (getLocalNameString(child_node.name()) == "titlePg") {
                title_page_node = child_node;
                break;
            }
        }
    }
    if (title_page_node && isSectionFlagEnabled(title_page_node)) {
        page_setup.extension_attributes["different_first_page_header_footer"] = true;
    }
}

void parseNodeIntoBlocks(
    pugi::xml_node node,
    std::vector<CoreLogic::DocumentBlock>& output_blocks,
    const NumberingDefinition& numbering_definition,
    ListNumberingCounters& list_counters,
    const StylesDefinition& styles_definition,
    const std::map<std::string, std::string>& image_relationships,
    const DocxPackageContext& package_context,
    CoreLogic::PageSetup& current_page_setup,
    const std::string& region
) {
    if (!node) {
        return;
    }

    CoreLogic::LayoutLogger& global_logger = CoreLogic::LayoutLogger::get_global_logger_instance();

    for (pugi::xml_node child_node = node.first_child();
         child_node;
         child_node = child_node.next_sibling()) {
        const std::string node_local_name = getLocalNameString(child_node.name());

        if (node_local_name == "p") {
            CoreLogic::InputParagraph paragraph;
            std::string paragraph_style_id;

            pugi::xml_node paragraph_properties_node = child_node.child("w:pPr");
            if (paragraph_properties_node) {
                pugi::xml_node style_node = paragraph_properties_node.child("w:pStyle");
                if (style_node) {
                    paragraph_style_id = style_node.attribute("w:val").as_string();
                }
            }

            styles_definition.applyParagraphStyleBase(paragraph.paragraph_format, paragraph_style_id);
            paragraph.paragraph_format.style_identifier =
                styles_definition.resolveEffectiveParagraphStyleId(paragraph_style_id);
            paragraph.paragraph_format.default_tab_stop_interval_in_points =
                package_context.default_tab_stop_in_points;

            extractParagraphProperties(child_node, paragraph);
            applyParagraphNumbering(
                child_node,
                paragraph,
                numbering_definition,
                list_counters,
                &styles_definition,
                paragraph_style_id
            );

            CoreLogic::InputTextRun base_run;
            styles_definition.applyRunDefaults(base_run, paragraph_style_id);

            ParagraphExtraction extraction;
            extractRunsRecursive(
                child_node,
                extraction,
                styles_definition,
                base_run,
                image_relationships,
                package_context,
                current_page_setup
            );
            paragraph.text_runs = std::move(extraction.text_runs);
            paragraph.paragraph_format.page_break_after = extraction.contains_page_break;

            if (paragraph.text_runs.empty()) {
                CoreLogic::InputTextRun empty_run = base_run;
                empty_run.text_content = "";
                paragraph.text_runs.push_back(std::move(empty_run));
            }

            std::string paragraph_preview_text;
            for (const CoreLogic::InputTextRun& text_run : paragraph.text_runs) {
                paragraph_preview_text += text_run.text_content;
            }
            if (paragraph_preview_text.size() > 240) {
                paragraph_preview_text.resize(240);
            }

            const bool has_page_break_before = paragraph.paragraph_format.page_break_before;
            bool transferred_page_break_to_first_floating = false;

            for (CoreLogic::InputParagraph& floating_paragraph : extraction.floating_paragraphs) {
                if (has_page_break_before && !transferred_page_break_to_first_floating) {
                    floating_paragraph.paragraph_format.page_break_before = true;
                    transferred_page_break_to_first_floating = true;
                }

                std::string floating_preview_text;
                for (const CoreLogic::InputTextRun& text_run : floating_paragraph.text_runs) {
                    floating_preview_text += text_run.text_content;
                }
                CoreLogic::DocumentBlock floating_block;
                floating_block.block_element = std::move(floating_paragraph);
                output_blocks.push_back(std::move(floating_block));

                global_logger.log_debug(
                    "DocxReader",
                    "event=block type=floating_paragraph region=" + region
                        + " index=" + std::to_string(output_blocks.size() - 1)
                        + " text=" + floating_preview_text
                );
            }

            for (const CoreLogic::InputImage& extracted_image : extraction.images) {
                if (!extracted_image.is_floating) {
                    continue;
                }
                CoreLogic::DocumentBlock image_block;
                image_block.block_element = extracted_image;
                output_blocks.push_back(std::move(image_block));
                global_logger.log_debug(
                    "DocxReader",
                    "event=block type=floating_image region=" + region
                        + " index=" + std::to_string(output_blocks.size() - 1)
                        + " width=" + std::to_string(extracted_image.width_in_points)
                        + " height=" + std::to_string(extracted_image.height_in_points)
                );
            }

            if (transferred_page_break_to_first_floating) {
                paragraph.paragraph_format.page_break_before = false;
            }

            CoreLogic::DocumentBlock paragraph_block;
            paragraph_block.block_element = std::move(paragraph);
            output_blocks.push_back(std::move(paragraph_block));

            global_logger.log_debug(
                "DocxReader",
                "event=block type=paragraph region=" + region
                    + " index=" + std::to_string(output_blocks.size() - 1)
                    + " text=" + paragraph_preview_text
            );

            for (const CoreLogic::InputImage& extracted_image : extraction.images) {
                if (extracted_image.is_floating) {
                    continue;
                }
                CoreLogic::DocumentBlock image_block;
                image_block.block_element = extracted_image;
                output_blocks.push_back(std::move(image_block));
                global_logger.log_debug(
                    "DocxReader",
                    "event=block type=image region=" + region
                        + " index=" + std::to_string(output_blocks.size() - 1)
                        + " width=" + std::to_string(extracted_image.width_in_points)
                        + " height=" + std::to_string(extracted_image.height_in_points)
                );
            }

            pugi::xml_node section_properties_node =
                paragraph_properties_node ? paragraph_properties_node.child("w:sectPr") : pugi::xml_node{};
            if (!section_properties_node && paragraph_properties_node) {
                for (pugi::xml_node property_child = paragraph_properties_node.first_child();
                     property_child;
                     property_child = property_child.next_sibling()) {
                    if (getLocalNameString(property_child.name()) == "sectPr") {
                        section_properties_node = property_child;
                        break;
                    }
                }
            }
            if (section_properties_node) {
                CoreLogic::InputSectionBreak section_break;
                parsePageSetup(section_properties_node, section_break.section_page_setup);
                parseSectionBreakReferences(section_properties_node, section_break);
                current_page_setup = section_break.section_page_setup;

                CoreLogic::DocumentBlock section_break_block;
                section_break_block.block_element = std::move(section_break);
                output_blocks.push_back(std::move(section_break_block));
            }
        } else if (node_local_name == "tbl") {
            CoreLogic::InputTable table = parseTable(
                child_node,
                numbering_definition,
                list_counters,
                styles_definition,
                image_relationships,
                package_context,
                current_page_setup
            );
            const std::size_t row_count = table.table_rows.size();
            CoreLogic::DocumentBlock table_block;
            table_block.block_element = std::move(table);
            output_blocks.push_back(std::move(table_block));

            global_logger.log_debug(
                "DocxReader",
                "event=block type=table region=" + region
                    + " index=" + std::to_string(output_blocks.size() - 1)
                    + " rows=" + std::to_string(row_count)
            );
        } else if (node_local_name == "sdt") {
            pugi::xml_node structured_content_node = child_node.child("w:sdtContent");
            if (!structured_content_node) {
                for (pugi::xml_node nested_child = child_node.first_child();
                     nested_child;
                     nested_child = nested_child.next_sibling()) {
                    if (getLocalNameString(nested_child.name()) == "sdtContent") {
                        structured_content_node = nested_child;
                        break;
                    }
                }
            }
            if (structured_content_node) {
                parseNodeIntoBlocks(
                    structured_content_node,
                    output_blocks,
                    numbering_definition,
                    list_counters,
                    styles_definition,
                    image_relationships,
                    package_context,
                    current_page_setup,
                    region
                );
            }
        } else if (node_local_name == "sectPr") {
            CoreLogic::InputSectionBreak section_break;
            parsePageSetup(child_node, section_break.section_page_setup);
            parseSectionBreakReferences(child_node, section_break);
            current_page_setup = section_break.section_page_setup;

            CoreLogic::DocumentBlock section_break_block;
            section_break_block.block_element = std::move(section_break);
            output_blocks.push_back(std::move(section_break_block));
        }
    }
}

void appendBlocksFromContentNode(
    pugi::xml_node content_node,
    std::vector<CoreLogic::DocumentBlock>& blocks,
    const NumberingDefinition& numbering_definition,
    ListNumberingCounters& list_counters,
    const StylesDefinition& styles_definition,
    const std::map<std::string, std::string>& image_relationships,
    const DocxPackageContext& package_context,
    CoreLogic::PageSetup& current_page_setup,
    const std::string& region
) {
    if (!content_node) {
        return;
    }
    parseNodeIntoBlocks(
        content_node,
        blocks,
        numbering_definition,
        list_counters,
        styles_definition,
        image_relationships,
        package_context,
        current_page_setup,
        region
    );
}

void parseHeaderFooterPart(
    const DocxPackageContext& package_context,
    const std::string& relationship_target,
    const NumberingDefinition& numbering_definition,
    ListNumberingCounters& list_counters,
    const StylesDefinition& styles_definition,
    const std::map<std::string, std::string>& image_relationships,
    CoreLogic::HeaderFooterPart& header_footer_part,
    CoreLogic::PageSetup& current_page_setup
) {
    if (relationship_target.empty()) {
        return;
    }
    const std::filesystem::path resolved_path = resolveRelationshipTargetPath(
        package_context.package_root_directory,
        package_context.content_directory,
        relationship_target
    );
    if (resolved_path.empty()) {
        return;
    }
    const std::string part_xml_content = read_text_file_from_context(package_context, resolved_path);
    if (part_xml_content.empty()) {
        return;
    }

    pugi::xml_document part_document;
    const unsigned int xml_parse_flags = pugi::parse_default | pugi::parse_ws_pcdata;
    if (!part_document.load_string(part_xml_content.c_str(), xml_parse_flags)) {
        return;
    }

    pugi::xml_node content_node = part_document.document_element();
    if (!content_node) {
        content_node = part_document.child("w:hdr");
    }
    if (!content_node) {
        content_node = part_document.child("w:ftr");
    }
    if (!content_node) {
        for (pugi::xml_node child_node = part_document.first_child();
             child_node;
             child_node = child_node.next_sibling()) {
            const std::string local_name = getLocalNameString(child_node.name());
            if (local_name == "hdr" || local_name == "ftr") {
                content_node = child_node;
                break;
            }
        }
    }
    if (!content_node) {
        content_node = part_document.child("w:document").child("w:body");
    }

    appendBlocksFromContentNode(
        content_node,
        header_footer_part.content,
        numbering_definition,
        list_counters,
        styles_definition,
        image_relationships,
        package_context,
        current_page_setup,
        header_footer_part.is_footer ? "footer" : "header"
    );
}

} // namespace internal
} // namespace DocumentReaders