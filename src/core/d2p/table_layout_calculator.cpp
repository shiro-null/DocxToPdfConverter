#include "core/d2p/TableLayoutCalculator.h"
#include "core/d2p/DiagnosticLog.h"
#include "core/d2p/TextLayoutCalculator.h"
#include <variant>
#include <vector>

namespace CoreLogic {

    namespace {
        // Khử số ma thuật: Chiều cao tối thiểu của một hàng bảng
        const float MINIMUM_TABLE_ROW_HEIGHT_IN_POINTS = 20.0f;
    }

    void TableLayoutCalculator::calculate_table_coordinates(
        const InputTable& input_table, 
        PageManager& document_page_manager,
        TextLayoutCalculator& text_layout_calculator_reference
    ) {
        document_page_manager.decrease_current_coordinate_y(input_table.space_before_in_points);

        if (input_table.table_rows.empty() == true) {
            return;
        }

        // Vấn đề 3: Tính độ rộng lớn nhất bằng cách quét toàn bộ các hàng thay vì chỉ lấy hàng đầu tiên
        float maximum_table_width_in_points = 0.0f;
        for (const auto& current_table_row : input_table.table_rows) {
            float current_row_width_in_points = 0.0f;
            for (const auto& current_table_cell : current_table_row.table_cells) {
                current_row_width_in_points = current_row_width_in_points + current_table_cell.width_in_points;
            }
            if (current_row_width_in_points > maximum_table_width_in_points) {
                maximum_table_width_in_points = current_row_width_in_points;
            }
        }

        float available_page_width = document_page_manager.get_margin_right_coordinate() - document_page_manager.get_margin_left_coordinate();
        float table_start_coordinate_x = document_page_manager.get_margin_left_coordinate();

        if (input_table.table_alignment == ParagraphFormat::AlignmentType::Center) {
            table_start_coordinate_x = document_page_manager.get_margin_left_coordinate() + (available_page_width - maximum_table_width_in_points) / 2.0f;
        } else if (input_table.table_alignment == ParagraphFormat::AlignmentType::Right) {
            table_start_coordinate_x = document_page_manager.get_margin_right_coordinate() - maximum_table_width_in_points;
        }

        bool is_first_row_on_current_page = true;

        for (const auto& current_table_row : input_table.table_rows) {
            float row_start_coordinate_y = document_page_manager.get_current_coordinate_y();
            float current_cell_coordinate_x = table_start_coordinate_x;
            
            // Xài hằng số khai báo ở trên thay vì số ma thuật
            float maximum_row_height = MINIMUM_TABLE_ROW_HEIGHT_IN_POINTS;

            // BƯỚC A: TÍNH TOÁN CHIỀU CAO ĐỘNG BẰNG CÁCH ỦY QUYỀN CHO TEXT LAYOUT
            for (const auto& current_table_cell : current_table_row.table_cells) {
                float available_cell_text_width = current_table_cell.width_in_points 
                                                - current_table_cell.padding_left_in_points 
                                                - current_table_cell.padding_right_in_points;

                if (available_cell_text_width <= 0.0f) {
                    available_cell_text_width = 1.0f;
                }

                float cell_calculated_content_height = 0.0f;

                for (const auto& cell_document_block : current_table_cell.cell_contents) {
                    if (auto* cell_paragraph = std::get_if<InputParagraph>(&cell_document_block.block_element)) {
                        // Gọi thằng Chữ đo giùm chiều cao
                        cell_calculated_content_height = cell_calculated_content_height 
                            + text_layout_calculator_reference.calculate_paragraph_height_within_bounded_box(
                                *cell_paragraph, 
                                available_cell_text_width
                            );
                    }
                }

                float total_single_cell_height = current_table_cell.padding_top_in_points 
                                                + cell_calculated_content_height 
                                                + current_table_cell.padding_bottom_in_points;

                if (total_single_cell_height > maximum_row_height) {
                    maximum_row_height = total_single_cell_height;
                }
            }

            // BƯỚC B: KIỂM TRA ĐIỀU KIỆN NGẮT TRANG BẢNG (PAGE BREAK)
            if (row_start_coordinate_y - maximum_row_height < document_page_manager.get_margin_bottom_coordinate()) {
                document_page_manager.process_new_page_creation();
                row_start_coordinate_y = document_page_manager.get_current_coordinate_y();
                is_first_row_on_current_page = true;
            }

            // BƯỚC C: KẺ KHUNG VÀ VẼ CHỮ BẰNG CÁCH ỦY QUYỀN
            std::size_t current_cell_index_number = 0;
            
            for (const auto& current_table_cell : current_table_row.table_cells) {
                float cell_left_coordinate_x = current_cell_coordinate_x;
                float cell_right_coordinate_x = current_cell_coordinate_x + current_table_cell.width_in_points;

                if (input_table.has_border_lines) {
                    float cell_top_coordinate_y = row_start_coordinate_y;
                    float cell_bottom_coordinate_y = row_start_coordinate_y - maximum_row_height;

                    if (is_first_row_on_current_page == true) {
                        OutputLine top_border_line;
                        top_border_line.start_coordinate_x = cell_left_coordinate_x;
                        top_border_line.start_coordinate_y = cell_top_coordinate_y;
                        top_border_line.end_coordinate_x = cell_right_coordinate_x;
                        top_border_line.end_coordinate_y = cell_top_coordinate_y;
                        top_border_line.line_thickness = input_table.border_line_thickness;
                        document_page_manager.add_line_block_to_current_page(top_border_line);
                        DiagnosticLog::append("TableLayout", "event=geometry type=line edge=top"
                            " x1=" + std::to_string(top_border_line.start_coordinate_x)
                            + " y1=" + std::to_string(top_border_line.start_coordinate_y)
                            + " x2=" + std::to_string(top_border_line.end_coordinate_x)
                            + " y2=" + std::to_string(top_border_line.end_coordinate_y));
                    }

                    OutputLine bottom_border_line;
                    bottom_border_line.start_coordinate_x = cell_left_coordinate_x;
                    bottom_border_line.start_coordinate_y = cell_bottom_coordinate_y;
                    bottom_border_line.end_coordinate_x = cell_right_coordinate_x;
                    bottom_border_line.end_coordinate_y = cell_bottom_coordinate_y;
                    bottom_border_line.line_thickness = input_table.border_line_thickness;
                    document_page_manager.add_line_block_to_current_page(bottom_border_line);
                    DiagnosticLog::append("TableLayout", "event=geometry type=line edge=bottom"
                        " x1=" + std::to_string(bottom_border_line.start_coordinate_x)
                        + " y1=" + std::to_string(bottom_border_line.start_coordinate_y)
                        + " x2=" + std::to_string(bottom_border_line.end_coordinate_x)
                        + " y2=" + std::to_string(bottom_border_line.end_coordinate_y));

                    if (current_cell_index_number == 0) {
                        OutputLine left_border_line;
                        left_border_line.start_coordinate_x = cell_left_coordinate_x;
                        left_border_line.start_coordinate_y = cell_top_coordinate_y;
                        left_border_line.end_coordinate_x = cell_left_coordinate_x;
                        left_border_line.end_coordinate_y = cell_bottom_coordinate_y;
                        left_border_line.line_thickness = input_table.border_line_thickness;
                        document_page_manager.add_line_block_to_current_page(left_border_line);
                        DiagnosticLog::append("TableLayout", "event=geometry type=line edge=left"
                            " x1=" + std::to_string(left_border_line.start_coordinate_x)
                            + " y1=" + std::to_string(left_border_line.start_coordinate_y)
                            + " x2=" + std::to_string(left_border_line.end_coordinate_x)
                            + " y2=" + std::to_string(left_border_line.end_coordinate_y));
                    }

                    OutputLine right_border_line;
                    right_border_line.start_coordinate_x = cell_right_coordinate_x;
                    right_border_line.start_coordinate_y = cell_top_coordinate_y;
                    right_border_line.end_coordinate_x = cell_right_coordinate_x;
                    right_border_line.end_coordinate_y = cell_bottom_coordinate_y;
                    right_border_line.line_thickness = input_table.border_line_thickness;
                    document_page_manager.add_line_block_to_current_page(right_border_line);
                    DiagnosticLog::append("TableLayout", "event=geometry type=line edge=right"
                        " x1=" + std::to_string(right_border_line.start_coordinate_x)
                        + " y1=" + std::to_string(right_border_line.start_coordinate_y)
                        + " x2=" + std::to_string(right_border_line.end_coordinate_x)
                        + " y2=" + std::to_string(right_border_line.end_coordinate_y));
                }

                float current_cell_text_cursor_y = row_start_coordinate_y - current_table_cell.padding_top_in_points;
                float available_cell_text_width = current_table_cell.width_in_points 
                                                - current_table_cell.padding_left_in_points 
                                                - current_table_cell.padding_right_in_points;

                for (const auto& cell_document_block : current_table_cell.cell_contents) {
                    if (auto* cell_paragraph = std::get_if<InputParagraph>(&cell_document_block.block_element)) {
                        // Gọi thằng Chữ qua vẽ giùm, vẽ xong nó trả về cái chiều cao đã nuốt để dời con trỏ Y
                        float consumed_paragraph_height = text_layout_calculator_reference.draw_paragraph_within_bounded_box(
                            *cell_paragraph,
                            document_page_manager,
                            cell_left_coordinate_x + current_table_cell.padding_left_in_points,
                            current_cell_text_cursor_y,
                            available_cell_text_width
                        );
                        current_cell_text_cursor_y = current_cell_text_cursor_y - consumed_paragraph_height;
                    }
                }

                current_cell_coordinate_x = cell_right_coordinate_x;
                current_cell_index_number = current_cell_index_number + 1;
            }
            
            is_first_row_on_current_page = false;
            document_page_manager.decrease_current_coordinate_y(maximum_row_height);
        }

        document_page_manager.decrease_current_coordinate_y(input_table.space_after_in_points);
    }

} // Kết thúc không gian tên CoreLogic