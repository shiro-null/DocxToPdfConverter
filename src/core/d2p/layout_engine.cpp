#include "core/d2p/LayoutEngine.h"
#include "core/d2p/PageManager.h"
#include "core/d2p/TextLayoutCalculator.h"
#include "core/d2p/ImageLayoutCalculator.h"
#include "core/d2p/TableLayoutCalculator.h"
#include <variant>

namespace CoreLogic {

    DocumentDataOutput LayoutEngine::calculate_document_layout(const DocumentDataInput& input_document_data) {
        
        // Khởi tạo cấu hình trang từ dữ liệu đầu vào cho PageManager
        document_page_manager.initialize_page_manager_configuration(input_document_data.page_setup);

        for (const auto& current_document_block : input_document_data.document_blocks) {
            
            if (auto* input_paragraph = std::get_if<InputParagraph>(&current_document_block.block_element)) {
                text_layout_calculator.calculate_paragraph_coordinates(
                    *input_paragraph, 
                    document_page_manager
                );
            }
            else if (auto* input_image = std::get_if<InputImage>(&current_document_block.block_element)) {
                image_layout_calculator.calculate_image_coordinates(
                    *input_image, 
                    document_page_manager
                );
            }
            else if (auto* input_table = std::get_if<InputTable>(&current_document_block.block_element)) {
                table_layout_calculator.calculate_table_coordinates(
                    *input_table, 
                    document_page_manager
                );
            }
        }

        // Chốt trang cuối cùng sau khi đã duyệt xong tất cả các khối
        document_page_manager.finalize_document_processing();

        return document_page_manager.get_total_document_output();
    }

} // Kết thúc không gian tên CoreLogic