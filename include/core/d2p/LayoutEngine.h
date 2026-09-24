#pragma once
#include "DocumentData.h"
#include "PageManager.h"
#include "TextLayoutCalculator.h"
#include "ImageLayoutCalculator.h"
#include "TableLayoutCalculator.h"
#include <vector>

namespace CoreLogic {

    class LayoutEngine {
    private:
        PageManager document_page_manager;
        TextLayoutCalculator text_layout_calculator;
        ImageLayoutCalculator image_layout_calculator;
        TableLayoutCalculator table_layout_calculator;

        // Dựng nội dung dải đầu hoặc chân trang, dùng ContentBlockOrigin rõ ràng, loại bỏ toàn bộ số giả định
        OutputPage build_header_footer_band(
            const HeaderFooterPart& header_footer_part,
            const PageSetup& page_setup,
            bool is_header_band
        );

        // Cập nhật số trang động (PAGE / NUMPAGES) dựa trên thuộc tính block_origin, triệt tiêu việc so sánh toạ độ Y
        void update_dynamic_page_number_fields(
            DocumentDataOutput& finalized_output,
            const PageSetup& page_setup
        );

    public:
        LayoutEngine() = default;
        ~LayoutEngine() = default;

        DocumentDataOutput calculate_document_layout(
            const DocumentDataInput& input_document_data
        );
    };

} // Kết thúc không gian tên CoreLogic