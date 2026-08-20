#pragma once

#include "core/d2p/DocumentData.h"

namespace DocumentWriters {

class WriterDiagnostics;

class OutputContractValidator {
public:
    bool validate(const CoreLogic::DocumentDataOutput& document,
                  const std::string& output_file_path,
                  const WriterDiagnostics& diagnostics) const;
};

} // namespace DocumentWriters
