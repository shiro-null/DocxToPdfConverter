#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <variant>
#include "core/DocumentData.h"

// Khai báo trước (Forward declaration) để main biết hàm này nằm ở file khác
DocumentDataInput parseWordDocument(const std::string& xml_content);

int main() {
    // Point this to the EXACT path of your unzipped document.xml
    std::string xml_path = "C:/Git_projects/tool_pdf/convert_pdf/test_data/unzip/BM.01-QT.XN.202-Carcinoma nguyên phát ở CTC trên mẫu khoét chóp CTC/word/document.xml";

    // 1. Read the XML file into a string
    std::ifstream file(xml_path);
    if (!file.is_open()) {
        std::cerr << "Failed to open file: " << xml_path << "\n";
        return 1;
    }
    
    std::stringstream buffer;
    buffer << file.rdbuf();
    std::string xml_content = buffer.str();
    file.close();

    std::cout << "Starting to parse document.xml...\n";
    std::cout << "--------------------------------------------------\n";

    // 2. Run the parser
    DocumentDataInput data = parseWordDocument(xml_content);

    // 3. Print the results to the console to verify
    int block_count = 0;
    for (const auto& block : data.blocks) {
        block_count++;
        std::cout << "[Block " << block_count << "]: ";

        // Use std::get_if to safely check the variant
        if (auto* para = std::get_if<InputParagraph>(&block.element)) {
            for (const auto& run : para->runs) {
                std::cout << run.text;
            }
        } 
        else if (auto* img = std::get_if<InputImage>(&block.element)) {
            std::cout << "[IMAGE]";
        } 
        else if (auto* tbl = std::get_if<InputTable>(&block.element)) {
            std::cout << "[TABLE]";
        }
        
        std::cout << "\n"; 
    }

    std::cout << "--------------------------------------------------\n";
    std::cout << "Done! Extracted " << data.blocks.size() << " blocks.\n";

    return 0;
}