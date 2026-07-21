#pragma once
#include "DocumentData.h"
#include "PageManager.h"

namespace CoreLogic {

    class ImageLayoutCalculator {
    public:
        ImageLayoutCalculator() = default;
        ~ImageLayoutCalculator() = default;

        void calculate_image_coordinates(
            const InputImage& input_image, 
            PageManager& document_page_manager
        );
    };

} // Kết thúc không gian tên CoreLogic