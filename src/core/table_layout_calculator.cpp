#include "../../include/core/TableLayoutCalculator.h"
#include <variant>

namespace CoreLogic {

    void TableLayoutCalculator::calculate_table_coordinates(
        const InputTable& input_table, 
        PageManager& document_page_manager
    ) {
        document_page_manager.decrease_current_coordinate_y(input_table.space_before_in_points);

        float table_start_coordinate_y = document_page_manager.get_current_coordinate_y();

        for (const auto& current_table_row : input_table.table_rows) {
            float row_start_coordinate_y = document_page_manager.get_current_coordinate_y();
            float current_cell_coordinate_x = document_page_manager.get_margin_left_coordinate();
            float maximum_row_height = 30.0f; // Chiều cao mặc định tạm thời cho một hàng

            for (const auto& current_table_cell : current_table_row.table_cells) {
                float cell_left_coordinate_x = current_cell_coordinate_x;
                float cell_right_coordinate_x = current_cell_coordinate_x + current_table_cell.width_in_points;

                // 1. KẺ ĐƯỜNG BIÊN BẢNG (NẾU BẢNG CÓ CẤU HÌNH KHUNG)
                if (input_table.has_border_lines) {
                    float cell_top_coordinate_y = row_start_coordinate_y;
                    float cell_bottom_coordinate_y = row_start_coordinate_y - maximum_row_height;

                    OutputLine top_border_line;
                    top_border_line.start_coordinate_x = cell_left_coordinate_x;
                    top_border_line.start_coordinate_y = cell_top_coordinate_y;
                    top_border_line.end_coordinate_x = cell_right_coordinate_x;
                    top_border_line.end_coordinate_y = cell_top_coordinate_y;
                    top_border_line.line_thickness = input_table.border_line_thickness;
                    document_page_manager.add_line_block_to_current_page(top_border_line);

                    OutputLine bottom_border_line;
                    bottom_border_line.start_coordinate_x = cell_left_coordinate_x;
                    bottom_border_line.start_coordinate_y = cell_bottom_coordinate_y;
                    bottom_border_line.end_coordinate_x = cell_right_coordinate_x;
                    bottom_border_line.end_coordinate_y = cell_bottom_coordinate_y;
                    bottom_border_line.line_thickness = input_table.border_line_thickness;
                    document_page_manager.add_line_block_to_current_page(bottom_border_line);

                    OutputLine left_border_line;
                    left_border_line.start_coordinate_x = cell_left_coordinate_x;
                    left_border_line.start_coordinate_y = cell_top_coordinate_y;
                    left_border_line.end_coordinate_x = cell_left_coordinate_x;
                    left_border_line.end_coordinate_y = cell_bottom_coordinate_y;
                    left_border_line.line_thickness = input_table.border_line_thickness;
                    document_page_manager.add_line_block_to_current_page(left_border_line);

                    OutputLine right_border_line;
                    right_border_line.start_coordinate_x = cell_right_coordinate_x;
                    right_border_line.start_coordinate_y = cell_top_coordinate_y;
                    right_border_line.end_coordinate_x = cell_right_coordinate_x;
                    right_border_line.end_coordinate_y = cell_bottom_coordinate_y;
                    right_border_line.line_thickness = input_table.border_line_thickness;
                    document_page_manager.add_line_block_to_current_page(right_border_line);
                }

                // 2. TÍNH TOÁN VÀ ĐỔ CHỮ LỌT LÒNG VÀO TRONG Ô
                for (const auto& cell_document_block : current_table_cell.cell_contents) {
                    if (auto* cell_paragraph = std::get_if<InputParagraph>(&cell_document_block.block_element)) {
                        for (const auto& text_run : cell_paragraph->text_runs) {
                            
                            // Tọa độ X xuất phát từ lề trái ô cộng thêm khoảng đệm padding_left
                            float text_coordinate_x = cell_left_coordinate_x + current_table_cell.padding_left_in_points;
                            
                            // Tọa độ Y xuất phát từ mép trên ô trừ đi khoảng đệm padding_top và kích thước font chữ
                            float text_coordinate_y = row_start_coordinate_y - current_table_cell.padding_top_in_points - text_run.font_size;

                            OutputTextBlock output_text_block;
                            output_text_block.text_content = text_run.text_content;
                            output_text_block.font_family = text_run.font_family;
                            output_text_block.font_size = text_run.font_size;
                            output_text_block.is_bold = text_run.is_bold;
                            output_text_block.is_italic = text_run.is_italic;
                            output_text_block.is_underline = text_run.is_underline;
                            output_text_block.coordinate_x = text_coordinate_x;
                            output_text_block.coordinate_y = text_coordinate_y;

                            document_page_manager.add_text_block_to_current_page(output_text_block);
                        }
                    }
                }

                // Dịch chuyển con trỏ X sang mép ô tiếp theo
                current_cell_coordinate_x = cell_right_coordinate_x;
            }

            document_page_manager.decrease_current_coordinate_y(maximum_row_height);
        }

        document_page_manager.decrease_current_coordinate_y(input_table.space_after_in_points);
    }

} // Kết thúc không gian tên CoreLogic