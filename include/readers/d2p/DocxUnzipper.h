#pragma once

#include <filesystem>
#include <iostream>

#include "readers/d2p/ReaderDiagnostics.h"

namespace DocumentReaders {

    class DocxUnzipper {
    public:
        static bool extract_docx(
            const std::filesystem::path& docx_file_path,
            const std::filesystem::path& output_directory_path,
            std::ostream& diagnostic_output_stream = std::cerr
        );
    };

} // namespace DocumentReaders