#include "../../include/core/ImageLayoutCalculator.h"

namespace CoreLogic {

    void ImageLayoutCalculator::calculate_image_coordinates(
        const InputImage& input_image, 
        PageManager& document_page_manager
    ) {
        float total_required_height = input_image.space_before_in_points 
                                    + input_image.height_in_points 
                                    + input_image.space_after_in_points;

        // Sử dụng đúng tên hàm get_margin_bottom_coordinate()
        if (document_page_manager.get_current_coordinate_y() - total_required_height < document_page_manager.get_margin_bottom_coordinate()) {
            document_page_manager.process_new_page_creation();
        }

        document_page_manager.decrease_current_coordinate_y(input_image.space_before_in_points);

        // Sử dụng đúng tên hàm get_margin_right_coordinate() và get_margin_left_coordinate()
        float available_page_width = document_page_manager.get_margin_right_coordinate() - document_page_manager.get_margin_left_coordinate();
        float calculated_coordinate_x = document_page_manager.get_margin_left_coordinate();

        if (input_image.image_alignment == ParagraphFormat::AlignmentType::Center) {
            calculated_coordinate_x = document_page_manager.get_margin_left_coordinate() 
                                    + (available_page_width - input_image.width_in_points) / 2.0f;
        } 
        else if (input_image.image_alignment == ParagraphFormat::AlignmentType::Right) {
            calculated_coordinate_x = document_page_manager.get_margin_right_coordinate() - input_image.width_in_points;
        }

        float calculated_coordinate_y = document_page_manager.get_current_coordinate_y() - input_image.height_in_points;

        OutputImage output_image;
        output_image.image_file_path = input_image.image_file_path;
        output_image.coordinate_x = calculated_coordinate_x;
        output_image.coordinate_y = calculated_coordinate_y;
        output_image.width_in_points = input_image.width_in_points;
        output_image.height_in_points = input_image.height_in_points;

        // Sử dụng đúng tên hàm add_image_block_to_current_page()
        document_page_manager.add_image_block_to_current_page(output_image);

        document_page_manager.set_current_coordinate_y(calculated_coordinate_y - input_image.space_after_in_points);
    }

} // Kết thúc không gian tên CoreLogic