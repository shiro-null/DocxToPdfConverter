#include "readers/d2p/DocxUnzipper.h"

#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <miniz.h>
#include <string>
#include <system_error>
#include <vector>

namespace DocumentReaders {

namespace {

    constexpr mz_uint MAXIMUM_ALLOWED_ARCHIVE_ENTRY_COUNT = 10000U;
    constexpr std::uint64_t MAXIMUM_SINGLE_ENTRY_UNCOMPRESSED_BYTES = 256ULL * 1024ULL * 1024ULL;
    constexpr std::uint64_t MAXIMUM_TOTAL_UNCOMPRESSED_BYTES = 512ULL * 1024ULL * 1024ULL;
    constexpr std::uint64_t MINIMUM_BYTES_FOR_COMPRESSION_RATIO_CHECK = 10ULL * 1024ULL * 1024ULL;
    constexpr std::uint64_t MAXIMUM_ALLOWED_COMPRESSION_RATIO = 100ULL;

    bool is_path_within_base_directory(
        const std::filesystem::path& base_directory_path,
        const std::filesystem::path& candidate_file_path
    ) {
        const std::filesystem::path normalized_base_path = base_directory_path.lexically_normal();
        const std::filesystem::path normalized_candidate_path = candidate_file_path.lexically_normal();

        auto base_iterator = normalized_base_path.begin();
        auto candidate_iterator = normalized_candidate_path.begin();

        while (base_iterator != normalized_base_path.end()) {
            if (base_iterator->empty() || *base_iterator == ".") {
                ++base_iterator;
                continue;
            }
            if (candidate_iterator == normalized_candidate_path.end()) {
                return false;
            }
            if (*base_iterator != *candidate_iterator) {
                return false;
            }
            ++base_iterator;
            ++candidate_iterator;
        }

        return candidate_iterator != normalized_candidate_path.end();
    }

    bool try_resolve_safe_archive_entry_path(
        const std::filesystem::path& output_directory_path,
        const std::string& raw_archive_entry_name,
        std::filesystem::path& out_resolved_file_path
    ) {
        if (raw_archive_entry_name.empty()) {
            return false;
        }
        if (raw_archive_entry_name.find('\0') != std::string::npos) {
            return false;
        }

        std::string normalized_slash_entry_name = raw_archive_entry_name;
        for (char& character : normalized_slash_entry_name) {
            if (character == '\\') {
                character = '/';
            }
        }

        if (normalized_slash_entry_name.front() == '/') {
            return false;
        }

        std::size_t segment_start_index = 0;
        while (segment_start_index <= normalized_slash_entry_name.size()) {
            const std::size_t next_slash_index =
                normalized_slash_entry_name.find('/', segment_start_index);
            const std::string segment = (next_slash_index == std::string::npos)
                ? normalized_slash_entry_name.substr(segment_start_index)
                : normalized_slash_entry_name.substr(
                      segment_start_index,
                      next_slash_index - segment_start_index
                  );

            if (segment == ".." || segment.find(':') != std::string::npos) {
                return false;
            }

            if (next_slash_index == std::string::npos) {
                break;
            }
            segment_start_index = next_slash_index + 1;
        }

        const std::filesystem::path relative_entry_path =
            std::filesystem::u8path(normalized_slash_entry_name).lexically_normal();
        if (relative_entry_path.empty() ||
            relative_entry_path == "." ||
            relative_entry_path.is_absolute()) {
            return false;
        }

        const std::filesystem::path first_component = *relative_entry_path.begin();
        if (first_component == "..") {
            return false;
        }

        const std::filesystem::path resolved_candidate_path =
            (output_directory_path / relative_entry_path).lexically_normal();
        if (!is_path_within_base_directory(output_directory_path, resolved_candidate_path)) {
            return false;
        }

        out_resolved_file_path = resolved_candidate_path;
        return true;
    }

} // namespace

bool DocxUnzipper::extract_docx(
    const std::filesystem::path& docx_file_path,
    const std::filesystem::path& output_directory_path,
    std::ostream& diagnostic_output_stream
) {
    ReaderDiagnostics diagnostics(diagnostic_output_stream);
    std::ifstream input_file_stream(docx_file_path, std::ios::binary | std::ios::ate);
    if (!input_file_stream.is_open()) {
        diagnostics.report(
            ReaderDiagnosticLevel::Error,
            { "DocxUnzipper", "open", docx_file_path.generic_string(), "" },
            "Unable to open the DOCX file for reading."
        );
        return false;
    }

    const std::streamsize file_size = input_file_stream.tellg();
    if (file_size <= 0) {
        diagnostics.report(
            ReaderDiagnosticLevel::Error,
            { "DocxUnzipper", "read", docx_file_path.generic_string(), "" },
            "The DOCX file is empty or its size could not be determined."
        );
        return false;
    }
    input_file_stream.seekg(0, std::ios::beg);

    std::vector<char> file_buffer(static_cast<std::size_t>(file_size));
    if (input_file_stream.read(file_buffer.data(), file_size).fail()) {
        diagnostics.report(
            ReaderDiagnosticLevel::Error,
            { "DocxUnzipper", "read", docx_file_path.generic_string(), "" },
            "Failed to read the DOCX file."
        );
        return false;
    }

    mz_zip_archive zip_archive_data;
    std::memset(&zip_archive_data, 0, sizeof(zip_archive_data));

    if (!mz_zip_reader_init_mem(
            &zip_archive_data,
            file_buffer.data(),
            static_cast<std::size_t>(file_size),
            0
        )) {
        diagnostics.report(
            ReaderDiagnosticLevel::Error,
            { "DocxUnzipper", "zip", docx_file_path.generic_string(), "" },
            "Failed to initialize the ZIP reader."
        );
        return false;
    }

    const mz_uint number_of_files = mz_zip_reader_get_num_files(&zip_archive_data);
    if (number_of_files > MAXIMUM_ALLOWED_ARCHIVE_ENTRY_COUNT) {
        diagnostics.report(
            ReaderDiagnosticLevel::Error,
            { "DocxUnzipper", "security", docx_file_path.generic_string(), "" },
            "The number of entries in the ZIP archive exceeds the safety limit."
        );
        mz_zip_reader_end(&zip_archive_data);
        return false;
    }

    std::error_code create_root_error;
    std::filesystem::create_directories(output_directory_path, create_root_error);
    if (create_root_error) {
        diagnostics.report(
            ReaderDiagnosticLevel::Error,
            { "DocxUnzipper", "extract", docx_file_path.generic_string(), output_directory_path.generic_string() },
            "Unable to create the extraction destination directory."
        );
        mz_zip_reader_end(&zip_archive_data);
        return false;
    }

    std::uint64_t accumulated_uncompressed_bytes = 0;

    for (mz_uint file_index = 0; file_index < number_of_files; ++file_index) {
        mz_zip_archive_file_stat file_statistics;
        if (!mz_zip_reader_file_stat(&zip_archive_data, file_index, &file_statistics)) {
            continue;
        }
        if (mz_zip_reader_is_file_a_directory(&zip_archive_data, file_index) != 0) {
            continue;
        }

        const std::string current_file_name = file_statistics.m_filename;
        std::filesystem::path output_file_path;
        if (!try_resolve_safe_archive_entry_path(
                output_directory_path,
                current_file_name,
                output_file_path
            )) {
            diagnostics.report(
                ReaderDiagnosticLevel::Error,
                { "DocxUnzipper", "security", docx_file_path.generic_string(), current_file_name },
                "Rejected an unsafe path inside the ZIP archive (Zip Slip)."
            );
            mz_zip_reader_end(&zip_archive_data);
            return false;
        }

        const std::uint64_t entry_uncompressed_bytes =
            static_cast<std::uint64_t>(file_statistics.m_uncomp_size);
        const std::uint64_t entry_compressed_bytes =
            static_cast<std::uint64_t>(file_statistics.m_comp_size);

        const bool exceeds_single_entry_limit =
            entry_uncompressed_bytes > MAXIMUM_SINGLE_ENTRY_UNCOMPRESSED_BYTES;
        const bool exceeds_total_archive_limit =
            (MAXIMUM_TOTAL_UNCOMPRESSED_BYTES - accumulated_uncompressed_bytes) < entry_uncompressed_bytes;
        const bool exceeds_compression_ratio_limit =
            (entry_uncompressed_bytes > MINIMUM_BYTES_FOR_COMPRESSION_RATIO_CHECK) &&
            (entry_compressed_bytes == 0 ||
             (entry_uncompressed_bytes / entry_compressed_bytes) > MAXIMUM_ALLOWED_COMPRESSION_RATIO);

        if (exceeds_single_entry_limit || exceeds_total_archive_limit || exceeds_compression_ratio_limit) {
            diagnostics.report(
                ReaderDiagnosticLevel::Error,
                { "DocxUnzipper", "security", docx_file_path.generic_string(), current_file_name },
                "The uncompressed archive size exceeds the safety limit (possible ZIP bomb)."
            );
            mz_zip_reader_end(&zip_archive_data);
            return false;
        }

        accumulated_uncompressed_bytes += entry_uncompressed_bytes;

        std::error_code parent_directory_error;
        std::filesystem::create_directories(output_file_path.parent_path(), parent_directory_error);

        std::size_t uncompressed_data_size = 0;
        void* extracted_data_buffer =
            mz_zip_reader_extract_to_heap(&zip_archive_data, file_index, &uncompressed_data_size, 0);

        if (extracted_data_buffer != nullptr) {
            std::ofstream output_file_stream(output_file_path, std::ios::binary);
            if (output_file_stream.is_open()) {
                output_file_stream.write(
                    static_cast<const char*>(extracted_data_buffer),
                    static_cast<std::streamsize>(uncompressed_data_size)
                );
                output_file_stream.close();
            } else {
                diagnostics.report(
                    ReaderDiagnosticLevel::Warning,
                    { "DocxUnzipper", "extract", docx_file_path.generic_string(), current_file_name },
                    "Unable to create the output file."
                );
            }
            mz_free(extracted_data_buffer);
        } else if (uncompressed_data_size == 0) {
            std::ofstream output_file_stream(output_file_path, std::ios::binary);
            output_file_stream.close();
        }
    }

    mz_zip_reader_end(&zip_archive_data);
    return true;
}

} // namespace DocumentReaders