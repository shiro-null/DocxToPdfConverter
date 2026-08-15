#include "core/d2p/LayoutEngine.h"
#include "core/d2p/PageManager.h"
#include "core/d2p/TextLayoutCalculator.h"
#include "core/d2p/ImageLayoutCalculator.h"
#include "core/d2p/TableLayoutCalculator.h"
#include <iostream>
#include <variant>

namespace CoreLogic {

    struct DocumentBlockVisitor {
        TextLayoutCalculator& text_layout_calculator_reference;
        ImageLayoutCalculator& image_layout_calculator_reference;
        TableLayoutCalculator& table_layout_calculator_reference;
        PageManager& document_page_manager_reference;

        void operator()(const InputParagraph& input_paragraph) const {
            text_layout_calculator_reference.calculate_paragraph_coordinates(
                input_paragraph, 
                document_page_manager_reference
            );
        }

        void operator()(const InputImage& input_image) const {
            image_layout_calculator_reference.calculate_image_coordinates(
                input_image, 
                document_page_manager_reference
            );
        }

        void operator()(const InputTable& input_table) const {
            // MỚI: Truyền thằng lính đánh thuê TextLayout qua cho thằng Bảng xài
            table_layout_calculator_reference.calculate_table_coordinates(
                input_table, 
                document_page_manager_reference,
                text_layout_calculator_reference
            );
        }

        // Ngắt phần (section break): bộ đọc chỉ ghi nhận dữ liệu, layout engine
        // chưa xử lý đổi trang/đổi khổ giấy tại đây (bước triển khai sau).
        void operator()(const InputSectionBreak& /*input_section_break*/) const {
        }
    };

    OutputPage LayoutEngine::buildHeaderFooterBand(const HeaderFooterPart& header_footer_part,
                                                   const PageSetup& page_setup,
                                                   bool is_header_band) {
        OutputPage resulting_band;
        if (header_footer_part.content.empty()) {
            return resulting_band;
        }

        float margin_left_coordinate = page_setup.margin_left_in_points;
        float available_band_width = page_setup.page_width_in_points
                                     - page_setup.margin_left_in_points
                                     - page_setup.margin_right_in_points;
        if (available_band_width <= 0.0f) {
            return resulting_band;
        }

        float start_coordinate_y = 0.0f;
        if (is_header_band) {
            float header_distance = page_setup.header_distance_in_points > 0.0f
                                        ? page_setup.header_distance_in_points
                                        : 36.0f;
            start_coordinate_y = header_distance;
        } else {
            float footer_distance = page_setup.footer_distance_in_points > 0.0f
                                        ? page_setup.footer_distance_in_points
                                        : 36.0f;
            start_coordinate_y = page_setup.page_height_in_points - footer_distance;
        }

        PageManager band_page_manager;
        band_page_manager.initialize_page_manager_configuration(page_setup);

        for (const DocumentBlock& current_band_block : header_footer_part.content) {
            if (std::holds_alternative<InputParagraph>(current_band_block.block_element)) {
                text_layout_calculator.draw_paragraph_within_bounded_box(
                    std::get<InputParagraph>(current_band_block.block_element),
                    band_page_manager,
                    margin_left_coordinate,
                    start_coordinate_y,
                    available_band_width);
            } else if (std::holds_alternative<InputImage>(current_band_block.block_element)) {
                std::cerr << "[LayoutEngine] Warning: Hinh anh trong dau/chan trang chua duoc ho tro, bo qua.\n";
            } else {
                std::cerr << "[LayoutEngine] Warning: Bang trong dau/chan trang chua duoc ho tro, bo qua.\n";
            }
        }

        band_page_manager.finalize_document_processing();
        const DocumentDataOutput band_output = band_page_manager.get_total_document_output();
        if (band_output.output_pages.empty() == false) {
            resulting_band = band_output.output_pages.front();
        }
        return resulting_band;
    }

    // Chọn phần đầu/ chân trang cho toàn tài liệu: ưu tiên loại mặc định,
    // nếu không có thì dùng phần đầu tiên xuất hiện.
    namespace {
        const HeaderFooterPart* selectBandPart(const std::vector<HeaderFooterPart>& header_footer_parts,
                                               bool want_footer_band) {
            const HeaderFooterPart* selected_part = nullptr;
            for (const HeaderFooterPart& current_part : header_footer_parts) {
                if (current_part.is_footer != want_footer_band) {
                    continue;
                }
                if (selected_part == nullptr
                    || (current_part.reference_type == HeaderFooterReference::ReferenceType::Default
                        && selected_part->reference_type != HeaderFooterReference::ReferenceType::Default)) {
                    selected_part = &current_part;
                }
            }
            return selected_part;
        }
    }

    DocumentDataOutput LayoutEngine::calculate_document_layout(const DocumentDataInput& input_document_data) {
        
        document_page_manager.initialize_page_manager_configuration(input_document_data.page_setup);

        // Tính toán sẵn đầu/ chân trang và dập lên từng trang trong quá trình tạo trang.
        const HeaderFooterPart* header_part = selectBandPart(input_document_data.header_footer_parts, false);
        const HeaderFooterPart* footer_part = selectBandPart(input_document_data.header_footer_parts, true);

        OutputPage header_band;
        OutputPage footer_band;
        if (header_part != nullptr) {
            header_band = buildHeaderFooterBand(*header_part, input_document_data.page_setup, true);
        }
        if (footer_part != nullptr) {
            footer_band = buildHeaderFooterBand(*footer_part, input_document_data.page_setup, false);
        }
        document_page_manager.install_header_footer_bands(header_band, footer_band);

        DocumentBlockVisitor current_block_visitor = {
            text_layout_calculator,
            image_layout_calculator,
            table_layout_calculator,
            document_page_manager
        };

        for (const auto& current_document_block : input_document_data.document_blocks) {
            std::visit(current_block_visitor, current_document_block.block_element);
        }

        document_page_manager.finalize_document_processing();

        return document_page_manager.get_total_document_output();
    }

} // Kết thúc không gian tên CoreLogic