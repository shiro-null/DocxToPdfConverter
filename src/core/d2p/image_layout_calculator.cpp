#include "core/d2p/ImageLayoutCalculator.h"
#include <filesystem>
#include <iostream>

namespace CoreLogic {

    void ImageLayoutCalculator::calculate_image_coordinates(
        const InputImage& input_image, 
        PageManager& document_page_manager
    ) {
        const float available_page_width = 
            document_page_manager.get_margin_right_coordinate() - document_page_manager.get_margin_left_coordinate();
        const float available_page_height = 
            document_page_manager.get_margin_top_coordinate() - document_page_manager.get_margin_bottom_coordinate();

        if (available_page_width <= 0.0f || available_page_height <= 0.0f) {
            document_page_manager.record_layout_diagnostic_entry(
                DiagnosticSeverityLevel::Critical,
                "ImageLayoutCalculator",
                "Kich thuoc vung trang danh cho hinh anh khong hop le (<= 0.0f)."
            );
            return;
        }

        // KIỂM TRA TẬP TIN HÌNH ẢNH VÀ KÍCH THƯỚC ĐẦU VÀO TỪ XML
        bool is_image_data_valid = true;
        std::string diagnostic_error_message = "";

        if (input_image.image_file_path.empty() == true) {
            is_image_data_valid = false;
            diagnostic_error_message = "Duong dan tap tin hinh anh bi rong tu tai lieu XML.";
            document_page_manager.record_layout_diagnostic_entry(
                DiagnosticSeverityLevel::Error,
                "ImageLayoutCalculator",
                diagnostic_error_message
            );
        } else if (std::filesystem::exists(input_image.image_file_path) == false) {
            is_image_data_valid = false;
            diagnostic_error_message = "Tap tin hinh anh khong ton tai tren o dia: '" + input_image.image_file_path + "'";
            document_page_manager.record_layout_diagnostic_entry(
                DiagnosticSeverityLevel::Error,
                "ImageLayoutCalculator",
                diagnostic_error_message
            );
        }

        if (input_image.width_in_points <= 0.0f || input_image.height_in_points <= 0.0f) {
            is_image_data_valid = false;
            diagnostic_error_message = "Kich thuoc hinh anh tu XML khong hop le: rong=" + 
                                       std::to_string(input_image.width_in_points) + ", cao=" + 
                                       std::to_string(input_image.height_in_points);
            document_page_manager.record_layout_diagnostic_entry(
                DiagnosticSeverityLevel::Error,
                "ImageLayoutCalculator",
                diagnostic_error_message
            );
        }

        const float maximum_allowed_image_height = available_page_height 
                                                 - input_image.space_before_in_points 
                                                 - input_image.space_after_in_points;

        float calculated_width = input_image.width_in_points;
        float calculated_height = input_image.height_in_points;

        if (is_image_data_valid == true && maximum_allowed_image_height > 0.0f) {
            float scale_ratio = 1.0f;

            if (calculated_width > available_page_width) {
                scale_ratio = available_page_width / calculated_width;
            }

            if (calculated_height * scale_ratio > maximum_allowed_image_height) {
                scale_ratio = maximum_allowed_image_height / calculated_height;
            }

            calculated_width = calculated_width * scale_ratio;
            calculated_height = calculated_height * scale_ratio;
        }

        const float total_required_height = input_image.space_before_in_points 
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
        } else if (input_image.image_alignment == ParagraphFormat::AlignmentType::Right) {
            calculated_coordinate_x = document_page_manager.get_margin_right_coordinate() - calculated_width;
        }

        const float calculated_coordinate_y = document_page_manager.get_current_coordinate_y() - calculated_height;

        OutputImage output_image;
        output_image.image_file_path = input_image.image_file_path;
        output_image.coordinate_x = calculated_coordinate_x;
        output_image.coordinate_y = calculated_coordinate_y;
        output_image.width_in_points = calculated_width;
        output_image.height_in_points = calculated_height;
        output_image.rotation_degrees = input_image.rotation_degrees;
        output_image.is_floating = input_image.is_floating;
        
        // BÁO CHO WRITER BIẾT ĐỂ CHỪA TRỐNG KHOẢNG NÀY NẾU DỮ LIỆU ẢNH BỊ LỖI
        output_image.is_layout_valid = is_image_data_valid;
        output_image.diagnostic_error_message = diagnostic_error_message;

        document_page_manager.add_image_block_to_current_page(output_image);

        document_page_manager.set_current_coordinate_y(calculated_coordinate_y - input_image.space_after_in_points);
    }

} // Kết thúc không gian tên CoreLogic