#include <pugixml.hpp>
#include <iostream>
#include <string>
#include <vector>
#include "../../include/core/DocumentData.h"

// ============================================================================
// PHẦN 1: XỬ LÝ CHỮ (GIỮ NGUYÊN BẢN CHẤT "VỨT RÁC" CỦA ÔNG)
// ============================================================================

void processRunNode(pugi::xml_node r_node, std::vector<InputTextRun>& runs) {
    pugi::xml_node rPr = r_node.child("w:rPr");
    if (rPr && rPr.child("w:vanish")) {
        return; // Liệng nguyên cái khối <w:r> vô sọt rác. Bye bye!
    }

    float font_size = 12.0f;
    bool is_bold = false;
    bool is_italic = false;

    if (rPr) {
        pugi::xml_node sz_node = rPr.child("w:sz");
        if (sz_node) {
            int sz_val = sz_node.attribute("w:val").as_int();
            font_size = sz_val / 20.0f; // Chia 20. Đéo rảnh để quy đổi giùm.
        }
        if (rPr.child("w:b")) is_bold = true;
        if (rPr.child("w:i")) is_italic = true;
    }

    for (pugi::xml_node child = r_node.first_child(); child; child = child.next_sibling()) {
        std::string node_name = child.name();
        InputTextRun run;
        run.font_size = font_size;
        run.is_bold = is_bold;
        run.is_italic = is_italic;

        if (node_name == "w:t") {
            std::string raw_text = child.text().as_string();
            if (raw_text == "Choisissez un élément." || raw_text.empty()) {
                continue; // Bỏ qua placeholder chó chết của Word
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
        return; // Xử lý xong thì thoát, đéo cần rà con của nó nữa
    }

    for (pugi::xml_node child = node.first_child(); child; child = child.next_sibling()) {
        extractRunsRecursive(child, runs);
    }
}

// ============================================================================
// PHẦN 2: XỬ LÝ BẢNG (TABLE) - ĐỆ QUY KHÔNG CHỪA MỘT AI
// ============================================================================

// Hàm phụ trợ: Lấy độ rộng ô, chia 20.0f cho ra point. Không hỏi nhiều.
float getCellWidth(pugi::xml_node tc_node) {
    pugi::xml_node tcPr = tc_node.child("w:tcPr");
    if (tcPr) {
        pugi::xml_node tcW = tcPr.child("w:tcW");
        if (tcW) {
            int w_val = tcW.attribute("w:w").as_int();
            if (w_val > 0) {
                return w_val / 20.0f; // Chia 20 để ra point. Chuẩn mẹ nó rồi.
            }
        }
    }
    return 0.0f; // 0.0f nghĩa là để Word/PDF tự co giãn (auto)
}

// Forward declaration needed because parseCellContent calls parseTable before its definition.
InputTable parseTable(pugi::xml_node tbl_node);

// Hàm đệ quy xử lý nội dung bên trong ô (có thể là <w:p> hoặc <w:tbl> lồng nhau)
void parseCellContent(pugi::xml_node tc_node, std::vector<DocumentBlock>& cell_contents) {
    for (pugi::xml_node child = tc_node.first_child(); child; child = child.next_sibling()) {
        std::string name = child.name();
        
        if (name == "w:p") {
            InputParagraph para;
            extractRunsRecursive(child, para.runs);
            
            if (para.runs.empty()) continue; // Rác thì bỏ, không nhét vào làm gì

            DocumentBlock block;
            block.element = para;
            cell_contents.push_back(block);
        } 
        else if (name == "w:tbl") {
            // Nếu là bảng lồng (nested table), gọi đệ quy parseTable. 
            // Nó sẽ tự lo việc bóc tách tiếp, không sợ chồng chất.
            InputTable nested_table = parseTable(child);
            
            DocumentBlock block;
            block.element = nested_table; 
            cell_contents.push_back(block);
        }
        // Các thẻ rác khác như <w:tblPr>, <w:tcPr> ở cấp độ sai thì mặc kệ.
    }
}

// Hàm chính xử lý 1 cái bảng <w:tbl>
InputTable parseTable(pugi::xml_node tbl_node) {
    InputTable table;
    
    // Duyệt từng hàng <w:tr>
    for (pugi::xml_node tr_node = tbl_node.child("w:tr"); tr_node; tr_node = tr_node.next_sibling("w:tr")) {
        TableRow row;
        
        // Duyệt từng ô <w:tc> trong hàng
        for (pugi::xml_node tc_node = tr_node.child("w:tc"); tc_node; tc_node = tc_node.next_sibling("w:tc")) {
            TableCell cell;
            cell.width_pt = getCellWidth(tc_node);
            
            // Xử lý nội dung bên trong ô (đệ quy, vì trong ô có thể có bảng khác)
            parseCellContent(tc_node, cell.contents); // <-- Khớp 100% với DocumentData.h của ông
            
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
        std::cerr << "Đm, parse XML fail rồi ông ơi: " << result.description() << "\n";
        return output;
    }

    pugi::xml_node body = doc.child("w:document").child("w:body");
    if (!body) {
        std::cerr << "Đéo tìm thấy thẻ <w:body> nào hết!\n";
        return output;
    }

    // Rà TẤT CẢ mọi thứ trong body, không chỉ mỗi <w:p>
    for (pugi::xml_node child = body.first_child(); child; child = child.next_sibling()) {
        std::string name = child.name();
        
        if (name == "w:p") {
            InputParagraph para;
            extractRunsRecursive(child, para.runs);
            
            if (para.runs.empty()) continue; // Rác thì bỏ

            DocumentBlock block;
            block.element = para;
            output.blocks.push_back(block);
        } 
        else if (name == "w:tbl") {
            // Gặp bảng là chiến luôn
            InputTable table = parseTable(child);
            
            DocumentBlock block;
            block.element = table; // Variant tự động map vào InputTable
            output.blocks.push_back(block);
        }
        // Bỏ qua các thẻ rác khác ở cấp body như <w:sectPr>, <w:sdt> wrapper...
    }

    return output;
}