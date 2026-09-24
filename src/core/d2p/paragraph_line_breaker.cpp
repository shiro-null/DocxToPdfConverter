#include "core/d2p/ParagraphLineBreaker.h"
#include "core/d2p/FontManager.h"
#include <vector>
#include <string>
#include <unordered_map>
#include <algorithm>
#include <iostream>
#include <exception>

namespace CoreLogic {

    float ParagraphLineBreaker::calculate_dynamic_line_height(
        const LineInformation& processing_line, 
        const ParagraphFormat& paragraph_format
    ) {
        // LUẬT 1: Cấu hình Exact (chính xác) từ XML w:lineRule="exact"
        if (paragraph_format.line_spacing_rule == ParagraphFormat::LineSpacingRule::Exact) {
            if (paragraph_format.line_spacing_in_points > 0.0f) {
                return paragraph_format.line_spacing_in_points;
            }
            return processing_line.maximum_font_size_in_line;
        }

        if (processing_line.words_in_this_line.empty() == true) {
            return processing_line.maximum_font_size_in_line;
        }

        // TÌM PHÔNG CHỮ CHIẾM ĐA SỐ KÝ TỰ TRONG DÒNG ĐỂ LẤY METRICS CHUẨN XÁC
        std::unordered_map<std::string, std::size_t> font_family_character_count_map;
        std::unordered_map<std::string, const WordTokenInformation*> font_family_sample_word_map;
        std::string dominant_font_family_name = "";
        std::size_t maximum_character_count_found = 0;

        for (const WordTokenInformation& current_word_item : processing_line.words_in_this_line) {
            if (current_word_item.is_tab_character == true || current_word_item.text_content.empty() == true) {
                continue;
            }
            const std::string& family_name = current_word_item.original_text_format.font_family;
            const std::size_t word_character_count = current_word_item.text_content.length();

            font_family_character_count_map[family_name] += word_character_count;
            font_family_sample_word_map[family_name] = &current_word_item;

            if (font_family_character_count_map[family_name] > maximum_character_count_found) {
                maximum_character_count_found = font_family_character_count_map[family_name];
                dominant_font_family_name = family_name;
            }
        }

        float natural_line_height_result = 0.0f;
        try {
            if (dominant_font_family_name.empty() == false) {
                const WordTokenInformation* dominant_sample_word = font_family_sample_word_map[dominant_font_family_name];
                natural_line_height_result = FontManager::get_global_font_manager_instance().get_font_line_spacing(
                    dominant_sample_word->original_text_format.font_family,
                    dominant_sample_word->original_text_format.font_size,
                    dominant_sample_word->original_text_format.is_bold,
                    dominant_sample_word->original_text_format.is_italic
                );
            } else if (processing_line.words_in_this_line.empty() == false) {
                const WordTokenInformation& first_word = processing_line.words_in_this_line.front();
                natural_line_height_result = FontManager::get_global_font_manager_instance().get_font_line_spacing(
                    first_word.original_text_format.font_family,
                    first_word.original_text_format.font_size,
                    first_word.original_text_format.is_bold,
                    first_word.original_text_format.is_italic
                );
            }
        } catch (const std::exception& exception_instance) {
            std::cerr << "[ParagraphLineBreaker Error] Ngoai le khi truy van khoang cach dong tu FontManager: " 
                      << exception_instance.what() << "\n";
            natural_line_height_result = 0.0f;
        }

        // Nếu FontManager không lấy được khoảng cách dòng thực tế, ghi nhận lỗi và dùng cỡ chữ lớn nhất làm sàn an toàn
        if (natural_line_height_result <= 0.0f) {
            std::cerr << "[ParagraphLineBreaker Error] Line spacing tu phap metrics <= 0.0f. Bao luu chieu cao toi thieu: " 
                      << processing_line.maximum_font_size_in_line << " pt.\n";
            natural_line_height_result = processing_line.maximum_font_size_in_line;
        }

        // LUẬT 2: Cấu hình AtLeast (tối thiểu) từ XML w:lineRule="atLeast"
        if (paragraph_format.line_spacing_rule == ParagraphFormat::LineSpacingRule::AtLeast) {
            return std::max(paragraph_format.line_spacing_in_points, natural_line_height_result);
        }

        // LUẬT 3: Hệ số dãn dòng tỷ lệ (w:lineRule="auto"), nếu không có cấu hình thì hệ số là 1.0f
        const float dynamic_multiplier = paragraph_format.line_spacing_multiplier > 0.0f 
            ? paragraph_format.line_spacing_multiplier 
            : 1.0f;

        return natural_line_height_result * dynamic_multiplier;
    }

    std::vector<LineInformation> ParagraphLineBreaker::break_tokens_into_measured_lines(
        const std::vector<WordTokenInformation>& all_words_in_paragraph,
        const ParagraphFormat& paragraph_format,
        float available_maximum_width_in_points
    ) {
        std::vector<LineInformation> all_lines_in_paragraph;
        LineInformation current_line_building;
        bool is_first_line_of_paragraph = true;

        for (const WordTokenInformation& processing_word : all_words_in_paragraph) {
            float current_indentation_value = paragraph_format.indent_left_in_points;
            if (is_first_line_of_paragraph == true) {
                current_indentation_value = current_indentation_value + paragraph_format.indent_first_line_in_points;
            }

            const float available_width_for_this_line = available_maximum_width_in_points - current_indentation_value;

            if (processing_word.is_new_line_character == true || processing_word.text_content == "\n") {
                current_line_building.calculated_line_height = calculate_dynamic_line_height(current_line_building, paragraph_format);
                all_lines_in_paragraph.push_back(current_line_building);
                current_line_building = LineInformation();
                is_first_line_of_paragraph = false;
                continue;
            }

            const float effective_word_width = processing_word.is_measurement_valid 
                ? processing_word.word_width_in_points 
                : processing_word.reserved_fallback_width_in_points;

            if (current_line_building.total_width_of_line + effective_word_width > available_width_for_this_line) {
                if (processing_word.text_content != " ") {
                    if (current_line_building.words_in_this_line.empty() == false) {
                        current_line_building.calculated_line_height = calculate_dynamic_line_height(current_line_building, paragraph_format);
                        all_lines_in_paragraph.push_back(current_line_building);
                    }
                    
                    current_line_building = LineInformation();
                    current_line_building.words_in_this_line.push_back(processing_word);
                    current_line_building.total_width_of_line = effective_word_width;
                    current_line_building.maximum_font_size_in_line = processing_word.original_text_format.font_size;
                    is_first_line_of_paragraph = false;
                }
            } else {
                current_line_building.words_in_this_line.push_back(processing_word);
                current_line_building.total_width_of_line = current_line_building.total_width_of_line + effective_word_width;
                
                if (processing_word.text_content == " ") {
                    current_line_building.count_of_space_characters = current_line_building.count_of_space_characters + 1;
                }

                if (processing_word.original_text_format.font_size > current_line_building.maximum_font_size_in_line) {
                    current_line_building.maximum_font_size_in_line = processing_word.original_text_format.font_size;
                }
            }
        }
        
        if (current_line_building.words_in_this_line.empty() == false) {
            current_line_building.calculated_line_height = calculate_dynamic_line_height(current_line_building, paragraph_format);
            all_lines_in_paragraph.push_back(current_line_building);
        }
        
        return all_lines_in_paragraph;
    }

    std::vector<TextSegmentInLine> ParagraphLineBreaker::segment_line_by_tab_stops(
        const std::vector<WordTokenInformation>& words_in_line
    ) {
        std::vector<TextSegmentInLine> segments_list;
        TextSegmentInLine active_segment;

        for (std::size_t word_index = 0; word_index < words_in_line.size(); ++word_index) {
            const WordTokenInformation& word_item = words_in_line[word_index];
            if (word_item.is_tab_character == true) {
                if (active_segment.word_indices_in_segment.empty() == false || active_segment.has_preceding_tab == true) {
                    segments_list.push_back(active_segment);
                    active_segment = TextSegmentInLine();
                }
                active_segment.has_preceding_tab = true;
            } else {
                active_segment.word_indices_in_segment.push_back(word_index);
                const float effective_width = word_item.is_measurement_valid ? word_item.word_width_in_points : word_item.reserved_fallback_width_in_points;
                active_segment.total_segment_width += effective_width;
            }
        }
        if (active_segment.word_indices_in_segment.empty() == false || active_segment.has_preceding_tab == true) {
            segments_list.push_back(active_segment);
        }
        return segments_list;
    }

    float ParagraphLineBreaker::calculate_total_paragraph_height(
        const std::vector<LineInformation>& all_lines_in_paragraph,
        const ParagraphFormat& paragraph_format
    ) {
        float effective_space_before = paragraph_format.contextual_spacing ? 0.0f : paragraph_format.space_before_in_points;
        float total_calculated_height = effective_space_before;
        
        for (const LineInformation& processing_line : all_lines_in_paragraph) {
            const float line_height = processing_line.calculated_line_height > 0.0f 
                ? processing_line.calculated_line_height 
                : calculate_dynamic_line_height(processing_line, paragraph_format);
            total_calculated_height = total_calculated_height + line_height;
        }
        
        float effective_space_after = paragraph_format.contextual_spacing ? 0.0f : paragraph_format.space_after_in_points;
        total_calculated_height = total_calculated_height + effective_space_after;
        return total_calculated_height;
    }

} // Kết thúc không gian tên CoreLogic