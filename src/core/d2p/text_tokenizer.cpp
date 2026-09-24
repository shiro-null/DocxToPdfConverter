#include "core/d2p/TextTokenizer.h"
#include "core/d2p/FontManager.h"
#include <vector>
#include <string>
#include <iostream>
#include <exception>

namespace CoreLogic {

    namespace {
        // Hằng số quy chuẩn theo đặc tả ECMA-376 Part 1 (mục 17.15.1.25): 720 twips = 36.0 points
        constexpr float ECMA_376_DEFAULT_TAB_STOP_INTERVAL_IN_POINTS = 36.0f;
    }

    std::vector<std::string> TextTokenizer::split_text_into_individual_words(const std::string& input_text_content) {
        std::vector<std::string> result_word_list;
        std::string current_word_buffer = "";
        
        for (char current_character : input_text_content) {
            if (current_character == ' ') {
                if (current_word_buffer.empty() == false) {
                    result_word_list.push_back(current_word_buffer);
                    current_word_buffer = "";
                }
                result_word_list.push_back(" "); 
            } else if (current_character == '\t') {
                if (current_word_buffer.empty() == false) {
                    result_word_list.push_back(current_word_buffer);
                    current_word_buffer = "";
                }
                result_word_list.push_back("\t");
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

    std::vector<WordTokenInformation> TextTokenizer::split_super_long_word_into_fitted_pieces(
        const WordTokenInformation& oversized_word_information,
        float maximum_allowed_width_in_points
    ) {
        std::vector<WordTokenInformation> chopped_word_pieces_list;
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

            float current_character_width_in_points = 0.0f;
            try {
                current_character_width_in_points = FontManager::get_global_font_manager_instance().calculate_text_width_in_points(
                    current_unicode_character,
                    oversized_word_information.original_text_format.font_family,
                    oversized_word_information.original_text_format.font_size,
                    oversized_word_information.original_text_format.is_bold,
                    oversized_word_information.original_text_format.is_italic
                );
            } catch (const std::exception& exception_instance) {
                std::cerr << "[TextTokenizer Error] Ngoai le khi do ky tu Unicode trong tu dai: " 
                          << exception_instance.what() << "\n";
                current_character_width_in_points = oversized_word_information.original_text_format.font_size;
            }

            if (current_chunk_width_in_points + current_character_width_in_points > maximum_allowed_width_in_points && current_chunk_buffer.empty() == false) {
                WordTokenInformation newly_chopped_piece;
                newly_chopped_piece.text_content = current_chunk_buffer;
                newly_chopped_piece.word_width_in_points = current_chunk_width_in_points;
                newly_chopped_piece.original_text_format = oversized_word_information.original_text_format;
                newly_chopped_piece.is_tab_character = false;
                newly_chopped_piece.is_new_line_character = false;
                newly_chopped_piece.is_measurement_valid = true;
                
                chopped_word_pieces_list.push_back(newly_chopped_piece);

                current_chunk_buffer = current_unicode_character;
                current_chunk_width_in_points = current_character_width_in_points;
            } else {
                current_chunk_buffer = current_chunk_buffer + current_unicode_character;
                current_chunk_width_in_points = current_chunk_width_in_points + current_character_width_in_points;
            }
        }

        if (current_chunk_buffer.empty() == false) {
            WordTokenInformation newly_chopped_piece;
            newly_chopped_piece.text_content = current_chunk_buffer;
            newly_chopped_piece.word_width_in_points = current_chunk_width_in_points;
            newly_chopped_piece.original_text_format = oversized_word_information.original_text_format;
            newly_chopped_piece.is_tab_character = false;
            newly_chopped_piece.is_new_line_character = false;
            newly_chopped_piece.is_measurement_valid = true;
            chopped_word_pieces_list.push_back(newly_chopped_piece);
        }

        return chopped_word_pieces_list;
    }

    bool TextTokenizer::is_complex_script_codepoint(char32_t unicode_codepoint) {
        if (unicode_codepoint >= 0x0590 && unicode_codepoint <= 0x05FF) return true;
        if (unicode_codepoint >= 0x0600 && unicode_codepoint <= 0x08FF) return true;
        if (unicode_codepoint >= 0x0900 && unicode_codepoint <= 0x097F) return true;
        if (unicode_codepoint >= 0x0E00 && unicode_codepoint <= 0x0E7F) return true;
        return false;
    }

    bool TextTokenizer::check_string_contains_complex_script(const std::string& input_utf8_string) {
        std::size_t current_byte_index = 0;
        const std::size_t total_length = input_utf8_string.length();

        while (current_byte_index < total_length) {
            const unsigned char lead_byte = static_cast<unsigned char>(input_utf8_string[current_byte_index]);
            char32_t codepoint = 0;
            std::size_t sequence_length = 0;

            if (lead_byte < 0x80) {
                codepoint = lead_byte;
                sequence_length = 1;
            } else if ((lead_byte & 0xE0) == 0xC0) {
                if (current_byte_index + 1 < total_length) {
                    codepoint = ((lead_byte & 0x1F) << 6) |
                                (static_cast<unsigned char>(input_utf8_string[current_byte_index + 1]) & 0x3F);
                    sequence_length = 2;
                }
            } else if ((lead_byte & 0xF0) == 0xE0) {
                if (current_byte_index + 2 < total_length) {
                    codepoint = ((lead_byte & 0x0F) << 12) |
                                ((static_cast<unsigned char>(input_utf8_string[current_byte_index + 1]) & 0x3F) << 6) |
                                (static_cast<unsigned char>(input_utf8_string[current_byte_index + 2]) & 0x3F);
                    sequence_length = 3;
                }
            } else if ((lead_byte & 0xF8) == 0xF0) {
                if (current_byte_index + 3 < total_length) {
                    codepoint = ((lead_byte & 0x07) << 18) |
                                ((static_cast<unsigned char>(input_utf8_string[current_byte_index + 1]) & 0x3F) << 12) |
                                ((static_cast<unsigned char>(input_utf8_string[current_byte_index + 2]) & 0x3F) << 6) |
                                (static_cast<unsigned char>(input_utf8_string[current_byte_index + 3]) & 0x3F);
                    sequence_length = 4;
                }
            }

            if (sequence_length == 0) {
                current_byte_index = current_byte_index + 1;
                continue;
            }

            if (is_complex_script_codepoint(codepoint) == true) {
                return true;
            }

            current_byte_index = current_byte_index + sequence_length;
        }

        return false;
    }

    void TextTokenizer::resolve_effective_text_format(
        const std::string& word_text,
        const InputTextRun& source_run_format,
        std::string& output_resolved_font_family,
        float& output_resolved_font_size
    ) {
        const bool is_complex_script_word = check_string_contains_complex_script(word_text);

        if (is_complex_script_word == true) {
            if (source_run_format.complex_script_font.empty() == false) {
                output_resolved_font_family = source_run_format.complex_script_font;
            } else {
                output_resolved_font_family = source_run_format.font_family;
            }

            if (source_run_format.complex_script_font_size > 0.0f) {
                output_resolved_font_size = source_run_format.complex_script_font_size;
            } else {
                output_resolved_font_size = source_run_format.font_size;
            }
        } else {
            output_resolved_font_family = source_run_format.font_family;
            output_resolved_font_size = source_run_format.font_size;
        }
    }

    std::vector<WordTokenInformation> TextTokenizer::tokenize_paragraph_into_words(
        const InputParagraph& input_paragraph,
        float available_maximum_width_in_points
    ) {
        std::vector<WordTokenInformation> all_words_in_paragraph;

        // Ưu tiên đọc khoảng cách Tab mặc định từ Reader nạp từ XML, nếu không có thì áp dụng chuẩn ECMA-376
        float resolved_tab_stop_width = input_paragraph.paragraph_format.default_tab_stop_interval_in_points;
        if (resolved_tab_stop_width <= 0.0f) {
            resolved_tab_stop_width = ECMA_376_DEFAULT_TAB_STOP_INTERVAL_IN_POINTS;
        }

        for (const auto& current_text_run : input_paragraph.text_runs) {
            if (current_text_run.text_content.empty() == true) {
                WordTokenInformation empty_word_information;
                empty_word_information.text_content = "";
                empty_word_information.word_width_in_points = 0.0f;
                empty_word_information.original_text_format = current_text_run;
                empty_word_information.is_tab_character = false;
                empty_word_information.is_new_line_character = false;
                empty_word_information.is_measurement_valid = true;
                all_words_in_paragraph.push_back(empty_word_information);
                continue;
            }

            std::vector<std::string> splitted_words_list = split_text_into_individual_words(current_text_run.text_content);
            
            for (const std::string& single_word_string : splitted_words_list) {
                WordTokenInformation new_word_information;
                new_word_information.text_content = single_word_string;
                new_word_information.original_text_format = current_text_run;

                std::string effective_font_family = "";
                float effective_font_size = 0.0f;
                resolve_effective_text_format(single_word_string, current_text_run, effective_font_family, effective_font_size);

                new_word_information.original_text_format.font_family = effective_font_family;
                new_word_information.original_text_format.font_size = effective_font_size;
                
                if (single_word_string == "\n") {
                    new_word_information.word_width_in_points = 0.0f;
                    new_word_information.is_tab_character = false;
                    new_word_information.is_new_line_character = true;
                    new_word_information.is_measurement_valid = true;
                    all_words_in_paragraph.push_back(new_word_information);
                } else if (single_word_string == "\t") {
                    new_word_information.word_width_in_points = resolved_tab_stop_width;
                    new_word_information.is_tab_character = true;
                    new_word_information.is_new_line_character = false;
                    new_word_information.is_measurement_valid = true;
                    all_words_in_paragraph.push_back(new_word_information);
                } else {
                    new_word_information.is_tab_character = false;
                    new_word_information.is_new_line_character = false;

                    try {
                        new_word_information.word_width_in_points = FontManager::get_global_font_manager_instance().calculate_text_width_in_points(
                            single_word_string, 
                            effective_font_family, 
                            effective_font_size,
                            current_text_run.is_bold,
                            current_text_run.is_italic
                        );

                        if (new_word_information.word_width_in_points <= 0.0f && single_word_string != " ") {
                            new_word_information.is_measurement_valid = false;
                            new_word_information.diagnostic_error_message = 
                                "Phong chu '" + effective_font_family + "' khong the do do rong cho tu: '" + single_word_string + "'.";
                            
                            // Bảo lưu không gian chiếm dụng tối thiểu để chống sụp đổ layout
                            new_word_information.reserved_fallback_width_in_points = effective_font_size * single_word_string.length();
                            new_word_information.reserved_fallback_height_in_points = effective_font_size;
                        } else {
                            new_word_information.is_measurement_valid = true;
                        }
                    } catch (const std::exception& exception_instance) {
                        std::cerr << "[TextTokenizer Error] Ngoai le khi do do rong tu '" << single_word_string 
                                  << "': " << exception_instance.what() << "\n";
                        new_word_information.is_measurement_valid = false;
                        new_word_information.diagnostic_error_message = exception_instance.what();
                        new_word_information.reserved_fallback_width_in_points = effective_font_size * single_word_string.length();
                        new_word_information.reserved_fallback_height_in_points = effective_font_size;
                    }

                    if (new_word_information.word_width_in_points > available_maximum_width_in_points && single_word_string != " ") {
                        std::vector<WordTokenInformation> chopped_word_pieces_list = split_super_long_word_into_fitted_pieces(
                            new_word_information, 
                            available_maximum_width_in_points
                        );
                        for (const WordTokenInformation& chopped_piece : chopped_word_pieces_list) {
                            all_words_in_paragraph.push_back(chopped_piece);
                        }
                    } else {
                        all_words_in_paragraph.push_back(new_word_information);
                    }
                }
            }
        }

        return all_words_in_paragraph;
    }

} // Kết thúc không gian tên CoreLogic