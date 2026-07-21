#include "../../include/core/LayoutEngine.h"
#include "../../include/core/PageManager.h"
#include "../../include/core/TextLayoutCalculator.h"
#include "../../include/core/ImageLayoutCalculator.h"
#include "../../include/core/TableLayoutCalculator.h"
#include <variant>

namespace CoreLogic {

    DocumentDataOutput LayoutEngine::calculate_document_layout(const DocumentDataInput& input_document_data) {
        
        document_page_manager.reset_page_manager_state();

        for (const auto& current_document_block : input_document_data.document_blocks) {
            
            if (auto* input_paragraph = std::get_if<InputParagraph>(&current_document_block.block_element)) {
                text_layout_calculator.calculate_paragraph_coordinates(*input_paragraph, document_page_manager);
            }
            else if (auto* input_image = std::get_if<InputImage>(&current_document_block.block_element)) {
                image_layout_calculator.calculate_image_coordinates(*input_image, document_page_manager);
            }
            else if (auto* input_table = std::get_if<InputTable>(&current_document_block.block_element)) {
                table_layout_calculator.calculate_table_coordinates(*input_table, document_page_manager);
            }
        }

        // Gọi đúng hàm void để chốt trang cuối
        document_page_manager.finalize_document_processing();

        // Trả về dữ liệu kết quả tổng hợp
        return document_page_manager.get_total_document_output();
    }

} // Kết thúc không gian tên CoreLogic