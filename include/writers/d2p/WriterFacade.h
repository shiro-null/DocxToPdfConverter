#pragma once

#include "IDocumentWriter.h"
#include <filesystem>

namespace DocumentWriters {

class WriterDiagnostics;

class WriterFacade final : public IDocumentWriter {
public:
    explicit WriterFacade(WriterDiagnostics& diagnostics);

    bool write(const CoreLogic::DocumentDataOutput& document_data_output,
               const std::string& output_file_path) override;
    bool write(const CoreLogic::DocumentDataOutput& document_data_output,
               const std::filesystem::path& output_file_path);

private:
    WriterDiagnostics& diagnostics;
};

} // namespace DocumentWriters
