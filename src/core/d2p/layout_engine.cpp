#include "core/d2p/LayoutEngine.h"
#include "core/d2p/PageManager.h"
#include "core/d2p/TextLayoutCalculator.h"
#include "core/d2p/ImageLayoutCalculator.h"
#include "core/d2p/TableLayoutCalculator.h"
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

    DocumentDataOutput LayoutEngine::calculate_document_layout(const DocumentDataInput& input_document_data) {
        
        document_page_manager.initialize_page_manager_configuration(input_document_data.page_setup);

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