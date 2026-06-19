#include <iostream>
#include <filesystem>
#include <fstream>
#include <vector>
#include <string>
#include <miniz.h>

namespace fs = std::filesystem;

bool extract_docx(const fs::path& docx_path, const fs::path& output_dir) {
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

int main() {
    // Use the EXACT full paths so the computer can't get confused
    fs::path input_dir = "../../test_data"; 
    fs::path output_base_dir = "../../test_data/unzip"; 

    if (!fs::exists(input_dir)) {
        std::cerr << "[FATAL] Input directory does not exist: " << input_dir << "\n";
        return 1;
    }

    fs::create_directories(output_base_dir);
    
    std::cout << "Starting DOCX extraction...\n";
    std::cout << "Source: " << fs::absolute(input_dir) << "\n";
    std::cout << "Target: " << fs::absolute(output_base_dir) << "\n\n";

    int success_count = 0;
    int fail_count = 0;

    for (const auto& entry : fs::directory_iterator(input_dir)) {
        if (entry.is_regular_file() && entry.path().extension() == ".docx") {
            fs::path docx_path = entry.path();
            
            // Create a unique subfolder for each docx
            fs::path out_dir = output_base_dir / docx_path.stem();
            
            std::cout << "Extracting: " << docx_path.filename().string() << " ... ";
            
            if (extract_docx(docx_path, out_dir)) {
                std::cout << "SUCCESS\n";
                success_count++;
            } else {
                std::cout << "FAILED\n";
                fail_count++;
            }
        }
    }

    std::cout << "\nDone! Success: " << success_count << ", Failed: " << fail_count << "\n";
    return 0;
}