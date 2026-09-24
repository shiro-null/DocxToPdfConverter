#pragma once

#include <ostream>
#include <string>

namespace DocumentReaders {

enum class ReaderDiagnosticLevel { Info, Warning, Error };

struct ReaderDiagnosticContext {
    std::string component;
    std::string phase;
    std::string source;
    std::string part;
};

class ReaderDiagnostics {
public:
    explicit ReaderDiagnostics(std::ostream& output_stream);

    void report(ReaderDiagnosticLevel level,
                const ReaderDiagnosticContext& context,
                const std::string& message) const;

private:
    std::ostream& output_stream;
};

} // namespace DocumentReaders
