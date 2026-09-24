#include "core/d2p/TextLayoutCalculator.h"
#include "core/d2p/FontManager.h"
#include <iostream>
#include <cmath>
#include <algorithm>
#include <vector>
#include <exception>

namespace CoreLogic {

    namespace {
        constexpr float ECMA_376_DEFAULT_TAB_STOP_INTERVAL_IN_POINTS = 36.0f;
    }

    float TextLayoutCalculator::render_paragraph_lines_to_target(
        const std::vector<LineInformation>& all_lines_in_paragraph,
        const InputParagraph& input_paragraph,
        PageManager& page_manager_reference,
        float start_coordinate_x,
        float start_coordinate_y,
        float available_maximum_width_in_points,
        bool allow_page_break,
        ContentBlockOrigin block_origin
    ) {
        float effective_space_before = input_paragraph.paragraph_format.space_before_in_points;
        if (allow_page_break == true) {
            const float margin_top_coordinate = page_manager_reference.get_margin_top_coordinate();
            if (std::abs(start_coordinate_y - margin_top_coordinate) < 1.0f || input_paragraph.paragraph_format.contextual_spacing == true) {
                effective_space_before = 0.0f;
            }
        } else {
            if (input_paragraph.paragraph_format.contextual_spacing == true) {
                effective_space_before = 0.0f;
            }
        }

        float current_cursor_coordinate_y = start_coordinate_y - effective_space_before;
        float total_consumed_height = effective_space_before;
        const float bottom_page_margin_limit = page_manager_reference.get_margin_bottom_coordinate();
        bool is_first_line_of_paragraph = true;

        float resolved_tab_interval = input_paragraph.paragraph_format.default_tab_stop_interval_in_points;
        if (resolved_tab_interval <= 0.0f) {
            resolved_tab_interval = ECMA_376_DEFAULT_TAB_STOP_INTERVAL_IN_POINTS;
        }

        for (unsigned int line_index_number = 0; line_index_number < all_lines_in_paragraph.size(); line_index_number = line_index_number + 1) {
            const LineInformation& processing_line = all_lines_in_paragraph[line_index_number];
            const float calculated_line_height = processing_line.calculated_line_height > 0.0f 
                ? processing_line.calculated_line_height 
                : ParagraphLineBreaker::calculate_dynamic_line_height(processing_line, input_paragraph.paragraph_format);

            if (allow_page_break == true) {
                if (current_cursor_coordinate_y - calculated_line_height < bottom_page_margin_limit) {
                    page_manager_reference.process_new_page_creation();
                    current_cursor_coordinate_y = page_manager_reference.get_current_coordinate_y();
                }
            }

            float current_indentation_value = input_paragraph.paragraph_format.indent_left_in_points;
            if (is_first_line_of_paragraph == true) {
                current_indentation_value = current_indentation_value + input_paragraph.paragraph_format.indent_first_line_in_points;
            }

            bool contains_any_tab_in_line = false;
            for (const WordTokenInformation& checking_word : processing_line.words_in_this_line) {
                if (checking_word.is_tab_character == true) {
                    contains_any_tab_in_line = true;
                    break;
                }
            }

            if (contains_any_tab_in_line == true) {
                std::vector<TextSegmentInLine> line_segments = ParagraphLineBreaker::segment_line_by_tab_stops(processing_line.words_in_this_line);
                float current_layout_cursor_x = start_coordinate_x + current_indentation_value;

                for (const TextSegmentInLine& current_segment : line_segments) {
                    float segment_starting_coordinate_x = current_layout_cursor_x;

                    if (current_segment.has_preceding_tab == true) {
                        const float relative_x_position = current_layout_cursor_x - start_coordinate_x;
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
                            resolved_tab_stop_position = (std::floor((relative_x_position + 1.0f) / resolved_tab_interval) + 1.0f) * resolved_tab_interval;
                            resolved_alignment = CoreLogic::TabStop::AlignmentType::Left;
                        }

                        const float anchor_coordinate_x = start_coordinate_x + resolved_tab_stop_position;

                        if (resolved_alignment == CoreLogic::TabStop::AlignmentType::Center) {
                            segment_starting_coordinate_x = anchor_coordinate_x - (current_segment.total_segment_width / 2.0f);
                        } else if (resolved_alignment == CoreLogic::TabStop::AlignmentType::Right) {
                            segment_starting_coordinate_x = anchor_coordinate_x - current_segment.total_segment_width;
                        } else {
                            segment_starting_coordinate_x = anchor_coordinate_x;
                        }

                        if (segment_starting_coordinate_x < current_layout_cursor_x) {
                            segment_starting_coordinate_x = current_layout_cursor_x + resolved_tab_interval;
                        }
                    }

                    float running_word_cursor_x = segment_starting_coordinate_x;
                    for (std::size_t word_index : current_segment.word_indices_in_segment) {
                        const WordTokenInformation& finalized_word = processing_line.words_in_this_line[word_index];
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
                            
                            float dynamic_font_ascent = 0.0f;
                            try {
                                dynamic_font_ascent = FontManager::get_global_font_manager_instance().get_font_ascent(
                                    finalized_word.original_text_format.font_family,
                                    finalized_word.original_text_format.font_size,
                                    finalized_word.original_text_format.is_bold,
                                    finalized_word.original_text_format.is_italic
                                );
                            } catch (const std::exception& exception_instance) {
                                std::cerr << "[TextLayoutCalculator Error] Ngoai le khi lay ascent cho tu '" 
                                          << finalized_word.text_content << "': " << exception_instance.what() << "\n";
                                dynamic_font_ascent = finalized_word.original_text_format.font_size;
                            }

                            finalized_text_block.coordinate_x = running_word_cursor_x;
                            finalized_text_block.coordinate_y = current_cursor_coordinate_y - dynamic_font_ascent;

                            finalized_text_block.block_origin = block_origin;
                            finalized_text_block.is_layout_valid = finalized_word.is_measurement_valid;
                            finalized_text_block.diagnostic_error_message = finalized_word.diagnostic_error_message;
                            finalized_text_block.layout_width_in_points = finalized_word.is_measurement_valid 
                                ? finalized_word.word_width_in_points 
                                : finalized_word.reserved_fallback_width_in_points;
                            finalized_text_block.layout_height_in_points = calculated_line_height;

                            page_manager_reference.add_text_block_to_current_page(finalized_text_block);
                        }
                        const float effective_width = finalized_word.is_measurement_valid 
                            ? finalized_word.word_width_in_points 
                            : finalized_word.reserved_fallback_width_in_points;
                        running_word_cursor_x = running_word_cursor_x + effective_width;
                    }
                    current_layout_cursor_x = running_word_cursor_x;
                }
            } else {
                const float available_width = available_maximum_width_in_points - current_indentation_value;
                const float extra_space_amount = available_width - processing_line.total_width_of_line;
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
                    const WordTokenInformation& finalized_word = processing_line.words_in_this_line[word_index_number];

                    const float effective_width = finalized_word.is_measurement_valid 
                        ? finalized_word.word_width_in_points 
                        : finalized_word.reserved_fallback_width_in_points;

                    if (finalized_word.text_content == " " && space_addition_for_justify > 0.0f && processing_line.count_of_space_characters > 0) {
                        current_coordinate_x = current_coordinate_x + effective_width + space_addition_for_justify;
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

                        float dynamic_font_ascent = 0.0f;
                        try {
                            dynamic_font_ascent = FontManager::get_global_font_manager_instance().get_font_ascent(
                                finalized_word.original_text_format.font_family,
                                finalized_word.original_text_format.font_size,
                                finalized_word.original_text_format.is_bold,
                                finalized_word.original_text_format.is_italic
                            );
                        } catch (const std::exception& exception_instance) {
                            std::cerr << "[TextLayoutCalculator Error] Ngoai le khi lay ascent cho tu '" 
                                      << finalized_word.text_content << "': " << exception_instance.what() << "\n";
                            dynamic_font_ascent = finalized_word.original_text_format.font_size;
                        }

                        finalized_text_block.coordinate_x = current_coordinate_x;
                        finalized_text_block.coordinate_y = current_cursor_coordinate_y - dynamic_font_ascent;

                        finalized_text_block.block_origin = block_origin;
                        finalized_text_block.is_layout_valid = finalized_word.is_measurement_valid;
                        finalized_text_block.diagnostic_error_message = finalized_word.diagnostic_error_message;
                        finalized_text_block.layout_width_in_points = effective_width;
                        finalized_text_block.layout_height_in_points = calculated_line_height;

                        page_manager_reference.add_text_block_to_current_page(finalized_text_block);
                    }
                    current_coordinate_x = current_coordinate_x + effective_width;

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
            
            const float starting_coordinate_y = start_coordinate_y - effective_space_before;
            paragraph_background_rectangle.height_in_points = starting_coordinate_y - current_cursor_coordinate_y;
            paragraph_background_rectangle.fill_color = input_paragraph.paragraph_format.shading_fill;
            
            page_manager_reference.add_rectangle_block_to_current_page(paragraph_background_rectangle);
        }

        const float effective_space_after = input_paragraph.paragraph_format.contextual_spacing ? 0.0f : input_paragraph.paragraph_format.space_after_in_points;
        current_cursor_coordinate_y = current_cursor_coordinate_y - effective_space_after;
        total_consumed_height = total_consumed_height + effective_space_after;

        if (allow_page_break == true) {
            page_manager_reference.set_current_coordinate_y(current_cursor_coordinate_y);
        }

        return total_consumed_height;
    }

    void TextLayoutCalculator::calculate_paragraph_coordinates(
        const InputParagraph& input_paragraph, 
        PageManager& page_manager_reference
    ) {
        if (input_paragraph.paragraph_format.page_break_before == true) {
            page_manager_reference.process_new_page_creation();
        }

        const float margin_left_coordinate = page_manager_reference.get_margin_left_coordinate();
        const float margin_right_coordinate = page_manager_reference.get_margin_right_coordinate();
        const float absolute_maximum_page_width = margin_right_coordinate - margin_left_coordinate;
        const float start_coordinate_y = page_manager_reference.get_current_coordinate_y();

        std::vector<WordTokenInformation> all_words = TextTokenizer::tokenize_paragraph_into_words(
            input_paragraph, 
            absolute_maximum_page_width
        );

        std::vector<LineInformation> all_lines = ParagraphLineBreaker::break_tokens_into_measured_lines(
            all_words, 
            input_paragraph.paragraph_format, 
            absolute_maximum_page_width
        );

        render_paragraph_lines_to_target(
            all_lines,
            input_paragraph,
            page_manager_reference,
            margin_left_coordinate,
            start_coordinate_y,
            absolute_maximum_page_width,
            true,
            ContentBlockOrigin::DocumentBody
        );
    }

    float TextLayoutCalculator::calculate_paragraph_height_within_bounded_box(
        const InputParagraph& input_paragraph,
        float available_maximum_width_in_points
    ) {
        std::vector<WordTokenInformation> all_words = TextTokenizer::tokenize_paragraph_into_words(
            input_paragraph, 
            available_maximum_width_in_points
        );

        std::vector<LineInformation> all_lines = ParagraphLineBreaker::break_tokens_into_measured_lines(
            all_words, 
            input_paragraph.paragraph_format, 
            available_maximum_width_in_points
        );

        return ParagraphLineBreaker::calculate_total_paragraph_height(all_lines, input_paragraph.paragraph_format);
    }

    float TextLayoutCalculator::draw_paragraph_within_bounded_box(
        const InputParagraph& input_paragraph,
        PageManager& page_manager_reference,
        float start_coordinate_x,
        float start_coordinate_y,
        float available_maximum_width_in_points,
        ContentBlockOrigin block_origin
    ) {
        std::vector<WordTokenInformation> all_words = TextTokenizer::tokenize_paragraph_into_words(
            input_paragraph, 
            available_maximum_width_in_points
        );

        std::vector<LineInformation> all_lines = ParagraphLineBreaker::break_tokens_into_measured_lines(
            all_words, 
            input_paragraph.paragraph_format, 
            available_maximum_width_in_points
        );

        return render_paragraph_lines_to_target(
            all_lines,
            input_paragraph,
            page_manager_reference,
            start_coordinate_x,
            start_coordinate_y,
            available_maximum_width_in_points,
            false,
            block_origin
        );
    }

} // Kết thúc không gian tên CoreLogic