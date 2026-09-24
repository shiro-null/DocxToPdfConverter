#pragma once
#include "DocumentData.h"
#include "PageManager.h"

namespace CoreLogic {

    class ImageLayoutCalculator {
    public:
        ImageLayoutCalculator() = default;
        ~ImageLayoutCalculator() = default;

        // Tính toán toạ độ hình ảnh; nếu kích thước bằng 0 hoặc tệp hỏng thì ghi nhận lỗi và tạo khối giữ chỗ
        void calculate_image_coordinates(
            const InputImage& input_image, 
            PageManager& document_page_manager
        );
    };

} // Kết thúc không gian tên CoreLogic