#include "core/d2p/LayoutEngine.h"
#include "core/d2p/PageManager.h"
#include "core/d2p/TextLayoutCalculator.h"
#include "core/d2p/ImageLayoutCalculator.h"
#include "core/d2p/TableLayoutCalculator.h"
#include "core/d2p/FontManager.h"
#include "core/d2p/DiagnosticLog.h"
#include <iostream>
#include <variant>
#include <algorithm>
#include <string>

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
            table_layout_calculator_reference.calculate_table_coordinates(
                input_table, 
                document_page_manager_reference,
                text_layout_calculator_reference
            );
        }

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

        // TỌA ĐỘ TRỤC Y CHUẨN XÁC TRONG HỆ TỌA ĐỘ PDF (GỐC 0 Ở ĐÁY TRANG GIẤY)
        // TỌA ĐỘ TRỤC Y CHUẨN XÁC THEO ĐẶC TẢ OPENXML (GỐC 0 Ở ĐÁY TRANG PDF)
        float start_coordinate_y = 0.0f;
        if (is_header_band) {
            float header_distance = page_setup.header_distance_in_points;
            start_coordinate_y = page_setup.page_height_in_points - header_distance;
        } else {
            // Trong Word, footer_distance là khoảng cách từ mép đáy trang lên đường chân chữ (Baseline).
            // Ta cộng đúng khoảng Ascent để khi hàm vẽ trừ Ascent ra, Baseline sẽ nằm chính xác tại footer_distance.
            float footer_distance = page_setup.footer_distance_in_points;
            
            float first_line_ascent = 0.0f;
            for (const DocumentBlock& current_band_block : header_footer_part.content) {
                if (std::holds_alternative<InputParagraph>(current_band_block.block_element)) {
                    const InputParagraph& para = std::get<InputParagraph>(current_band_block.block_element);
                    if (!para.text_runs.empty()) {
                        first_line_ascent = FontManager::get_global_font_manager_instance().get_font_ascent(
                            para.text_runs.front().font_family,
                            para.text_runs.front().font_size,
                            para.text_runs.front().is_bold,
                            para.text_runs.front().is_italic
                        );
                        break;
                    }
                }
            }
            if (first_line_ascent <= 0.0f) {
                first_line_ascent = 9.0f;
            }

            start_coordinate_y = footer_distance + first_line_ascent;
        }

        PageManager band_page_manager;
        band_page_manager.initialize_page_manager_configuration(page_setup);
        DiagnosticLog::append(
            "LayoutEngine",
            std::string("event=band region=") + (is_header_band ? "header" : "footer")
                + " role=pre_text part=" + header_footer_part.part_name
                + " blocks=" + std::to_string(header_footer_part.content.size()));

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
        DiagnosticLog::append(
            "LayoutEngine",
            "event=regions header=" + std::to_string(header_part != nullptr)
                + " footer=" + std::to_string(footer_part != nullptr));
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

        DocumentDataOutput finalized_output = document_page_manager.get_total_document_output();
        const std::size_t total_pages_count = finalized_output.output_pages.size();

        // CẬP NHẬT SỐ TRANG ĐỘNG CHUẨN XÁC CHO TỪNG TRANG SAU KHI PHÂN TRANG HOÀN TẤT
        for (std::size_t page_index = 0; page_index < total_pages_count; ++page_index) {
            OutputPage& current_page = finalized_output.output_pages[page_index];
            const std::string current_page_str = std::to_string(page_index + 1);
            const std::string total_pages_str = std::to_string(total_pages_count);

            for (std::size_t block_index = 0; block_index < current_page.text_blocks.size(); ++block_index) {
                OutputTextBlock& text_block = current_page.text_blocks[block_index];

                // Chỉ quét các khối chữ nằm ở khu vực Footer (tọa độ Y thấp gần mép đáy trang)
                if (text_block.coordinate_y <= input_document_data.page_setup.margin_bottom_in_points + 25.0f) {
                    if (text_block.text_content == "1/2") {
                        text_block.text_content = current_page_str + "/" + total_pages_str;
                    } else if (text_block.text_content == "Trang" || text_block.text_content == "Page") {
                        if (block_index + 1 < current_page.text_blocks.size()) {
                            OutputTextBlock& page_number_block = current_page.text_blocks[block_index + 1];
                            if (page_number_block.text_content == "1" || page_number_block.text_content == "PAGE") {
                                page_number_block.text_content = current_page_str;
                            }
                        }
                        if (block_index + 3 < current_page.text_blocks.size() && current_page.text_blocks[block_index + 2].text_content == "/") {
                            OutputTextBlock& total_pages_block = current_page.text_blocks[block_index + 3];
                            if (total_pages_block.text_content == "2" || total_pages_block.text_content == "NUMPAGES") {
                                total_pages_block.text_content = total_pages_str;
                            }
                        }
                    } else if (text_block.text_content == "NUMPAGES") {
                        text_block.text_content = total_pages_str;
                    }
                }
            }
        }

        return finalized_output;
    }

} // Kết thúc không gian tên CoreLogic