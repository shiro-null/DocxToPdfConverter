#pragma once
#include <string>
#include <vector>
#include <variant>

// ========================================================
// PHẦN 1: ĐỒ CHƠI ĐẦU VÀO (INPUT)
// Dành cho phe Đọc (Reader) moi từ XML nhét vào
// ========================================================

// 1. Đối tượng chứa văn bản thô
struct InputTextRun {
    std::string text;
    std::string font_family = "Arial"; // Chừa sẵn để mốt bắt đổi font
    float font_size = 12.0f;
    bool is_bold = false;
    bool is_italic = false;
    bool is_underline = false;
};

// 2. Định dạng của một đoạn văn (Canh lề, cách dòng)
struct ParagraphFormat {
    enum class Alignment { Left, Center, Right, Justify };
    Alignment align = Alignment::Left;
    float line_spacing = 1.0f; // Hệ số giãn dòng (1.0 = đơn, 1.5, 2.0...)

    // Khoảng cách trước/sau đoạn văn (points)
    float space_before_pt = 0.0f;
    float space_after_pt = 0.0f;

    // Thụt đầu dòng (points)
    float indent_left_pt = 0.0f;
    float indent_first_line_pt = 0.0f;

    // Chống dòng mồ côi (Word mặc định bật)
    bool widow_orphan_control = true;
};

// 3. Đối tượng đoạn văn
struct InputParagraph {
    ParagraphFormat format;
    std::vector<InputTextRun> runs;
};

// 4. Đối tượng hình ảnh 
struct InputImage {
    std::string image_path; 
    float width_pt;         
    float height_pt;
};

// 5. Cấu trúc Bảng biểu (Lồng nhau)
struct DocumentBlock; // Forward declaration

struct TableCell {
    std::vector<DocumentBlock> contents; 
    float width_pt; 
};

struct TableRow {
    std::vector<TableCell> cells;
};

struct InputTable {
    std::vector<TableRow> rows;
    bool has_border = true;
};

// 6. Một Block đầu vào có thể là 1 trong 3 loại
struct DocumentBlock {
    std::variant<InputParagraph, InputImage, InputTable> element;
};

// Chốt sổ dữ liệu đầu vào
struct DocumentDataInput {
    std::vector<DocumentBlock> blocks;
};


// ========================================================
// PHẦN 2: ĐỒ CHƠI ĐẦU RA (OUTPUT)
// Dành cho Core Layout tính toán xong, nhè ra cho PDF vẽ
// ========================================================

// 1. Cục chữ đã được tính tọa độ nằm chính xác trên giấy
struct OutputTextBlock {
    std::string text;
    std::string font_family;
    float font_size;
    bool is_bold;
    bool is_italic;
    bool is_underline;
    float x;
    float y;
};

// 2. Hình ảnh đã được chốt tọa độ X, Y
struct OutputImage {
    std::string image_path;
    float x;
    float y;
    float width_pt;
    float height_pt;
};

// 3. Đường thẳng (Dùng để thằng PDF kẻ khung viền cho Bảng biểu hoặc gạch chân)
struct OutputLine {
    float start_x;
    float start_y;
    float end_x;
    float end_y;
    float thickness = 1.0f; // Độ dày nét mực
};

// 4. Nguyên một trang giấy A4 chứa rổ đồ nghề đã sẵn sàng vẽ
struct OutputPage {
    std::vector<OutputTextBlock> texts;
    std::vector<OutputImage> images;
    std::vector<OutputLine> lines; 
};

// Chốt sổ dữ liệu đầu ra để mớm cho thằng Writer
struct DocumentDataOutput {
    std::vector<OutputPage> pages;
};