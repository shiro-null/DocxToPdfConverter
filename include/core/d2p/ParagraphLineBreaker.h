#pragma once
#include "DocumentData.h"
#include "TextTokenizer.h"
#include <vector>
#include <string>
#include <cstddef>

namespace CoreLogic {

    struct LineInformation {
        std::vector<WordTokenInformation> words_in_this_line;
        float total_width_of_line = 0.0f;
        float maximum_font_size_in_line = 0.0f;
        int count_of_space_characters = 0;
        
        // Độ cao dòng thực tế lấy từ bảng thông số Typography của file phông chữ
        float calculated_line_height = 0.0f;
        float line_ascent_in_points = 0.0f;
        float line_descent_in_points = 0.0f;
        
        bool is_line_valid = true;
        std::string diagnostic_error_message = "";
    };

    struct TextSegmentInLine {
        std::vector<std::size_t> word_indices_in_segment;
        bool has_preceding_tab = false;
        float total_segment_width = 0.0f;
    };

    class ParagraphLineBreaker {
    public:
        ParagraphLineBreaker() = default;
        ~ParagraphLineBreaker() = default;

        // Chia dòng dựa hoàn toàn vào dữ liệu ParagraphFormat, cấm tự ý gán lề mặc định
        static std::vector<LineInformation> break_tokens_into_measured_lines(
            const std::vector<WordTokenInformation>& all_words_in_paragraph,
            const ParagraphFormat& paragraph_format,
            float available_maximum_width_in_points
        );

        static std::vector<TextSegmentInLine> segment_line_by_tab_stops(
            const std::vector<WordTokenInformation>& words_in_line
        );

        // Truy vấn khoảng cách dòng thực tế từ FontManager, ném lỗi ra nhật ký nếu metrics không hợp lệ
        static float calculate_dynamic_line_height(
            const LineInformation& processing_line, 
            const ParagraphFormat& paragraph_format
        );

        static float calculate_total_paragraph_height(
            const std::vector<LineInformation>& all_lines_in_paragraph,
            const ParagraphFormat& paragraph_format
        );
    };

} // Kết thúc không gian tên CoreLogic