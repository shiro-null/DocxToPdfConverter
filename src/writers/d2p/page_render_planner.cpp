#include "writers/d2p/PageRenderPlanner.h"

namespace DocumentWriters {

PageRenderPlanner::PageRenderPlanner(const CoreCoordinateAdapter& coordinate_adapter)
    : coordinate_adapter(coordinate_adapter) {
}

PageRenderPlan PageRenderPlanner::create_plan(const CoreLogic::OutputPage& page) const {
    PageRenderPlan plan;
    plan.width = page.page_width_in_points;
    plan.height = page.page_height_in_points;
    plan.commands.reserve(page.line_blocks.size() + page.image_blocks.size()
                          + page.rectangle_blocks.size() + page.text_blocks.size());

    for (const CoreLogic::OutputLine& line : page.line_blocks) {
        plan.commands.emplace_back(RenderLineCommand {
            coordinate_adapter.to_pdf_point(line.start_coordinate_x, line.start_coordinate_y),
            coordinate_adapter.to_pdf_point(line.end_coordinate_x, line.end_coordinate_y),
            line.line_thickness
        });
    }
    for (const CoreLogic::OutputImage& image : page.image_blocks) {
        plan.commands.emplace_back(RenderImageCommand {
            image.image_file_path,
            coordinate_adapter.to_pdf_point(image.coordinate_x, image.coordinate_y),
            image.width_in_points,
            image.height_in_points
        });
    }
    for (const CoreLogic::OutputRectangle& rectangle : page.rectangle_blocks) {
        plan.commands.emplace_back(RenderRectangleCommand {
            coordinate_adapter.to_pdf_point(rectangle.coordinate_x, rectangle.coordinate_y),
            rectangle.width_in_points,
            rectangle.height_in_points,
            rectangle.fill_color
        });
    }
    for (const CoreLogic::OutputTextBlock& text : page.text_blocks) {
        plan.commands.emplace_back(RenderTextCommand {
            text.text_content,
            text.font_family,
            text.font_size,
            text.is_bold,
            text.is_italic,
            text.is_underline,
            coordinate_adapter.to_pdf_point(text.coordinate_x, text.coordinate_y)
        });
    }
    return plan;
}

} // namespace DocumentWriters
