#pragma once
#include "DocumentData.h"
#include <vector>

namespace CoreLogic {

    class PageManager {
    private:
        DocumentDataOutput document_data_output;
        OutputPage current_output_page;
        
        // Cấu hình thông số trang giấy linh hoạt (Thay thế cho các biến hardcode cũ)
        PageSetup current_page_setup;
        
        float current_coordinate_y = 0.0f;

        // Đầu/Chân trang đã được LayoutEngine tính toán sẵn tọa độ; được
        // dập lên mọi trang khi tạo trang mới (xem install_header_footer_bands).
        OutputPage header_band;
        OutputPage footer_band;

    public:
        PageManager();
        ~PageManager() = default;

        // Phương thức khởi tạo cấu hình trang từ dữ liệu đầu vào
        void initialize_page_manager_configuration(const PageSetup& input_page_setup);

        // Các phương thức dọn dẹp và tạo trang mới
        void reset_page_manager_state();
        void process_new_page_creation();

        void add_rectangle_block_to_current_page(const OutputRectangle& rectangle_block_information);

        // Lưu các khối đầu/ chân trang để dập lên từng trang (gọi trước khi xử lý nội dung)
        void install_header_footer_bands(const OutputPage& input_header_band, const OutputPage& input_footer_band);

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