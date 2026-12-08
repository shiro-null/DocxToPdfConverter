#include "readers/d2p/ReaderDiagnostics.h"

#include "core/d2p/LayoutLogger.h"

namespace DocumentReaders {

ReaderDiagnostics::ReaderDiagnostics(std::ostream& output_stream)
    : output_stream(output_stream) {
}

void ReaderDiagnostics::report(
    ReaderDiagnosticLevel level,
    const ReaderDiagnosticContext& context,
    const std::string& message
) const {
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

    const std::string structured_message =
        std::string("phase=") + context.phase
        + (context.source.empty() ? "" : " source=" + context.source)
        + (context.part.empty() ? "" : " part=" + context.part)
        + " message=" + message;

    CoreLogic::LayoutLogger& global_logger = CoreLogic::LayoutLogger::get_global_logger_instance();
    if (level == ReaderDiagnosticLevel::Error) {
        global_logger.log_error(context.component, structured_message);
    } else if (level == ReaderDiagnosticLevel::Warning) {
        global_logger.log_warning(context.component, structured_message);
    } else {
        global_logger.log_info(context.component, structured_message);
    }
}

} // namespace DocumentReaders