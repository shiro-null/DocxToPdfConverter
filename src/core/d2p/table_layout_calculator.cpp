#include "core/d2p/TableLayoutCalculator.h"
#include "core/d2p/TextLayoutCalculator.h"
#include <variant>
#include <vector>
#include <algorithm>
#include <iostream>

namespace CoreLogic {

    void TableLayoutCalculator::calculate_table_coordinates(
        const InputTable& input_table, 
        PageManager& document_page_manager,
        TextLayoutCalculator& text_layout_calculator_reference
    ) {
        document_page_manager.decrease_current_coordinate_y(input_table.space_before_in_points);

        if (input_table.table_rows.empty() == true) {
            document_page_manager.record_layout_diagnostic_entry(
                DiagnosticSeverityLevel::Warning,
                "TableLayoutCalculator",
                "Bang bieu khong chua bat ky hang nao (table_rows rong)."
            );
            return;
        }

        const float available_page_width = 
            document_page_manager.get_margin_right_coordinate() - document_page_manager.get_margin_left_coordinate();

        if (available_page_width <= 0.0f) {
            document_page_manager.record_layout_diagnostic_entry(
                DiagnosticSeverityLevel::Critical,
                "TableLayoutCalculator",
                "Be rong kha dung cua trang giay cho bang bieu <= 0.0f."
            );
            return;
        }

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

        if (maximum_table_width_in_points <= 0.0f) {
            document_page_manager.record_layout_diagnostic_entry(
                DiagnosticSeverityLevel::Error,
                "TableLayoutCalculator",
                "Tong do rong cac o trong bang bieu bang 0.0f. Du lieu w:tblGrid hoac w:tcW bi thieu tu XML."
            );
            return;
        }

        float table_start_coordinate_x = document_page_manager.get_margin_left_coordinate();

        if (input_table.table_alignment == ParagraphFormat::AlignmentType::Center) {
            table_start_coordinate_x = document_page_manager.get_margin_left_coordinate() 
                                     + (available_page_width - maximum_table_width_in_points) / 2.0f;
        } else if (input_table.table_alignment == ParagraphFormat::AlignmentType::Right) {
            table_start_coordinate_x = document_page_manager.get_margin_right_coordinate() - maximum_table_width_in_points;
        }

        bool is_first_row_on_current_page = true;

        for (const auto& current_table_row : input_table.table_rows) {
            float row_start_coordinate_y = document_page_manager.get_current_coordinate_y();
            
            // XÁC ĐỊNH CHIỀU CAO HÀNG TỪ CẤU HÌNH XML (w:trHeight) NẾU CÓ, KHÔNG DÙNG SỐ MA THUẬT 20.0f
            float resolved_row_height_in_points = 0.0f;
            if (current_table_row.height_rule == TableRow::HeightRule::Exact ||
                current_table_row.height_rule == TableRow::HeightRule::AtLeast) {
                resolved_row_height_in_points = current_table_row.height_in_points;
            }

            // TÍNH TOÁN CHIỀU CAO THỰC TẾ DỰA TRÊN NỘI DUNG CỦA TỪNG Ô
            for (const auto& current_table_cell : current_table_row.table_cells) {
                const float available_cell_text_width = current_table_cell.width_in_points 
                                                      - current_table_cell.padding_left_in_points 
                                                      - current_table_cell.padding_right_in_points;

                if (available_cell_text_width <= 0.0f) {
                    document_page_manager.record_layout_diagnostic_entry(
                        DiagnosticSeverityLevel::Warning,
                        "TableLayoutCalculator",
                        "Do rong kha dung cua o bang <= 0.0f (width=" + 
                        std::to_string(current_table_cell.width_in_points) + ")."
                    );
                    continue;
                }

                float cell_calculated_content_height = 0.0f;

                for (const auto& cell_document_block : current_table_cell.cell_contents) {
                    if (const auto* cell_paragraph = std::get_if<InputParagraph>(&cell_document_block.block_element)) {
                        cell_calculated_content_height = cell_calculated_content_height 
                            + text_layout_calculator_reference.calculate_paragraph_height_within_bounded_box(
                                *cell_paragraph, 
                                available_cell_text_width
                            );
                    }
                }

                const float total_single_cell_height = current_table_cell.padding_top_in_points 
                                                     + cell_calculated_content_height 
                                                     + current_table_cell.padding_bottom_in_points;

                if (current_table_row.height_rule == TableRow::HeightRule::Exact) {
                    // Luật Exact bắt buộc giữ nguyên chiều cao khai báo từ XML
                    resolved_row_height_in_points = current_table_row.height_in_points;
                } else {
                    if (total_single_cell_height > resolved_row_height_in_points) {
                        resolved_row_height_in_points = total_single_cell_height;
                    }
                }
            }

            if (resolved_row_height_in_points <= 0.0f) {
                document_page_manager.record_layout_diagnostic_entry(
                    DiagnosticSeverityLevel::Warning,
                    "TableLayoutCalculator",
                    "Hang bang co chieu cao bang 0.0f, khong co noi dung hoac cau hinh chieu cao."
                );
            }

            // KIỂM TRA ĐIỀU KIỆN PHÂN TRANG CHO HÀNG BẢNG
            if (row_start_coordinate_y - resolved_row_height_in_points < document_page_manager.get_margin_bottom_coordinate()) {
                document_page_manager.process_new_page_creation();
                row_start_coordinate_y = document_page_manager.get_current_coordinate_y();
                is_first_row_on_current_page = true;
            }

            float current_cell_coordinate_x = table_start_coordinate_x;
            std::size_t current_cell_index_number = 0;
            
            for (const auto& current_table_cell : current_table_row.table_cells) {
                const float cell_left_coordinate_x = current_cell_coordinate_x;
                const float cell_right_coordinate_x = current_cell_coordinate_x + current_table_cell.width_in_points;

                // VẼ MÀU NỀN CHO Ô NẾU CÓ KHAI BÁO SHADING
                if (current_table_cell.shading_fill.empty() == false) {
                    OutputRectangle cell_background;
                    cell_background.coordinate_x = cell_left_coordinate_x;
                    cell_background.coordinate_y = row_start_coordinate_y - resolved_row_height_in_points;
                    cell_background.width_in_points = current_table_cell.width_in_points;
                    cell_background.height_in_points = resolved_row_height_in_points;
                    cell_background.fill_color = current_table_cell.shading_fill;
                    document_page_manager.add_rectangle_block_to_current_page(cell_background);
                }

                // VẼ CÁC ĐƯỜNG VIỀN CHO Ô
                if (input_table.has_border_lines == true && input_table.border_line_thickness > 0.0f) {
                    const float cell_top_coordinate_y = row_start_coordinate_y;
                    const float cell_bottom_coordinate_y = row_start_coordinate_y - resolved_row_height_in_points;

                    if (is_first_row_on_current_page == true) {
                        OutputLine top_border_line;
                        top_border_line.start_coordinate_x = cell_left_coordinate_x;
                        top_border_line.start_coordinate_y = cell_top_coordinate_y;
                        top_border_line.end_coordinate_x = cell_right_coordinate_x;
                        top_border_line.end_coordinate_y = cell_top_coordinate_y;
                        top_border_line.line_thickness = input_table.border_line_thickness;
                        document_page_manager.add_line_block_to_current_page(top_border_line);
                    }

                    OutputLine bottom_border_line;
                    bottom_border_line.start_coordinate_x = cell_left_coordinate_x;
                    bottom_border_line.start_coordinate_y = cell_bottom_coordinate_y;
                    bottom_border_line.end_coordinate_x = cell_right_coordinate_x;
                    bottom_border_line.end_coordinate_y = cell_bottom_coordinate_y;
                    bottom_border_line.line_thickness = input_table.border_line_thickness;
                    document_page_manager.add_line_block_to_current_page(bottom_border_line);

                    if (current_cell_index_number == 0) {
                        OutputLine left_border_line;
                        left_border_line.start_coordinate_x = cell_left_coordinate_x;
                        left_border_line.start_coordinate_y = cell_top_coordinate_y;
                        left_border_line.end_coordinate_x = cell_left_coordinate_x;
                        left_border_line.end_coordinate_y = cell_bottom_coordinate_y;
                        left_border_line.line_thickness = input_table.border_line_thickness;
                        document_page_manager.add_line_block_to_current_page(left_border_line);
                    }

                    OutputLine right_border_line;
                    right_border_line.start_coordinate_x = cell_right_coordinate_x;
                    right_border_line.start_coordinate_y = cell_top_coordinate_y;
                    right_border_line.end_coordinate_x = cell_right_coordinate_x;
                    right_border_line.end_coordinate_y = cell_bottom_coordinate_y;
                    right_border_line.line_thickness = input_table.border_line_thickness;
                    document_page_manager.add_line_block_to_current_page(right_border_line);
                }

                // DÀN TRANG NỘI DUNG VĂN BẢN TRONG Ô
                float current_cell_text_cursor_y = row_start_coordinate_y - current_table_cell.padding_top_in_points;
                const float available_cell_text_width = current_table_cell.width_in_points 
                                                      - current_table_cell.padding_left_in_points 
                                                      - current_table_cell.padding_right_in_points;

                if (available_cell_text_width > 0.0f) {
                    for (const auto& cell_document_block : current_table_cell.cell_contents) {
                        if (const auto* cell_paragraph = std::get_if<InputParagraph>(&cell_document_block.block_element)) {
                            const float consumed_paragraph_height = text_layout_calculator_reference.draw_paragraph_within_bounded_box(
                                *cell_paragraph,
                                document_page_manager,
                                cell_left_coordinate_x + current_table_cell.padding_left_in_points,
                                current_cell_text_cursor_y,
                                available_cell_text_width,
                                ContentBlockOrigin::DocumentBody
                            );
                            current_cell_text_cursor_y = current_cell_text_cursor_y - consumed_paragraph_height;
                        }
                    }
                }

                current_cell_coordinate_x = cell_right_coordinate_x;
                current_cell_index_number = current_cell_index_number + 1;
            }
            
            is_first_row_on_current_page = false;
            document_page_manager.decrease_current_coordinate_y(resolved_row_height_in_points);
        }

        document_page_manager.decrease_current_coordinate_y(input_table.space_after_in_points);
    }

} // Kết thúc không gian tên CoreLogic