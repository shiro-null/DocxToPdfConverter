#include "core/d2p/PageManager.h"
#include <iostream>

namespace CoreLogic {

    namespace {
        void save_current_page_to_output_if_not_empty(
            const OutputPage& current_page_reference, 
            DocumentDataOutput& document_output_reference
        ) {
            if (current_page_reference.text_blocks.empty() == false || 
                current_page_reference.image_blocks.empty() == false || 
                current_page_reference.line_blocks.empty() == false ||
                current_page_reference.rectangle_blocks.empty() == false) {
                
                document_output_reference.output_pages.push_back(current_page_reference);
            }
        }

        void stamp_bands_onto_page(
            const OutputPage& header_band, 
            const OutputPage& footer_band, 
            OutputPage& target_page
        ) {
            target_page.text_blocks.insert(
                target_page.text_blocks.end(),
                header_band.text_blocks.begin(), 
                header_band.text_blocks.end()
            );
            target_page.text_blocks.insert(
                target_page.text_blocks.end(),
                footer_band.text_blocks.begin(), 
                footer_band.text_blocks.end()
            );
            target_page.image_blocks.insert(
                target_page.image_blocks.end(),
                header_band.image_blocks.begin(), 
                header_band.image_blocks.end()
            );
            target_page.image_blocks.insert(
                target_page.image_blocks.end(),
                footer_band.image_blocks.begin(), 
                footer_band.image_blocks.end()
            );
            target_page.line_blocks.insert(
                target_page.line_blocks.end(),
                header_band.line_blocks.begin(), 
                header_band.line_blocks.end()
            );
            target_page.line_blocks.insert(
                target_page.line_blocks.end(),
                footer_band.line_blocks.begin(), 
                footer_band.line_blocks.end()
            );
            target_page.rectangle_blocks.insert(
                target_page.rectangle_blocks.end(),
                header_band.rectangle_blocks.begin(), 
                header_band.rectangle_blocks.end()
            );
            target_page.rectangle_blocks.insert(
                target_page.rectangle_blocks.end(),
                footer_band.rectangle_blocks.begin(), 
                footer_band.rectangle_blocks.end()
            );
        }
    }

    PageManager::PageManager() {
        reset_page_manager_state();
    }

    void PageManager::initialize_page_manager_configuration(const PageSetup& input_page_setup) {
        if (input_page_setup.page_width_in_points <= 0.0f || input_page_setup.page_height_in_points <= 0.0f) {
            record_layout_diagnostic_entry(
                DiagnosticSeverityLevel::Critical,
                "PageManager",
                "Kich thuoc trang giay khong hop le tu XML: width=" + 
                std::to_string(input_page_setup.page_width_in_points) + ", height=" + 
                std::to_string(input_page_setup.page_height_in_points)
            );
        }

        current_page_setup = input_page_setup;
        reset_page_manager_state();
    }

    void PageManager::install_header_footer_bands(
        const OutputPage& input_header_band, 
        const OutputPage& input_footer_band
    ) {
        header_band = input_header_band;
        footer_band = input_footer_band;
        stamp_bands_onto_page(header_band, footer_band, current_output_page);
    }

    void PageManager::reset_page_manager_state() {
        document_data_output.output_pages.clear();
        document_data_output.diagnostic_records.clear();
        current_output_page = OutputPage();
        
        current_output_page.page_width_in_points = current_page_setup.page_width_in_points;
        current_output_page.page_height_in_points = current_page_setup.page_height_in_points;

        stamp_bands_onto_page(header_band, footer_band, current_output_page);

        current_coordinate_y = current_page_setup.page_height_in_points - current_page_setup.margin_top_in_points;
    }

    void PageManager::process_new_page_creation() {
        save_current_page_to_output_if_not_empty(current_output_page, document_data_output);
        
        current_output_page = OutputPage();
        current_output_page.page_width_in_points = current_page_setup.page_width_in_points;
        current_output_page.page_height_in_points = current_page_setup.page_height_in_points;

        stamp_bands_onto_page(header_band, footer_band, current_output_page);

        current_coordinate_y = current_page_setup.page_height_in_points - current_page_setup.margin_top_in_points;
    }

    float PageManager::get_margin_left_coordinate() const {
        return current_page_setup.margin_left_in_points;
    }

    float PageManager::get_margin_right_coordinate() const {
        return current_page_setup.page_width_in_points - current_page_setup.margin_right_in_points;
    }

    float PageManager::get_margin_top_coordinate() const {
        return current_page_setup.page_height_in_points - current_page_setup.margin_top_in_points;
    }

    float PageManager::get_margin_bottom_coordinate() const {
        return current_page_setup.margin_bottom_in_points;
    }

    float PageManager::get_current_coordinate_y() const {
        return current_coordinate_y;
    }

    void PageManager::set_current_coordinate_y(float new_coordinate_y) {
        current_coordinate_y = new_coordinate_y;
    }

    void PageManager::decrease_current_coordinate_y(float delta_y) {
        current_coordinate_y = current_coordinate_y - delta_y;
    }

    void PageManager::add_text_block_to_current_page(const OutputTextBlock& text_block) {
        current_output_page.text_blocks.push_back(text_block);
    }

    void PageManager::add_image_block_to_current_page(const OutputImage& image_block) {
        current_output_page.image_blocks.push_back(image_block);
    }

    void PageManager::add_line_block_to_current_page(const OutputLine& line_block) {
        current_output_page.line_blocks.push_back(line_block);
    }

    void PageManager::add_rectangle_block_to_current_page(const OutputRectangle& rectangle_block_information) {
        current_output_page.rectangle_blocks.push_back(rectangle_block_information);
    }

    void PageManager::record_layout_diagnostic_entry(
        DiagnosticSeverityLevel severity_level,
        const std::string& component_name,
        const std::string& error_message,
        float coordinate_x,
        float coordinate_y
    ) {
        LayoutDiagnosticRecord diagnostic_record;
        diagnostic_record.severity_level = severity_level;
        diagnostic_record.component_name = component_name;
        diagnostic_record.error_message = error_message;
        diagnostic_record.page_index = document_data_output.output_pages.size() + 1;
        diagnostic_record.coordinate_x = coordinate_x;
        diagnostic_record.coordinate_y = coordinate_y;

        document_data_output.diagnostic_records.push_back(diagnostic_record);

        std::cerr << "[Layout Diagnostic - " << component_name << "] "
                  << (severity_level == DiagnosticSeverityLevel::Critical ? "CRITICAL: " : 
                     (severity_level == DiagnosticSeverityLevel::Error ? "ERROR: " : "WARNING: "))
                  << error_message 
                  << " (Trang: " << diagnostic_record.page_index 
                  << ", Toa do: " << coordinate_x << ", " << coordinate_y << ")\n";
    }

    void PageManager::finalize_document_processing() {
        save_current_page_to_output_if_not_empty(current_output_page, document_data_output);
    }

    DocumentDataOutput PageManager::get_total_document_output() const {
        return document_data_output;
    }

} // Kết thúc không gian tên CoreLogic