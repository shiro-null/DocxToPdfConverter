#include "core/d2p/TableLayoutCalculator.h"
#include "core/d2p/FontManager.h"
#include <variant>
#include <vector>
#include <string>

namespace CoreLogic {

    namespace {
        std::vector<std::string> split_text_into_individual_words(const std::string& input_text_content) {
            std::vector<std::string> result_word_list;
            std::string current_word_buffer = "";
            
            for (char current_character : input_text_content) {
                if (current_character == ' ' || current_character == '\n') {
                    if (current_word_buffer.empty() == false) {
                        result_word_list.push_back(current_word_buffer);
                        current_word_buffer = "";
                    }
                    if (current_character == '\n') {
                        result_word_list.push_back("\n");
                    }
                } else {
                    current_word_buffer += current_character;
                }
            }
            if (current_word_buffer.empty() == false) {
                result_word_list.push_back(current_word_buffer);
            }
            return result_word_list;
        }
    }

    void TableLayoutCalculator::calculate_table_coordinates(
        const InputTable& input_table, 
        PageManager& document_page_manager
    ) {
        document_page_manager.decrease_current_coordinate_y(input_table.space_before_in_points);

        float table_start_coordinate_y = document_page_manager.get_current_coordinate_y();

        if (input_table.table_rows.empty() == true) {
            return;
        }

        float total_table_width_in_points = 0.0f;
        for (const auto& current_table_cell : input_table.table_rows[0].table_cells) {
            total_table_width_in_points = total_table_width_in_points + current_table_cell.width_in_points;
        }

        float available_page_width = document_page_manager.get_margin_right_coordinate() - document_page_manager.get_margin_left_coordinate();
        float table_start_coordinate_x = document_page_manager.get_margin_left_coordinate();

        if (input_table.table_alignment == ParagraphFormat::AlignmentType::Center) {
            table_start_coordinate_x = document_page_manager.get_margin_left_coordinate() + (available_page_width - total_table_width_in_points) / 2.0f;
        } else if (input_table.table_alignment == ParagraphFormat::AlignmentType::Right) {
            table_start_coordinate_x = document_page_manager.get_margin_right_coordinate() - total_table_width_in_points;
        }

        for (const auto& current_table_row : input_table.table_rows) {
            float row_start_coordinate_y = document_page_manager.get_current_coordinate_y();
            float current_cell_coordinate_x = table_start_coordinate_x;
            float maximum_row_height = 20.0f;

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
                        for (const auto& text_run : cell_paragraph->text_runs) {
                            std::vector<std::string> splitted_words_list = split_text_into_individual_words(text_run.text_content);
                            
                            float current_word_line_width_accumulator = 0.0f;
                            int total_lines_for_text_run = 1;

                            for (const std::string& single_word_string : splitted_words_list) {
                                // Sử dụng FontManager Singleton tính độ rộng chữ chuẩn xác
                                float estimated_word_width = FontManager::get_global_font_manager_instance().calculate_text_width_in_points(
                                    single_word_string, 
                                    text_run.font_family, 
                                    text_run.font_size
                                );

                                if (single_word_string == "\n") {
                                    total_lines_for_text_run = total_lines_for_text_run + 1;
                                    current_word_line_width_accumulator = 0.0f;
                                    continue;
                                }

                                if (current_word_line_width_accumulator + estimated_word_width > available_cell_text_width) {
                                    total_lines_for_text_run = total_lines_for_text_run + 1;
                                    current_word_line_width_accumulator = estimated_word_width;
                                } else {
                                    current_word_line_width_accumulator = current_word_line_width_accumulator + estimated_word_width;
                                }
                            }

                            cell_calculated_content_height = cell_calculated_content_height 
                                                           + (total_lines_for_text_run * text_run.font_size * cell_paragraph->paragraph_format.line_spacing_multiplier);
                        }
                    }
                }

                float total_single_cell_height = current_table_cell.padding_top_in_points 
                                                + cell_calculated_content_height 
                                                + current_table_cell.padding_bottom_in_points;

                if (total_single_cell_height > maximum_row_height) {
                    maximum_row_height = total_single_cell_height;
                }
            }

            if (row_start_coordinate_y - maximum_row_height < document_page_manager.get_margin_bottom_coordinate()) {
                document_page_manager.process_new_page_creation();
                row_start_coordinate_y = document_page_manager.get_current_coordinate_y();
            }

            for (const auto& current_table_cell : current_table_row.table_cells) {
                float cell_left_coordinate_x = current_cell_coordinate_x;
                float cell_right_coordinate_x = current_cell_coordinate_x + current_table_cell.width_in_points;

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

                float current_cell_text_cursor_y = row_start_coordinate_y - current_table_cell.padding_top_in_points;
                float available_cell_text_width = current_table_cell.width_in_points 
                                                - current_table_cell.padding_left_in_points 
                                                - current_table_cell.padding_right_in_points;

                for (const auto& cell_document_block : current_table_cell.cell_contents) {
                    if (auto* cell_paragraph = std::get_if<InputParagraph>(&cell_document_block.block_element)) {
                        for (const auto& text_run : cell_paragraph->text_runs) {
                            std::vector<std::string> splitted_words_list = split_text_into_individual_words(text_run.text_content);
                            
                            float text_coordinate_x = cell_left_coordinate_x + current_table_cell.padding_left_in_points;

                            for (const std::string& single_word_string : splitted_words_list) {
                                float estimated_word_width = FontManager::get_global_font_manager_instance().calculate_text_width_in_points(
                                    single_word_string, 
                                    text_run.font_family, 
                                    text_run.font_size
                                );

                                if (single_word_string == "\n" || (text_coordinate_x + estimated_word_width > cell_left_coordinate_x + current_table_cell.padding_left_in_points + available_cell_text_width)) {
                                    current_cell_text_cursor_y = current_cell_text_cursor_y - (text_run.font_size * cell_paragraph->paragraph_format.line_spacing_multiplier);
                                    text_coordinate_x = cell_left_coordinate_x + current_table_cell.padding_left_in_points;

                                    if (single_word_string == "\n") {
                                        continue;
                                    }
                                }

                                float text_coordinate_y = current_cell_text_cursor_y - text_run.font_size;

                                OutputTextBlock output_text_block;
                                output_text_block.text_content = single_word_string;
                                output_text_block.font_family = text_run.font_family;
                                output_text_block.font_size = text_run.font_size;
                                output_text_block.is_bold = text_run.is_bold;
                                output_text_block.is_italic = text_run.is_italic;
                                output_text_block.is_underline = text_run.is_underline;
                                output_text_block.coordinate_x = text_coordinate_x;
                                output_text_block.coordinate_y = text_coordinate_y;

                                document_page_manager.add_text_block_to_current_page(output_text_block);

                                text_coordinate_x = text_coordinate_x + estimated_word_width + (text_run.font_size * 0.2f);
                            }
                        }
                    }
                }

                current_cell_coordinate_x = cell_right_coordinate_x;
            }

            document_page_manager.decrease_current_coordinate_y(maximum_row_height);
        }

        document_page_manager.decrease_current_coordinate_y(input_table.space_after_in_points);
    }

} // Kết thúc không gian tên CoreLogic