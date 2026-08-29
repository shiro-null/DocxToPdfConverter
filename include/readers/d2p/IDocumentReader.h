#pragma once
#include <filesystem>
#include "core/d2p/DocumentData.h"

namespace DocumentReaders {
    // Giao diện chuẩn cho tất cả các bộ đọc tài liệu
    class IDocumentReader {
    public:
        virtual ~IDocumentReader() = default;

        // Nhận đường dẫn thư mục DOCX đã được giải nén để có thể truy cập
        // toàn bộ các phần (document.xml, styles.xml, numbering.xml,
        // footers/headers, media, relationships...).
        virtual CoreLogic::DocumentDataInput Parse(const std::filesystem::path& extracted_docx_directory) = 0;
    };
}