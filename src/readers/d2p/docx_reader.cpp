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
#include <miniz.h>

#include "readers/d2p/DocxReader.h"
#include "readers/d2p/docx_internal.h"
#include "readers/d2p/docx_numbering.h"
#include "readers/d2p/docx_paragraphs.h"
#include "readers/d2p/docx_sections.h"
#include "readers/d2p/docx_styles.h"
#include "readers/d2p/docx_tables.h"

using namespace CoreLogic;

namespace DocumentReaders {
namespace internal {

std::map<std::string, std::string> parseRelationshipMap(const std::string& relationship_xml_content) {
    std::map<std::string, std::string> result_map;
    if (relationship_xml_content.empty()) return result_map;
    
    pugi::xml_document xml_document;
    if (!xml_document.load_string(relationship_xml_content.c_str())) return result_map;
    
    pugi::xml_node relationships_node = xml_document.child("Relationships");
    if (!relationships_node) {
        for (pugi::xml_node child = xml_document.first_child(); child; child = child.next_sibling()) {
            std::string name = child.name();
            if (name.find("Relationships") != std::string::npos || name.find("relationships") != std::string::npos) {
                relationships_node = child;
                break;
            }
        }
    }
    if (!relationships_node) relationships_node = xml_document.first_child();

    for (pugi::xml_node current_node = relationships_node.first_child(); current_node; current_node = current_node.next_sibling()) {
        std::string id = "";
        std::string target = "";
        for (pugi::xml_attribute attr : current_node.attributes()) {
            std::string attr_name = attr.name();
            size_t colon = attr_name.find(':');
            std::string local_attr = (colon != std::string::npos) ? attr_name.substr(colon + 1) : attr_name;
            if (local_attr == "Id" || local_attr == "id") id = attr.value();
            if (local_attr == "Target" || local_attr == "target") target = attr.value();
        }
        if (!id.empty() && !target.empty()) {
            result_map[id] = target;
        }
    }
    return result_map;
}

std::filesystem::path resolveRelationshipTargetPath(const std::filesystem::path& package_root_directory,
                                                    const std::filesystem::path& content_directory,
                                                    const std::string& target_path) {
    if (target_path.empty()) return {};
    std::filesystem::path normalized_target(target_path);
    if (target_path.rfind("/", 0) == 0) {
        return (package_root_directory / target_path.substr(1)).lexically_normal();
    }
    if (target_path.rfind("word/", 0) == 0 || target_path.rfind("word\\", 0) == 0) {
        return (package_root_directory / normalized_target).lexically_normal();
    }
    return (content_directory / normalized_target).lexically_normal();
}

static std::string findRelationshipTarget(const std::map<std::string, std::string>& rel_map, const std::string& rel_id) {
    if (rel_id.empty()) return "";
    auto it = rel_map.find(rel_id);
    if (it != rel_map.end()) return it->second;

    std::string lower_rel_id = rel_id;
    std::transform(lower_rel_id.begin(), lower_rel_id.end(), lower_rel_id.begin(), ::tolower);

    for (const auto& pair : rel_map) {
        std::string key = pair.first;
        std::transform(key.begin(), key.end(), key.begin(), ::tolower);
        if (key == lower_rel_id) return pair.second;
    }
    return "";
}

static std::string getRelsPathForPart(const std::string& part_path) {
    size_t last_slash = part_path.find_last_of("/\\");
    if (last_slash == std::string::npos) {
        return "_rels/" + part_path + ".rels";
    }
    return part_path.substr(0, last_slash) + "/_rels/" + part_path.substr(last_slash + 1) + ".rels";
}

static void collectAllSectionNodes(pugi::xml_node node, std::vector<pugi::xml_node>& sect_nodes) {
    if (!node) return;

    std::string name = node.name();
    size_t colon_pos = name.find(':');
    std::string local_name = (colon_pos != std::string::npos) ? name.substr(colon_pos + 1) : name;

    if (local_name == "sectPr") {
        sect_nodes.push_back(node);
        return;
    }

    for (pugi::xml_node child = node.first_child(); child; child = child.next_sibling()) {
        collectAllSectionNodes(child, sect_nodes);
    }
}

} // namespace internal

CoreLogic::DocumentDataInput DocxReader::Parse(const std::filesystem::path& docx_file_path) {
    using namespace internal;
    DocumentDataInput document_data_output;

    std::ifstream input_file_stream(docx_file_path, std::ios::binary | std::ios::ate);
    if (!input_file_stream.is_open()) {
        diagnostics.report(ReaderDiagnosticLevel::Error,
                           {"DocxReader", "open", docx_file_path.generic_string(), ""},
                           "Khong the mo file DOCX de doc vao RAM");
        return document_data_output;
    }
    std::streamsize file_size = input_file_stream.tellg();
    input_file_stream.seekg(0, std::ios::beg);
    
    std::vector<char> file_buffer(file_size);
    if (input_file_stream.read(file_buffer.data(), file_size).fail()) {
        diagnostics.report(ReaderDiagnosticLevel::Error,
                           {"DocxReader", "read", docx_file_path.generic_string(), ""},
                           "Khong the tai du lieu file DOCX vao RAM");
        return document_data_output;
    }

    mz_zip_archive zip_archive_data;
    memset(&zip_archive_data, 0, sizeof(zip_archive_data));
    if (!mz_zip_reader_init_mem(&zip_archive_data, file_buffer.data(), file_size, 0)) {
        diagnostics.report(ReaderDiagnosticLevel::Error,
                           {"DocxReader", "zip", docx_file_path.generic_string(), ""},
                           "Khoi tao bo giai nen ZIP tren RAM that bai");
        return document_data_output;
    }

    std::filesystem::path temp_image_directory = docx_file_path.parent_path() / "temp_media_docx";
    std::filesystem::create_directories(temp_image_directory);

    DocxPackageContext ctx;
    ctx.package_root_directory = temp_image_directory;
    ctx.content_directory = temp_image_directory / "word";

    mz_uint number_of_files = mz_zip_reader_get_num_files(&zip_archive_data);
    for (mz_uint file_index = 0; file_index < number_of_files; file_index++) {
        mz_zip_archive_file_stat file_stats;
        if (!mz_zip_reader_file_stat(&zip_archive_data, file_index, &file_stats)) continue;
        if (mz_zip_reader_is_file_a_directory(&zip_archive_data, file_index) != 0) continue;

        std::string internal_file_name = file_stats.m_filename;
        size_t uncompressed_data_size = 0;
        void* extracted_data_buffer = mz_zip_reader_extract_to_heap(&zip_archive_data, file_index, &uncompressed_data_size, 0);
        
        if (extracted_data_buffer != nullptr) {
            std::string lower_name = internal_file_name;
            std::transform(lower_name.begin(), lower_name.end(), lower_name.begin(), ::tolower);
            
            if (lower_name.find("media/") != std::string::npos) {
                std::filesystem::path image_output_path = temp_image_directory / std::filesystem::u8path(internal_file_name);
                std::filesystem::create_directories(image_output_path.parent_path());
                std::ofstream image_file_stream(image_output_path, std::ios::binary);
                if (image_file_stream.is_open()) {
                    image_file_stream.write(static_cast<const char*>(extracted_data_buffer), uncompressed_data_size);
                    image_file_stream.close();
                }
            } else {
                ctx.xml_cache[internal_file_name] = std::string(static_cast<const char*>(extracted_data_buffer), uncompressed_data_size);
            }
            mz_free(extracted_data_buffer);
        }
    }
    mz_zip_reader_end(&zip_archive_data);

// --- BẮT ĐẦU ĐOẠN NẠP FILE XML ---
    std::string document_xml  = ctx.findFile("word/document.xml");
    if (document_xml.empty()) document_xml = ctx.findFile("document.xml");
    
    // Nạp document.xml.rels (ưu tiên đường dẫn word/_rels trước)
    std::string document_rels = ctx.findFile("word/_rels/document.xml.rels");
    if (document_rels.empty()) document_rels = ctx.findFile("document.xml.rels");

    std::string numbering_xml = ctx.findFile("numbering.xml");
    std::string styles_xml    = ctx.findFile("styles.xml");
    std::string theme1_xml    = ctx.findFile("theme1.xml");
    std::string settings_xml  = ctx.findFile("settings.xml");

    if (document_xml.empty()) {
        diagnostics.report(ReaderDiagnosticLevel::Error,
                           {"DocxReader", "document_xml", docx_file_path.generic_string(), "word/document.xml"},
                           "Khong the doc duoc noi dung document.xml tu RAM");
        return document_data_output;
    }
    // --- KẾT THÚC ĐOẠN NẠP FILE XML ---

    if (document_xml.empty()) {
        diagnostics.report(ReaderDiagnosticLevel::Error,
                           {"DocxReader", "document_xml", docx_file_path.generic_string(), "word/document.xml"},
                           "Khong the doc duoc noi dung document.xml tu RAM");
        return document_data_output;
    }

    NumberingDefinition numbering_definition_object;
    numbering_definition_object.load(numbering_xml);
    ListNumberingCounters list_numbering_counters;

    StylesDefinition styles_definition_object;
    styles_definition_object.load(styles_xml, theme1_xml);

    std::map<std::string, std::string> image_relationships_map = parseRelationshipMap(document_rels);

    pugi::xml_document xml_document_object;
    const unsigned int xml_parse_flags = pugi::parse_default | pugi::parse_ws_pcdata;

    if (!xml_document_object.load_string(document_xml.c_str(), xml_parse_flags)) {
        diagnostics.report(ReaderDiagnosticLevel::Error,
                           {"DocxReader", "xml", docx_file_path.generic_string(), "word/document.xml"},
                           "Loi phan tich cau truc XML document.xml");
        return document_data_output;
    }

    pugi::xml_node document_body_node = xml_document_object.child("w:document").child("w:body");
    if (!document_body_node) {
        document_body_node = xml_document_object.child("document").child("body");
    }
    if (!document_body_node) {
        diagnostics.report(ReaderDiagnosticLevel::Warning,
                           {"DocxReader", "xml", docx_file_path.generic_string(), "word/document.xml"},
                           "Khong tim thay the <w:body>");
        return document_data_output;
    }

    std::vector<pugi::xml_node> all_sect_pr_nodes;
    collectAllSectionNodes(document_body_node, all_sect_pr_nodes);

    if (!all_sect_pr_nodes.empty()) {
        parsePageSetup(all_sect_pr_nodes.front(), document_data_output.page_setup);
    }

    CoreLogic::PageSetup active_page_setup = document_data_output.page_setup;

    parseNodeIntoBlocks(document_body_node, document_data_output.document_blocks, numbering_definition_object, list_numbering_counters,
                        styles_definition_object, image_relationships_map, ctx, active_page_setup);

    std::set<std::string> seen_header_footer_parts_set;

    for (pugi::xml_node sect_pr_node : all_sect_pr_nodes) {
        InputSectionBreak section_break_data;
        parsePageSetup(sect_pr_node, section_break_data.section_page_setup);
        parseSectionBreakReferences(sect_pr_node, section_break_data);

        for (const HeaderFooterReference& header_reference_data : section_break_data.header_part_references) {
            if (header_reference_data.relationship_id.empty()) continue;
            std::string resolved_target_path = findRelationshipTarget(image_relationships_map, header_reference_data.relationship_id);
            if (resolved_target_path.empty() || seen_header_footer_parts_set.count(resolved_target_path) > 0) continue;
            
            HeaderFooterPart header_part_data;
            header_part_data.part_name = resolved_target_path;
            header_part_data.reference_type = header_reference_data.reference_type;
            header_part_data.is_footer = false;

            std::string part_rels_path = getRelsPathForPart(resolved_target_path);
            std::string part_rels_content = ctx.findFile(part_rels_path);
            std::map<std::string, std::string> part_relationships_map = image_relationships_map;
            if (!part_rels_content.empty()) {
                std::map<std::string, std::string> specific_map = parseRelationshipMap(part_rels_content);
                for (const auto& pair : specific_map) {
                    part_relationships_map[pair.first] = pair.second;
                }
            }

            parseHeaderFooterPart(ctx, resolved_target_path, numbering_definition_object, list_numbering_counters,
                                  styles_definition_object, part_relationships_map, header_part_data, section_break_data.section_page_setup);
            if (!header_part_data.content.empty()) {
                document_data_output.header_footer_parts.push_back(header_part_data);
                seen_header_footer_parts_set.insert(resolved_target_path);
            }
        }

        for (const HeaderFooterReference& footer_reference_data : section_break_data.footer_part_references) {
            if (footer_reference_data.relationship_id.empty()) continue;
            std::string resolved_target_path = findRelationshipTarget(image_relationships_map, footer_reference_data.relationship_id);
            if (resolved_target_path.empty() || seen_header_footer_parts_set.count(resolved_target_path) > 0) continue;
            
            HeaderFooterPart footer_part_data;
            footer_part_data.part_name = resolved_target_path;
            footer_part_data.reference_type = footer_reference_data.reference_type;
            footer_part_data.is_footer = true;

            std::string part_rels_path = getRelsPathForPart(resolved_target_path);
            std::string part_rels_content = ctx.findFile(part_rels_path);
            std::map<std::string, std::string> part_relationships_map = image_relationships_map;
            if (!part_rels_content.empty()) {
                std::map<std::string, std::string> specific_map = parseRelationshipMap(part_rels_content);
                for (const auto& pair : specific_map) {
                    part_relationships_map[pair.first] = pair.second;
                }
            }

            parseHeaderFooterPart(ctx, resolved_target_path, numbering_definition_object, list_numbering_counters,
                                  styles_definition_object, part_relationships_map, footer_part_data, section_break_data.section_page_setup);
            if (!footer_part_data.content.empty()) {
                document_data_output.header_footer_parts.push_back(footer_part_data);
                seen_header_footer_parts_set.insert(resolved_target_path);
            }
        }
    }

    return document_data_output;
}

} // namespace DocumentReaders