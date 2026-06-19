#pragma once
#include <string>
#include "core/DocumentData.h" 

// Khai báo hàm phân tích tệp tài liệu Word để các tệp mã nguồn khác có thể sử dụng.
// Hàm này nhận vào nội dung chuỗi văn bản XML và trả về cấu trúc dữ liệu đầu vào hoàn chỉnh.
DocumentDataInput parseWordDocument(const std::string& xml_content);