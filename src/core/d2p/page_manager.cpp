#include "core/d2p/PageManager.h"

namespace CoreLogic {

    namespace {
        // Hàm trợ giúp nội bộ để tái sử dụng logic kiểm tra và lưu trang
        void save_current_page_to_output_if_not_empty(
            const OutputPage& current_page_reference, 
            DocumentDataOutput& document_output_reference
        ) {
            if (current_page_reference.text_blocks.empty() == false || 
                current_page_reference.image_blocks.empty() == false || 
                current_page_reference.line_blocks.empty() == false) {
                
                document_output_reference.output_pages.push_back(current_page_reference);
            }
        }
    }

    PageManager::PageManager() {
        reset_page_manager_state();
    }

    void PageManager::initialize_page_manager_configuration(const PageSetup& input_page_setup) {
        current_page_setup = input_page_setup;
        reset_page_manager_state();
    }

    void PageManager::reset_page_manager_state() {
        document_data_output.output_pages.clear();
        current_output_page = OutputPage();
        
        current_output_page.page_width_in_points = current_page_setup.page_width_in_points;
        current_output_page.page_height_in_points = current_page_setup.page_height_in_points;

        current_coordinate_y = current_page_setup.page_height_in_points - current_page_setup.margin_top_in_points;
    }

    void PageManager::process_new_page_creation() {
        // Gọi hàm trợ giúp để khử trùng lặp logic code
        save_current_page_to_output_if_not_empty(current_output_page, document_data_output);
        
        current_output_page = OutputPage();
        
        current_output_page.page_width_in_points = current_page_setup.page_width_in_points;
        current_output_page.page_height_in_points = current_page_setup.page_height_in_points;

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

    void PageManager::finalize_document_processing() {
        // Tái sử dụng hàm trợ giúp một cách sạch sẽ
        save_current_page_to_output_if_not_empty(current_output_page, document_data_output);
    }

    DocumentDataOutput PageManager::get_total_document_output() const {
        return document_data_output;
    }

} // Kết thúc không gian tên CoreLogic