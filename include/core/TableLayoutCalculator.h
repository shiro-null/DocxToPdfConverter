#pragma once
#include "DocumentData.h"
#include "PageManager.h"

namespace CoreLogic {

    class TableLayoutCalculator {
    public:
        TableLayoutCalculator() = default;
        ~TableLayoutCalculator() = default;

        void calculate_table_coordinates(
            const InputTable& input_table, 
            PageManager& document_page_manager
        );
    };

} // Kết thúc không gian tên CoreLogic