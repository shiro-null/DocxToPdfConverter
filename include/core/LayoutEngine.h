#pragma once
#include "DocumentData.h"
#include <podofo/podofo.h>
#include <podofo/main/PdfMemDocument.h> // Sửa lại tệp tin này, bắt buộc là PdfMemDocument
#include <podofo/main/PdfFont.h>     
#include <podofo/main/PdfTextState.h>

// Class responsible for calculating coordinates and layout for the document.
class LayoutEngine {
private:
    // Explicitly initialize variables to prevent garbage values.
    // Set standard A4 margins in PDF points (1 inch = 72 points).
    // A4 dimensions: Width = 595 points, Height = 842 points.
    float margin_left = 72.0f;
    float margin_right = 523.0f; // 595.0 - 72.0
    float margin_bottom = 72.0f;
    float margin_top = 770.0f;   // 842.0 - 72.0

    // Set the initial cursor coordinates to the top left corner of the page.
    float current_coordinate_x = 72.0f;
    float current_coordinate_y = 770.0f;

    OutputPage current_output_page;
    DocumentDataOutput total_document_output;

    // Declare the measurement document using PdfMemDocument, NOT PdfDocument
    PoDoFo::PdfMemDocument temporary_measurement_document;

    // Helper function: Save the current working page and reset parameters for a new page.
    void process_new_page_creation();

public:
    // Constructor to initialize the layout engine object.
    LayoutEngine();

    // Method to calculate coordinates and formatting for the entire input document.
    DocumentDataOutput calculate_document_layout(const DocumentDataInput& input_document_data);
};