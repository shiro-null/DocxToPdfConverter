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
#include <algorithm> // Thư viện để xài hàm chữ hoa chữ thường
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

// Kho chứa siêu tốc toàn bộ dữ liệu XML trên RAM
static std::map<std::string, std::string> in_memory_xml_cache;

// Helper function để đọc Header/Footer từ RAM (thay vì file cứng)
std::string read_text_file_from_path(const std::filesystem::path& file_path) {
    std::string search_path = file_path.generic_string();
    std::transform(search_path.begin(), search_path.end(), search_path.begin(), ::tolower);
    
    for (const auto& cache_pair : in_memory_xml_cache) {
        std::string internal_path = cache_pair.first;
        std::transform(internal_path.begin(), internal_path.end(), internal_path.begin(), ::tolower);
        
        if (search_path.length() >= internal_path.length() && 
            search_path.compare(search_path.length() - internal_path.length(), internal_path.length(), internal_path) == 0) {
            return cache_pair.second;
        }
    }
    return "";
}

std::map<std::string, std::string> parseRelationshipMap(const std::string& relationship_xml_content) {
    std::map<std::string, std::string> result_map;
    if (relationship_xml_content.empty() == true) return result_map;
    
    pugi::xml_document xml_document;
    if (xml_document.load_string(relationship_xml_content.c_str()) == false) return result_map;
    
    pugi::xml_node relationships_node = xml_document.child("Relationships");
    for (pugi::xml_node current_node = relationships_node.child("Relationship"); current_node; current_node = current_node.next_sibling("Relationship")) {
        std::string id = current_node.attribute("Id").as_string();
        std::string target = current_node.attribute("Target").as_string();
        if (id.empty() == false && target.empty() == false) {
            result_map[id] = target;
        }
    }
    return result_map;
}

std::filesystem::path resolveRelationshipTargetPath(const std::filesystem::path& package_root_directory,
                                                    const std::filesystem::path& content_directory,
                                                    const std::string& target_path) {
    if (target_path.empty() == true) return {};
    std::filesystem::path normalized_target(target_path);
    if (target_path.rfind("/", 0) == 0) {
        return (package_root_directory / target_path.substr(1)).lexically_normal();
    }
    if (target_path.rfind("word/", 0) == 0 || target_path.rfind("word\\", 0) == 0) {
        return (package_root_directory / normalized_target).lexically_normal();
    }
    return (content_directory / normalized_target).lexically_normal();
}
} // Kết thúc internal

struct WordprocessingContext {
    std::filesystem::path package_root_directory;
    std::filesystem::path content_directory;
    std::string document_xml_content;
    std::string document_relationships_xml_content;
    std::string numbering_xml_content;
    std::string styles_xml_content;
    std::string theme1_xml_content;
};

// ============================================================
// DocxReader::Parse - Đọc 100% trên RAM
// ============================================================
CoreLogic::DocumentDataInput DocxReader::Parse(const std::filesystem::path& docx_file_path) {
    using namespace internal;
    DocumentDataInput document_data_output;
    in_memory_xml_cache.clear();

    std::ifstream input_file_stream(docx_file_path, std::ios::binary | std::ios::ate);
    if (input_file_stream.is_open() == false) {
        diagnostics.report(ReaderDiagnosticLevel::Error,
                           {"DocxReader", "open", docx_file_path.generic_string(), ""},
                           "Khong the mo file DOCX de doc vao RAM");
        return document_data_output;
    }
    std::streamsize file_size = input_file_stream.tellg();
    input_file_stream.seekg(0, std::ios::beg);
    
    std::vector<char> file_buffer(file_size);
    if (input_file_stream.read(file_buffer.data(), file_size).fail() == true) {
        diagnostics.report(ReaderDiagnosticLevel::Error,
                           {"DocxReader", "read", docx_file_path.generic_string(), ""},
                           "Khong the tai du lieu file DOCX vao RAM");
        return document_data_output;
    }

    mz_zip_archive zip_archive_data;
    memset(&zip_archive_data, 0, sizeof(zip_archive_data));
    if (mz_zip_reader_init_mem(&zip_archive_data, file_buffer.data(), file_size, 0) == false) {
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
        if (mz_zip_reader_file_stat(&zip_archive_data, file_index, &file_stats) == false) continue;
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
                if (image_file_stream.is_open() == true) {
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

    // HÀM TÌM KIẾM CHỐNG ĐẠN: Bỏ qua phân biệt HOA/thường, chuẩn hóa dấu xuyệc!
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
    
    // Gọi tìm file bằng bộ công cụ chống đạn
    word_processing_context.document_xml_content = find_file_in_ram("word/document.xml");
    if (word_processing_context.document_xml_content.empty() == true) {
        word_processing_context.document_xml_content = find_file_in_ram("document.xml");
    }
    
    word_processing_context.document_relationships_xml_content = find_file_in_ram("document.xml.rels");
    word_processing_context.numbering_xml_content = find_file_in_ram("numbering.xml");
    word_processing_context.styles_xml_content = find_file_in_ram("styles.xml");
    word_processing_context.theme1_xml_content = find_file_in_ram("theme1.xml");

    if (word_processing_context.document_xml_content.empty() == true) {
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
    if (xml_document_object.load_string(word_processing_context.document_xml_content.c_str()) == false) {
        diagnostics.report(ReaderDiagnosticLevel::Error,
                           {"DocxReader", "xml", docx_file_path.generic_string(), "word/document.xml"},
                           "Loi phan tich cau truc XML document.xml");
        return document_data_output;
    }

    pugi::xml_node document_body_node = xml_document_object.child("w:document").child("w:body");
    if (document_body_node == false) {
        diagnostics.report(ReaderDiagnosticLevel::Warning,
                           {"DocxReader", "xml", docx_file_path.generic_string(), "word/document.xml"},
                           "Khong tim thay the <w:body>");
        return document_data_output;
    }

    parseNodeIntoBlocks(document_body_node, document_data_output.document_blocks, numbering_definition_object, list_numbering_counters,
                        styles_definition_object, image_relationships_map,
                        word_processing_context.package_root_directory, word_processing_context.content_directory);

    pugi::xml_node body_section_properties_node = document_body_node.child("w:sectPr");
    if (body_section_properties_node) {
        InputSectionBreak section_break_data;
        parsePageSetup(body_section_properties_node, section_break_data.section_page_setup);
        parseSectionBreakReferences(body_section_properties_node, section_break_data);
        document_data_output.page_setup = section_break_data.section_page_setup;

        DocumentBlock section_break_document_block;
        section_break_document_block.block_element = section_break_data;
        document_data_output.document_blocks.push_back(section_break_document_block);
    }

    std::set<std::string> seen_header_footer_parts_set;
    for (const DocumentBlock& current_document_block : document_data_output.document_blocks) {
        if (std::holds_alternative<InputSectionBreak>(current_document_block.block_element) == true) {
            InputSectionBreak current_section_break = std::get<InputSectionBreak>(current_document_block.block_element);
            
            for (const HeaderFooterReference& header_reference_data : current_section_break.header_part_references) {
                if (header_reference_data.relationship_id.empty() == true) continue;
                std::string resolved_target_path = image_relationships_map.count(header_reference_data.relationship_id) > 0
                    ? image_relationships_map.at(header_reference_data.relationship_id) : "";
                if (resolved_target_path.empty() == true || seen_header_footer_parts_set.count(resolved_target_path) > 0) continue;
                
                HeaderFooterPart header_part_data;
                header_part_data.part_name = resolved_target_path;
                header_part_data.reference_type = header_reference_data.reference_type;
                header_part_data.is_footer = false;
                parseHeaderFooterPart(word_processing_context.package_root_directory, word_processing_context.content_directory, resolved_target_path,
                                      numbering_definition_object, list_numbering_counters, styles_definition_object,
                                      image_relationships_map, header_part_data);
                if (header_part_data.content.empty() == false) {
                    document_data_output.header_footer_parts.push_back(header_part_data);
                    seen_header_footer_parts_set.insert(resolved_target_path);
                }
            }
            
            for (const HeaderFooterReference& footer_reference_data : current_section_break.footer_part_references) {
                if (footer_reference_data.relationship_id.empty() == true) continue;
                std::string resolved_target_path = image_relationships_map.count(footer_reference_data.relationship_id) > 0
                    ? image_relationships_map.at(footer_reference_data.relationship_id) : "";
                if (resolved_target_path.empty() == true || seen_header_footer_parts_set.count(resolved_target_path) > 0) continue;
                
                HeaderFooterPart footer_part_data;
                footer_part_data.part_name = resolved_target_path;
                footer_part_data.reference_type = footer_reference_data.reference_type;
                footer_part_data.is_footer = true;
                parseHeaderFooterPart(word_processing_context.package_root_directory, word_processing_context.content_directory, resolved_target_path,
                                      numbering_definition_object, list_numbering_counters, styles_definition_object,
                                      image_relationships_map, footer_part_data);
                if (footer_part_data.content.empty() == false) {
                    document_data_output.header_footer_parts.push_back(footer_part_data);
                    seen_header_footer_parts_set.insert(resolved_target_path);
                }
            }
        }
    }

    in_memory_xml_cache.clear(); 
    return document_data_output;
}
} // Kết thúc DocumentReaders