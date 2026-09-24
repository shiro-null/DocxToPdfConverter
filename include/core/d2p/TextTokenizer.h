#pragma once
#include "DocumentData.h"
#include <string>
#include <vector>

namespace CoreLogic {

    struct WordTokenInformation {
        std::string text_content = "";
        float word_width_in_points = 0.0f;
        InputTextRun original_text_format;
        bool is_tab_character = false;
        bool is_new_line_character = false;
        
        // Kích thước bảo lưu khi phông chữ bị lỗi để chống sụp đổ bố cục
        float reserved_fallback_width_in_points = 0.0f;
        float reserved_fallback_height_in_points = 0.0f;

        bool is_measurement_valid = true;
        std::string diagnostic_error_message = "";
    };

    class TextTokenizer {
    public:
        TextTokenizer() = default;
        ~TextTokenizer() = default;

        static std::vector<WordTokenInformation> tokenize_paragraph_into_words(
            const InputParagraph& input_paragraph,
            float available_maximum_width_in_points
        );

        static bool check_string_contains_complex_script(const std::string& input_utf8_string);

        static void resolve_effective_text_format(
            const std::string& word_text,
            const InputTextRun& source_run_format,
            std::string& output_resolved_font_family,
            float& output_resolved_font_size
        );

    private:
        static std::vector<std::string> split_text_into_individual_words(
            const std::string& input_text_content
        );

        static std::vector<WordTokenInformation> split_super_long_word_into_fitted_pieces(
            const WordTokenInformation& oversized_word_information,
            float maximum_allowed_width_in_points
        );

        static bool is_complex_script_codepoint(char32_t unicode_codepoint);
    };

} // Kết thúc không gian tên CoreLogic