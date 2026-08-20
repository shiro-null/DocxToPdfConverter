#include "writers/d2p/OutputFileSink.h"

#include <chrono>
#include <string>
#include <system_error>

#ifdef _WIN32
#include <Windows.h>
#endif

namespace DocumentWriters {
namespace {

std::filesystem::path make_temporary_path(const std::filesystem::path& output_path) {
    const auto nonce = std::chrono::steady_clock::now().time_since_epoch().count();
    return output_path.parent_path() /
        (output_path.filename().string() + ".writing-" + std::to_string(nonce) + ".tmp");
}

} // namespace

bool OutputFileSink::write_atomically(
    const std::filesystem::path& output_path,
    const std::function<void(const std::filesystem::path&)>& write_temporary_file) const {
    std::error_code error;
    if (output_path.has_parent_path()) {
        std::filesystem::create_directories(output_path.parent_path(), error);
        if (error) {
            return false;
        }
    }

    const std::filesystem::path temporary_path = make_temporary_path(output_path);
    try {
        write_temporary_file(temporary_path);

#ifdef _WIN32
        if (!MoveFileExW(temporary_path.c_str(), output_path.c_str(),
                         MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            std::filesystem::remove(temporary_path, error);
            return false;
        }
#else
        std::filesystem::rename(temporary_path, output_path, error);
        if (error) {
            std::filesystem::remove(temporary_path, error);
            return false;
        }
#endif
        return true;
    } catch (...) {
        std::filesystem::remove(temporary_path, error);
        return false;
    }
}

} // namespace DocumentWriters
