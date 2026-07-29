#pragma once
#include <string>
#include "core/d2p/DocumentData.h"

namespace DocumentReaders {
    // Giao diện chuẩn cho tất cả các bộ đọc tài liệu
    class IDocumentReader {
    public:
        virtual ~IDocumentReader() = default;

        // Cập nhật không gian tên CoreLogic và viết tường minh biến truyền vào
        virtual CoreLogic::DocumentDataInput Parse(const std::string& document_content) = 0;
    };
}