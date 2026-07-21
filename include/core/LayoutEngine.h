#pragma once
#include "DocumentData.h"
#include "PageManager.h"
#include "TextLayoutCalculator.h"
#include "ImageLayoutCalculator.h"
#include "TableLayoutCalculator.h"

namespace CoreLogic {

    // Lớp điều phối trung tâm, nhận dữ liệu đầu vào và quản lý tiến trình tính toán bố cục.
    class LayoutEngine {
    private:
        PageManager document_page_manager;
        TextLayoutCalculator text_layout_calculator;
        ImageLayoutCalculator image_layout_calculator;
        TableLayoutCalculator table_layout_calculator;

    public:
        LayoutEngine() = default;
        ~LayoutEngine() = default;

        // Phương thức chính kích hoạt toàn bộ quy trình tính toán tọa độ cho tài liệu.
        DocumentDataOutput calculate_document_layout(const DocumentDataInput& input_document_data);
    };

} // Kết thúc không gian tên CoreLogic