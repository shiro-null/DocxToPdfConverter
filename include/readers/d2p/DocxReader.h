#pragma once

// Cập nhật đường dẫn tuyệt đối một cách tường minh
#include "readers/d2p/IDocumentReader.h"
#include "core/d2p/DocumentData.h" // THÊM DÒNG NÀY: Để compiler hiểu kiểu CoreLogic::DocumentDataInput
#include <filesystem>
#include <iostream>

#include "readers/d2p/ReaderDiagnostics.h"

namespace DocumentReaders {

// Lớp xử lý dữ liệu từ tập tin XML của Word
class DocxReader : public IDocumentReader {
public:
    explicit DocxReader(std::ostream& diagnostic_output = std::cerr)
        : diagnostics(diagnostic_output) {
    }
    ~DocxReader() override = default;
    
    // Bổ sung không gian tên CoreLogic và ghi tường minh biến đầu vào
    CoreLogic::DocumentDataInput Parse(const std::filesystem::path& extracted_docx_directory) override;

private:
    ReaderDiagnostics diagnostics;
};


} // namespace DocumentReaders