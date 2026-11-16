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

#include "readers/d2p/DocxReader.h"
#include "readers/d2p/docx_internal.h"
#include "readers/d2p/docx_numbering.h"
#include "readers/d2p/docx_paragraphs.h"
#include "readers/d2p/docx_sections.h"
#include "readers/d2p/docx_styles.h"
#include "readers/d2p/docx_tables.h"

using namespace CoreLogic;

// ============================================================
// HÀM TIỆN ÍCH NỘI BỘ (static – không xuất hiện trong header)
// ============================================================
namespace {

static std::string readTextFile(const std::filesystem::path& file_path) {
    std::ifstream input_stream(file_path);
    if (!input_stream.is_open()) return "";
    std::stringstream buffer;
    buffer << input_stream.rdbuf();
    return buffer.str();
}

static std::filesystem::path findContentDirectory(const std::filesystem::path& package_root) {
    std::filesystem::path rels_path = package_root / "_rels" / ".rels";
    std::string rels_content = readTextFile(rels_path);
    if (rels_content.empty()) return {};

    pugi::xml_document doc;
    if (!doc.load_string(rels_content.c_str())) return {};

    pugi::xml_node relationships_node = doc.child("Relationships");
    for (pugi::xml_node rel_node = relationships_node.child("Relationship");
         rel_node; rel_node = rel_node.next_sibling("Relationship")) {
        std::string type = rel_node.attribute("Type").as_string();
        if (type.find("officeDocument") != std::string::npos) {
            std::string target = rel_node.attribute("Target").as_string();
            std::filesystem::path content_path = package_root / target;
            return content_path.parent_path(); // thư mục chứa document.xml
        }
    }
    return {}; // fallback
}

} // anonymous namespace

// ============================================================
// CÁC HÀM PUBLIC CỦA NAMESPACE DocumentReaders::internal
// (định nghĩa khớp với khai báo trong docx_internal.h)
// ============================================================
namespace DocumentReaders {
namespace internal {

std::map<std::string, std::string> parseRelationshipMap(const std::string& rels_xml_content) {
    std::map<std::string, std::string> relationship_map;
    if (rels_xml_content.empty()) return relationship_map;

    pugi::xml_document rels_doc;
    if (!rels_doc.load_string(rels_xml_content.c_str())) return relationship_map;

    pugi::xml_node relationships_node = rels_doc.child("Relationships");
    for (pugi::xml_node rel_node = relationships_node.child("Relationship");
         rel_node; rel_node = rel_node.next_sibling("Relationship")) {
        std::string rel_id = rel_node.attribute("Id").as_string();
        std::string target = rel_node.attribute("Target").as_string();
        if (!rel_id.empty() && !target.empty())
            relationship_map[rel_id] = target;
    }
    return relationship_map;
}

std::filesystem::path resolveRelationshipTargetPath(const std::filesystem::path& package_root_directory,
                                                    const std::filesystem::path& content_directory,
                                                    const std::string& target) {
    if (target.empty()) return {};
    std::filesystem::path normalized_target(target);
    if (target.rfind("/", 0) == 0)
        return (package_root_directory / target.substr(1)).lexically_normal();
    if (target.rfind("word/", 0) == 0 || target.rfind("word\\", 0) == 0)
        return (package_root_directory / normalized_target).lexically_normal();
    return (content_directory / normalized_target).lexically_normal();
}

std::string read_text_file_from_path(const std::filesystem::path& file_path) {
    return readTextFile(file_path);
}

} // namespace internal
} // namespace DocumentReaders

// ============================================================
// TIẾP TỤC NAMESPACE DocumentReaders
// (WordprocessingContext, DocxReader::Parse, v.v.)
// ============================================================
namespace DocumentReaders {

struct WordprocessingContext {
    std::filesystem::path package_root_directory;
    std::filesystem::path content_directory;  // thư mục chứa document.xml
    std::string document_xml_content;
    std::string document_relationships_xml_content;
    std::string numbering_xml_content;
    std::string styles_xml_content;
    std::string theme1_xml_content;

    explicit WordprocessingContext(const std::filesystem::path& extracted_docx_directory) {
        package_root_directory = extracted_docx_directory;
        content_directory = findContentDirectory(package_root_directory);
        if (content_directory.empty()) {
            // fallback: thư mục word (chuẩn cũ)
            content_directory = package_root_directory / "word";
        }
        document_xml_content = readTextFile(content_directory / "document.xml");
        document_relationships_xml_content = readTextFile(content_directory / "_rels" / "document.xml.rels");
        numbering_xml_content = readTextFile(content_directory / "numbering.xml");
        styles_xml_content = readTextFile(content_directory / "styles.xml");
        theme1_xml_content = readTextFile(content_directory / "theme" / "theme1.xml");
    }

    std::string readPart(const std::string& relative_part_path) const {
        return readTextFile(package_root_directory / relative_part_path);
    }

    std::string readContentPart(const std::string& part_file_name) const {
        return readTextFile(content_directory / part_file_name);
    }
};

// ============================================================
// DocxReader::Parse – tích hợp toàn bộ logic
// ============================================================
CoreLogic::DocumentDataInput DocxReader::Parse(const std::filesystem::path& extracted_docx_directory) {
    using namespace internal;

    DocumentDataInput output;

    WordprocessingContext context(extracted_docx_directory);
    if (context.document_xml_content.empty()) {
        std::cerr << "Khong tim thay hoac khong the doc document.xml trong: "
                  << extracted_docx_directory << "\n";
        return output;
    }

    NumberingDefinition numbering_definition;
    numbering_definition.load(context.numbering_xml_content);
    ListNumberingCounters list_counters;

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

    // Parse toàn bộ body bằng parseNodeIntoBlocks (hàm này ở trong internal)
    parseNodeIntoBlocks(body, output.document_blocks, numbering_definition, list_counters,
                        styles_definition, image_relationships,
                        context.package_root_directory, context.content_directory);

    // Xử lý section break ở cuối body
    pugi::xml_node body_section_properties = body.child("w:sectPr");
    if (body_section_properties) {
        InputSectionBreak section_break;
        parsePageSetup(body_section_properties, section_break.section_page_setup);
        parseSectionBreakReferences(body_section_properties, section_break);
        output.page_setup = section_break.section_page_setup;

        DocumentBlock section_break_block;
        section_break_block.block_element = section_break;
        output.document_blocks.push_back(section_break_block);
    }

    // Xử lý header/footer parts
    std::set<std::string> seen_header_footer_parts;
    for (const DocumentBlock& block : output.document_blocks) {
        if (std::holds_alternative<InputSectionBreak>(block.block_element)) {
            InputSectionBreak section_break = std::get<InputSectionBreak>(block.block_element);
            for (const HeaderFooterReference& header_reference : section_break.header_part_references) {
                if (header_reference.relationship_id.empty()) continue;
                std::string resolved_target = image_relationships.count(header_reference.relationship_id) > 0
                    ? image_relationships.at(header_reference.relationship_id)
                    : "";
                if (resolved_target.empty() || seen_header_footer_parts.count(resolved_target) > 0) continue;
                HeaderFooterPart part;
                part.part_name = resolved_target;
                part.reference_type = header_reference.reference_type;
                part.is_footer = false;
                parseHeaderFooterPart(context.package_root_directory, context.content_directory, resolved_target,
                                      numbering_definition, list_counters, styles_definition,
                                      image_relationships, part);
                if (!part.content.empty()) {
                    output.header_footer_parts.push_back(part);
                    seen_header_footer_parts.insert(resolved_target);
                }
            }
            for (const HeaderFooterReference& footer_reference : section_break.footer_part_references) {
                if (footer_reference.relationship_id.empty()) continue;
                std::string resolved_target = image_relationships.count(footer_reference.relationship_id) > 0
                    ? image_relationships.at(footer_reference.relationship_id)
                    : "";
                if (resolved_target.empty() || seen_header_footer_parts.count(resolved_target) > 0) continue;
                HeaderFooterPart part;
                part.part_name = resolved_target;
                part.reference_type = footer_reference.reference_type;
                part.is_footer = true;
                parseHeaderFooterPart(context.package_root_directory, context.content_directory, resolved_target,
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

} // namespace DocumentReaders
