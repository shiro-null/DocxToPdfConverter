#include "core/d2p/ImageLayoutCalculator.h"

namespace CoreLogic {

    void ImageLayoutCalculator::calculate_image_coordinates(
        const InputImage& input_image, 
        PageManager& document_page_manager
    ) {
        // BƯỚC 1: Đo lường không gian an toàn tuyệt đối của một trang giấy
        float available_page_width = document_page_manager.get_margin_right_coordinate() - document_page_manager.get_margin_left_coordinate();
        float available_page_height = document_page_manager.get_margin_top_coordinate() - document_page_manager.get_margin_bottom_coordinate();

        // BƯỚC 2: Trừ hao khoảng trắng trên dưới để ra sức chứa tối đa cho phép bản thân tấm hình
        float maximum_allowed_image_height = available_page_height 
                                           - input_image.space_before_in_points 
                                           - input_image.space_after_in_points;

        // BƯỚC 3: Tính toán hệ số thu nhỏ (Aspect Ratio) bảo toàn tỷ lệ khung hình
        float calculated_width = input_image.width_in_points;
        float calculated_height = input_image.height_in_points;
        float scale_ratio = 1.0f;

        // Nếu hình tràn ngang, tính hệ số bóp bề ngang
        if (calculated_width > available_page_width) {
            scale_ratio = available_page_width / calculated_width;
        }

        // Nếu hình sau khi bóp ngang (hoặc chưa bóp) vẫn còn tràn dọc, bóp thêm cho lọt thỏm vô lề
        if (calculated_height * scale_ratio > maximum_allowed_image_height) {
            scale_ratio = maximum_allowed_image_height / calculated_height;
        }

        // Áp dụng hệ số an toàn vô kích thước thực tế
        calculated_width = calculated_width * scale_ratio;
        calculated_height = calculated_height * scale_ratio;

        // BƯỚC 4: Bắt đầu canh tọa độ lật trang và vẽ hình với kích thước đã được nắn lại
        float total_required_height = input_image.space_before_in_points 
                                    + calculated_height 
                                    + input_image.space_after_in_points;

        if (document_page_manager.get_current_coordinate_y() - total_required_height < document_page_manager.get_margin_bottom_coordinate()) {
            document_page_manager.process_new_page_creation();
        }

        document_page_manager.decrease_current_coordinate_y(input_image.space_before_in_points);

        float calculated_coordinate_x = document_page_manager.get_margin_left_coordinate();

        if (input_image.image_alignment == ParagraphFormat::AlignmentType::Center) {
            calculated_coordinate_x = document_page_manager.get_margin_left_coordinate() 
                                    + (available_page_width - calculated_width) / 2.0f;
        } 
        else if (input_image.image_alignment == ParagraphFormat::AlignmentType::Right) {
            calculated_coordinate_x = document_page_manager.get_margin_right_coordinate() - calculated_width;
        }

        float calculated_coordinate_y = document_page_manager.get_current_coordinate_y() - calculated_height;

        OutputImage output_image;
        output_image.image_file_path = input_image.image_file_path;
        output_image.coordinate_x = calculated_coordinate_x;
        output_image.coordinate_y = calculated_coordinate_y;
        
        // Gán kích thước chuẩn vô cục xuất dữ liệu
        output_image.width_in_points = calculated_width;
        output_image.height_in_points = calculated_height;

        // Bắt đầu phần bổ sung dữ liệu theo yêu cầu
        output_image.rotation_degrees = input_image.rotation_degrees;
        output_image.is_floating = input_image.is_floating;
        // Kết thúc phần bổ sung

        document_page_manager.add_image_block_to_current_page(output_image);

        document_page_manager.set_current_coordinate_y(calculated_coordinate_y - input_image.space_after_in_points);
    }

} // Kết thúc không gian tên CoreLogic