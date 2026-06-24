#pragma once
#include <string>
#include "../core/DocumentData.h"

// Giao diện chuẩn cho tất cả các bộ kết xuất (Writers)
class IDocumentWriter {
public:
    virtual ~IDocumentWriter() = default;

    // Hàm thuần ảo bắt buộc các lớp con phải triển khai
    // Nhận vào dữ liệu đã layout (Output) và đường dẫn file cần lưu
    virtual bool write(const DocumentDataOutput& data, const std::string& output_path) = 0;
};