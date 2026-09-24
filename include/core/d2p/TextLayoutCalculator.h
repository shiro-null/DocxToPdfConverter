#pragma once
#include "DocumentData.h"
#include "core/d2p/PageManager.h"
#include "core/d2p/TextTokenizer.h"
#include "core/d2p/ParagraphLineBreaker.h"
#include <vector>

namespace CoreLogic {

    class TextLayoutCalculator {
    public:
        TextLayoutCalculator() = default;
        ~TextLayoutCalculator() = default;

        void calculate_paragraph_coordinates(
            const InputParagraph& input_paragraph, 
            PageManager& page_manager_reference
        );

        float calculate_paragraph_height_within_bounded_box(
            const InputParagraph& input_paragraph,
            float available_maximum_width_in_points
        );

        // Đưa vào cờ block_origin để phân định ranh giới Body vs Header vs Footer
        float draw_paragraph_within_bounded_box(
            const InputParagraph& input_paragraph,
            PageManager& page_manager_reference,
            float start_coordinate_x,
            float start_coordinate_y,
            float available_maximum_width_in_points,
            ContentBlockOrigin block_origin = ContentBlockOrigin::DocumentBody
        );

    private:
        // Hàm hiển thị duy nhất, bọc khối try-catch và bảo lưu khoảng trống khi vẽ
        float render_paragraph_lines_to_target(
            const std::vector<LineInformation>& all_lines_in_paragraph,
            const InputParagraph& input_paragraph,
            PageManager& page_manager_reference,
            float start_coordinate_x,
            float start_coordinate_y,
            float available_maximum_width_in_points,
            bool allow_page_break,
            ContentBlockOrigin block_origin
        );
    };

} // Kết thúc không gian tên CoreLogic