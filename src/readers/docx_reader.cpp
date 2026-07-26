#include <pugixml.hpp>
#include <iostream>
#include <string>
#include <vector>
#include "../../include/core/DocumentData.h"

// ============================================================================
// PHẦN 1: XỬ LÝ CHỮ (RUN) - KHỚP 100% VỚI STRUCT InputTextRun
// ============================================================================

void processRunNode(pugi::xml_node r_node, std::vector<InputTextRun>& runs) {
    pugi::xml_node rPr = r_node.child("w:rPr");
    if (rPr && rPr.child("w:vanish")) {
        return; // Ẩn thì vứt
    }

    float font_size = 12.0f;
    bool is_bold = false;
    bool is_italic = false;
    bool is_underline = false; // Có trong struct thì tôi lụm luôn

    if (rPr) {
        pugi::xml_node sz_node = rPr.child("w:sz");
        if (sz_node) {
            int sz_val = sz_node.attribute("w:val").as_int();
            font_size = sz_val / 20.0f; 
        }
        if (rPr.child("w:b")) is_bold = true;
        if (rPr.child("w:i")) is_italic = true;
        if (rPr.child("w:u")) is_underline = true; // Lụm underline nếu có thẻ <w:u>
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
            run.text = raw_text;
            runs.push_back(run);
        } 
        else if (node_name == "w:br") {
            run.text = "\n";
            runs.push_back(run);
        } 
        else if (node_name == "w:tab") {
            run.text = "    "; 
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

// ============================================================================
// PHẦN 1.5: LỤM ĐỊNH DẠNG ĐOẠN VĂN (CHỈ LỤM NHỮNG GÌ STRUCT CÓ)
// ============================================================================
void extractParagraphProperties(pugi::xml_node p_node, InputParagraph& para) {
    // Set mặc định theo struct
    para.format.align = ParagraphFormat::Alignment::Left;
    para.format.line_spacing = 1.0f;

    pugi::xml_node pPr = p_node.child("w:pPr");
    if (!pPr) return;

    // 1. Canh lề (Alignment) - <w:jc w:val="..." />
    pugi::xml_node jc = pPr.child("w:jc");
    if (jc) {
        std::string val = jc.attribute("w:val").as_string();
        if (val == "center") {
            para.format.align = ParagraphFormat::Alignment::Center;
        } else if (val == "right") {
            para.format.align = ParagraphFormat::Alignment::Right;
        } else if (val == "both") {
            para.format.align = ParagraphFormat::Alignment::Justify;
        } else {
            para.format.align = ParagraphFormat::Alignment::Left;
        }
    }

    // 2. Khoảng cách dòng & đoạn (Spacing) - <w:spacing w:before/w:after/w:line="..." />
    pugi::xml_node spacing = pPr.child("w:spacing");
    if (spacing) {
        // w:before / w:after: đơn vị twips, chia 20 ra points
        if (spacing.attribute("w:before")) {
            para.format.space_before_pt = spacing.attribute("w:before").as_int() / 20.0f;
        }
        if (spacing.attribute("w:after")) {
            para.format.space_after_pt = spacing.attribute("w:after").as_int() / 20.0f;
        }

        // w:line: mặc định (không set w:lineRule, hoặc lineRule="auto") tính theo
        // 1/240 của một dòng đơn (240 = 1.0x). Nếu lineRule="exact"/"atLeast" thì
        // w:line là twips tuyệt đối (1/20 point/dòng); ở đây quy ước hệ số dựa trên
        // dòng đơn chuẩn 240 twips, đúng công thức được yêu cầu.
        int line_val = spacing.attribute("w:line").as_int();
        if (line_val > 0) {
            para.format.line_spacing = line_val / 240.0f;
        }
    }

    // 3. Thụt đầu dòng (Indentation) - <w:ind w:left="..." w:firstLine="..." />
    pugi::xml_node ind = pPr.child("w:ind");
    if (ind) {
        if (ind.attribute("w:left")) {
            para.format.indent_left_pt = ind.attribute("w:left").as_int() / 20.0f;
        }
        if (ind.attribute("w:firstLine")) {
            para.format.indent_first_line_pt = ind.attribute("w:firstLine").as_int() / 20.0f;
        }
    }

    // 4. Chống dòng mồ côi (Widow/Orphan control) - <w:widowControl w:val="0"/>
    // Word mặc định luôn bật (true). Chỉ tắt khi thấy val="0" hoặc "false".
    pugi::xml_node widowControl = pPr.child("w:widowControl");
    if (widowControl) {
        std::string val = widowControl.attribute("w:val").as_string();
        if (val == "0" || val == "false") {
            para.format.widow_orphan_control = false;
        } else {
            para.format.widow_orphan_control = true;
        }
    }
}

// ============================================================================
// PHẦN 2: XỬ LÝ BẢNG (TABLE) - GIỮ NGUYÊN LOGIC ĐÃ CHỨNG MINH
// ============================================================================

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
            extractParagraphProperties(child, para); // Lụm format trước
            extractRunsRecursive(child, para.runs);   // Lụm chữ sau
            
            if (para.runs.empty()) continue; 

            DocumentBlock block;
            block.element = para;
            cell_contents.push_back(block);
        } 
        else if (name == "w:tbl") {
            InputTable nested_table = parseTable(child);
            
            DocumentBlock block;
            block.element = nested_table; 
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
            cell.width_pt = getCellWidth(tc_node);
            
            parseCellContent(tc_node, cell.contents); 
            
            row.cells.push_back(cell);
        }
        table.rows.push_back(row);
    }
    
    return table;
}

// ============================================================================
// PHẦN 3: HÀM CHÍNH - RÀ NÁT DOCUMENT.XML
// ============================================================================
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
        std::cerr << "Đéo tìm thấy thẻ <w:body> nào hết!\n";
        return output;
    }

    for (pugi::xml_node child = body.first_child(); child; child = child.next_sibling()) {
        std::string name = child.name();
        
        if (name == "w:p") {
            InputParagraph para;
            extractParagraphProperties(child, para); 
            extractRunsRecursive(child, para.runs);
            
            if (para.runs.empty()) continue; 

            DocumentBlock block;
            block.element = para;
            output.blocks.push_back(block);
        } 
        else if (name == "w:tbl") {
            InputTable table = parseTable(child);
            
            DocumentBlock block;
            block.element = table; 
            output.blocks.push_back(block);
        }
    }

    return output;
}