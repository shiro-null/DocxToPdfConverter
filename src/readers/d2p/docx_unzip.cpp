#include "readers/d2p/DocxUnzipper.h"
#include <iostream>
#include <filesystem>
#include <fstream>
#include <vector>
#include <string>
#include <miniz.h>

namespace fs = std::filesystem;
namespace DocumentReaders {
    bool DocxUnzipper::extract_docx(const fs::path& docx_path,
                                    const fs::path& output_dir,
                                    std::ostream& diagnostic_output) {
        ReaderDiagnostics diagnostics(diagnostic_output);
        std::ifstream input_file_stream(docx_path, std::ios::binary | std::ios::ate);
        if (input_file_stream.is_open() == false) {
            diagnostics.report(ReaderDiagnosticLevel::Error,
                               {"DocxUnzipper", "open", docx_path.generic_string(), ""},
                               "Khong the mo file docx de doc");
            return false;
        }
        
        std::streamsize file_size = input_file_stream.tellg();
        input_file_stream.seekg(0, std::ios::beg);
        
        std::vector<char> file_buffer(file_size);
        if (input_file_stream.read(file_buffer.data(), file_size).fail() == true) {
            diagnostics.report(ReaderDiagnosticLevel::Error,
                               {"DocxUnzipper", "read", docx_path.generic_string(), ""},
                               "Doc file docx that bai");
            return false;
        }

        mz_zip_archive zip_archive_data;
        memset(&zip_archive_data, 0, sizeof(zip_archive_data));

        if (mz_zip_reader_init_mem(&zip_archive_data, file_buffer.data(), file_size, 0) == false) {
            diagnostics.report(ReaderDiagnosticLevel::Error,
                               {"DocxUnzipper", "zip", docx_path.generic_string(), ""},
                               "Khoi tao bo giai nen zip that bai");
            return false;
        }

        fs::create_directories(output_dir);

        mz_uint number_of_files = mz_zip_reader_get_num_files(&zip_archive_data);
        for (mz_uint file_index = 0; file_index < number_of_files; file_index++) {
            mz_zip_archive_file_stat file_stats;
            if (mz_zip_reader_file_stat(&zip_archive_data, file_index, &file_stats) == false) {
                continue;
            }
            if (mz_zip_reader_is_file_a_directory(&zip_archive_data, file_index) != 0) {
                continue;
            }

            // SỬ DỤNG HÀM CỦA C++ ĐỂ GHÉP ĐƯỜNG DẪN TRÁNH BỊ LỖI DẤU XUYỆC TRÊN WINDOWS
            std::string current_file_name = file_stats.m_filename;
            fs::path output_file_path = output_dir / fs::u8path(current_file_name);
            fs::create_directories(output_file_path.parent_path());

            // TƯỚC QUYỀN GHI FILE CỦA MINIZ, BẮT NÓ ÓI DỮ LIỆU RA BỘ NHỚ RAM
            size_t uncompressed_data_size = 0;
            void* extracted_data_buffer = mz_zip_reader_extract_to_heap(&zip_archive_data, file_index, &uncompressed_data_size, 0);
            
            if (extracted_data_buffer != nullptr) {
                // TỰ TAY DÙNG OFSTREAM XỊN CỦA C++ ĐỂ GHI FILE XUỐNG ĐĨA
                std::ofstream output_file_stream(output_file_path, std::ios::binary);
                if (output_file_stream.is_open() == true) {
                    output_file_stream.write(static_cast<const char*>(extracted_data_buffer), uncompressed_data_size);
                    output_file_stream.close();
                } else {
                    diagnostics.report(ReaderDiagnosticLevel::Warning,
                                       {"DocxUnzipper", "extract", docx_path.generic_string(), current_file_name},
                                       "Khong the tao file con");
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
}