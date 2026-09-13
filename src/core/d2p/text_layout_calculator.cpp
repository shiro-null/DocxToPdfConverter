#include "core/d2p/TextLayoutCalculator.h"
#include "core/d2p/FontManager.h"
#include <iostream>

namespace CoreLogic {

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

        std::vector<WordInformation> split_super_long_word_into_fitted_pieces(
            const WordInformation& oversized_word_information,
            float maximum_allowed_width_in_points
        ) {
            std::vector<WordInformation> chopped_word_pieces_list;
            std::string current_chunk_buffer = "";
            float current_chunk_width_in_points = 0.0f;

            std::size_t current_byte_index_position = 0;
            const std::string& original_text_content = oversized_word_information.text_content;
            const std::size_t total_string_byte_length = original_text_content.length();

            while (current_byte_index_position < total_string_byte_length) {
                
                const unsigned char first_byte_value = static_cast<unsigned char>(original_text_content[current_byte_index_position]);
                std::size_t character_byte_length = 1;

                if ((first_byte_value & 0xE0) == 0xC0) {
                    character_byte_length = 2;
                } else if ((first_byte_value & 0xF0) == 0xE0) {
                    character_byte_length = 3;
                } else if ((first_byte_value & 0xF8) == 0xF0) {
                    character_byte_length = 4;
                }

                std::string current_unicode_character = original_text_content.substr(current_byte_index_position, character_byte_length);
                current_byte_index_position = current_byte_index_position + character_byte_length;

                float current_character_width_in_points = FontManager::get_global_font_manager_instance().calculate_text_width_in_points(
                    current_unicode_character,
                    oversized_word_information.original_text_format.font_family,
                    oversized_word_information.original_text_format.font_size
                );

                if (current_chunk_width_in_points + current_character_width_in_points > maximum_allowed_width_in_points && current_chunk_buffer.empty() == false) {
                    WordInformation newly_chopped_piece;
                    newly_chopped_piece.text_content = current_chunk_buffer;
                    newly_chopped_piece.word_width_in_points = current_chunk_width_in_points;
                    newly_chopped_piece.original_text_format = oversized_word_information.original_text_format;
                    
                    chopped_word_pieces_list.push_back(newly_chopped_piece);

                    current_chunk_buffer = current_unicode_character;
                    current_chunk_width_in_points = current_character_width_in_points;
                } else {
                    current_chunk_buffer = current_chunk_buffer + current_unicode_character;
                    current_chunk_width_in_points = current_chunk_width_in_points + current_character_width_in_points;
                }
            }

            if (current_chunk_buffer.empty() == false) {
                WordInformation newly_chopped_piece;
                newly_chopped_piece.text_content = current_chunk_buffer;
                newly_chopped_piece.word_width_in_points = current_chunk_width_in_points;
                newly_chopped_piece.original_text_format = oversized_word_information.original_text_format;
                chopped_word_pieces_list.push_back(newly_chopped_piece);
            }

            return chopped_word_pieces_list;
        }

        // Hàm nội bộ hỗ trợ gom dòng chuẩn xác để tái sử dụng cho cả 3 phương thức bên dưới
        std::vector<LineInformation> build_lines_for_paragraph(
            const InputParagraph& input_paragraph, 
            float available_maximum_width_in_points
        ) {
            std::vector<WordInformation> all_words_in_paragraph;
            for (const auto& current_text_run : input_paragraph.text_runs) {
                std::vector<std::string> splitted_words_list = split_text_into_individual_words(current_text_run.text_content);
                
                for (const std::string& single_word_string : splitted_words_list) {
                    WordInformation new_word_information;
                    new_word_information.text_content = single_word_string;
                    new_word_information.original_text_format = current_text_run;
                    
                    if (single_word_string == "\n") {
                        new_word_information.word_width_in_points = 0.0f;
                        all_words_in_paragraph.push_back(new_word_information);
                    } else {
                        new_word_information.word_width_in_points = FontManager::get_global_font_manager_instance().calculate_text_width_in_points(
                            single_word_string, 
                            current_text_run.font_family, 
                            current_text_run.font_size
                        );

                        if (new_word_information.word_width_in_points > available_maximum_width_in_points && single_word_string != " ") {
                            std::vector<WordInformation> chopped_word_pieces_list = split_super_long_word_into_fitted_pieces(
                                new_word_information, 
                                available_maximum_width_in_points
                            );
                            for (const WordInformation& chopped_piece : chopped_word_pieces_list) {
                                all_words_in_paragraph.push_back(chopped_piece);
                            }
                        } else {
                            all_words_in_paragraph.push_back(new_word_information);
                        }
                    }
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

                float available_width_for_this_line = available_maximum_width_in_points - current_indentation_value;

                if (processing_word.text_content == "\n") {
                    all_lines_in_paragraph.push_back(current_line_building);
                    current_line_building = LineInformation();
                    is_first_line_of_paragraph = false;
                    continue;
                }

                if (current_line_building.total_width_of_line + processing_word.word_width_in_points > available_width_for_this_line) {
                    if (processing_word.text_content != " ") {
                        
                        // Chặn họng nó lại: Chỉ khi nào dòng hiện tại có chứa chữ thật sự thì mới được quyền đẩy vô danh sách
                        if (current_line_building.words_in_this_line.empty() == false) {
                            all_lines_in_paragraph.push_back(current_line_building);
                        }
                        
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
            
            return all_lines_in_paragraph;
        }
    }

    TextLayoutCalculator::TextLayoutCalculator() {
        // Khởi tạo thông số mặc định
    }

    void TextLayoutCalculator::calculate_paragraph_coordinates(
        const InputParagraph& input_paragraph, 
        PageManager& page_manager_reference
    ) {
        float margin_left_coordinate = page_manager_reference.get_margin_left_coordinate();
        float margin_right_coordinate = page_manager_reference.get_margin_right_coordinate();
        float absolute_maximum_page_width = margin_right_coordinate - margin_left_coordinate;

        std::vector<LineInformation> all_lines_in_paragraph = build_lines_for_paragraph(input_paragraph, absolute_maximum_page_width);
        
        float current_coordinate_y = page_manager_reference.get_current_coordinate_y();
        current_coordinate_y = current_coordinate_y - input_paragraph.paragraph_format.space_before_in_points;

        bool is_first_line_of_paragraph = true;
        
        for (unsigned int line_index_number = 0; line_index_number < all_lines_in_paragraph.size(); line_index_number = line_index_number + 1) {
            LineInformation& processing_line = all_lines_in_paragraph[line_index_number];
            
            // Xử lý Widow/Orphan rớt trang cho đoạn văn bình thường trên giấy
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
            
            float available_width = absolute_maximum_page_width - current_indentation_value;
            float extra_space_amount = available_width - processing_line.total_width_of_line;
            float current_coordinate_x = margin_left_coordinate + current_indentation_value;
            float space_addition_for_justify = 0.0f;

            if (input_paragraph.paragraph_format.alignment_type == ParagraphFormat::AlignmentType::Center) {
                current_coordinate_x = current_coordinate_x + (extra_space_amount / 2.0f);
            } else if (input_paragraph.paragraph_format.alignment_type == ParagraphFormat::AlignmentType::Right) {
                current_coordinate_x = current_coordinate_x + extra_space_amount;
            } else if (input_paragraph.paragraph_format.alignment_type == ParagraphFormat::AlignmentType::Justify) {
                if (line_index_number < all_lines_in_paragraph.size() - 1) {
                    if (processing_line.count_of_space_characters > 0) {
                        space_addition_for_justify = extra_space_amount / processing_line.count_of_space_characters;
                    } else if (processing_line.words_in_this_line.size() > 1) {
                        // Trị ngoại lệ: Nếu dòng toàn chữ bị băm (không có khoảng trắng), chia không gian dư thừa cho các rãnh cắt
                        space_addition_for_justify = extra_space_amount / (processing_line.words_in_this_line.size() - 1);
                    }
                }
            }

            for (std::size_t word_index_number = 0; word_index_number < processing_line.words_in_this_line.size(); word_index_number = word_index_number + 1) {
                const WordInformation& finalized_word = processing_line.words_in_this_line[word_index_number];
                
                if (finalized_word.text_content == " " && space_addition_for_justify > 0.0f && processing_line.count_of_space_characters > 0) {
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
                    // Bắt đầu phần bổ sung dữ liệu theo yêu cầu
                    finalized_text_block.text_color = finalized_word.original_text_format.text_color;
                    finalized_text_block.is_strikethrough = finalized_word.original_text_format.is_strikethrough;
                    finalized_text_block.character_spacing_in_points = finalized_word.original_text_format.character_spacing_in_points;
                    // Kết thúc phần bổ sung
                    finalized_text_block.coordinate_x = current_coordinate_x;
                    
                    // (Lưu ý: Tọa độ Y thì mày tự xử theo đúng logic của từng hàm vẽ đoạn văn hoặc vẽ trong bảng nha)
                    finalized_text_block.coordinate_y = current_coordinate_y; 

                    page_manager_reference.add_text_block_to_current_page(finalized_text_block);
                }
                current_coordinate_x = current_coordinate_x + finalized_word.word_width_in_points;

                // Tản không gian bù trừ cho các khối chữ bị băm (nếu có)
                if (processing_line.count_of_space_characters == 0 && space_addition_for_justify > 0.0f && word_index_number < processing_line.words_in_this_line.size() - 1) {
                    current_coordinate_x = current_coordinate_x + space_addition_for_justify;
                }
            }

            float calculated_line_height = processing_line.maximum_font_size_in_line * input_paragraph.paragraph_format.line_spacing_multiplier;
            current_coordinate_y = current_coordinate_y - calculated_line_height;
            is_first_line_of_paragraph = false;
        }

        // Tiến hành kiểm tra và khởi tạo khối màu nền cho toàn bộ đoạn văn bản nếu tồn tại mã màu
        if (input_paragraph.paragraph_format.shading_fill.empty() == false) {
            OutputRectangle paragraph_background_rectangle;
            paragraph_background_rectangle.coordinate_x = margin_left_coordinate;
            
            // Tọa độ trục Y bắt đầu của hình chữ nhật được tính từ mép dưới cùng của đoạn văn
            paragraph_background_rectangle.coordinate_y = current_coordinate_y;
            paragraph_background_rectangle.width_in_points = absolute_maximum_page_width;
            
            // Chiều cao tổng thể là điểm bắt đầu trừ đi điểm kết thúc của nội dung văn bản
            float starting_coordinate_y = page_manager_reference.get_current_coordinate_y() - input_paragraph.paragraph_format.space_before_in_points;
            paragraph_background_rectangle.height_in_points = starting_coordinate_y - current_coordinate_y;
            paragraph_background_rectangle.fill_color = input_paragraph.paragraph_format.shading_fill;
            
            page_manager_reference.add_rectangle_block_to_current_page(paragraph_background_rectangle);
        }

        current_coordinate_y = current_coordinate_y - input_paragraph.paragraph_format.space_after_in_points;
        page_manager_reference.set_current_coordinate_y(current_coordinate_y);
    }

    float TextLayoutCalculator::calculate_paragraph_height_within_bounded_box(
        const InputParagraph& input_paragraph,
        float available_maximum_width_in_points
    ) {
        std::vector<LineInformation> all_lines_in_paragraph = build_lines_for_paragraph(input_paragraph, available_maximum_width_in_points);
        
        float total_calculated_height = input_paragraph.paragraph_format.space_before_in_points;
        
        for (const LineInformation& processing_line : all_lines_in_paragraph) {
            float calculated_line_height = processing_line.maximum_font_size_in_line * input_paragraph.paragraph_format.line_spacing_multiplier;
            total_calculated_height = total_calculated_height + calculated_line_height;
        }
        
        total_calculated_height = total_calculated_height + input_paragraph.paragraph_format.space_after_in_points;
        return total_calculated_height;
    }

    float TextLayoutCalculator::draw_paragraph_within_bounded_box(
        const InputParagraph& input_paragraph,
        PageManager& page_manager_reference,
        float start_coordinate_x,
        float start_coordinate_y,
        float available_maximum_width_in_points
    ) {
        std::vector<LineInformation> all_lines_in_paragraph = build_lines_for_paragraph(input_paragraph, available_maximum_width_in_points);
        
        float current_cursor_coordinate_y = start_coordinate_y - input_paragraph.paragraph_format.space_before_in_points;
        float total_consumed_height = input_paragraph.paragraph_format.space_before_in_points;
        bool is_first_line_of_paragraph = true;

        for (unsigned int line_index_number = 0; line_index_number < all_lines_in_paragraph.size(); line_index_number = line_index_number + 1) {
            LineInformation& processing_line = all_lines_in_paragraph[line_index_number];
            
            float current_indentation_value = input_paragraph.paragraph_format.indent_left_in_points;
            if (is_first_line_of_paragraph == true) {
                current_indentation_value = current_indentation_value + input_paragraph.paragraph_format.indent_first_line_in_points;
            }
            
            float available_width = available_maximum_width_in_points - current_indentation_value;
            float extra_space_amount = available_width - processing_line.total_width_of_line;
            float current_coordinate_x = start_coordinate_x + current_indentation_value;
            float space_addition_for_justify = 0.0f;

            if (input_paragraph.paragraph_format.alignment_type == ParagraphFormat::AlignmentType::Center) {
                current_coordinate_x = current_coordinate_x + (extra_space_amount / 2.0f);
            } else if (input_paragraph.paragraph_format.alignment_type == ParagraphFormat::AlignmentType::Right) {
                current_coordinate_x = current_coordinate_x + extra_space_amount;
            } else if (input_paragraph.paragraph_format.alignment_type == ParagraphFormat::AlignmentType::Justify) {
                if (line_index_number < all_lines_in_paragraph.size() - 1) {
                    if (processing_line.count_of_space_characters > 0) {
                        space_addition_for_justify = extra_space_amount / processing_line.count_of_space_characters;
                    } else if (processing_line.words_in_this_line.size() > 1) {
                        // Trị ngoại lệ: Nếu dòng toàn chữ bị băm (không có khoảng trắng), chia không gian dư thừa cho các rãnh cắt
                        space_addition_for_justify = extra_space_amount / (processing_line.words_in_this_line.size() - 1);
                    }
                }
            }

            for (std::size_t word_index_number = 0; word_index_number < processing_line.words_in_this_line.size(); word_index_number = word_index_number + 1) {
                const WordInformation& finalized_word = processing_line.words_in_this_line[word_index_number];
                
                if (finalized_word.text_content == " " && space_addition_for_justify > 0.0f && processing_line.count_of_space_characters > 0) {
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
                    // Xin phép bổ sung các thuộc tính định dạng chữ chi tiết theo yêu cầu của hệ thống
                    finalized_text_block.text_color = finalized_word.original_text_format.text_color;
                    finalized_text_block.is_strikethrough = finalized_word.original_text_format.is_strikethrough;
                    finalized_text_block.character_spacing_in_points = finalized_word.original_text_format.character_spacing_in_points;//
                    finalized_text_block.coordinate_x = current_coordinate_x;
                    
                    // Đoạn văn trong ô bảng sẽ mốc tọa độ dựa trên baseline chuẩn của font size
                    finalized_text_block.coordinate_y = current_cursor_coordinate_y - finalized_word.original_text_format.font_size;

                    page_manager_reference.add_text_block_to_current_page(finalized_text_block);
                }
                current_coordinate_x = current_coordinate_x + finalized_word.word_width_in_points;

                // Tản không gian bù trừ cho các khối chữ bị băm (nếu có)
                if (processing_line.count_of_space_characters == 0 && space_addition_for_justify > 0.0f && word_index_number < processing_line.words_in_this_line.size() - 1) {
                    current_coordinate_x = current_coordinate_x + space_addition_for_justify;
                }
            }

            float calculated_line_height = processing_line.maximum_font_size_in_line * input_paragraph.paragraph_format.line_spacing_multiplier;
            current_cursor_coordinate_y = current_cursor_coordinate_y - calculated_line_height;
            total_consumed_height = total_consumed_height + calculated_line_height;
            is_first_line_of_paragraph = false;
        }

        // Tiến hành kiểm tra và khởi tạo khối màu nền cho toàn bộ đoạn văn bản bên trong ô giới hạn
        if (input_paragraph.paragraph_format.shading_fill.empty() == false) {
            OutputRectangle paragraph_background_rectangle;
            paragraph_background_rectangle.coordinate_x = start_coordinate_x;
            paragraph_background_rectangle.coordinate_y = current_cursor_coordinate_y;
            paragraph_background_rectangle.width_in_points = available_maximum_width_in_points;
            
            float starting_coordinate_y = start_coordinate_y - input_paragraph.paragraph_format.space_before_in_points;
            paragraph_background_rectangle.height_in_points = starting_coordinate_y - current_cursor_coordinate_y;
            paragraph_background_rectangle.fill_color = input_paragraph.paragraph_format.shading_fill;
            
            page_manager_reference.add_rectangle_block_to_current_page(paragraph_background_rectangle);
        }

        total_consumed_height = total_consumed_height + input_paragraph.paragraph_format.space_after_in_points;
        return total_consumed_height;
    }

} // Kết thúc không gian tên CoreLogic