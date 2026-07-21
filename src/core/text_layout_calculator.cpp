#include "../../include/core/TextLayoutCalculator.h"
#include <iostream>

namespace CoreLogic {

    // Phương thức hỗ trợ tách toàn bộ văn bản thành từng từ đơn lẻ dựa trên khoảng trắng
    // (Được đặt trong vùng không gian tên ẩn để chỉ sử dụng nội bộ trong tệp tin này)
    namespace {
        std::vector<std::string> split_text_into_individual_words(const std::string& input_text_content) {
            std::vector<std::string> result_word_list;
            std::string current_word_buffer = "";
            
            for (char current_character : input_text_content) {
                if (current_character == ' ') {
                    if (current_word_buffer.empty() == false) {
                        result_word_list.push_back(current_word_buffer);
                        current_word_buffer = "";
                    }
                    // Bắt buộc giữ lại khoảng trắng thành một phần tử riêng để tính toán canh đều (Justify)
                    result_word_list.push_back(" "); 
                } else if (current_character == '\n') {
                    if (current_word_buffer.empty() == false) {
                        result_word_list.push_back(current_word_buffer);
                        current_word_buffer = "";
                    }
                    result_word_list.push_back("\n");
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

    // Cấu trúc dữ liệu nội bộ để lưu trữ thông tin của từng từ và từng dòng
    struct WordInformation {
        std::string text_content;
        float word_width_in_points;
        InputTextRun original_text_format;
    };

    struct LineInformation {
        std::vector<WordInformation> words_in_this_line;
        float total_width_of_line = 0.0f;
        float maximum_font_size_in_line = 0.0f;
        int count_of_space_characters = 0;
    };

    TextLayoutCalculator::TextLayoutCalculator() {
        // Không gian dành cho việc thiết lập cấu hình ban đầu
    }

    // Phương thức xử lý tính toán tọa độ cho toàn bộ một đoạn văn bản
    void TextLayoutCalculator::calculate_paragraph_coordinates(const InputParagraph& input_paragraph, PageManager& page_manager_reference) {

        float current_coordinate_y = page_manager_reference.get_current_coordinate_y();
        float margin_left_coordinate = page_manager_reference.get_margin_left_coordinate();
        float margin_right_coordinate = page_manager_reference.get_margin_right_coordinate();

        // BƯỚC 1: Áp dụng khoảng hở đầu đoạn văn (Trục Y của PDF hướng lên trên, Y giảm nghĩa là đi xuống)
        current_coordinate_y = current_coordinate_y - input_paragraph.paragraph_format.space_before_in_points;

        // BƯỚC 2: Chẻ chữ và tính toán kích thước trước khi vẽ
        std::vector<WordInformation> all_words_in_paragraph;
        for (const auto& current_text_run : input_paragraph.text_runs) {
            
            PoDoFo::PdfFont* measurement_font = temporary_measurement_document.GetFonts().SearchFont(current_text_run.font_family);
            if (measurement_font == nullptr) {
                measurement_font = temporary_measurement_document.GetFonts().SearchFont("Arial");
            }

            std::vector<std::string> splitted_words_list = split_text_into_individual_words(current_text_run.text_content);
            
            for (const std::string& single_word_string : splitted_words_list) {
                WordInformation new_word_information;
                new_word_information.text_content = single_word_string;
                new_word_information.original_text_format = current_text_run;
                
                // Tránh lỗi khi không có phông chữ hoặc khi gặp ký tự xuống dòng
                if (measurement_font == nullptr || single_word_string == "\n") {
                    new_word_information.word_width_in_points = single_word_string.length() * (current_text_run.font_size * 0.5f);
                } else {
                    PoDoFo::PdfTextState current_text_state;
                    current_text_state.FontSize = current_text_run.font_size;
                    new_word_information.word_width_in_points = measurement_font->GetStringLength(single_word_string, current_text_state);
                }
                all_words_in_paragraph.push_back(new_word_information);
            }
        }

        // BƯỚC 3: Thuật toán Gom dòng (Line Builder) - Xếp từ vào dòng sao cho không bị tràn lề
        std::vector<LineInformation> all_lines_in_paragraph;
        LineInformation current_line_building;
        bool is_first_line_of_paragraph = true;

        for (const WordInformation& processing_word : all_words_in_paragraph) {
            
            // Tính toán khoảng thụt đầu dòng (Indentation)
            float current_indentation_value = input_paragraph.paragraph_format.indent_left_in_points;
            if (is_first_line_of_paragraph == true) {
                current_indentation_value = current_indentation_value + input_paragraph.paragraph_format.indent_first_line_in_points;
            }

            float available_width_for_this_line = margin_right_coordinate - (margin_left_coordinate + current_indentation_value);

            // Bắt buộc rớt dòng nếu người dùng chủ động nhấn Enter
            if (processing_word.text_content == "\n") {
                all_lines_in_paragraph.push_back(current_line_building);
                current_line_building = LineInformation();
                is_first_line_of_paragraph = false;
                continue;
            }

            // Kiểm tra điều kiện tràn lề phải (Word Wrap)
            if (current_line_building.total_width_of_line + processing_word.word_width_in_points > available_width_for_this_line) {
                // Không đẩy khoảng trắng xuống đầu dòng mới làm hư lề
                if (processing_word.text_content != " ") {
                    all_lines_in_paragraph.push_back(current_line_building);
                    current_line_building = LineInformation();
                    current_line_building.words_in_this_line.push_back(processing_word);
                    current_line_building.total_width_of_line = processing_word.word_width_in_points;
                    current_line_building.maximum_font_size_in_line = processing_word.original_text_format.font_size;
                    is_first_line_of_paragraph = false;
                }
            } else {
                current_line_building.words_in_this_line.push_back(processing_word);
                current_line_building.total_width_of_line = current_line_building.total_width_of_line + processing_word.word_width_in_points;
                
                if (processing_word.text_content == " ") {
                    current_line_building.count_of_space_characters = current_line_building.count_of_space_characters + 1;
                }

                if (processing_word.original_text_format.font_size > current_line_building.maximum_font_size_in_line) {
                    current_line_building.maximum_font_size_in_line = processing_word.original_text_format.font_size;
                }
            }
        }
        
        // Cất dòng cuối cùng còn dang dở vào danh sách
        if (current_line_building.words_in_this_line.empty() == false) {
            all_lines_in_paragraph.push_back(current_line_building);
        }

        // BƯỚC 4 & 5: Canh lề, Giãn dòng và Xử lý ngắt trang
        is_first_line_of_paragraph = true;
        for (unsigned int line_index_number = 0; line_index_number < all_lines_in_paragraph.size(); line_index_number = line_index_number + 1) {
            
            LineInformation& processing_line = all_lines_in_paragraph[line_index_number];
            
            // Xử lý cơ bản chống dòng mồ côi (Kiểm tra tràn trang)
            if (input_paragraph.paragraph_format.widow_orphan_control == true) {
                float required_height_for_current_line = processing_line.maximum_font_size_in_line * input_paragraph.paragraph_format.line_spacing_multiplier;
                if (current_coordinate_y - required_height_for_current_line < page_manager_reference.get_margin_bottom_coordinate()) {
                    page_manager_reference.process_new_page_creation();
                    // Lấy lại tọa độ Y mới sau khi đã lật sang trang
                    current_coordinate_y = page_manager_reference.get_current_coordinate_y(); 
                }
            }

            float current_indentation_value = input_paragraph.paragraph_format.indent_left_in_points;
            if (is_first_line_of_paragraph == true) {
                current_indentation_value = current_indentation_value + input_paragraph.paragraph_format.indent_first_line_in_points;
            }
            
            float available_width = margin_right_coordinate - (margin_left_coordinate + current_indentation_value);
            float extra_space_amount = available_width - processing_line.total_width_of_line;
            
            float current_coordinate_x = margin_left_coordinate + current_indentation_value;
            float space_addition_for_justify = 0.0f;

            // Toán học canh lề (Alignment Mathematics)
            if (input_paragraph.paragraph_format.alignment_type == ParagraphFormat::AlignmentType::Center) {
                current_coordinate_x = current_coordinate_x + (extra_space_amount / 2.0f);
            } else if (input_paragraph.paragraph_format.alignment_type == ParagraphFormat::AlignmentType::Right) {
                current_coordinate_x = current_coordinate_x + extra_space_amount;
            } else if (input_paragraph.paragraph_format.alignment_type == ParagraphFormat::AlignmentType::Justify) {
                // Luật của Word: Dòng cuối cùng của đoạn văn không bao giờ được canh đều
                if (line_index_number < all_lines_in_paragraph.size() - 1 && processing_line.count_of_space_characters > 0) {
                    space_addition_for_justify = extra_space_amount / processing_line.count_of_space_characters;
                }
            }

            // Ghi tọa độ của từng chữ để đẩy qua Writer
            for (const WordInformation& finalized_word : processing_line.words_in_this_line) {
                
                // Nếu là khoảng trắng và đang ở chế độ Canh đều, chỉ cộng khoảng cách chứ không cần vẽ
                if (finalized_word.text_content == " " && space_addition_for_justify > 0.0f) {
                    current_coordinate_x = current_coordinate_x + finalized_word.word_width_in_points + space_addition_for_justify;
                    continue; 
                }
                
                if (finalized_word.text_content != " ") {
                    OutputTextBlock finalized_text_block;
                    finalized_text_block.text_content = finalized_word.text_content;
                    finalized_text_block.font_family = finalized_word.original_text_format.font_family;
                    finalized_text_block.font_size = finalized_word.original_text_format.font_size;
                    finalized_text_block.is_bold = finalized_word.original_text_format.is_bold;
                    finalized_text_block.is_italic = finalized_word.original_text_format.is_italic;
                    finalized_text_block.is_underline = finalized_word.original_text_format.is_underline;
                    finalized_text_block.coordinate_x = current_coordinate_x;
                    finalized_text_block.coordinate_y = current_coordinate_y;

                    page_manager_reference.add_text_block_to_current_page(finalized_text_block);
                }
                current_coordinate_x = current_coordinate_x + finalized_word.word_width_in_points;
            }

            // Giãn dòng (Dời cây bút xuống dưới chuẩn bị cho dòng tiếp theo)
            float calculated_line_height = processing_line.maximum_font_size_in_line * input_paragraph.paragraph_format.line_spacing_multiplier;
            current_coordinate_y = current_coordinate_y - calculated_line_height;
            is_first_line_of_paragraph = false;
        }

        // BƯỚC 6: Áp dụng khoảng hở đáy đoạn văn (Space After)
        current_coordinate_y = current_coordinate_y - input_paragraph.paragraph_format.space_after_in_points;
        
        // Giao trả tọa độ cây bút lại cho sếp PageManager quản lý
        page_manager_reference.set_current_coordinate_y(current_coordinate_y);
    }

} // Kết thúc không gian tên CoreLogic