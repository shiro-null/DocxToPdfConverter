#pragma once
#include "DocumentData.h"
#include "PageManager.h"
#include "TextLayoutCalculator.h"
#include <vector>
#include <cstddef>

namespace CoreLogic {

    class TableLayoutCalculator {
    public:
        TableLayoutCalculator() = default;
        ~TableLayoutCalculator() = default;

        // Phương thức chính tính toán toạ độ và điều phối dàn trang cho toàn bộ bảng biểu
        void calculate_table_coordinates(
            const InputTable& input_table, 
            PageManager& document_page_manager,
            TextLayoutCalculator& text_layout_calculator_reference
        );

    private:
        // Xác thực tính toàn vẹn của bảng trước khi tính toạ độ (kiểm tra hàng, cột, độ rộng)
        bool validate_table_structure_and_record_diagnostics(
            const InputTable& input_table,
            PageManager& document_page_manager,
            float available_table_width_in_points
        );

        // Phân giải độ rộng thực tế của từng cột trong bảng từ grid_column_widths
        std::vector<float> resolve_actual_column_widths(
            const InputTable& input_table,
            float available_table_width_in_points,
            PageManager& document_page_manager
        );

        // Tính toán chiều cao thực tế của một hàng dựa trên nội dung các ô và luật chiều cao hàng (w:trHeight)
        float calculate_row_height_in_points(
            const TableRow& table_row,
            const std::vector<float>& column_widths_in_points,
            TextLayoutCalculator& text_layout_calculator_reference,
            PageManager& document_page_manager
        );

        // Vẽ màu nền (shading) và đường viền của từng ô (borders)
        void render_cell_background_and_borders(
            const TableCell& table_cell,
            float cell_coordinate_x,
            float cell_coordinate_y,
            float cell_width_in_points,
            float cell_height_in_points,
            PageManager& document_page_manager
        );

        // Vẽ đường viền bao quanh toàn bộ bảng biểu
        void render_table_outer_borders(
            const InputTable& input_table,
            float table_start_x,
            float table_start_y,
            float total_table_width,
            float total_table_height,
            PageManager& document_page_manager
        );
    };

} // Kết thúc không gian tên CoreLogic