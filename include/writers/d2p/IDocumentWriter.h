#pragma once
#include <string>
#include "core/d2p/DocumentData.h"

namespace DocumentWriters {

    // Lớp giao diện cơ sở quy định tiêu chuẩn cho tất cả các bộ kết xuất tài liệu (Writers).
    class IDocumentWriter {
    public:
        virtual ~IDocumentWriter() = default;

        // Phương thức thuần ảo bắt buộc các lớp con phải triển khai.
        // Nhận vào dữ liệu đã sắp xếp bố cục (Output) và đường dẫn tệp tin cần lưu.
        virtual bool write(const CoreLogic::DocumentDataOutput& document_data_output, const std::string& output_file_path) = 0;
    };

} // Kết thúc không gian tên DocumentWriters