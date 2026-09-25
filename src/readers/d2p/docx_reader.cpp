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

// Memory cache for unzipped XML parts (shared across translation units)
std::map<std::string, std::string> in_memory_xml_cache;

std::string read_text_file_from_path(const std::filesystem::path& file_path) {
    std::string search_path = file_path.generic_string();
    std::transform(search_path.begin(), search_path.end(), search_path.begin(), ::tolower);
    for (auto& c : search_path) if (c == '\\') c = '/';

    std::string target_filename = file_path.filename().generic_string();
    std::transform(target_filename.begin(), target_filename.end(), target_filename.begin(), ::tolower);

    for (const auto& cache_pair : in_memory_xml_cache) {
        std::string cached_path = cache_pair.first;
        std::transform(cached_path.begin(), cached_path.end(), cached_path.begin(), ::tolower);
        for (auto& c : cached_path) if (c == '\\') c = '/';

        if (search_path.length() >= cached_path.length() && 
            search_path.compare(search_path.length() - cached_path.length(), cached_path.length(), cached_path) == 0) {
            return cache_pair.second;
        }
        if (cached_path.length() >= search_path.length() &&
            cached_path.compare(cached_path.length() - search_path.length(), search_path.length(), search_path) == 0) {
            return cache_pair.second;
        }
    }

    if (!target_filename.empty()) {
        for (const auto& cache_pair : in_memory_xml_cache) {
            std::string cached_path = cache_pair.first;
            std::transform(cached_path.begin(), cached_path.end(), cached_path.begin(), ::tolower);
            for (auto& c : cached_path) if (c == '\\') c = '/';

            std::filesystem::path p(cached_path);
            std::string cached_filename = p.filename().generic_string();
            std::transform(cached_filename.begin(), cached_filename.end(), cached_filename.begin(), ::tolower);

            if (cached_filename == target_filename) {
                return cache_pair.second;
            }
        }
    }
    return "";
}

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

struct WordprocessingContext {
    std::filesystem::path package_root_directory;
    std::filesystem::path content_directory;
    std::string document_xml_content;
    std::string document_relationships_xml_content;
    std::string numbering_xml_content;
    std::string styles_xml_content;
    std::string theme1_xml_content;
};

} // namespace internal

CoreLogic::DocumentDataInput DocxReader::Parse(const std::filesystem::path& docx_file_path) {
    using namespace internal;
    DocumentDataInput document_data_output;
    in_memory_xml_cache.clear();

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
                in_memory_xml_cache[internal_file_name] = std::string(static_cast<const char*>(extracted_data_buffer), uncompressed_data_size);
            }
            mz_free(extracted_data_buffer);
        }
    }
    mz_zip_reader_end(&zip_archive_data);

    auto find_file_in_ram = [&](std::string target_name) -> std::string {
        std::transform(target_name.begin(), target_name.end(), target_name.begin(), ::tolower);
        for (auto& character : target_name) if (character == '\\') character = '/';

        for (const auto& cache_pair : in_memory_xml_cache) {
            std::string cached_path = cache_pair.first;
            std::transform(cached_path.begin(), cached_path.end(), cached_path.begin(), ::tolower);
            for (auto& character : cached_path) if (character == '\\') character = '/';

            if (cached_path.length() >= target_name.length() &&
                cached_path.compare(cached_path.length() - target_name.length(), target_name.length(), target_name) == 0) {
                return cache_pair.second;
            }
        }
        return "";
    };

    WordprocessingContext word_processing_context;
    word_processing_context.package_root_directory = temp_image_directory;
    word_processing_context.content_directory = temp_image_directory / "word";
    
    word_processing_context.document_xml_content = find_file_in_ram("word/document.xml");
    if (word_processing_context.document_xml_content.empty()) {
        word_processing_context.document_xml_content = find_file_in_ram("document.xml");
    }
    
    word_processing_context.document_relationships_xml_content = find_file_in_ram("document.xml.rels");
    word_processing_context.numbering_xml_content = find_file_in_ram("numbering.xml");
    word_processing_context.styles_xml_content = find_file_in_ram("styles.xml");
    word_processing_context.theme1_xml_content = find_file_in_ram("theme1.xml");

    if (word_processing_context.document_xml_content.empty()) {
        diagnostics.report(ReaderDiagnosticLevel::Error,
                           {"DocxReader", "document_xml", docx_file_path.generic_string(), "word/document.xml"},
                           "Khong the doc duoc noi dung document.xml tu RAM");
        return document_data_output;
    }

    NumberingDefinition numbering_definition_object;
    numbering_definition_object.load(word_processing_context.numbering_xml_content);
    ListNumberingCounters list_numbering_counters;

    StylesDefinition styles_definition_object;
    styles_definition_object.load(word_processing_context.styles_xml_content, word_processing_context.theme1_xml_content);

    std::map<std::string, std::string> image_relationships_map = parseRelationshipMap(word_processing_context.document_relationships_xml_content);

    pugi::xml_document xml_document_object;
    const unsigned int xml_parse_flags = pugi::parse_default | pugi::parse_ws_pcdata;

    if (!xml_document_object.load_string(word_processing_context.document_xml_content.c_str(), xml_parse_flags)) {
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

    parseNodeIntoBlocks(document_body_node, document_data_output.document_blocks, numbering_definition_object, list_numbering_counters,
                        styles_definition_object, image_relationships_map,
                        word_processing_context.package_root_directory, word_processing_context.content_directory);

    std::vector<pugi::xml_node> all_sect_pr_nodes;
    collectAllSectionNodes(document_body_node, all_sect_pr_nodes);

    std::set<std::string> seen_header_footer_parts_set;

    for (pugi::xml_node sect_pr_node : all_sect_pr_nodes) {
        InputSectionBreak section_break_data;
        parsePageSetup(sect_pr_node, section_break_data.section_page_setup);
        parseSectionBreakReferences(sect_pr_node, section_break_data);
        if (section_break_data.section_page_setup.page_width_in_points > 0) {
            document_data_output.page_setup = section_break_data.section_page_setup;
        }

        for (const HeaderFooterReference& header_reference_data : section_break_data.header_part_references) {
            if (header_reference_data.relationship_id.empty()) continue;
            std::string resolved_target_path = findRelationshipTarget(image_relationships_map, header_reference_data.relationship_id);
            if (resolved_target_path.empty() || seen_header_footer_parts_set.count(resolved_target_path) > 0) continue;
            
            HeaderFooterPart header_part_data;
            header_part_data.part_name = resolved_target_path;
            header_part_data.reference_type = header_reference_data.reference_type;
            header_part_data.is_footer = false;
            parseHeaderFooterPart(word_processing_context.package_root_directory, word_processing_context.content_directory, resolved_target_path,
                                  numbering_definition_object, list_numbering_counters, styles_definition_object,
                                  image_relationships_map, header_part_data);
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
            parseHeaderFooterPart(word_processing_context.package_root_directory, word_processing_context.content_directory, resolved_target_path,
                                  numbering_definition_object, list_numbering_counters, styles_definition_object,
                                  image_relationships_map, footer_part_data);
            if (!footer_part_data.content.empty()) {
                document_data_output.header_footer_parts.push_back(footer_part_data);
                seen_header_footer_parts_set.insert(resolved_target_path);
            }
        }
    }

    // Fallback: If no headers were discovered via section breaks, scan memory cache directly
    bool has_header_part = false;
    for (const auto& part : document_data_output.header_footer_parts) {
        if (!part.is_footer) { has_header_part = true; break; }
    }
    if (!has_header_part) {
        for (const auto& cache_pair : in_memory_xml_cache) {
            std::string key = cache_pair.first;
            std::transform(key.begin(), key.end(), key.begin(), ::tolower);
            if (key.find("header") != std::string::npos && key.find(".xml") != std::string::npos && key.find(".rels") == std::string::npos) {
                HeaderFooterPart fallback_header;
                fallback_header.part_name = cache_pair.first;
                fallback_header.reference_type = CoreLogic::HeaderFooterReference::ReferenceType::Default;
                fallback_header.is_footer = false;
                parseHeaderFooterPart(word_processing_context.package_root_directory, word_processing_context.content_directory, cache_pair.first,
                                      numbering_definition_object, list_numbering_counters, styles_definition_object,
                                      image_relationships_map, fallback_header);
                if (!fallback_header.content.empty()) {
                    document_data_output.header_footer_parts.push_back(fallback_header);
                    break;
                }
            }
        }
    }

    // Prepend header text blocks directly into document_blocks so they render as top-of-page text
    std::vector<DocumentBlock> header_blocks;
    for (const auto& part : document_data_output.header_footer_parts) {
        if (!part.is_footer) {
            header_blocks.insert(header_blocks.end(), part.content.begin(), part.content.end());
        }
    }
    if (!header_blocks.empty()) {
        document_data_output.document_blocks.insert(
            document_data_output.document_blocks.begin(),
            header_blocks.begin(),
            header_blocks.end()
        );
    }

    in_memory_xml_cache.clear(); 
    return document_data_output;
}

} // namespace DocumentReaders