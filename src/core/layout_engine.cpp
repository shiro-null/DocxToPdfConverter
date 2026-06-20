// In this LayoutEngine file, I will write functions to receive raw text strings from the Reader.
// Then, I apply the division by 20 formula (PDF_pt = Word_Twips / 20) to calculate the actual x, y coordinates.
// Align and check if the text has reached the end of the page margin, if so, automatically add to the y coordinate to move to a new line.
// After the calculation is complete, put it into the DocumentData object.

#include "../../include/core/LayoutEngine.h"
#include <podofo/podofo.h>
#include <iostream>

// Helper function: Save the current working page and reset parameters for a new page.
void LayoutEngine::process_new_page_creation() {
    total_document_output.pages.push_back(current_output_page);
    current_output_page.texts.clear();
    current_output_page.images.clear();
    current_output_page.lines.clear();
    
    // Reset the cursor coordinates to the top left corner of the new page.
    current_coordinate_y = margin_top;
    current_coordinate_x = margin_left;
}

// Constructor to initialize the layout engine object.
LayoutEngine::LayoutEngine() {
    current_coordinate_x = margin_left;
    current_coordinate_y = margin_top;
}

// Method to calculate coordinates and formatting for the entire input document.
DocumentDataOutput LayoutEngine::calculate_document_layout(const DocumentDataInput& input_document_data) {
    
    // Iterate through all input data blocks.
    for (const auto& current_document_block : input_document_data.blocks) {
        
        // Check if the current data block is a text paragraph.
        if (auto* input_paragraph = std::get_if<InputParagraph>(&current_document_block.element)) {
            
            // Iterate through each small text component inside the paragraph.
            for (const auto& input_text_run : input_paragraph->runs) {
                
                // Handle the case where the user actively breaks the line with the Enter key.
                if (input_text_run.text == "\n") {
                    current_coordinate_y = current_coordinate_y - (input_text_run.font_size * 1.5f);
                    current_coordinate_x = margin_left;
                    continue;
                }

                // 1. Initialize font via PoDoFo 0.10.x font manager
                PoDoFo::PdfFont* measurement_font = temporary_measurement_document.GetFonts().SearchFont(input_text_run.font_family);

                // Fallback to Arial if the requested font is missing to prevent system crashes
                if (measurement_font == nullptr) {
                    measurement_font = temporary_measurement_document.GetFonts().SearchFont("Arial");
                }

                float text_string_width = 0.0f;

                // 2. Final safeguard: If still null, calculate roughly; otherwise use PoDoFo tool
                if (measurement_font == nullptr) {
                    // Rough calculation: Average character width is about half the font size
                    text_string_width = input_text_run.text.length() * (input_text_run.font_size * 0.5f);
                } else {
                    PoDoFo::PdfTextState current_text_state;
                    current_text_state.FontSize = input_text_run.font_size;
                    text_string_width = measurement_font->GetStringLength(input_text_run.text, current_text_state);
                }
                
                // Check for right margin overflow condition (Word Wrap).
                if (current_coordinate_x + text_string_width > margin_right) {
                    current_coordinate_y = current_coordinate_y - (input_text_run.font_size * 1.5f);
                    current_coordinate_x = margin_left;
                }

                // Check for bottom margin overflow condition (Page Break).
                if (current_coordinate_y < margin_bottom) {
                    process_new_page_creation();
                }

                // Initialize the output object for the text block whose coordinates have been determined.
                OutputTextBlock finalized_text_block;
                finalized_text_block.text = input_text_run.text;
                finalized_text_block.font_family = input_text_run.font_family;
                finalized_text_block.font_size = input_text_run.font_size;
                finalized_text_block.is_bold = input_text_run.is_bold;
                finalized_text_block.is_italic = input_text_run.is_italic;
                finalized_text_block.is_underline = input_text_run.is_underline;
                finalized_text_block.x = current_coordinate_x;
                finalized_text_block.y = current_coordinate_y;

                current_output_page.texts.push_back(finalized_text_block);

                // Move the cursor to the right to prepare for the next text string.
                current_coordinate_x = current_coordinate_x + text_string_width;
            }
            
            // At the end of a paragraph, the cursor needs to be moved to a new line.
            current_coordinate_y = current_coordinate_y - 20.0f; 
            current_coordinate_x = margin_left;
        }
        // Processing branches for InputImage and InputTable will be expanded here in the future.
    }

    // Ensure the last page is added to the overall result list.
    process_new_page_creation();

    return total_document_output;
}