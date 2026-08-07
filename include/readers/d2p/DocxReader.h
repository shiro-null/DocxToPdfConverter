#pragma once

// Cập nhật đường dẫn tuyệt đối một cách tường minh
#include "readers/d2p/IDocumentReader.h"
#include "core/d2p/DocumentData.h" // THÊM DÒNG NÀY: Để compiler hiểu kiểu CoreLogic::DocumentDataInput
#include <filesystem>

namespace DocumentReaders {

// Lớp xử lý dữ liệu từ tập tin XML của Word
class DocxReader : public IDocumentReader {
public:
    DocxReader() = default;
    ~DocxReader() override = default;
    
    // Bổ sung không gian tên CoreLogic và ghi tường minh biến đầu vào
    CoreLogic::DocumentDataInput Parse(const std::filesystem::path& extracted_docx_directory) override;
};

// =========================================================================
// THÊM MỚI: Khai báo hàm tự do (free function)
// Hàm này được định nghĩa ở file docx_reader.cpp
// =========================================================================
CoreLogic::DocumentDataInput parseWordDocument(const std::filesystem::path& extracted_docx_directory);

} // namespace DocumentReaders