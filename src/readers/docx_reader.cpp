#include <pugixml.hpp>
#include <iostream>
#include <string>
#include "../../include/core/DocumentData.h"
// Hàm phụ trợ: Xử lý một khối chữ <w:r>
// Thấy vanish là liệng vô sọt rác, không làm màu
void processRunNode(pugi::xml_node r_node, std::vector<InputTextRun>& runs) {
    // 1. BỘ LỌC TÀNG HÌNH: Check <w:rPr> và <w:vanish/>
    pugi::xml_node rPr = r_node.child("w:rPr");
    if (rPr && rPr.child("w:vanish")) {
        return; // Liệng nguyên cái khối <w:r> vô sọt rác. Bye bye!
    }

    // 2. Dịch thông số Size và Định dạng
    float font_size = 12.0f;
    bool is_bold = false;
    bool is_italic = false;

    if (rPr) {
        // Lấy size và CHIA CHO 20. Đéo rảnh để quy đổi giùm.
        pugi::xml_node sz_node = rPr.child("w:sz");
        if (sz_node) {
            int sz_val = sz_node.attribute("w:val").as_int();
            font_size = sz_val / 20.0f; 
        }
        
        // In đậm / In nghiêng
        if (rPr.child("w:b")) is_bold = true;
        if (rPr.child("w:i")) is_italic = true;
    }

    // 3. Móc chữ và xử lý phím đặc biệt
    for (pugi::xml_node child = r_node.first_child(); child; child = child.next_sibling()) {
        std::string node_name = child.name();
        
        InputTextRun run;
        run.font_size = font_size;
        run.is_bold = is_bold;
        run.is_italic = is_italic;

        if (node_name == "w:t") {
            std::string raw_text = child.text().as_string();
            
            // Lọc bỏ cái placeholder tiếng Pháp chó chết của Word dropdown
            if (raw_text == "Choisissez un élément." || raw_text.empty()) {
                continue; // Bỏ qua, không thèm nhét vô runs
            }
            
            // Hốt hết chữ vô đây
            run.text = raw_text;
            runs.push_back(run);
        } 
        else if (node_name == "w:br") {
            // Phím Enter ngang hông
            run.text = "\n";
            runs.push_back(run);
        } 
        else if (node_name == "w:tab") {
            // Phím Tab -> 4 khoảng trắng
            run.text = "    "; 
            runs.push_back(run);
        }
    }
}

// Hàm đệ quy: Chui tuốt luốt vô trong, mặc kệ mẹ vỏ bọc <w:sdt>
// Chỉ cần thấy <w:r> là bốc chữ, thấy node khác thì chui tiếp vào con của nó
void extractRunsRecursive(pugi::xml_node node, std::vector<InputTextRun>& runs) {
    if (!node) return;

    // Nếu gặp <w:r>, xử lý nó ngay lập tức
    if (std::string(node.name()) == "w:r") {
        processRunNode(node, runs);
        return; // Xử lý xong thì thoát, đéo cần rà con của nó nữa
    }

    // Nếu không phải <w:r>, chui tiếp vào các node con
    for (pugi::xml_node child = node.first_child(); child; child = child.next_sibling()) {
        extractRunsRecursive(child, runs);
    }
}

// HÀM CHÍNH: Rà nát document.xml và tọng vô DocumentDataInput
DocumentDataInput parseWordDocument(const std::string& xml_content) {
    DocumentDataInput output;

    pugi::xml_document doc;
    pugi::xml_parse_result result = doc.load_string(xml_content.c_str());
    
    if (!result) {
        std::cerr << "Đm, parse XML fail rồi ông ơi: " << result.description() << "\n";
        return output;
    }

    // Tìm thẻ <w:body>
    pugi::xml_node body = doc.child("w:document").child("w:body");
    if (!body) {
        std::cerr << "Đéo tìm thấy thẻ <w:body> nào hết!\n";
        return output;
    }

    // Rà từng đoạn văn <w:p>
    for (pugi::xml_node p_node = body.child("w:p"); p_node; p_node = p_node.next_sibling("w:p")) {
        InputParagraph para;

        // Chui vô trong đoạn văn, rà tìm <w:r>
        extractRunsRecursive(p_node, para.runs);

        // ĐÓNG GÓI: Nhét cục paragraph vô cái variant 'element'
        DocumentBlock block;
        block.element = para; // <--- SỬA CHỖ NÀY! (Thay vì block.paragraph)
        
        output.blocks.push_back(block);
    }

    return output;
}