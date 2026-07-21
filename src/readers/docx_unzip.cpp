#include "../../include/readers/DocxUnzipper.h" // Thêm dòng này!
#include <iostream>
#include <filesystem>
#include <fstream>
#include <vector>
#include <string>
#include <miniz.h>

namespace fs = std::filesystem;
namespace DocumentReaders {
    bool DocxUnzipper::extract_docx(const fs::path& docx_path, const fs::path& output_dir) {
    // 1. Read the .docx file into memory to avoid Windows UTF-8/ANSI path issues with miniz
    std::ifstream file(docx_path, std::ios::binary | std::ios::ate);
    if (!file.is_open()) {
        std::cerr << "[ERROR] Failed to open file: " << docx_path << "\n";
        return false;
    }
    
    std::streamsize size = file.tellg();
    file.seekg(0, std::ios::beg);
    
    std::vector<char> buffer(size);
    if (!file.read(buffer.data(), size)) {
        std::cerr << "[ERROR] Failed to read file into memory: " << docx_path << "\n";
        return false;
    }

    // 2. Initialize miniz zip reader from memory
    mz_zip_archive zip_archive;
    memset(&zip_archive, 0, sizeof(zip_archive));

    if (!mz_zip_reader_init_mem(&zip_archive, buffer.data(), size, 0)) {
        std::cerr << "[ERROR] Failed to parse zip archive: " << docx_path << "\n";
        return false;
    }

    // 3. Create the output directory for this specific docx
    fs::create_directories(output_dir);

    // 4. Extract all files
    mz_uint num_files = mz_zip_reader_get_num_files(&zip_archive);
    for (mz_uint i = 0; i < num_files; i++) {
        mz_zip_archive_file_stat file_stat;
        if (!mz_zip_reader_file_stat(&zip_archive, i, &file_stat)) {
            continue;
        }

        // Skip directory entries (we create them dynamically via filesystem)
        if (mz_zip_reader_is_file_a_directory(&zip_archive, i)) {
            continue;
        }

        std::string filename = file_stat.m_filename;
        fs::path out_path = output_dir / filename;

        // Create parent folders (e.g., word/, docProps/) if they don't exist
        fs::create_directories(out_path.parent_path());

        // Extract the file to disk
        if (!mz_zip_reader_extract_to_file(&zip_archive, i, out_path.string().c_str(), 0)) {
            std::cerr << "[WARN] Failed to extract: " << filename << "\n";
        }
    }

    mz_zip_reader_end(&zip_archive);
    return true;
}
}
