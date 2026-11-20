#include "writers/d2p/PdfWriter.h"

#include <iostream>

namespace DocumentWriters {

PdfWriter::PdfWriter()
    : diagnostics(std::cerr), writer_facade(diagnostics) {
}

bool PdfWriter::write(const CoreLogic::DocumentDataOutput& document_data_output,
                      const std::string& output_file_path) {
    return writer_facade.write(document_data_output, output_file_path);
}

bool PdfWriter::write(const CoreLogic::DocumentDataOutput& document_data_output,
                      const std::filesystem::path& output_file_path) {
    return writer_facade.write(document_data_output, output_file_path);
}

} // namespace DocumentWriters
