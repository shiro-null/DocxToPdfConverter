#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <variant>
#include <filesystem>
#include "core/DocumentData.h"
#include "readers/IDocumentReader.h"
#include "readers/DocxUnzipper.h" // Include the unzipper header here
#include "core/LayoutEngine.h"
#include "writers/PdfWriter.h"

// The main function receives parameters from the outside when launching the program
int main(int argument_count, char* argument_values[]) {
    
    // Check if the user forgot to provide the DOCX file path
    if (argument_count < 2) {
        std::cerr << "Error: You have not provided the DOCX file path to process!\n";
        std::cerr << "Usage: DocxToPdfConverter <docx_file_path>\n";
        return 1;
    }

    // 1. Get the file path from the command line parameter entered by the user
    std::filesystem::path docx_file_path = argument_values[1];
    
    // Check if the file provided by the user actually exists on the hard drive
    if (std::filesystem::exists(docx_file_path) == false) {
        std::cerr << "Error: The file does not exist at the path: " << docx_file_path << "\n";
        return 1;
    }

    // Automatically analyze the path to create an extraction directory at the same level as the original file
    std::filesystem::path parent_directory = docx_file_path.parent_path();
    std::string file_name_without_extension = docx_file_path.stem().string();
    
    std::filesystem::path extracted_data_directory = parent_directory / "unzip" / file_name_without_extension;
    std::filesystem::path xml_file_path = extracted_data_directory / "word" / "document.xml";
    std::filesystem::path output_pdf_path = parent_directory / (file_name_without_extension + ".pdf");

    std::cout << "==================================================\n";
    std::cout << "PHASE 1: EXTRACT THE DOCX FILE\n";
    std::cout << "==================================================\n";
    
    // 2. Call the extraction function
    if (extract_docx(docx_file_path, extracted_data_directory) == false) {
        std::cerr << "Critical Error: Cannot extract the DOCX file!\n";
        return 1;
    }
    std::cout << "Extraction successful to directory: " << extracted_data_directory << "\n\n";

    std::cout << "==================================================\n";
    std::cout << "PHASE 2: READ AND ANALYZE XML CODE\n";
    std::cout << "==================================================\n";

    // 3. Read the content of the newly extracted XML file into memory
    std::ifstream xml_file_stream(xml_file_path.string());
    if (xml_file_stream.is_open() == false) {
        std::cerr << "Critical Error: Cannot open the XML file at path: " << xml_file_path << "\n";
        return 1;
    }
    
    std::stringstream data_buffer;
    data_buffer << xml_file_stream.rdbuf();
    std::string xml_content_string = data_buffer.str();
    xml_file_stream.close();

    // 4. Run the data analyzer
    DocumentDataInput input_document_data = parseWordDocument(xml_content_string);
    if (input_document_data.blocks.empty()) {
        std::cerr << "Warning: No content blocks were parsed from the DOCX XML.\n";
    }

    // 5. Print the results to the screen for verification
    int document_block_counter = 0;
    for (const auto& current_document_block : input_document_data.blocks) {
        document_block_counter++;
        std::cout << "[Document Block " << document_block_counter << "]: ";

        if (auto* text_paragraph = std::get_if<InputParagraph>(&current_document_block.element)) {
            for (const auto& text_string : text_paragraph->runs) {
                std::cout << text_string.text;
            }
        } 
        else if (auto* image_block = std::get_if<InputImage>(&current_document_block.element)) {
            std::cout << "[IMAGE]";
        } 
        else if (auto* table_block = std::get_if<InputTable>(&current_document_block.element)) {
            std::cout << "[TABLE]";
        }
        
        std::cout << "\n"; 
    }

    std::cout << "--------------------------------------------------\n";
    std::cout << "Completed! Successfully extracted " << input_document_data.blocks.size() << " data blocks.\n\n";

    std::cout << "==================================================\n";
    std::cout << "PHASE 3: CALCULATE LAYOUT COORDINATES (CORE TEST)\n";
    std::cout << "==================================================\n";

    // Wrap the layout calculation in a try-catch block to prevent crashes
    try {
        LayoutEngine document_layout_calculator;
        DocumentDataOutput final_layout_output = document_layout_calculator.calculate_document_layout(input_document_data);

        // 6. Print the calculated coordinates to the screen for verification
        int page_counter = 0;
        for (const auto& current_page : final_layout_output.pages) {
            page_counter = page_counter + 1;
            std::cout << "--- PAGE NUMBER " << page_counter << " ---\n";
            
            for (const auto& text_block : current_page.texts) {
                std::cout << "Coordinate (X: " << text_block.x << ", Y: " << text_block.y << ") | "
                          << "Font Size: " << text_block.font_size << " | "
                          << "Text: [" << text_block.text << "]\n";
            }
        }

        std::cout << "\n==================================================\n";
        std::cout << "PHASE 4: WRITE PDF FILE\n";
        std::cout << "==================================================\n";

        PdfWriter pdf_writer;
        if (pdf_writer.write(final_layout_output, output_pdf_path.string()) == false) {
            std::cerr << "Critical error in Phase 4: Failed to generate PDF output file.\n";
            return 1;
        }

        std::cout << "PDF output saved to: " << output_pdf_path << "\n";
    } 
    catch (const std::exception& error_message) {
        // If an error occurs, print it clearly to debug instead of crashing silently
        std::cerr << "Critical error in Phase 3: " << error_message.what() << "\n";
    } 
    catch (...) {
        std::cerr << "Unknown error in Phase 3 caused the system to crash!\n";
    }

    std::cout << "--------------------------------------------------\n";
    std::cout << "Program completed successfully!\n";

    return 0;
}