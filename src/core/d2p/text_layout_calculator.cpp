#include "core/d2p/TextLayoutCalculator.h"
#include "core/d2p/FontManager.h"
#include "core/d2p/DiagnosticLog.h"
#include <iostream>
#include <cmath>
#include <algorithm>
#include <vector>
#include <unordered_map>

namespace CoreLogic {

    struct WordInformation {
        std::string text_content;
        float word_width_in_points = 0.0f;
        InputTextRun original_text_format;
        bool is_tab_character = false;
    };

    struct LineInformation {
        std::vector<WordInformation> words_in_this_line;
        float total_width_of_line = 0.0f;
        float maximum_font_size_in_line = 0.0f;
        int count_of_space_characters = 0;
    };

    struct TextSegmentInLine {
        std::vector<std::size_t> word_indices_in_segment;
        bool has_preceding_tab = false;
        float total_segment_width = 0.0f;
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
                    oversized_word_information.original_text_format.font_size,
                    oversized_word_information.original_text_format.is_bold,
                    oversized_word_information.original_text_format.is_italic
                );

                if (current_chunk_width_in_points + current_character_width_in_points > maximum_allowed_width_in_points && current_chunk_buffer.empty() == false) {
                    WordInformation newly_chopped_piece;
                    newly_chopped_piece.text_content = current_chunk_buffer;
                    newly_chopped_piece.word_width_in_points = current_chunk_width_in_points;
                    newly_chopped_piece.original_text_format = oversized_word_information.original_text_format;
                    newly_chopped_piece.is_tab_character = false;
                    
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
                newly_chopped_piece.is_tab_character = false;
                chopped_word_pieces_list.push_back(newly_chopped_piece);
            }

            return chopped_word_pieces_list;
        }

        bool is_complex_script_codepoint(char32_t unicode_codepoint) {
            if (unicode_codepoint >= 0x0590 && unicode_codepoint <= 0x05FF) return true;
            if (unicode_codepoint >= 0x0600 && unicode_codepoint <= 0x08FF) return true;
            if (unicode_codepoint >= 0x0900 && unicode_codepoint <= 0x097F) return true;
            if (unicode_codepoint >= 0x0E00 && unicode_codepoint <= 0x0E7F) return true;
            return false;
        }

        bool check_string_contains_complex_script(const std::string& input_utf8_string) {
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

        void resolve_effective_text_format(
            const std::string& word_text,
            const InputTextRun& source_run_format,
            std::string& out_resolved_font_family,
            float& out_resolved_font_size
        ) {
            const bool is_complex_script_word = check_string_contains_complex_script(word_text);

            if (is_complex_script_word == true) {
                if (source_run_format.complex_script_font.empty() == false) {
                    out_resolved_font_family = source_run_format.complex_script_font;
                } else {
                    out_resolved_font_family = source_run_format.font_family;
                }

                if (source_run_format.complex_script_font_size > 0.0f) {
                    out_resolved_font_size = source_run_format.complex_script_font_size;
                } else {
                    out_resolved_font_size = source_run_format.font_size;
                }
            } else {
                out_resolved_font_family = source_run_format.font_family;
                out_resolved_font_size = source_run_format.font_size;
            }
        }

        std::vector<LineInformation> build_lines_for_paragraph(
            const InputParagraph& input_paragraph, 
            float available_maximum_width_in_points
        ) {
            std::vector<WordInformation> all_words_in_paragraph;
            const float standard_tab_stop_width = 36.0f;

            for (const auto& current_text_run : input_paragraph.text_runs) {
                if (current_text_run.text_content.empty() == true) {
                    WordInformation empty_word_information;
                    empty_word_information.text_content = "";
                    empty_word_information.word_width_in_points = 0.0f;
                    empty_word_information.original_text_format = current_text_run;
                    empty_word_information.is_tab_character = false;
                    all_words_in_paragraph.push_back(empty_word_information);
                    continue;
                }

                std::vector<std::string> splitted_words_list = split_text_into_individual_words(current_text_run.text_content);
                
                for (const std::string& single_word_string : splitted_words_list) {
                    WordInformation new_word_information;
                    new_word_information.text_content = single_word_string;
                    new_word_information.original_text_format = current_text_run;

                    std::string effective_font_family;
                    float effective_font_size = 0.0f;
                    resolve_effective_text_format(single_word_string, current_text_run, effective_font_family, effective_font_size);

                    new_word_information.original_text_format.font_family = effective_font_family;
                    new_word_information.original_text_format.font_size = effective_font_size;
                    
                    if (single_word_string == "\n") {
                        new_word_information.word_width_in_points = 0.0f;
                        new_word_information.is_tab_character = false;
                        all_words_in_paragraph.push_back(new_word_information);
                    } else if (single_word_string == "\t") {
                        new_word_information.word_width_in_points = standard_tab_stop_width;
                        new_word_information.is_tab_character = true;
                        all_words_in_paragraph.push_back(new_word_information);
                    } else {
                        new_word_information.is_tab_character = false;
                        new_word_information.word_width_in_points = FontManager::get_global_font_manager_instance().calculate_text_width_in_points(
                            single_word_string, 
                            effective_font_family, 
                            effective_font_size,
                            current_text_run.is_bold,
                            current_text_run.is_italic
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

        std::vector<TextSegmentInLine> segment_line_by_tab_stops(const std::vector<WordInformation>& words_in_line) {
            std::vector<TextSegmentInLine> segments_list;
            TextSegmentInLine active_segment;

            for (std::size_t word_index = 0; word_index < words_in_line.size(); ++word_index) {
                const WordInformation& word_item = words_in_line[word_index];
                if (word_item.is_tab_character == true) {
                    if (active_segment.word_indices_in_segment.empty() == false || active_segment.has_preceding_tab == true) {
                        segments_list.push_back(active_segment);
                        active_segment = TextSegmentInLine();
                    }
                    active_segment.has_preceding_tab = true;
                } else {
                    active_segment.word_indices_in_segment.push_back(word_index);
                    active_segment.total_segment_width += word_item.word_width_in_points;
                }
            }
            if (active_segment.word_indices_in_segment.empty() == false || active_segment.has_preceding_tab == true) {
                segments_list.push_back(active_segment);
            }
            return segments_list;
        }

        float calculate_dynamic_line_height(
            const LineInformation& processing_line, 
            const ParagraphFormat& paragraph_format
        ) {
            if (paragraph_format.line_spacing_rule == ParagraphFormat::LineSpacingRule::Exact) {
                if (paragraph_format.line_spacing_in_points > 0.0f) {
                    return paragraph_format.line_spacing_in_points;
                }
                return processing_line.maximum_font_size_in_line;
            }

            if (processing_line.words_in_this_line.empty() == true) {
                return processing_line.maximum_font_size_in_line * 1.15f;
            }

            std::unordered_map<std::string, std::size_t> font_family_character_count_map;
            std::unordered_map<std::string, const WordInformation*> font_family_sample_word_map;
            std::string dominant_font_family_name = "";
            std::size_t maximum_character_count_found = 0;

            for (const WordInformation& current_word_item : processing_line.words_in_this_line) {
                if (current_word_item.is_tab_character == true || current_word_item.text_content.empty() == true) {
                    continue;
                }
                const std::string& family_name = current_word_item.original_text_format.font_family;
                std::size_t word_character_count = current_word_item.text_content.length();

                font_family_character_count_map[family_name] += word_character_count;
                font_family_sample_word_map[family_name] = &current_word_item;

                if (font_family_character_count_map[family_name] > maximum_character_count_found) {
                    maximum_character_count_found = font_family_character_count_map[family_name];
                    dominant_font_family_name = family_name;
                }
            }

            float natural_line_height_result = 0.0f;
            if (dominant_font_family_name.empty() == false) {
                const WordInformation* dominant_sample_word = font_family_sample_word_map[dominant_font_family_name];
                natural_line_height_result = FontManager::get_global_font_manager_instance().get_font_line_spacing(
                    dominant_sample_word->original_text_format.font_family,
                    dominant_sample_word->original_text_format.font_size,
                    dominant_sample_word->original_text_format.is_bold,
                    dominant_sample_word->original_text_format.is_italic
                );
            } else if (processing_line.words_in_this_line.empty() == false) {
                const WordInformation& first_word = processing_line.words_in_this_line.front();
                natural_line_height_result = FontManager::get_global_font_manager_instance().get_font_line_spacing(
                    first_word.original_text_format.font_family,
                    first_word.original_text_format.font_size,
                    first_word.original_text_format.is_bold,
                    first_word.original_text_format.is_italic
                );
            }

            if (natural_line_height_result <= 0.0f) {
                natural_line_height_result = processing_line.maximum_font_size_in_line * 1.15f;
            }

            if (paragraph_format.line_spacing_rule == ParagraphFormat::LineSpacingRule::AtLeast) {
                return std::max(paragraph_format.line_spacing_in_points, natural_line_height_result);
            }

            float dynamic_multiplier = paragraph_format.line_spacing_multiplier > 0.0f 
                ? paragraph_format.line_spacing_multiplier 
                : 1.0f;

            return natural_line_height_result * dynamic_multiplier;
        }
    }

    TextLayoutCalculator::TextLayoutCalculator() {
    }

    void TextLayoutCalculator::calculate_paragraph_coordinates(
        const InputParagraph& input_paragraph, 
        PageManager& page_manager_reference
    ) {
        if (input_paragraph.paragraph_format.page_break_before == true) {
            page_manager_reference.process_new_page_creation();
        }

        float margin_left_coordinate = page_manager_reference.get_margin_left_coordinate();
        float margin_right_coordinate = page_manager_reference.get_margin_right_coordinate();
        float absolute_maximum_page_width = margin_right_coordinate - margin_left_coordinate;

        std::vector<LineInformation> all_lines_in_paragraph = build_lines_for_paragraph(input_paragraph, absolute_maximum_page_width);

        std::string paragraph_sample;
        for (const auto& run : input_paragraph.text_runs) {
            if (run.text_content.empty() == false) {
                paragraph_sample = run.text_content.substr(0, std::min<std::size_t>(40, run.text_content.length()));
                break;
            }
        }
        DiagnosticLog::append(
            "TextLayout",
            "event=block type=paragraph lines=" + std::to_string(all_lines_in_paragraph.size())
                + " current_y=" + std::to_string(page_manager_reference.get_current_coordinate_y())
                + " keep_lines=" + std::to_string(input_paragraph.paragraph_format.keep_lines)
                + " keep_with_next=" + std::to_string(input_paragraph.paragraph_format.keep_with_next)
                + " page_break_before=" + std::to_string(input_paragraph.paragraph_format.page_break_before)
                + " page_break_after=" + std::to_string(input_paragraph.paragraph_format.page_break_after)
                + " sample=" + paragraph_sample);
        
        float current_coordinate_y = page_manager_reference.get_current_coordinate_y();
        const float start_y_before_paragraph = current_coordinate_y;

        const float margin_top_coordinate = page_manager_reference.get_margin_top_coordinate();
        float effective_space_before = input_paragraph.paragraph_format.space_before_in_points;
        
        if (std::abs(current_coordinate_y - margin_top_coordinate) < 1.0f || 
            input_paragraph.paragraph_format.contextual_spacing == true) {
            effective_space_before = 0.0f;
        }
        current_coordinate_y = current_coordinate_y - effective_space_before;

        const float bottom_page_margin_limit = page_manager_reference.get_margin_bottom_coordinate();

        float total_paragraph_height = effective_space_before;
        for (const LineInformation& line : all_lines_in_paragraph) {
            total_paragraph_height += calculate_dynamic_line_height(line, input_paragraph.paragraph_format);
        }
        total_paragraph_height += input_paragraph.paragraph_format.contextual_spacing
            ? 0.0f
            : input_paragraph.paragraph_format.space_after_in_points;
        const float usable_page_height = margin_top_coordinate - bottom_page_margin_limit;
        if (input_paragraph.paragraph_format.keep_lines == true
            && total_paragraph_height <= usable_page_height
            && current_coordinate_y - total_paragraph_height < bottom_page_margin_limit) {
            DiagnosticLog::append(
                "TextLayout",
                "event=page_break reason=keep_lines block_height="
                    + std::to_string(total_paragraph_height)
                    + " remaining_height="
                    + std::to_string(current_coordinate_y - bottom_page_margin_limit));
            page_manager_reference.process_new_page_creation();
            current_coordinate_y = page_manager_reference.get_current_coordinate_y();
            effective_space_before = 0.0f;
        }

        bool is_first_line_of_paragraph = true;
        
        for (unsigned int line_index_number = 0; line_index_number < all_lines_in_paragraph.size(); line_index_number = line_index_number + 1) {
            LineInformation& processing_line = all_lines_in_paragraph[line_index_number];
            
            float calculated_line_height = calculate_dynamic_line_height(processing_line, input_paragraph.paragraph_format);

            if (current_coordinate_y - calculated_line_height < bottom_page_margin_limit) {
                DiagnosticLog::append(
                    "TextLayout",
                    "event=page_break reason=remaining_height current_y="
                        + std::to_string(current_coordinate_y)
                        + " line_height=" + std::to_string(calculated_line_height)
                        + " bottom_limit=" + std::to_string(bottom_page_margin_limit)
                        + " line_index=" + std::to_string(line_index_number));
                page_manager_reference.process_new_page_creation();
                current_coordinate_y = page_manager_reference.get_current_coordinate_y(); 
            }

            float current_indentation_value = input_paragraph.paragraph_format.indent_left_in_points;
            if (is_first_line_of_paragraph == true) {
                current_indentation_value = current_indentation_value + input_paragraph.paragraph_format.indent_first_line_in_points;
            }

            bool contains_any_tab_in_line = false;
            for (const WordInformation& checking_word : processing_line.words_in_this_line) {
                if (checking_word.is_tab_character == true) {
                    contains_any_tab_in_line = true;
                    break;
                }
            }

            if (contains_any_tab_in_line == true) {
                std::vector<TextSegmentInLine> line_segments = segment_line_by_tab_stops(processing_line.words_in_this_line);
                float current_layout_cursor_x = margin_left_coordinate + current_indentation_value;

                for (const TextSegmentInLine& current_segment : line_segments) {
                    float segment_starting_coordinate_x = current_layout_cursor_x;

                    if (current_segment.has_preceding_tab == true) {
                        float relative_x_position = current_layout_cursor_x - margin_left_coordinate;
                        float resolved_tab_stop_position = -1.0f;
                        CoreLogic::TabStop::AlignmentType resolved_alignment = CoreLogic::TabStop::AlignmentType::Left;

                        for (const CoreLogic::TabStop& candidate_tab_stop : input_paragraph.paragraph_format.tab_stops) {
                            if (candidate_tab_stop.position_in_points > relative_x_position + 1.0f) {
                                resolved_tab_stop_position = candidate_tab_stop.position_in_points;
                                resolved_alignment = candidate_tab_stop.alignment_type;
                                break;
                            }
                        }

                        if (resolved_tab_stop_position < 0.0f) {
                            const float default_word_tab_interval = 36.0f;
                            resolved_tab_stop_position = (std::floor((relative_x_position + 1.0f) / default_word_tab_interval) + 1.0f) * default_word_tab_interval;
                            resolved_alignment = CoreLogic::TabStop::AlignmentType::Left;
                        }

                        float anchor_coordinate_x = margin_left_coordinate + resolved_tab_stop_position;

                        if (resolved_alignment == CoreLogic::TabStop::AlignmentType::Center) {
                            segment_starting_coordinate_x = anchor_coordinate_x - (current_segment.total_segment_width / 2.0f);
                        } else if (resolved_alignment == CoreLogic::TabStop::AlignmentType::Right) {
                            segment_starting_coordinate_x = anchor_coordinate_x - current_segment.total_segment_width;
                        } else {
                            segment_starting_coordinate_x = anchor_coordinate_x;
                        }

                        if (segment_starting_coordinate_x < current_layout_cursor_x) {
                            segment_starting_coordinate_x = current_layout_cursor_x + 4.0f;
                        }
                    }

                    float running_word_cursor_x = segment_starting_coordinate_x;
                    for (std::size_t word_index : current_segment.word_indices_in_segment) {
                        const WordInformation& finalized_word = processing_line.words_in_this_line[word_index];
                        if (finalized_word.text_content.empty() == false && finalized_word.text_content != " ") {
                            OutputTextBlock finalized_text_block;
                            finalized_text_block.text_content = finalized_word.text_content;
                            finalized_text_block.font_family = finalized_word.original_text_format.font_family;
                            finalized_text_block.font_size = finalized_word.original_text_format.font_size;
                            finalized_text_block.is_bold = finalized_word.original_text_format.is_bold;
                            finalized_text_block.is_italic = finalized_word.original_text_format.is_italic;
                            finalized_text_block.is_underline = finalized_word.original_text_format.is_underline;
                            finalized_text_block.text_color = finalized_word.original_text_format.text_color;
                            finalized_text_block.is_strikethrough = finalized_word.original_text_format.is_strikethrough;
                            finalized_text_block.character_spacing_in_points = finalized_word.original_text_format.character_spacing_in_points;
                            finalized_text_block.font_file_path = FontManager::get_global_font_manager_instance().get_font_file_path(
                                finalized_word.original_text_format.font_family,
                                finalized_word.original_text_format.is_bold,
                                finalized_word.original_text_format.is_italic
                            );
                            
                            float dynamic_font_ascent = FontManager::get_global_font_manager_instance().get_font_ascent(
                                finalized_word.original_text_format.font_family,
                                finalized_word.original_text_format.font_size,
                                finalized_word.original_text_format.is_bold,
                                finalized_word.original_text_format.is_italic
                            );

                            finalized_text_block.coordinate_x = running_word_cursor_x;
                            finalized_text_block.coordinate_y = current_coordinate_y - dynamic_font_ascent;

                            page_manager_reference.add_text_block_to_current_page(finalized_text_block);
                        }
                        running_word_cursor_x = running_word_cursor_x + finalized_word.word_width_in_points;
                    }
                    current_layout_cursor_x = running_word_cursor_x;
                }
            } else {
                float available_width = absolute_maximum_page_width - current_indentation_value;
                float extra_space_amount = available_width - processing_line.total_width_of_line;
                // SỬA CHÍNH XÁC: Dùng margin_left_coordinate của hàm calculate_paragraph_coordinates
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
                    
                    if (finalized_word.text_content.empty() == false && finalized_word.text_content != " ") {
                        OutputTextBlock finalized_text_block;
                        finalized_text_block.text_content = finalized_word.text_content;
                        finalized_text_block.font_family = finalized_word.original_text_format.font_family;
                        finalized_text_block.font_size = finalized_word.original_text_format.font_size;
                        finalized_text_block.is_bold = finalized_word.original_text_format.is_bold;
                        finalized_text_block.is_italic = finalized_word.original_text_format.is_italic;
                        finalized_text_block.is_underline = finalized_word.original_text_format.is_underline;
                        finalized_text_block.text_color = finalized_word.original_text_format.text_color;
                        finalized_text_block.is_strikethrough = finalized_word.original_text_format.is_strikethrough;
                        finalized_text_block.character_spacing_in_points = finalized_word.original_text_format.character_spacing_in_points;
                        finalized_text_block.font_file_path = FontManager::get_global_font_manager_instance().get_font_file_path(
                            finalized_word.original_text_format.font_family,
                            finalized_word.original_text_format.is_bold,
                            finalized_word.original_text_format.is_italic
                        );

                        float dynamic_font_ascent = FontManager::get_global_font_manager_instance().get_font_ascent(
                            finalized_word.original_text_format.font_family,
                            finalized_word.original_text_format.font_size,
                            finalized_word.original_text_format.is_bold,
                            finalized_word.original_text_format.is_italic
                        );

                        finalized_text_block.coordinate_x = current_coordinate_x;
                        finalized_text_block.coordinate_y = current_coordinate_y - dynamic_font_ascent;

                        page_manager_reference.add_text_block_to_current_page(finalized_text_block);
                    }
                    current_coordinate_x = current_coordinate_x + finalized_word.word_width_in_points;

                    if (processing_line.count_of_space_characters == 0 && space_addition_for_justify > 0.0f && word_index_number < processing_line.words_in_this_line.size() - 1) {
                        current_coordinate_x = current_coordinate_x + space_addition_for_justify;
                    }
                }
            }

            current_coordinate_y = current_coordinate_y - calculated_line_height;
            is_first_line_of_paragraph = false;
        }

        if (input_paragraph.paragraph_format.shading_fill.empty() == false) {
            OutputRectangle paragraph_background_rectangle;
            paragraph_background_rectangle.coordinate_x = margin_left_coordinate;
            paragraph_background_rectangle.coordinate_y = current_coordinate_y;
            paragraph_background_rectangle.width_in_points = absolute_maximum_page_width;
            
            float starting_coordinate_y = page_manager_reference.get_current_coordinate_y() - effective_space_before;
            paragraph_background_rectangle.height_in_points = starting_coordinate_y - current_coordinate_y;
            paragraph_background_rectangle.fill_color = input_paragraph.paragraph_format.shading_fill;
            
            page_manager_reference.add_rectangle_block_to_current_page(paragraph_background_rectangle);
            DiagnosticLog::append(
                "TextLayout",
                "event=geometry type=rectangle source=paragraph x="
                    + std::to_string(paragraph_background_rectangle.coordinate_x)
                    + " y=" + std::to_string(paragraph_background_rectangle.coordinate_y)
                    + " width=" + std::to_string(paragraph_background_rectangle.width_in_points)
                    + " height=" + std::to_string(paragraph_background_rectangle.height_in_points)
                    + " fill=" + paragraph_background_rectangle.fill_color);
        }

        float effective_space_after = input_paragraph.paragraph_format.contextual_spacing ? 0.0f : input_paragraph.paragraph_format.space_after_in_points;
        current_coordinate_y = current_coordinate_y - effective_space_after;

        // IN LOG THEO VẾT ĐỂ ĐO ĐẠC ĐỘ SỤT GIẢM TRỤC Y VÀ KHOẢNG CÁCH DÒNG THỰC TẾ
        const float total_y_dropped_for_this_paragraph = start_y_before_paragraph - current_coordinate_y;
        std::string sample_text = "";
        for (const auto& run : input_paragraph.text_runs) {
            if (!run.text_content.empty()) {
                sample_text = run.text_content.substr(0, std::min<std::size_t>(15, run.text_content.length()));
                break;
            }
        }
        DiagnosticLog::append(
            "TextLayout",
            "event=block_complete type=paragraph lines=" + std::to_string(all_lines_in_paragraph.size())
                + " line_height=" + std::to_string(all_lines_in_paragraph.empty()
                    ? 0.0f
                    : calculate_dynamic_line_height(all_lines_in_paragraph[0], input_paragraph.paragraph_format))
                + " space_before=" + std::to_string(effective_space_before)
                + " space_after=" + std::to_string(effective_space_after)
                + " total_drop_y=" + std::to_string(total_y_dropped_for_this_paragraph)
                + " sample=" + sample_text);

        page_manager_reference.set_current_coordinate_y(current_coordinate_y);

        if (input_paragraph.paragraph_format.page_break_after == true) {
            DiagnosticLog::append("TextLayout", "event=page_break reason=explicit_after");
            page_manager_reference.process_new_page_creation();
        }
    }

    float TextLayoutCalculator::calculate_paragraph_height_within_bounded_box(
        const InputParagraph& input_paragraph,
        float available_maximum_width_in_points
    ) {
        std::vector<LineInformation> all_lines_in_paragraph = build_lines_for_paragraph(input_paragraph, available_maximum_width_in_points);
        
        float effective_space_before = input_paragraph.paragraph_format.contextual_spacing ? 0.0f : input_paragraph.paragraph_format.space_before_in_points;
        float total_calculated_height = effective_space_before;
        
        for (const LineInformation& processing_line : all_lines_in_paragraph) {
            float calculated_line_height = calculate_dynamic_line_height(processing_line, input_paragraph.paragraph_format);
            total_calculated_height = total_calculated_height + calculated_line_height;
        }
        
        float effective_space_after = input_paragraph.paragraph_format.contextual_spacing ? 0.0f : input_paragraph.paragraph_format.space_after_in_points;
        total_calculated_height = total_calculated_height + effective_space_after;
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
        
        float effective_space_before = input_paragraph.paragraph_format.contextual_spacing ? 0.0f : input_paragraph.paragraph_format.space_before_in_points;
        float current_cursor_coordinate_y = start_coordinate_y - effective_space_before;
        float total_consumed_height = effective_space_before;
        bool is_first_line_of_paragraph = true;

        for (unsigned int line_index_number = 0; line_index_number < all_lines_in_paragraph.size(); line_index_number = line_index_number + 1) {
            LineInformation& processing_line = all_lines_in_paragraph[line_index_number];
            
            float calculated_line_height = calculate_dynamic_line_height(processing_line, input_paragraph.paragraph_format);

            float current_indentation_value = input_paragraph.paragraph_format.indent_left_in_points;
            if (is_first_line_of_paragraph == true) {
                current_indentation_value = current_indentation_value + input_paragraph.paragraph_format.indent_first_line_in_points;
            }

            bool contains_any_tab_in_line = false;
            for (const WordInformation& checking_word : processing_line.words_in_this_line) {
                if (checking_word.is_tab_character == true) {
                    contains_any_tab_in_line = true;
                    break;
                }
            }

            if (contains_any_tab_in_line == true) {
                std::vector<TextSegmentInLine> line_segments = segment_line_by_tab_stops(processing_line.words_in_this_line);
                float current_layout_cursor_x = start_coordinate_x + current_indentation_value;

                for (const TextSegmentInLine& current_segment : line_segments) {
                    float segment_starting_coordinate_x = current_layout_cursor_x;

                    if (current_segment.has_preceding_tab == true) {
                        float relative_x_position = current_layout_cursor_x - start_coordinate_x;
                        float resolved_tab_stop_position = -1.0f;
                        CoreLogic::TabStop::AlignmentType resolved_alignment = CoreLogic::TabStop::AlignmentType::Left;

                        for (const CoreLogic::TabStop& candidate_tab_stop : input_paragraph.paragraph_format.tab_stops) {
                            if (candidate_tab_stop.position_in_points > relative_x_position + 1.0f) {
                                resolved_tab_stop_position = candidate_tab_stop.position_in_points;
                                resolved_alignment = candidate_tab_stop.alignment_type;
                                break;
                            }
                        }

                        if (resolved_tab_stop_position < 0.0f) {
                            const float default_word_tab_interval = 36.0f;
                            resolved_tab_stop_position = (std::floor((relative_x_position + 1.0f) / default_word_tab_interval) + 1.0f) * default_word_tab_interval;
                            resolved_alignment = CoreLogic::TabStop::AlignmentType::Left;
                        }

                        float anchor_coordinate_x = start_coordinate_x + resolved_tab_stop_position;

                        if (resolved_alignment == CoreLogic::TabStop::AlignmentType::Center) {
                            segment_starting_coordinate_x = anchor_coordinate_x - (current_segment.total_segment_width / 2.0f);
                        } else if (resolved_alignment == CoreLogic::TabStop::AlignmentType::Right) {
                            segment_starting_coordinate_x = anchor_coordinate_x - current_segment.total_segment_width;
                        } else {
                            segment_starting_coordinate_x = anchor_coordinate_x;
                        }

                        if (segment_starting_coordinate_x < current_layout_cursor_x) {
                            segment_starting_coordinate_x = current_layout_cursor_x + 4.0f;
                        }
                    }

                    float running_word_cursor_x = segment_starting_coordinate_x;
                    for (std::size_t word_index : current_segment.word_indices_in_segment) {
                        const WordInformation& finalized_word = processing_line.words_in_this_line[word_index];
                        if (finalized_word.text_content.empty() == false && finalized_word.text_content != " ") {
                            OutputTextBlock finalized_text_block;
                            finalized_text_block.text_content = finalized_word.text_content;
                            finalized_text_block.font_family = finalized_word.original_text_format.font_family;
                            finalized_text_block.font_size = finalized_word.original_text_format.font_size;
                            finalized_text_block.is_bold = finalized_word.original_text_format.is_bold;
                            finalized_text_block.is_italic = finalized_word.original_text_format.is_italic;
                            finalized_text_block.is_underline = finalized_word.original_text_format.is_underline;
                            finalized_text_block.text_color = finalized_word.original_text_format.text_color;
                            finalized_text_block.is_strikethrough = finalized_word.original_text_format.is_strikethrough;
                            finalized_text_block.character_spacing_in_points = finalized_word.original_text_format.character_spacing_in_points;
                            finalized_text_block.font_file_path = FontManager::get_global_font_manager_instance().get_font_file_path(
                                finalized_word.original_text_format.font_family,
                                finalized_word.original_text_format.is_bold,
                                finalized_word.original_text_format.is_italic
                            );

                            float dynamic_font_ascent = FontManager::get_global_font_manager_instance().get_font_ascent(
                                finalized_word.original_text_format.font_family,
                                finalized_word.original_text_format.font_size,
                                finalized_word.original_text_format.is_bold,
                                finalized_word.original_text_format.is_italic
                            );

                            finalized_text_block.coordinate_x = running_word_cursor_x;
                            finalized_text_block.coordinate_y = current_cursor_coordinate_y - dynamic_font_ascent;

                            page_manager_reference.add_text_block_to_current_page(finalized_text_block);
                        }
                        running_word_cursor_x = running_word_cursor_x + finalized_word.word_width_in_points;
                    }
                    current_layout_cursor_x = running_word_cursor_x;
                }
            } else {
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
                    
                    if (finalized_word.text_content.empty() == false && finalized_word.text_content != " ") {
                        OutputTextBlock finalized_text_block;
                        finalized_text_block.text_content = finalized_word.text_content;
                        finalized_text_block.font_family = finalized_word.original_text_format.font_family;
                        finalized_text_block.font_size = finalized_word.original_text_format.font_size;
                        finalized_text_block.is_bold = finalized_word.original_text_format.is_bold;
                        finalized_text_block.is_italic = finalized_word.original_text_format.is_italic;
                        finalized_text_block.is_underline = finalized_word.original_text_format.is_underline;
                        finalized_text_block.text_color = finalized_word.original_text_format.text_color;
                        finalized_text_block.is_strikethrough = finalized_word.original_text_format.is_strikethrough;
                        finalized_text_block.character_spacing_in_points = finalized_word.original_text_format.character_spacing_in_points;
                        finalized_text_block.font_file_path = FontManager::get_global_font_manager_instance().get_font_file_path(
                            finalized_word.original_text_format.font_family,
                            finalized_word.original_text_format.is_bold,
                            finalized_word.original_text_format.is_italic
                        );

                        float dynamic_font_ascent = FontManager::get_global_font_manager_instance().get_font_ascent(
                            finalized_word.original_text_format.font_family,
                            finalized_word.original_text_format.font_size,
                            finalized_word.original_text_format.is_bold,
                            finalized_word.original_text_format.is_italic
                        );

                        finalized_text_block.coordinate_x = current_coordinate_x;
                        finalized_text_block.coordinate_y = current_cursor_coordinate_y - dynamic_font_ascent;

                        page_manager_reference.add_text_block_to_current_page(finalized_text_block);
                    }
                    current_coordinate_x = current_coordinate_x + finalized_word.word_width_in_points;

                    if (processing_line.count_of_space_characters == 0 && space_addition_for_justify > 0.0f && word_index_number < processing_line.words_in_this_line.size() - 1) {
                        current_coordinate_x = current_coordinate_x + space_addition_for_justify;
                    }
                }
            }

            current_cursor_coordinate_y = current_cursor_coordinate_y - calculated_line_height;
            total_consumed_height = total_consumed_height + calculated_line_height;
            is_first_line_of_paragraph = false;
        }

        if (input_paragraph.paragraph_format.shading_fill.empty() == false) {
            OutputRectangle paragraph_background_rectangle;
            paragraph_background_rectangle.coordinate_x = start_coordinate_x;
            paragraph_background_rectangle.coordinate_y = current_cursor_coordinate_y;
            paragraph_background_rectangle.width_in_points = available_maximum_width_in_points;
            
            float starting_coordinate_y = start_coordinate_y - effective_space_before;
            paragraph_background_rectangle.height_in_points = starting_coordinate_y - current_cursor_coordinate_y;
            paragraph_background_rectangle.fill_color = input_paragraph.paragraph_format.shading_fill;
            
            page_manager_reference.add_rectangle_block_to_current_page(paragraph_background_rectangle);
        }

        float effective_space_after = input_paragraph.paragraph_format.contextual_spacing ? 0.0f : input_paragraph.paragraph_format.space_after_in_points;
        total_consumed_height = total_consumed_height + effective_space_after;
        return total_consumed_height;
    }

} // namespace CoreLogic