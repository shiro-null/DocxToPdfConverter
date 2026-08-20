#pragma once

#include <cstddef>
#include <ostream>
#include <string>

namespace DocumentWriters {

enum class WriterDiagnosticLevel { Info, Warning, Error };

struct WriterDiagnosticContext {
    std::size_t page_index = 0;
    std::size_t block_index = 0;
    std::string block_type;
};

class WriterDiagnostics {
public:
    explicit WriterDiagnostics(std::ostream& output_stream);

    void report(WriterDiagnosticLevel level,
                const std::string& message,
                const WriterDiagnosticContext* context = nullptr) const;

private:
    std::ostream& output_stream;
};

} // namespace DocumentWriters
