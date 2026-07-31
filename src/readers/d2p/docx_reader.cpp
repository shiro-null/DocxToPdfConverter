#include <pugixml.hpp>
#include <iostream>
#include <string>
#include <vector>

// Phải gọi đầy đủ tệp tiêu đề và không gian tên
#include "core/d2p/DocumentData.h"
#include "readers/d2p/DocxReader.h"

using namespace CoreLogic;

namespace DocumentReaders {

    void processRunNode(pugi::xml_node r_node, std::vector<InputTextRun>& runs) {
        pugi::xml_node rPr = r_node.child("w:rPr");
        if (rPr && rPr.child("w:vanish")) {
            return; 
        }

        float font_size = 12.0f;
        bool is_bold = false;
        bool is_italic = false;
        bool is_underline = false; 

        if (rPr) {
            pugi::xml_node sz_node = rPr.child("w:sz");
            if (sz_node) {
                int sz_val = sz_node.attribute("w:val").as_int();
                font_size = sz_val / 20.0f; 
            }
            if (rPr.child("w:b")) is_bold = true;
            if (rPr.child("w:i")) is_italic = true;
            if (rPr.child("w:u")) is_underline = true; 
        }

        for (pugi::xml_node child = r_node.first_child(); child; child = child.next_sibling()) {
            std::string node_name = child.name();
            InputTextRun run;
            run.font_size = font_size;
            run.is_bold = is_bold;
            run.is_italic = is_italic;
            run.is_underline = is_underline;

            if (node_name == "w:t") {
                std::string raw_text = child.text().as_string();
                if (raw_text == "Choisissez un élément." || raw_text.empty()) {
                    continue; 
                }
                run.text_content = raw_text;
                runs.push_back(run);
            } 
            else if (node_name == "w:br") {
                run.text_content = "\n";
                runs.push_back(run);
            } 
            else if (node_name == "w:tab") {
                run.text_content = "    "; 
                runs.push_back(run);
            }
        }
    }

    void extractRunsRecursive(pugi::xml_node node, std::vector<InputTextRun>& runs) {
        if (!node) return;

        if (std::string(node.name()) == "w:r") {
            processRunNode(node, runs);
            return; 
        }

        for (pugi::xml_node child = node.first_child(); child; child = child.next_sibling()) {
            extractRunsRecursive(child, runs);
        }
    }

    void extractParagraphProperties(pugi::xml_node p_node, InputParagraph& para) {
        para.paragraph_format.alignment_type = ParagraphFormat::AlignmentType::Left;
        para.paragraph_format.line_spacing_multiplier = 1.0f;

        pugi::xml_node pPr = p_node.child("w:pPr");
        if (!pPr) return;

        pugi::xml_node jc = pPr.child("w:jc");
        if (jc) {
            std::string val = jc.attribute("w:val").as_string();
            if (val == "center") {
                para.paragraph_format.alignment_type = ParagraphFormat::AlignmentType::Center;
            } else if (val == "right") {
                para.paragraph_format.alignment_type = ParagraphFormat::AlignmentType::Right;
            } else if (val == "both") {
                para.paragraph_format.alignment_type = ParagraphFormat::AlignmentType::Justify;
            } else {
                para.paragraph_format.alignment_type = ParagraphFormat::AlignmentType::Left;
            }
        }

        pugi::xml_node spacing = pPr.child("w:spacing");
        if (spacing) {
            if (spacing.attribute("w:before")) {
                para.paragraph_format.space_before_in_points = spacing.attribute("w:before").as_int() / 20.0f;
            }
            if (spacing.attribute("w:after")) {
                para.paragraph_format.space_after_in_points = spacing.attribute("w:after").as_int() / 20.0f;
            }

            int line_val = spacing.attribute("w:line").as_int();
            if (line_val > 0) {
                para.paragraph_format.line_spacing_multiplier = line_val / 240.0f;
            }
        }

        pugi::xml_node ind = pPr.child("w:ind");
        if (ind) {
            if (ind.attribute("w:left")) {
                para.paragraph_format.indent_left_in_points = ind.attribute("w:left").as_int() / 20.0f;
            }
            if (ind.attribute("w:firstLine")) {
                para.paragraph_format.indent_first_line_in_points = ind.attribute("w:firstLine").as_int() / 20.0f;
            }
        }

        pugi::xml_node widowControl = pPr.child("w:widowControl");
        if (widowControl) {
            std::string val = widowControl.attribute("w:val").as_string();
            if (val == "0" || val == "false") {
                para.paragraph_format.widow_orphan_control = false;
            } else {
                para.paragraph_format.widow_orphan_control = true;
            }
        }
    }

    float getCellWidth(pugi::xml_node tc_node) {
        pugi::xml_node tcPr = tc_node.child("w:tcPr");
        if (tcPr) {
            pugi::xml_node tcW = tcPr.child("w:tcW");
            if (tcW) {
                int w_val = tcW.attribute("w:w").as_int();
                if (w_val > 0) {
                    return w_val / 20.0f; 
                }
            }
        }
        return 0.0f; 
    }

    InputTable parseTable(pugi::xml_node tbl_node);

    void parseCellContent(pugi::xml_node tc_node, std::vector<DocumentBlock>& cell_contents) {
        for (pugi::xml_node child = tc_node.first_child(); child; child = child.next_sibling()) {
            std::string name = child.name();
            
            if (name == "w:p") {
                InputParagraph para;
                extractParagraphProperties(child, para); 
                extractRunsRecursive(child, para.text_runs);   
                
                if (para.text_runs.empty()) continue; 

                DocumentBlock block;
                block.block_element = para;
                cell_contents.push_back(block);
            } 
            else if (name == "w:tbl") {
                InputTable nested_table = parseTable(child);
                
                DocumentBlock block;
                block.block_element = nested_table; 
                cell_contents.push_back(block);
            }
        }
    }

    InputTable parseTable(pugi::xml_node tbl_node) {
        InputTable table;
        
        for (pugi::xml_node tr_node = tbl_node.child("w:tr"); tr_node; tr_node = tr_node.next_sibling("w:tr")) {
            TableRow row;
            
            for (pugi::xml_node tc_node = tr_node.child("w:tc"); tc_node; tc_node = tc_node.next_sibling("w:tc")) {
                TableCell cell;
                cell.width_in_points = getCellWidth(tc_node);
                
                parseCellContent(tc_node, cell.cell_contents); 
                
                row.table_cells.push_back(cell);
            }
            table.table_rows.push_back(row);
        }
        
        return table;
    }

    DocumentDataInput parseWordDocument(const std::string& xml_content) {
        DocumentDataInput output;

        pugi::xml_document doc;
        pugi::xml_parse_result result = doc.load_string(xml_content.c_str());
        
        if (!result) {
            std::cerr << "Parse XML fail: " << result.description() << "\n";
            return output;
        }

        pugi::xml_node body = doc.child("w:document").child("w:body");
        if (!body) {
            std::cerr << "Không tìm thấy thẻ <w:body> nào hết!\n";
            return output;
        }

        for (pugi::xml_node child = body.first_child(); child; child = child.next_sibling()) {
            std::string name = child.name();
            
            if (name == "w:p") {
                InputParagraph para;
                extractParagraphProperties(child, para); 
                extractRunsRecursive(child, para.text_runs);
                
                if (para.text_runs.empty()) continue; 

                DocumentBlock block;
                block.block_element = para;
                output.document_blocks.push_back(block);
            } 
            else if (name == "w:tbl") {
                InputTable table = parseTable(child);
                
                DocumentBlock block;
                block.block_element = table; 
                output.document_blocks.push_back(block);
            }
        }

        return output;
    }

    CoreLogic::DocumentDataInput DocxReader::Parse(const std::string& document_content) {
        return parseWordDocument(document_content);
    }

} // Kết thúc không gian tên DocumentReaders