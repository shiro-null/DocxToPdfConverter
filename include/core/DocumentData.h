#ifndef DOCUMENT_DATA_H
#define DOCUMENT_DATA_H

#include <string>
#include <vector>

// Khối định dạng chữ, tương đương cái lồng <w:r> của Word
struct TextRun {
    std::string text;       // Chữ thật sự bên trong thẻ <w:t>
    std::string fontFamily; // Tên font chữ (vd: Arial)
    int fontSize;           // Kích thước chữ
    bool isBold;            // Có in đậm không?
    bool isItalic;          // Có in nghiêng không?
    
    TextRun() : fontSize(12), isBold(false), isItalic(false) {}
};

// Đoạn văn, tương đương cái lồng <w:p> của Word
struct Paragraph {
    std::vector<TextRun> runs; // Một đoạn văn chứa nhiều cục text định dạng khác nhau
    // Mày có thể nạp thêm margin, alignment (căn trái, phải, giữa) vô đây sau nếu form cần
};

// Cục Data tổng - Trạm trung chuyển chính của toàn bộ tờ bệnh án
struct DocumentData {
    std::vector<Paragraph> paragraphs; // Danh sách toàn bộ các đoạn văn từ trên xuống dưới
};

#endif // DOCUMENT_DATA_H