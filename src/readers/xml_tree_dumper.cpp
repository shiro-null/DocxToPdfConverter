#include <iostream>
#include <fstream>
#include <vector>
#include <string>
#include <filesystem>
#include "miniz.h"
#include "pugixml.hpp"

namespace fs = std::filesystem;

// Hàm đệ quy để duyệt cây XML và ghi cấu trúc vào luồng tệp đầu ra
void export_xml_tree(pugi::xml_node node, std::ofstream& out_file, int depth = 0) {
    if (!node) return;

    for (int i = 0; i < depth; ++i) {
        out_file << "  ";
    }

    out_file << "<" << node.name() << ">\n";

    for (pugi::xml_node child = node.first_child(); child; child = child.next_sibling()) {
        if (child.type() == pugi::node_element) {
            export_xml_tree(child, out_file, depth + 1);
        }
    }
}

int main() {
    std::string target_dir = "test_data";
    std::string output_dir = "test_data/unzip";

    // 1. Tự động kiểm tra và tạo thư mục đầu ra nếu chưa tồn tại
    if (!fs::exists(output_dir)) {
        fs::create_directories(output_dir);
    }

    std::cout << "BAT DAU QUET THU MUC: " << target_dir << "\n";
    std::cout << "--------------------------------------------------\n";
    
    int success_count = 0;

    // 2. Lặp qua tất cả các thành phần trong thư mục test_data
    for (const auto& entry : fs::directory_iterator(target_dir)) {
        // Chỉ xử lý các tệp thông thường và có đuôi mở rộng là .docx
        if (entry.is_regular_file() && entry.path().extension() == ".docx") {
            
            std::string docx_path = entry.path().string();
            // Lấy tên tệp gốc bỏ đi phần đuôi .docx để làm tên tệp txt
            std::string base_name = entry.path().stem().string();
            std::string output_txt_path = output_dir + "/" + base_name + "_tree.txt";

            std::cout << "-> Dang xu ly: " << entry.path().filename().string() << "\n";

            mz_zip_archive zip_archive;
            memset(&zip_archive, 0, sizeof(zip_archive));

            // Khởi tạo đọc tệp ZIP
            if (!mz_zip_reader_init_file(&zip_archive, docx_path.c_str(), 0)) {
                std::cerr << "   [Loi] Khong the mo tep.\n";
                continue; // Bỏ qua tệp lỗi, tiếp tục vòng lặp
            }

            int file_index = mz_zip_reader_locate_file(&zip_archive, "word/document.xml", nullptr, 0);
            if (file_index < 0) {
                std::cerr << "   [Loi] Khong tim thay 'word/document.xml'.\n";
                mz_zip_reader_end(&zip_archive);
                continue;
            }

            size_t uncomp_size = 0;
            void* buffer = mz_zip_reader_extract_file_to_heap(&zip_archive, "word/document.xml", &uncomp_size, 0);
            
            if (!buffer) {
                std::cerr << "   [Loi] Khong the giai nen du lieu XML.\n";
                mz_zip_reader_end(&zip_archive);
                continue;
            }

            pugi::xml_document doc;
            pugi::xml_parse_result result = doc.load_buffer(buffer, uncomp_size);

            if (!result) {
                std::cerr << "   [Loi] Phieu doc XML that bai.\n";
                mz_free(buffer);
                mz_zip_reader_end(&zip_archive);
                continue;
            }

            std::ofstream out_file(output_txt_path);
            if (out_file.is_open()) {
                out_file << "CAU TRUC CAY XML CUA TEP: " << entry.path().filename().string() << "\n";
                out_file << "==================================================\n";
                export_xml_tree(doc.root(), out_file);
                out_file.close();
                
                std::cout << "   [Thanh cong] Da xuat ra: " << output_txt_path << "\n";
                success_count++;
            } else {
                std::cerr << "   [Loi] Khong the tao tep txt dau ra.\n";
            }

            // Dọn dẹp bộ nhớ cho tệp hiện tại trước khi qua vòng lặp tiếp theo
            mz_free(buffer);
            mz_zip_reader_end(&zip_archive);
        }
    }
    
    std::cout << "--------------------------------------------------\n";
    std::cout << "HOAN TAT! Da xu ly thanh cong " << success_count << " tep Word.\n";

    return 0;
}