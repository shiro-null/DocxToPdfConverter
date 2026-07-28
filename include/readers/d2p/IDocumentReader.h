#pragma once
#include <string>
#include "core/d2p/DocumentData.h" // Nhớ trỏ đúng đường dẫn lùi về Core

namespace DocumentReaders {
    // Giao diện chuẩn cho tất cả các bộ đọc tài liệu (Parser)
    class IDocumentReader {
    public:
        virtual ~IDocumentReader() = default;

        // Hàm thuần ảo bắt buộc các class con phải làm theo.
        // Đổi tên thành 'Parse' cho nó tổng quát, vì lỡ sau này mày đọc file TXT hay Excel thì để chữ 'Word' ở đây là vô duyên.
        virtual DocumentDataInput Parse(const std::string& documentContent) = 0;
    };
}