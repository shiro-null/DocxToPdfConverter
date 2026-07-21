#pragma once
#include "DocumentData.h"
#include <vector>

namespace CoreLogic {

    class PageManager {
    private:
        DocumentDataOutput document_data_output;
        OutputPage current_output_page;
        
        // Cấu hình thông số trang giấy A4 mặc định (Đơn vị: PDF Points)
        float page_width = 595.0f;          
        float page_height = 842.0f;         
        float margin_left = 50.0f;
        float margin_right = 545.0f;        // 595 - 50
        float margin_top = 792.0f;          // 842 - 50
        float margin_bottom = 50.0f;
        
        float current_coordinate_y = 792.0f;

    public:
        PageManager();
        ~PageManager() = default;

        // Các phương thức dọn dẹp và tạo trang mới
        void reset_page_manager_state();
        void process_new_page_creation();

        // TÊN HÀM CHUẨN THEO TEXT_LAYOUT_CALCULATOR
        float get_margin_left_coordinate() const;
        float get_margin_right_coordinate() const;
        float get_margin_top_coordinate() const;
        float get_margin_bottom_coordinate() const;
        float get_current_coordinate_y() const;

        // Các phương thức điều khiển con trỏ Y
        void set_current_coordinate_y(float new_coordinate_y);
        void decrease_current_coordinate_y(float delta_y);

        // TÊN HÀM NẠP DỮ LIỆU CHUẨN DẠNG ADD_...
        void add_text_block_to_current_page(const OutputTextBlock& text_block);
        void add_image_block_to_current_page(const OutputImage& image_block);
        void add_line_block_to_current_page(const OutputLine& line_block);

        // Các phương thức đóng gói dữ liệu
        void finalize_document_processing();
        DocumentDataOutput get_total_document_output() const;
    };

} // Kết thúc không gian tên CoreLogic