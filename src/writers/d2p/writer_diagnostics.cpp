#include "writers/d2p/WriterDiagnostics.h"

#include <iostream>

namespace DocumentWriters {

WriterDiagnostics::WriterDiagnostics(std::ostream& output_stream)
    : output_stream(output_stream) {
}

void WriterDiagnostics::report(WriterDiagnosticLevel level,
                               const std::string& message,
                               const WriterDiagnosticContext* context) const {
    const char* level_name = "INFO";
    if (level == WriterDiagnosticLevel::Warning) {
        level_name = "WARN";
    } else if (level == WriterDiagnosticLevel::Error) {
        level_name = "ERROR";
    }

    output_stream << "[PdfWriter][" << level_name << "]";
    if (context != nullptr) {
        output_stream << "[page=" << context->page_index
                      << "][block=" << context->block_type << "#" << context->block_index << "]";
    }
    output_stream << " " << message << '\n';
}

} // namespace DocumentWriters
