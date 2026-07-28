#include "core/d2p/TextLayoutCalculator.h"
#include "core/d2p/FontManager.h"
#include <iostream>

namespace CoreLogic {

    namespace {

        // Phương thức trợ giúp đếm số lượng ký tự Unicode (Code Points) thực tế trong chuỗi UTF-8
        std::size_t calculate_utf8_character_code_point_count(const std::string& input_utf8_text_content) {
            std::size_t total_character_count = 0;
            std::size_t current_byte_index_position = 0;
            const std::size_t total_string_byte_length = input_utf8_text_content.length();

            while (current_byte_index_position < total_string_byte_length) {
                const unsigned char current_byte_value = static_cast<unsigned char>(input_utf8_text_content[current_byte_index_position]);

                if (current_byte_value < 0x80) {
                    current_byte_index_position += 1;
                } else if ((current_byte_value & 0xE0) == 0xC0) {
                    current_byte_index_position += 2;
                } else if ((current_byte_value & 0xF0) == 0xE0) {
                    current_byte_index_position += 3;
                } else if ((current_byte_value & 0xF8) == 0xF0) {
                    current_byte_index_position += 4;
                } else {
                    current_byte_index_position += 1;
                }

                total_character_count += 1;
            }

            return total_character_count;
        }

        // Phương thức hỗ trợ tách toàn bộ văn bản thành từng từ đơn lẻ dựa trên khoảng trắng
        std::vector<std::string> split_text_into_individual_words(const std::string& input_text_content) {
            std::vector<std::string> result_word_list;
            std::string current_word_buffer = "";
            
            for (char current_character : input_text_content) {
                if (current_character == ' ') {
                    if (current_word_buffer.empty() == false) {
                        result_word_list.push_back(current_word_buffer);
                        current_word_buffer = "";
                    }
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
        // Khởi tạo các thông số ban đầu
    }

    void TextLayoutCalculator::calculate_paragraph_coordinates(
        const InputParagraph& input_paragraph, 
        PageManager& page_manager_reference
    ) {

        float current_coordinate_y = page_manager_reference.get_current_coordinate_y();
        float margin_left_coordinate = page_manager_reference.get_margin_left_coordinate();
        float margin_right_coordinate = page_manager_reference.get_margin_right_coordinate();

        current_coordinate_y = current_coordinate_y - input_paragraph.paragraph_format.space_before_in_points;

        std::vector<WordInformation> all_words_in_paragraph;
        for (const auto& current_text_run : input_paragraph.text_runs) {

            std::vector<std::string> splitted_words_list = split_text_into_individual_words(current_text_run.text_content);
            
            for (const std::string& single_word_string : splitted_words_list) {
                WordInformation new_word_information;
                new_word_information.text_content = single_word_string;
                new_word_information.original_text_format = current_text_run;
                
                if (single_word_string == "\n") {
                    new_word_information.word_width_in_points = 0.0f;
                } else {
                    // Gọi trực tiếp FontManager Singleton để tính chính xác độ rộng word (có cache O(1))
                    new_word_information.word_width_in_points = FontManager::get_global_font_manager_instance().calculate_text_width_in_points(
                        single_word_string, 
                        current_text_run.font_family, 
                        current_text_run.font_size
                    );
                }
                all_words_in_paragraph.push_back(new_word_information);
            }
        }

        std::vector<LineInformation> all_lines_in_paragraph;
        LineInformation current_line_building;
        bool is_first_line_of_paragraph = true;

        for (const WordInformation& processing_word : all_words_in_paragraph) {
            
            float current_indentation_value = input_paragraph.paragraph_format.indent_left_in_points;
            if (is_first_line_of_paragraph == true) {
                current_indentation_value = current_indentation_value + input_paragraph.paragraph_format.indent_first_line_in_points;
            }

            float available_width_for_this_line = margin_right_coordinate - (margin_left_coordinate + current_indentation_value);

            if (processing_word.text_content == "\n") {
                all_lines_in_paragraph.push_back(current_line_building);
                current_line_building = LineInformation();
                is_first_line_of_paragraph = false;
                continue;
            }

            if (current_line_building.total_width_of_line + processing_word.word_width_in_points > available_width_for_this_line) {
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
        
        if (current_line_building.words_in_this_line.empty() == false) {
            all_lines_in_paragraph.push_back(current_line_building);
        }

        is_first_line_of_paragraph = true;
        for (unsigned int line_index_number = 0; line_index_number < all_lines_in_paragraph.size(); line_index_number = line_index_number + 1) {
            
            LineInformation& processing_line = all_lines_in_paragraph[line_index_number];
            
            if (input_paragraph.paragraph_format.widow_orphan_control == true) {
                float required_height_for_current_line = processing_line.maximum_font_size_in_line * input_paragraph.paragraph_format.line_spacing_multiplier;
                if (current_coordinate_y - required_height_for_current_line < page_manager_reference.get_margin_bottom_coordinate()) {
                    page_manager_reference.process_new_page_creation();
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

            if (input_paragraph.paragraph_format.alignment_type == ParagraphFormat::AlignmentType::Center) {
                current_coordinate_x = current_coordinate_x + (extra_space_amount / 2.0f);
            } else if (input_paragraph.paragraph_format.alignment_type == ParagraphFormat::AlignmentType::Right) {
                current_coordinate_x = current_coordinate_x + extra_space_amount;
            } else if (input_paragraph.paragraph_format.alignment_type == ParagraphFormat::AlignmentType::Justify) {
                if (line_index_number < all_lines_in_paragraph.size() - 1 && processing_line.count_of_space_characters > 0) {
                    space_addition_for_justify = extra_space_amount / processing_line.count_of_space_characters;
                }
            }

            for (const WordInformation& finalized_word : processing_line.words_in_this_line) {
                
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

            float calculated_line_height = processing_line.maximum_font_size_in_line * input_paragraph.paragraph_format.line_spacing_multiplier;
            current_coordinate_y = current_coordinate_y - calculated_line_height;
            is_first_line_of_paragraph = false;
        }

        current_coordinate_y = current_coordinate_y - input_paragraph.paragraph_format.space_after_in_points;
        page_manager_reference.set_current_coordinate_y(current_coordinate_y);
    }

} // Kết thúc không gian tên CoreLogic