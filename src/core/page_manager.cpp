#include "../../include/core/PageManager.h"

namespace CoreLogic {

    PageManager::PageManager() {
        reset_page_manager_state();
    }

    void PageManager::reset_page_manager_state() {
        document_data_output.output_pages.clear();
        current_output_page = OutputPage();
        current_coordinate_y = margin_top;
    }

    void PageManager::process_new_page_creation() {
        if (!current_output_page.text_blocks.empty() || 
            !current_output_page.image_blocks.empty() || 
            !current_output_page.line_blocks.empty()) {
            document_data_output.output_pages.push_back(current_output_page);
        }
        current_output_page = OutputPage();
        current_coordinate_y = margin_top;
    }

    float PageManager::get_margin_left_coordinate() const {
        return margin_left;
    }

    float PageManager::get_margin_right_coordinate() const {
        return margin_right;
    }

    float PageManager::get_margin_top_coordinate() const {
        return margin_top;
    }

    float PageManager::get_margin_bottom_coordinate() const {
        return margin_bottom;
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

    void PageManager::finalize_document_processing() {
        if (!current_output_page.text_blocks.empty() || 
            !current_output_page.image_blocks.empty() || 
            !current_output_page.line_blocks.empty()) {
            document_data_output.output_pages.push_back(current_output_page);
        }
    }

    DocumentDataOutput PageManager::get_total_document_output() const {
        return document_data_output;
    }

} // Kết thúc không gian tên CoreLogic