#pragma once

#include <filesystem>
#include <functional>

namespace DocumentWriters {

class OutputFileSink {
public:
    bool write_atomically(const std::filesystem::path& output_path,
                          const std::function<void(const std::filesystem::path&)>& write_temporary_file) const;
};

} // namespace DocumentWriters
