#pragma once
#include <filesystem>

// Khai báo hàm thực thi việc giải nén tệp tin DOCX.
// Hàm này sẽ nhận đường dẫn tệp tin gốc và thư mục đích, trả về true nếu thành công.
bool extract_docx(const std::filesystem::path& docx_path, const std::filesystem::path& output_dir);