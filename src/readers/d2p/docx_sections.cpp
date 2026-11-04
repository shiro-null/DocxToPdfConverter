#include "readers/d2p/docx_sections.h"
#include "readers/d2p/docx_internal.h"
#include "readers/d2p/docx_styles.h"
#include "readers/d2p/docx_numbering.h"
#include "readers/d2p/docx_paragraphs.h"
#include "readers/d2p/docx_tables.h"
#include "core/d2p/DiagnosticLog.h"
#include "core/d2p/DocumentData.h"
#include <algorithm>

namespace DocumentReaders {
namespace internal {

namespace {
    CoreLogic::HeaderFooterReference::ReferenceType parseHeaderFooterReferenceType(const std::string& type_value) {
        if (type_value == "first") return CoreLogic::HeaderFooterReference::ReferenceType::First;
        if (type_value == "even")  return CoreLogic::HeaderFooterReference::ReferenceType::Even;
        return CoreLogic::HeaderFooterReference::ReferenceType::Default;
    }

    std::string getLocalNameStr(const char* name) {
        if (!name) return "";
        std::string s(name);
        size_t pos = s.find(':');
        return (pos != std::string::npos) ? s.substr(pos + 1) : s;
    }
} // anonymous namespace

void parseSectionBreakReferences(pugi::xml_node section_properties_node, CoreLogic::InputSectionBreak& section_break) {
    if (!section_properties_node) return;

    for (pugi::xml_node child = section_properties_node.first_child(); child; child = child.next_sibling()) {
        std::string local_name = getLocalNameStr(child.name());

        if (local_name == "headerReference") {
            CoreLogic::HeaderFooterReference reference;
            std::string type_val = child.attribute("w:type").as_string();
            if (type_val.empty()) type_val = child.attribute("type").as_string();
            reference.reference_type = parseHeaderFooterReferenceType(type_val);
            
            std::string rel_id = "";
            for (pugi::xml_attribute attr : child.attributes()) {
                std::string attr_local = getLocalNameStr(attr.name());
                std::transform(attr_local.begin(), attr_local.end(), attr_local.begin(), ::tolower);
                if (attr_local == "id") {
                    rel_id = attr.value();
                    break;
                }
            }
            reference.relationship_id = rel_id;
            section_break.header_part_references.push_back(reference);
        }
        else if (local_name == "footerReference") {
            CoreLogic::HeaderFooterReference reference;
            std::string type_val = child.attribute("w:type").as_string();
            if (type_val.empty()) type_val = child.attribute("type").as_string();
            reference.reference_type = parseHeaderFooterReferenceType(type_val);
            
            std::string rel_id = "";
            for (pugi::xml_attribute attr : child.attributes()) {
                std::string attr_local = getLocalNameStr(attr.name());
                std::transform(attr_local.begin(), attr_local.end(), attr_local.begin(), ::tolower);
                if (attr_local == "id") {
                    rel_id = attr.value();
                    break;
                }
            }
            reference.relationship_id = rel_id;
            section_break.footer_part_references.push_back(reference);
        }
    }
}

void parsePageSetup(pugi::xml_node section_properties_node, CoreLogic::PageSetup& page_setup) {
    if (!section_properties_node) return;

    pugi::xml_node page_size_node = section_properties_node.child("w:pgSz");
    if (!page_size_node) {
        for (pugi::xml_node child = section_properties_node.first_child(); child; child = child.next_sibling()) {
            if (getLocalNameStr(child.name()) == "pgSz") { page_size_node = child; break; }
        }
    }
    if (page_size_node) {
        int width_twips = page_size_node.attribute("w:w").as_int();
        if (width_twips == 0) width_twips = page_size_node.attribute("w").as_int();
        int height_twips = page_size_node.attribute("w:h").as_int();
        if (height_twips == 0) height_twips = page_size_node.attribute("h").as_int();

        if (width_twips > 0) page_setup.page_width_in_points = width_twips / 20.0f;
        if (height_twips > 0) page_setup.page_height_in_points = height_twips / 20.0f;
        std::string orientation = page_size_node.attribute("w:orient").as_string();
        if (orientation.empty()) orientation = page_size_node.attribute("orient").as_string();
        if (orientation == "landscape") {
            page_setup.orientation = CoreLogic::PageSetup::PageOrientation::Landscape;
            if (page_setup.page_width_in_points < page_setup.page_height_in_points)
                std::swap(page_setup.page_width_in_points, page_setup.page_height_in_points);
        } else {
            page_setup.orientation = CoreLogic::PageSetup::PageOrientation::Portrait;
            if (page_setup.page_width_in_points > page_setup.page_height_in_points)
                std::swap(page_setup.page_width_in_points, page_setup.page_height_in_points);
        }
    }

    pugi::xml_node page_margins_node = section_properties_node.child("w:pgMar");
    if (!page_margins_node) {
        for (pugi::xml_node child = section_properties_node.first_child(); child; child = child.next_sibling()) {
            if (getLocalNameStr(child.name()) == "pgMar") { page_margins_node = child; break; }
        }
    }
    if (page_margins_node) {
        if (page_margins_node.attribute("w:top"))
            page_setup.margin_top_in_points = page_margins_node.attribute("w:top").as_int() / 20.0f;
        if (page_margins_node.attribute("w:right"))
            page_setup.margin_right_in_points = page_margins_node.attribute("w:right").as_int() / 20.0f;
        if (page_margins_node.attribute("w:bottom"))
            page_setup.margin_bottom_in_points = page_margins_node.attribute("w:bottom").as_int() / 20.0f;
        if (page_margins_node.attribute("w:left"))
            page_setup.margin_left_in_points = page_margins_node.attribute("w:left").as_int() / 20.0f;
        if (page_margins_node.attribute("w:gutter"))
            page_setup.gutter_in_points = page_margins_node.attribute("w:gutter").as_int() / 20.0f;
        if (page_margins_node.attribute("w:header"))
            page_setup.header_distance_in_points = page_margins_node.attribute("w:header").as_int() / 20.0f;
        if (page_margins_node.attribute("w:footer"))
            page_setup.footer_distance_in_points = page_margins_node.attribute("w:footer").as_int() / 20.0f;
    }

    pugi::xml_node columns_node = section_properties_node.child("w:cols");
    if (columns_node) {
        int columns_count = columns_node.attribute("w:num").as_int();
        if (columns_count > 0) page_setup.column_count = columns_count;
    }

    pugi::xml_node title_pg_node = section_properties_node.child("w:titlePg");
    if (!title_pg_node) {
        for (pugi::xml_node child = section_properties_node.first_child(); child; child = child.next_sibling()) {
            if (getLocalNameStr(child.name()) == "titlePg") { title_pg_node = child; break; }
        }
    }
    if (title_pg_node) {
        page_setup.different_first_page_header_footer = true;
    }
}

void parseNodeIntoBlocks(pugi::xml_node node,
                         std::vector<CoreLogic::DocumentBlock>& output_blocks,
                         const NumberingDefinition& numbering_definition,
                         ListNumberingCounters& list_counters,
                         const StylesDefinition& styles_definition,
                         const std::map<std::string, std::string>& image_relationships,
                         const DocxPackageContext& ctx,
                         CoreLogic::PageSetup& current_page_setup,
                         const std::string& region) {
    if (!node) return;

    for (pugi::xml_node child = node.first_child(); child; child = child.next_sibling()) {
        const std::string node_local = getLocalNameStr(child.name());

        if (node_local == "p") {
            CoreLogic::InputParagraph paragraph;
            std::string paragraph_style_id = "";
            
            pugi::xml_node style_node = child.child("w:pPr").child("w:pStyle");
            if (style_node) {
                paragraph_style_id = style_node.attribute("w:val").as_string();
            }

            styles_definition.applyParagraphStyleBase(paragraph.paragraph_format, paragraph_style_id);

            extractParagraphProperties(child, paragraph);
            applyParagraphNumbering(child, paragraph, numbering_definition, list_counters);

            CoreLogic::InputTextRun base_run;
            styles_definition.applyRunDefaults(base_run, paragraph_style_id);

            pugi::xml_node paragraph_properties_node = child.child("w:pPr");
            if (paragraph_properties_node) {
                if (paragraph_properties_node.child("w:numPr") || 
                    paragraph_properties_node.child("w:contextualSpacing") ||
                    (paragraph_properties_node.child("w:ind") && !paragraph_properties_node.child("w:spacing"))) {
                    paragraph.paragraph_format.contextual_spacing = true;
                }
            }

            ParagraphExtraction extraction;
            extractRunsRecursive(child, extraction, styles_definition, base_run,
                                 image_relationships, ctx, current_page_setup);
            paragraph.text_runs = std::move(extraction.text_runs);
            paragraph.paragraph_format.page_break_after = extraction.contains_page_break;

            if (paragraph.text_runs.empty()) {
                CoreLogic::InputTextRun empty_run = base_run;
                empty_run.text_content = "";
                paragraph.text_runs.push_back(empty_run);
            }

            CoreLogic::DocumentBlock block;
            block.block_element = paragraph;
            output_blocks.push_back(block);
            std::string paragraph_text;
            for (const CoreLogic::InputTextRun& run : paragraph.text_runs) {
                paragraph_text += run.text_content;
            }
            if (paragraph_text.size() > 240) {
                paragraph_text.resize(240);
            }
            const bool is_pre_text = region == "header" || region == "footer";
            const bool is_document_start = region == "body" && output_blocks.size() <= 3;
            CoreLogic::DiagnosticLog::append(
                "DocxReader",
                "event=block type=paragraph region=" + region
                    + (is_pre_text ? " role=pre_text" : "")
                    + (is_document_start ? " position=document_start" : "")
                    + " index=" + std::to_string(output_blocks.size() - 1)
                    + " runs=" + std::to_string(paragraph.text_runs.size())
                    + " list_item=" + std::to_string(paragraph.paragraph_format.is_list_item)
                    + " list_prefix=" + paragraph.paragraph_format.list_prefix_text
                    + " text=" + paragraph_text);

            for (const CoreLogic::InputImage& image : extraction.images) {
                CoreLogic::DocumentBlock image_block;
                image_block.block_element = image;
                output_blocks.push_back(image_block);
                CoreLogic::DiagnosticLog::append(
                    "DocxReader",
                    "event=block type=image region=" + region
                        + " index=" + std::to_string(output_blocks.size() - 1)
                        + " width=" + std::to_string(image.width_in_points)
                        + " height=" + std::to_string(image.height_in_points));
            }
            
            for (const CoreLogic::InputParagraph& floating_paragraph : extraction.floating_paragraphs) {
                CoreLogic::DocumentBlock float_block;
                float_block.block_element = floating_paragraph;
                output_blocks.push_back(float_block);

                std::string float_text;
                for (const auto& run : floating_paragraph.text_runs) float_text += run.text_content;

                CoreLogic::DiagnosticLog::append(
                    "DocxReader",
                    "event=block type=floating_paragraph region=" + region
                        + " index=" + std::to_string(output_blocks.size() - 1)
                        + " x=" + std::to_string(floating_paragraph.paragraph_format.offset_x_in_points)
                        + " y=" + std::to_string(floating_paragraph.paragraph_format.offset_y_in_points)
                        + " w=" + std::to_string(floating_paragraph.paragraph_format.width_in_points)
                        + " h=" + std::to_string(floating_paragraph.paragraph_format.height_in_points)
                        + " text=" + float_text);
            }

            pugi::xml_node pPr = child.child("w:pPr");
            pugi::xml_node sectPr = pPr ? pPr.child("w:sectPr") : pugi::xml_node{};
            if (!sectPr && pPr) {
                for (pugi::xml_node c = pPr.first_child(); c; c = c.next_sibling()) {
                    if (getLocalNameStr(c.name()) == "sectPr") { sectPr = c; break; }
                }
            }
            if (sectPr) {
                CoreLogic::InputSectionBreak section_break;
                parsePageSetup(sectPr, section_break.section_page_setup);
                parseSectionBreakReferences(sectPr, section_break);
                current_page_setup = section_break.section_page_setup;
                CoreLogic::DocumentBlock sb_block;
                sb_block.block_element = section_break;
                output_blocks.push_back(sb_block);
            }
        }
        else if (node_local == "tbl") {
            CoreLogic::InputTable table = parseTable(child, numbering_definition, list_counters,
                                                     styles_definition, image_relationships,
                                                     ctx, current_page_setup);
            CoreLogic::DocumentBlock block;
            block.block_element = table;
            output_blocks.push_back(block);
            CoreLogic::DiagnosticLog::append(
                "DocxReader",
                "event=block type=table region=" + region
                    + " index=" + std::to_string(output_blocks.size() - 1)
                    + " rows=" + std::to_string(table.table_rows.size()));
        }
        else if (node_local == "sdt") {
            pugi::xml_node sdt_content = child.child("w:sdtContent");
            if (!sdt_content) {
                for (pugi::xml_node c = child.first_child(); c; c = c.next_sibling()) {
                    if (getLocalNameStr(c.name()) == "sdtContent") { sdt_content = c; break; }
                }
            }
            if (sdt_content) {
                parseNodeIntoBlocks(sdt_content, output_blocks, numbering_definition,
                                    list_counters, styles_definition, image_relationships,
                                    ctx, current_page_setup, region);
            }
        }
        else if (node_local == "sectPr") {
            CoreLogic::InputSectionBreak section_break;
            parsePageSetup(child, section_break.section_page_setup);
            parseSectionBreakReferences(child, section_break);
            current_page_setup = section_break.section_page_setup;
            CoreLogic::DocumentBlock block;
            block.block_element = section_break;
            output_blocks.push_back(block);
        }
    }
}

void appendBlocksFromContentNode(pugi::xml_node content_node,
                                 std::vector<CoreLogic::DocumentBlock>& blocks,
                                 const NumberingDefinition& numbering_definition,
                                 ListNumberingCounters& list_counters,
                                 const StylesDefinition& styles_definition,
                                 const std::map<std::string, std::string>& image_relationships,
                                 const DocxPackageContext& ctx,
                                 CoreLogic::PageSetup& current_page_setup,
                                 const std::string& region) {
    if (!content_node) return;
    parseNodeIntoBlocks(content_node, blocks, numbering_definition, list_counters,
                        styles_definition, image_relationships,
                        ctx, current_page_setup, region);
}

void parseHeaderFooterPart(const DocxPackageContext& ctx,
                           const std::string& relationship_target,
                           const NumberingDefinition& numbering_definition,
                           ListNumberingCounters& list_counters,
                           const StylesDefinition& styles_definition,
                           const std::map<std::string, std::string>& image_relationships,
                           CoreLogic::HeaderFooterPart& header_footer_part,
                           CoreLogic::PageSetup& current_page_setup) {
    if (relationship_target.empty()) return;
    std::filesystem::path resolved_path = resolveRelationshipTargetPath(ctx.package_root_directory, ctx.content_directory, relationship_target);
    if (resolved_path.empty()) return;
    std::string part_xml_content = read_text_file_from_context(ctx, resolved_path);
    if (part_xml_content.empty()) return;

    pugi::xml_document part_document;
    if (!part_document.load_string(part_xml_content.c_str())) return;

    pugi::xml_node content_node = part_document.document_element();
    if (!content_node) content_node = part_document.child("w:hdr");
    if (!content_node) content_node = part_document.child("w:ftr");
    if (!content_node) {
        for (pugi::xml_node child = part_document.first_child(); child; child = child.next_sibling()) {
            std::string lname = getLocalNameStr(child.name());
            if (lname == "hdr" || lname == "ftr") { content_node = child; break; }
        }
    }
    if (!content_node) content_node = part_document.child("w:document").child("w:body");

    appendBlocksFromContentNode(content_node, header_footer_part.content, numbering_definition,
                                list_counters, styles_definition, image_relationships,
                                ctx, current_page_setup,
                                header_footer_part.is_footer ? "footer" : "header");
}

} // namespace internal
} // namespace DocumentReaders