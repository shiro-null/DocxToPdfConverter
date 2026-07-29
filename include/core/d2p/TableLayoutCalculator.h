#pragma once
#include "DocumentData.h"
#include "PageManager.h"
#include "TextLayoutCalculator.h" // Kêu đầu thằng lính đánh thuê vô đây

namespace CoreLogic {

    class TableLayoutCalculator {
    public:
        TableLayoutCalculator() = default;
        ~TableLayoutCalculator() = default;

        // Bổ sung thêm tham chiếu tới TextLayoutCalculator để bắt nó vẽ mướn
        void calculate_table_coordinates(
            const InputTable& input_table, 
            PageManager& document_page_manager,
            TextLayoutCalculator& text_layout_calculator_reference
        );
    };

} // Kết thúc không gian tên CoreLogic