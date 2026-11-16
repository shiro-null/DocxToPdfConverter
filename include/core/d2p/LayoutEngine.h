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

        // Tính toán sẵn tọa độ nội dung đầu (is_header_band = true) hoặc chân
        // trang (false) thành một khối OutputPage để dập lên mọi trang.
        OutputPage buildHeaderFooterBand(const HeaderFooterPart& header_footer_part,
                                         const PageSetup& page_setup,
                                         bool is_header_band);

    public:
        LayoutEngine() = default;
        ~LayoutEngine() = default;

        // Phương thức chính kích hoạt toàn bộ quy trình tính toán tọa độ cho tài liệu.
        DocumentDataOutput calculate_document_layout(const DocumentDataInput& input_document_data);
    };

} // Kết thúc không gian tên CoreLogic