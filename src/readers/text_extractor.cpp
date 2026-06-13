#include <iostream>
#include <fstream>
#include <vector>
#include <string>
#include <filesystem>
#include "miniz.h"
#include "pugixml.hpp"

namespace fs = std::filesystem;

// Hàm đệ quy trích xuất văn bản, hỗ trợ nhận diện ngắt dòng và khoảng thụt lề (Tab)
void extract_formatted_text(pugi::xml_node node, std::ofstream& out_file) {
    if (!node) return;

    for (pugi::xml_node child = node.first_child(); child; child = child.next_sibling()) {
        std::string node_name = child.name();

        if (node_name == "w:p") {
            // Khi gặp thẻ Paragraph, tiếp tục trích xuất nội dung bên trong
            extract_formatted_text(child, out_file);
            // Kết thúc đoạn văn, thực hiện ngắt dòng để giữ đúng bố cục của Word
            out_file << "\n";
        } 
        else if (node_name == "w:t") {
            // Ghi nội dung chuỗi văn bản vào tệp
            out_file << child.child_value();
        } 
        else if (node_name == "w:tab") {
            // Khi gặp thẻ Tab, ghi ký tự tab để mô phỏng khoảng cách thụt lề
            out_file << "\t";
        }
        else {
            // Bỏ qua các thẻ định dạng không cần thiết và tiếp tục đệ quy
            extract_formatted_text(child, out_file);
        }
    }
}

int main() {
    std::string target_dir = "test_data";
    std::string output_dir = "test_data/unzip";

    // Khởi tạo thư mục đầu ra nếu chưa tồn tại
    if (!fs::exists(output_dir)) {
        fs::create_directories(output_dir);
    }

    std::cout << "Bat dau quet va trich xuat van ban (giu bo cuc)...\n";
    std::cout << "--------------------------------------------------\n";
    int success_count = 0;

    for (const auto& entry : fs::directory_iterator(target_dir)) {
        if (entry.is_regular_file() && entry.path().extension() == ".docx") {
            
            std::string docx_path = entry.path().string();
            std::string base_name = entry.path().stem().string();
            // Đổi tên tệp đầu ra để không bị trùng với tệp xuất cấu trúc cây XML
            std::string output_txt_path = output_dir + "/" + base_name + "_formatted_text.txt";

            mz_zip_archive zip_archive;
            memset(&zip_archive, 0, sizeof(zip_archive));

            if (!mz_zip_reader_init_file(&zip_archive, docx_path.c_str(), 0)) {
                std::cerr << "   [Loi] Khong the mo tep: " << entry.path().filename().string() << "\n";
                continue;
            }

            int file_index = mz_zip_reader_locate_file(&zip_archive, "word/document.xml", nullptr, 0);
            if (file_index < 0) {
                mz_zip_reader_end(&zip_archive);
                continue;
            }

            size_t uncomp_size = 0;
            void* buffer = mz_zip_reader_extract_file_to_heap(&zip_archive, "word/document.xml", &uncomp_size, 0);
            
            if (!buffer) {
                mz_zip_reader_end(&zip_archive);
                continue;
            }

            pugi::xml_document doc;
            pugi::xml_parse_result result = doc.load_buffer(buffer, uncomp_size);

            if (result) {
                std::ofstream out_file(output_txt_path);
                if (out_file.is_open()) {
                    // Xuất tiêu đề tệp
                    out_file << "NOI DUNG VAN BAN: " << entry.path().filename().string() << "\n";
                    out_file << "==================================================\n\n";
                    
                    // Gọi hàm trích xuất
                    extract_formatted_text(doc.root(), out_file);
                    
                    out_file.close();
                    std::cout << "-> Da trich xuat bo cuc: " << output_txt_path << "\n";
                    success_count++;
                }
            }

            mz_free(buffer);
            mz_zip_reader_end(&zip_archive);
        }
    }
    
    std::cout << "--------------------------------------------------\n";
    std::cout << "Hoan tat! Da xu ly thanh cong " << success_count << " tep Word.\n";
    return 0;
}