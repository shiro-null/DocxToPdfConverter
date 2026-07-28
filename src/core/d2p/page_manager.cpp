#include "core/d2p/PageManager.h"

namespace CoreLogic {

    PageManager::PageManager() {
        reset_page_manager_state();
    }

    // Phương thức khởi tạo cấu hình trang từ dữ liệu đầu vào
    void PageManager::initialize_page_manager_configuration(const PageSetup& input_page_setup) {
        current_page_setup = input_page_setup;
        reset_page_manager_state();
    }

    void PageManager::reset_page_manager_state() {
        document_data_output.output_pages.clear();
        current_output_page = OutputPage();
        
        // Cấu hình kích thước khổ giấy cho trang đầu ra hiện tại
        current_output_page.page_width_in_points = current_page_setup.page_width_in_points;
        current_output_page.page_height_in_points = current_page_setup.page_height_in_points;

        // Tọa độ Y xuất phát từ mép lề trên của trang giấy (Hệ tọa độ PDF hướng lên trên)
        current_coordinate_y = current_page_setup.page_height_in_points - current_page_setup.margin_top_in_points;
    }

    void PageManager::process_new_page_creation() {
        if (!current_output_page.text_blocks.empty() || 
            !current_output_page.image_blocks.empty() || 
            !current_output_page.line_blocks.empty()) {
            document_data_output.output_pages.push_back(current_output_page);
        }
        
        current_output_page = OutputPage();
        
        // Đặt kích thước khổ giấy cho trang mới được tạo
        current_output_page.page_width_in_points = current_page_setup.page_width_in_points;
        current_output_page.page_height_in_points = current_page_setup.page_height_in_points;

        // Reset tọa độ Y quay trở lại mép lề trên cho trang mới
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