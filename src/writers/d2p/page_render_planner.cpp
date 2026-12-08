#include "writers/d2p/PageRenderPlanner.h"

namespace DocumentWriters {

PageRenderPlanner::PageRenderPlanner(const CoreCoordinateAdapter& coordinate_adapter)
    : coordinate_adapter(coordinate_adapter) {
}

PageRenderPlan PageRenderPlanner::create_plan(const CoreLogic::OutputPage& page) const {
    PageRenderPlan plan;
    plan.width = page.page_width_in_points;
    plan.height = page.page_height_in_points;
    plan.commands.reserve(
        page.rectangle_blocks.size() +
        page.image_blocks.size() +
        page.line_blocks.size() +
        page.text_blocks.size()
    );

    // Lớp 1: Hình chữ nhật nền (ô bảng, đoạn văn, highlight)
    for (const CoreLogic::OutputRectangle& rectangle_block : page.rectangle_blocks) {
        if (rectangle_block.fill_color.empty() ||
            rectangle_block.width_in_points <= 0.0f ||
            rectangle_block.height_in_points <= 0.0f) {
            continue;
        }
        plan.commands.emplace_back(RenderRectangleCommand {
            coordinate_adapter.to_pdf_point(rectangle_block.coordinate_x, rectangle_block.coordinate_y),
            rectangle_block.width_in_points,
            rectangle_block.height_in_points,
            rectangle_block.fill_color
        });
    }

    // Lớp 2: Hình ảnh hợp lệ
    for (const CoreLogic::OutputImage& image_block : page.image_blocks) {
        if (!image_block.is_layout_valid ||
            image_block.width_in_points <= 0.0f ||
            image_block.height_in_points <= 0.0f) {
            continue;
        }
        plan.commands.emplace_back(RenderImageCommand {
            image_block.image_file_path,
            coordinate_adapter.to_pdf_point(image_block.coordinate_x, image_block.coordinate_y),
            image_block.width_in_points,
            image_block.height_in_points,
            image_block.rotation_degrees
        });
    }

    // Lớp 3: Đường kẻ viền bảng / viền đoạn / gạch nối căn đều
    for (const CoreLogic::OutputLine& line_block : page.line_blocks) {
        if (line_block.line_thickness <= 0.0f) {
            continue;
        }
        plan.commands.emplace_back(RenderLineCommand {
            coordinate_adapter.to_pdf_point(line_block.start_coordinate_x, line_block.start_coordinate_y),
            coordinate_adapter.to_pdf_point(line_block.end_coordinate_x, line_block.end_coordinate_y),
            line_block.line_thickness
        });
    }

    // Lớp 4: Văn bản hợp lệ (bỏ qua block có is_layout_valid == false để giữ nguyên khoảng trống)
    for (const CoreLogic::OutputTextBlock& text_block : page.text_blocks) {
        if (!text_block.is_layout_valid ||
            text_block.text_content.empty() ||
            text_block.font_size <= 0.0f) {
            continue;
        }
        plan.commands.emplace_back(RenderTextCommand {
            text_block.text_content,
            text_block.font_family,
            text_block.font_file_path,
            text_block.font_size,
            text_block.is_bold,
            text_block.is_italic,
            text_block.is_underline,
            text_block.is_strikethrough,
            text_block.text_color,
            text_block.character_spacing_in_points,
            text_block.layout_width_in_points,
            coordinate_adapter.to_pdf_point(text_block.coordinate_x, text_block.coordinate_y)
        });
    }

    return plan;
}

} // namespace DocumentWriters