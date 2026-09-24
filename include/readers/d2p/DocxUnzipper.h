#pragma once
#include <filesystem>
#include <iostream>

#include "readers/d2p/ReaderDiagnostics.h"

namespace DocumentReaders {
    // Gom vô class dạng Utility để quản lý, tránh hàm chạy rông ngoài namespace
    class DocxUnzipper {
    public:
        // Khai báo hàm thực thi việc giải nén tệp tin DOCX.
        // Giữ nguyên tên extract_docx để mày đỡ lú.
        static bool extract_docx(const std::filesystem::path& docx_path,
                     const std::filesystem::path& output_dir,
                     std::ostream& diagnostic_output = std::cerr);
    };
}