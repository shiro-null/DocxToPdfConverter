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
#include "docx_internal.h"

using namespace CoreLogic;

namespace DocumentReaders {
namespace internal {

    namespace {

        // ===================================================================
        // BỐI CẢNH TÀI LIỆU WORD
        // Giữ đường dẫn gốc đã giải nén và cung cấp các tiện ích đọc phần XML.
        // Các bước sau (numbering, styles, rels, footers...) sẽ nạp thêm
        // dữ liệu tại đây để mọi hàm phân tích dùng chung.
        // ===================================================================
        struct WordprocessingContext {
            std::filesystem::path package_root_directory;
            std::filesystem::path word_directory;
            std::string document_xml_content;
            std::string document_relationships_xml_content;
            std::string numbering_xml_content;
            std::string styles_xml_content;
            std::string theme1_xml_content;

            explicit WordprocessingContext(const std::filesystem::path& extracted_docx_directory) {
                package_root_directory = extracted_docx_directory;
                word_directory = package_root_directory / "word";
                document_xml_content = read_text_file(word_directory / "document.xml");
                document_relationships_xml_content = read_text_file(word_directory / "_rels" / "document.xml.rels");
                numbering_xml_content = read_text_file(word_directory / "numbering.xml");
                styles_xml_content = read_text_file(word_directory / "styles.xml");
                theme1_xml_content = read_text_file(word_directory / "theme" / "theme1.xml");
            }

            // Đọc nội dung một phần bất kỳ bên trong gói (tương đối với thư mục gốc)
            std::string read_part(const std::string& relative_part_path) const {
                return read_text_file(package_root_directory / relative_part_path);
            }

            // Đọc nội dung một phần nằm trong thư mục word/ (vd "numbering.xml")
            std::string read_word_part(const std::string& part_file_name) const {
                return read_text_file(word_directory / part_file_name);
            }

        private:
            static std::string read_text_file(const std::filesystem::path& file_path) {
                std::ifstream input_stream(file_path);
                if (!input_stream.is_open()) {
                    return "";
                }
                std::stringstream buffer;
                buffer << input_stream.rdbuf();
                return buffer.str();
            }
        };

    } // Kết thúc không gian tên ẩn

    std::map<std::string, std::string> parseRelationshipMap(const std::string& rels_xml_content) {
        std::map<std::string, std::string> relationship_map;
        if (rels_xml_content.empty()) {
            return relationship_map;
        }

        pugi::xml_document rels_doc;
        if (!rels_doc.load_string(rels_xml_content.c_str())) {
            return relationship_map;
        }

        pugi::xml_node relationships_node = rels_doc.child("Relationships");
        for (pugi::xml_node rel_node = relationships_node.child("Relationship");
             rel_node; rel_node = rel_node.next_sibling("Relationship")) {
            std::string rel_id = rel_node.attribute("Id").as_string();
            std::string target = rel_node.attribute("Target").as_string();
            if (!rel_id.empty() && !target.empty()) {
                relationship_map[rel_id] = target;
            }
        }
        return relationship_map;
    }

    std::filesystem::path resolveRelationshipTargetPath(const std::filesystem::path& package_root_directory,
                                                        const std::filesystem::path& word_directory,
                                                        const std::string& target) {
        if (target.empty()) {
            return {};
        }

        std::filesystem::path normalized_target(target);
        if (target.rfind("/", 0) == 0) {
            return (package_root_directory / target.substr(1)).lexically_normal();
        }
        if (target.rfind("word/", 0) == 0 || target.rfind("word\\", 0) == 0) {
            return (package_root_directory / normalized_target).lexically_normal();
        }
        return (word_directory / normalized_target).lexically_normal();
    }

    std::string read_text_file_from_path(const std::filesystem::path& file_path) {
        std::ifstream input_stream(file_path);
        if (!input_stream.is_open()) {
            return "";
        }
        std::stringstream buffer;
        buffer << input_stream.rdbuf();
        return buffer.str();
    }

} // namespace internal

    DocumentDataInput parseWordDocument(const std::filesystem::path& extracted_docx_directory) {
        using namespace internal;

        DocumentDataInput output;

        WordprocessingContext context(extracted_docx_directory);
        if (context.document_xml_content.empty()) {
            std::cerr << "Khong tim thay hoac khong the doc word/document.xml trong: "
                      << extracted_docx_directory << "\n";
            return output;
        }

        // Nạp định nghĩa danh sách (numbering.xml) và bộ đếm để đánh số liên tục
        NumberingDefinition numbering_definition;
        numbering_definition.load(context.numbering_xml_content);
        ListNumberingCounters list_counters;

        // Nạp định nghĩa style (styles.xml) và phông theme (theme1.xml)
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

        for (pugi::xml_node child = body.first_child(); child; child = child.next_sibling()) {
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

                // Ngắt phần (section break) nằm trong w:pPr/w:sectPr
                pugi::xml_node paragraph_sect_pr = child.child("w:pPr").child("w:sectPr");
                if (paragraph_sect_pr) {
                    InputSectionBreak section_break;
                    parsePageSetup(paragraph_sect_pr, section_break.section_page_setup);
                    parseSectionBreakReferences(paragraph_sect_pr, section_break);

                    DocumentBlock section_break_block;
                    section_break_block.block_element = section_break;
                    output.document_blocks.push_back(section_break_block);
                }

                InputTextRun style_base_run;
                styles_definition.applyRunDefaults(style_base_run, paragraph_style_id);

                ParagraphExtraction extraction;
                extractRunsRecursive(child, extraction, styles_definition, style_base_run,
                                     image_relationships, context.package_root_directory, context.word_directory);
                para.text_runs = std::move(extraction.text_runs);
                para.paragraph_format.page_break_after = extraction.contains_page_break;

                if (!para.text_runs.empty()) {
                    DocumentBlock block;
                    block.block_element = para;
                    output.document_blocks.push_back(block);
                }
                for (const InputImage& image : extraction.images) {
                    DocumentBlock image_block;
                    image_block.block_element = image;
                    output.document_blocks.push_back(image_block);
                }
            }
            else if (name == "w:tbl") {
                InputTable table = parseTable(child, numbering_definition, list_counters, styles_definition,
                                              image_relationships, context.package_root_directory, context.word_directory);

                DocumentBlock block;
                block.block_element = table;
                output.document_blocks.push_back(block);
            }
        }

        // Phần cuối cùng của tài liệu: w:sectPr là con trực tiếp của w:body.
        // Lưu page setup cho toàn tài liệu và tạo một InputSectionBreak để các
        // tham chiếu đầu/ chân trang (w:headerReference/w:footerReference) của
        // phần cuối được xử lý giống như mọi phần khác.
        pugi::xml_node body_sect_pr = body.child("w:sectPr");
        if (body_sect_pr) {
            InputSectionBreak section_break;
            parsePageSetup(body_sect_pr, section_break.section_page_setup);
            parseSectionBreakReferences(body_sect_pr, section_break);
            output.page_setup = section_break.section_page_setup;

            DocumentBlock section_break_block;
            section_break_block.block_element = section_break;
            output.document_blocks.push_back(section_break_block);
        }

        std::set<std::string> seen_header_footer_parts;
        for (const DocumentBlock& block : output.document_blocks) {
            if (std::holds_alternative<InputSectionBreak>(block.block_element)) {
                InputSectionBreak section_break = std::get<InputSectionBreak>(block.block_element);
                for (const HeaderFooterReference& header_reference : section_break.header_part_references) {
                    if (header_reference.relationship_id.empty()) {
                        continue;
                    }
                    std::string resolved_target = image_relationships.count(header_reference.relationship_id) > 0
                        ? image_relationships.at(header_reference.relationship_id)
                        : "";
                    if (resolved_target.empty() || seen_header_footer_parts.count(resolved_target) > 0) {
                        continue;
                    }
                    HeaderFooterPart part;
                    part.part_name = resolved_target;
                    parseHeaderFooterPart(context.package_root_directory, context.word_directory, resolved_target,
                                          numbering_definition, list_counters, styles_definition,
                                          image_relationships, part);
                    if (!part.content.empty()) {
                        output.header_footer_parts.push_back(part);
                        seen_header_footer_parts.insert(resolved_target);
                    }
                }
                for (const HeaderFooterReference& footer_reference : section_break.footer_part_references) {
                    if (footer_reference.relationship_id.empty()) {
                        continue;
                    }
                    std::string resolved_target = image_relationships.count(footer_reference.relationship_id) > 0
                        ? image_relationships.at(footer_reference.relationship_id)
                        : "";
                    if (resolved_target.empty() || seen_header_footer_parts.count(resolved_target) > 0) {
                        continue;
                    }
                    HeaderFooterPart part;
                    part.part_name = resolved_target;
                    parseHeaderFooterPart(context.package_root_directory, context.word_directory, resolved_target,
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

    CoreLogic::DocumentDataInput DocxReader::Parse(const std::filesystem::path& extracted_docx_directory) {
        return parseWordDocument(extracted_docx_directory);
    }

} // Kết thúc không gian tên DocumentReaders
