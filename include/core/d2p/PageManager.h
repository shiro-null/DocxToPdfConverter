#pragma once
#include "DocumentData.h"
#include <vector>
#include <string>

namespace CoreLogic {

    class PageManager {
    private:
        DocumentDataOutput document_data_output;
        OutputPage current_output_page;
        PageSetup current_page_setup;
        float current_coordinate_y = 0.0f;

        OutputPage header_band;
        OutputPage footer_band;

    public:
        PageManager();
        ~PageManager() = default;

        void initialize_page_manager_configuration(const PageSetup& input_page_setup);
        void reset_page_manager_state();
        void process_new_page_creation();

        void add_rectangle_block_to_current_page(const OutputRectangle& rectangle_block_information);
        void install_header_footer_bands(const OutputPage& input_header_band, const OutputPage& input_footer_band);

        float get_margin_left_coordinate() const;
        float get_margin_right_coordinate() const;
        float get_margin_top_coordinate() const;
        float get_margin_bottom_coordinate() const;
        float get_current_coordinate_y() const;

        void set_current_coordinate_y(float new_coordinate_y);
        void decrease_current_coordinate_y(float delta_y);

        void add_text_block_to_current_page(const OutputTextBlock& text_block);
        void add_image_block_to_current_page(const OutputImage& image_block);
        void add_line_block_to_current_page(const OutputLine& line_block);

        // PHƯƠNG THỨC GHI NHẬN NHẬT KÝ CHẨN ĐOÁN LỖI BỐ CỤC
        void record_layout_diagnostic_entry(
            DiagnosticSeverityLevel severity_level,
            const std::string& component_name,
            const std::string& error_message,
            float coordinate_x = 0.0f,
            float coordinate_y = 0.0f
        );

        void finalize_document_processing();
        DocumentDataOutput get_total_document_output() const;
    };

} // Kết thúc không gian tên CoreLogic