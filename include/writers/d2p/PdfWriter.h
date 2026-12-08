#pragma once
#include "IDocumentWriter.h"
#include "WriterDiagnostics.h"
#include "WriterFacade.h"
#include <filesystem>

namespace DocumentWriters {

    // Compatibility facade retained for existing callers.
    class PdfWriter : public IDocumentWriter {
    public:
        PdfWriter();
        ~PdfWriter() override = default;

        // Triển khai phương thức xuất tài liệu từ lớp giao diện cơ sở.
        bool write(const CoreLogic::DocumentDataOutput& document_data_output, const std::string& output_file_path) override;
        bool write(const CoreLogic::DocumentDataOutput& document_data_output,
                   const std::filesystem::path& output_file_path);

    private:
        WriterDiagnostics diagnostics;
        WriterFacade writer_facade;
    };

} // Kết thúc không gian tên DocumentWriters
