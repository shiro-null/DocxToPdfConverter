#pragma once
#include "DocumentData.h"
#include "PageManager.h"
#include <podofo/podofo.h>
#include <podofo/main/PdfMemDocument.h>
#include <podofo/main/PdfFont.h>
#include <podofo/main/PdfTextState.h>

namespace CoreLogic {

    // Lớp chịu trách nhiệm tính toán chiều rộng chuỗi văn bản và sắp xếp tọa độ.
    class TextLayoutCalculator {
    private:
        // Tài liệu tạm thời dùng để kích hoạt bộ quản lý phông chữ của PoDoFo
        PoDoFo::PdfMemDocument temporary_measurement_document;

    public:
        TextLayoutCalculator();

        // Phương thức xử lý tính toán tọa độ cho toàn bộ một đoạn văn bản (ngoài giấy trắng bình thường)
        void calculate_paragraph_coordinates(
            const InputParagraph& input_paragraph, 
            PageManager& page_manager_reference
        );

        // MỚI: Chỉ tính toán và trả về tổng chiều cao cần thiết của đoạn văn (Dùng cho Bảng đo chiều cao hàng)
        float calculate_paragraph_height_within_bounded_box(
            const InputParagraph& input_paragraph,
            float available_maximum_width_in_points
        );

        // MỚI: Tính toán tọa độ và vẽ chữ thật sự vô một khung hình chữ nhật, trả về chiều cao đã sử dụng
        float draw_paragraph_within_bounded_box(
            const InputParagraph& input_paragraph,
            PageManager& page_manager_reference,
            float start_coordinate_x,
            float start_coordinate_y,
            float available_maximum_width_in_points
        );
    };

} // Kết thúc không gian tên CoreLogic