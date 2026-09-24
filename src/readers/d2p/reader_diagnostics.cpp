#include "readers/d2p/ReaderDiagnostics.h"

#include "core/d2p/DiagnosticLog.h"

namespace DocumentReaders {

ReaderDiagnostics::ReaderDiagnostics(std::ostream& output_stream)
    : output_stream(output_stream) {
}

void ReaderDiagnostics::report(ReaderDiagnosticLevel level,
                               const ReaderDiagnosticContext& context,
                               const std::string& message) const {
    const char* level_name = "INFO";
    if (level == ReaderDiagnosticLevel::Warning) {
        level_name = "WARN";
    } else if (level == ReaderDiagnosticLevel::Error) {
        level_name = "ERROR";
    }

    output_stream << "[" << context.component << "][" << level_name << "]"
                  << "[phase=" << context.phase << "]";
    if (context.source.empty() == false) {
        output_stream << "[source=" << context.source << "]";
    }
    if (context.part.empty() == false) {
        output_stream << "[part=" << context.part << "]";
    }
    output_stream << " " << message << '\n';

    CoreLogic::DiagnosticLog::append(
        context.component,
        std::string("level=") + level_name
            + " phase=" + context.phase
            + (context.source.empty() ? "" : " source=" + context.source)
            + (context.part.empty() ? "" : " part=" + context.part)
            + " message=" + message);
}

} // namespace DocumentReaders
