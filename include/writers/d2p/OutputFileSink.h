#pragma once

#include <filesystem>
#include <functional>
#include <string>

namespace DocumentWriters {

struct OutputWriteResult {
    bool success = false;
    std::string error_message;
};

class OutputFileSink {
public:
    OutputWriteResult write_atomically(
        const std::filesystem::path& output_path,
        const std::function<void(const std::filesystem::path&)>& write_temporary_file) const;
};

} // namespace DocumentWriters
