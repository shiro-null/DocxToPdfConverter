#include "core/d2p/LayoutEmitter.h"
#include "core/d2p/LayoutLogger.h"
#include "core/d2p/MathLayoutEngine.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <sstream>
#include <string>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

namespace CoreLogic {

    namespace {

        constexpr float COORDINATE_COMPARISON_EPSILON = 0.05f;

        struct DynamicFieldResolutionContext {
            std::size_t global_page_number = 1;
            std::size_t total_page_count = 1;
            std::size_t total_pages_within_section = 1;
        };

        struct EmitterExecutionContext {
            DocumentDataOutput& target_document_output;
            std::size_t current_page_number = 1;

            void record_diagnostic(
                DiagnosticSeverityLevel severity_level,
                const std::string& component_name,
                const std::string& error_message,
                float coordinate_x = 0.0f,
                float coordinate_y = 0.0f
            ) {
                LayoutDiagnosticRecord diagnostic_record;
                diagnostic_record.severity_level = severity_level;
                diagnostic_record.component_name = component_name;
                diagnostic_record.error_message = error_message;
                diagnostic_record.page_index = current_page_number;
                diagnostic_record.coordinate_x = coordinate_x;
                diagnostic_record.coordinate_y = coordinate_y;
                target_document_output.diagnostic_records.push_back(diagnostic_record);

                if (severity_level == DiagnosticSeverityLevel::Critical) {
                    LayoutLogger::get_global_logger_instance().log_critical(component_name, error_message);
                } else if (severity_level == DiagnosticSeverityLevel::Error) {
                    LayoutLogger::get_global_logger_instance().log_error(component_name, error_message);
                } else if (severity_level == DiagnosticSeverityLevel::Warning) {
                    LayoutLogger::get_global_logger_instance().log_warning(component_name, error_message);
                } else {
                    LayoutLogger::get_global_logger_instance().log_info(component_name, error_message);
                }
            }
        };

        bool are_coordinates_approximately_equal(float left_value, float right_value) {
            return std::abs(left_value - right_value) <= COORDINATE_COMPARISON_EPSILON;
        }

        std::string resolve_dynamic_field_string(
            DynamicFieldType dynamic_field_type,
            const DynamicFieldResolutionContext& field_context,
            const std::string& fallback_text_content
        ) {
            if (dynamic_field_type == DynamicFieldType::PageNumber) {
                return std::to_string(field_context.global_page_number);
            }
            if (dynamic_field_type == DynamicFieldType::TotalPages) {
                return std::to_string(field_context.total_page_count);
            }
            if (dynamic_field_type == DynamicFieldType::SectionPages) {
                return std::to_string(field_context.total_pages_within_section);
            }
            return fallback_text_content;
        }

        void substitute_dynamic_fields_in_normalized_blocks(
            std::vector<NormalizedBlock>& normalized_blocks,
            const DynamicFieldResolutionContext& field_context
        ) {
            for (NormalizedBlock& current_block : normalized_blocks) {
                if (auto* paragraph = std::get_if<NormalizedParagraph>(&current_block.block_element)) {
                    for (NormalizedTextRun& text_run : paragraph->text_runs) {
                        if (text_run.dynamic_field_type != DynamicFieldType::None) {
                            text_run.text_content = resolve_dynamic_field_string(
                                text_run.dynamic_field_type,
                                field_context,
                                text_run.text_content
                            );
                        }
                    }
                } else if (auto* table = std::get_if<NormalizedTable>(&current_block.block_element)) {
                    for (NormalizedTableRow& table_row : table->table_rows) {
                        for (NormalizedTableCell& table_cell : table_row.table_cells) {
                            substitute_dynamic_fields_in_normalized_blocks(table_cell.cell_blocks, field_context);
                        }
                    }
                }
            }
        }

        bool is_different_first_page_enabled(const PaginatedPage& paginated_page) {
            const auto iterator =
                paginated_page.page_setup.extension_attributes.find("different_first_page_header_footer");
            if (iterator == paginated_page.page_setup.extension_attributes.end()) {
                return false;
            }
            if (const bool* flag_pointer = std::get_if<bool>(&iterator->second)) {
                return *flag_pointer;
            }
            return false;
        }

        const NormalizedHeaderFooterBand* select_header_band_for_page(
            const NormalizedHeaderFooterSlots& slots,
            bool is_first_page_of_section,
            bool is_even_page,
            bool different_first_page
        ) {
            if (different_first_page == true && is_first_page_of_section == true) {
                return slots.first_page_header.has_value() ? &(*slots.first_page_header) : nullptr;
            }
            if (is_first_page_of_section == true && slots.first_page_header.has_value() == true) {
                return &(*slots.first_page_header);
            }
            if (is_even_page == true && slots.even_page_header.has_value() == true) {
                return &(*slots.even_page_header);
            }
            if (slots.default_header.has_value() == true) {
                return &(*slots.default_header);
            }
            return nullptr;
        }

        const NormalizedHeaderFooterBand* select_footer_band_for_page(
            const NormalizedHeaderFooterSlots& slots,
            bool is_first_page_of_section,
            bool is_even_page,
            bool different_first_page
        ) {
            if (different_first_page == true && is_first_page_of_section == true) {
                return slots.first_page_footer.has_value() ? &(*slots.first_page_footer) : nullptr;
            }
            if (is_first_page_of_section == true && slots.first_page_footer.has_value() == true) {
                return &(*slots.first_page_footer);
            }
            if (is_even_page == true && slots.even_page_footer.has_value() == true) {
                return &(*slots.even_page_footer);
            }
            if (slots.default_footer.has_value() == true) {
                return &(*slots.default_footer);
            }
            return nullptr;
        }

        void append_deduplicated_line(
            OutputPage& output_page,
            float start_x,
            float start_y,
            float end_x,
            float end_y,
            float line_thickness
        ) {
            if (line_thickness <= 0.0f) {
                return;
            }
            if (are_coordinates_approximately_equal(start_x, end_x)
                && are_coordinates_approximately_equal(start_y, end_y)) {
                return;
            }

            // Chuẩn hóa thứ tự hai đầu mút để nhận diện trùng lặp chính xác
            float normalized_start_x = start_x;
            float normalized_start_y = start_y;
            float normalized_end_x = end_x;
            float normalized_end_y = end_y;

            const bool should_swap = (normalized_end_x < normalized_start_x - COORDINATE_COMPARISON_EPSILON)
                || (are_coordinates_approximately_equal(normalized_start_x, normalized_end_x)
                    && normalized_end_y < normalized_start_y - COORDINATE_COMPARISON_EPSILON);

            if (should_swap == true) {
                std::swap(normalized_start_x, normalized_end_x);
                std::swap(normalized_start_y, normalized_end_y);
            }

            for (OutputLine& existing_line : output_page.line_blocks) {
                if (are_coordinates_approximately_equal(existing_line.start_coordinate_x, normalized_start_x)
                    && are_coordinates_approximately_equal(existing_line.start_coordinate_y, normalized_start_y)
                    && are_coordinates_approximately_equal(existing_line.end_coordinate_x, normalized_end_x)
                    && are_coordinates_approximately_equal(existing_line.end_coordinate_y, normalized_end_y)) {
                    if (line_thickness > existing_line.line_thickness) {
                        existing_line.line_thickness = line_thickness;
                    }
                    return;
                }
            }

            OutputLine output_line;
            output_line.start_coordinate_x = normalized_start_x;
            output_line.start_coordinate_y = normalized_start_y;
            output_line.end_coordinate_x = normalized_end_x;
            output_line.end_coordinate_y = normalized_end_y;
            output_line.line_thickness = line_thickness;
            output_page.line_blocks.push_back(output_line);
        }

        void emit_page_borders_to_output_page(
            const PaginatedPage& paginated_page,
            OutputPage& target_output_page
        ) {
            const PageBorders& borders = paginated_page.page_setup.borders;
            if (!borders.top.has_border && !borders.bottom.has_border &&
                !borders.left.has_border && !borders.right.has_border) {
                return;
            }

            if (borders.display_mode == PageBorders::DisplayMode::FirstPage &&
                paginated_page.is_first_page_of_section == false) {
                return;
            }
            if (borders.display_mode == PageBorders::DisplayMode::NotFirstPage &&
                paginated_page.is_first_page_of_section == true) {
                return;
            }

            const float page_width = paginated_page.page_setup.page_width_in_points;
            const float page_height = paginated_page.page_setup.page_height_in_points;
            if (page_width <= 0.0f || page_height <= 0.0f) {
                return;
            }

            float left_x = 0.0f;
            float right_x = page_width;
            float top_y = page_height;
            float bottom_y = 0.0f;

            if (borders.offset_from == PageBorders::OffsetFrom::Page) {
                left_x = std::max(0.0f, borders.left.space_in_points);
                right_x = std::min(page_width, page_width - std::max(0.0f, borders.right.space_in_points));
                top_y = std::min(page_height, page_height - std::max(0.0f, borders.top.space_in_points));
                bottom_y = std::max(0.0f, borders.bottom.space_in_points);
            } else {
                left_x = std::max(
                    0.0f,
                    paginated_page.page_setup.margin_left_in_points - borders.left.space_in_points
                );
                right_x = std::min(
                    page_width,
                    (page_width - paginated_page.page_setup.margin_right_in_points) + borders.right.space_in_points
                );
                top_y = std::min(
                    page_height,
                    (page_height - paginated_page.page_setup.margin_top_in_points) + borders.top.space_in_points
                );
                bottom_y = std::max(
                    0.0f,
                    paginated_page.page_setup.margin_bottom_in_points - borders.bottom.space_in_points
                );
            }

            if (right_x <= left_x || top_y <= bottom_y) {
                return;
            }

            const float top_inset = borders.top.is_double_line
                ? std::max(2.0f, borders.top.thickness_in_points * 1.15f)
                : 0.0f;
            const float bottom_inset = borders.bottom.is_double_line
                ? std::max(2.0f, borders.bottom.thickness_in_points * 1.15f)
                : 0.0f;
            const float left_inset = borders.left.is_double_line
                ? std::max(2.0f, borders.left.thickness_in_points * 1.15f)
                : 0.0f;
            const float right_inset = borders.right.is_double_line
                ? std::max(2.0f, borders.right.thickness_in_points * 1.15f)
                : 0.0f;

            const auto emit_edge = [&](const PageBorderEdge& edge,
                                       float start_x,
                                       float start_y,
                                       float end_x,
                                       float end_y,
                                       float inner_start_x,
                                       float inner_start_y,
                                       float inner_end_x,
                                       float inner_end_y) {
                if (!edge.has_border || edge.thickness_in_points <= 0.0f) {
                    return;
                }

                if (!edge.is_double_line) {
                    append_deduplicated_line(
                        target_output_page,
                        start_x,
                        start_y,
                        end_x,
                        end_y,
                        edge.thickness_in_points
                    );
                    return;
                }

                append_deduplicated_line(
                    target_output_page,
                    start_x,
                    start_y,
                    end_x,
                    end_y,
                    std::max(0.5f, edge.thickness_in_points * 0.65f)
                );
                append_deduplicated_line(
                    target_output_page,
                    inner_start_x,
                    inner_start_y,
                    inner_end_x,
                    inner_end_y,
                    std::max(0.4f, edge.thickness_in_points * 0.35f)
                );
            };

            const float top_inner_y = top_y - top_inset;
            const float bottom_inner_y = bottom_y + bottom_inset;
            const float left_inner_x = left_x + left_inset;
            const float right_inner_x = right_x - right_inset;

            emit_edge(
                borders.top,
                left_x,
                top_y,
                right_x,
                top_y,
                left_inner_x,
                top_inner_y,
                right_inner_x,
                top_inner_y
            );
            emit_edge(
                borders.bottom,
                left_x,
                bottom_y,
                right_x,
                bottom_y,
                left_inner_x,
                bottom_inner_y,
                right_inner_x,
                bottom_inner_y
            );
            emit_edge(
                borders.left,
                left_x,
                bottom_y,
                left_x,
                top_y,
                left_inner_x,
                bottom_inner_y,
                left_inner_x,
                top_inner_y
            );
            emit_edge(
                borders.right,
                right_x,
                bottom_y,
                right_x,
                top_y,
                right_inner_x,
                bottom_inner_y,
                right_inner_x,
                top_inner_y
            );
        }

        void append_filled_rectangle(
            OutputPage& output_page,
            float coordinate_x,
            float coordinate_y,
            float width_in_points,
            float height_in_points,
            const std::string& fill_color
        ) {
            if (fill_color.empty() == true || width_in_points <= 0.0f || height_in_points <= 0.0f) {
                return;
            }
            OutputRectangle rectangle;
            rectangle.coordinate_x = coordinate_x;
            rectangle.coordinate_y = coordinate_y;
            rectangle.width_in_points = width_in_points;
            rectangle.height_in_points = height_in_points;
            rectangle.fill_color = fill_color;
            output_page.rectangle_blocks.push_back(std::move(rectangle));
        }

        float resolve_effective_cell_border_thickness(
            const TableBorderEdge& cell_edge,
            const TableBorderEdge& table_edge,
            bool table_has_border_lines,
            float table_fallback_thickness
        ) {
            if (cell_edge.has_border == true && cell_edge.thickness_in_points > 0.0f) {
                return cell_edge.thickness_in_points;
            }
            if (table_edge.has_border == true && table_edge.thickness_in_points > 0.0f) {
                return table_edge.thickness_in_points;
            }
            if (table_has_border_lines == true && table_fallback_thickness > 0.0f) {
                return table_fallback_thickness;
            }
            return 0.0f;
        }

        // Chuyển đổi các khối đã đo của dải Header/Footer thành danh sách PlacedContentBlock xếp nối tiếp không cắt trang
        std::vector<PlacedContentBlock> convert_band_measured_blocks_to_placed_blocks(
            const std::vector<MeasuredBlock>& measured_blocks,
            std::vector<PaginatedFloatingImage>& out_floating_images,
            float& out_total_height_in_points
        );

        PaginatedTableFragment convert_band_measured_table_to_fragment(
            const MeasuredTable& source_table,
            std::vector<PaginatedFloatingImage>& out_floating_images
        ) {
            PaginatedTableFragment table_fragment;
            table_fragment.relative_coordinate_x = source_table.relative_coordinate_x;
            table_fragment.total_table_width_in_points = source_table.total_table_width_in_points;
            table_fragment.applied_space_before_in_points = source_table.space_before_in_points;
            table_fragment.applied_space_after_in_points = source_table.space_after_in_points;
            table_fragment.resolved_cell_spacing_in_points = source_table.resolved_cell_spacing_in_points;
            table_fragment.has_border_lines = source_table.has_border_lines;
            table_fragment.border_line_thickness = source_table.border_line_thickness;
            table_fragment.borders = source_table.borders;
            table_fragment.resolved_column_widths = source_table.resolved_column_widths;
            table_fragment.is_first_fragment_of_table = true;
            table_fragment.is_last_fragment_of_table = true;
            table_fragment.is_table_valid = source_table.is_table_valid;
            table_fragment.extension_attributes = source_table.extension_attributes;

            float accumulated_rows_height = 0.0f;
            for (const MeasuredTableRow& source_row : source_table.measured_rows) {
                PaginatedTableRowFragment row_fragment;
                row_fragment.original_row_index = source_row.row_index;
                row_fragment.resolved_row_fragment_height_in_points = source_row.resolved_row_height_in_points;
                row_fragment.is_repeated_header_row = false;
                row_fragment.is_first_fragment_of_row = true;
                row_fragment.is_last_fragment_of_row = true;
                row_fragment.is_row_valid = source_row.is_row_valid;
                row_fragment.extension_attributes = source_row.extension_attributes;

                for (const MeasuredTableCell& source_cell : source_row.measured_cells) {
                    PaginatedTableCellFragment cell_fragment;
                    cell_fragment.grid_column_start_index = source_cell.grid_column_start_index;
                    cell_fragment.column_span = source_cell.column_span;
                    cell_fragment.row_span = source_cell.row_span;
                    cell_fragment.relative_coordinate_x = source_cell.relative_coordinate_x;
                    cell_fragment.resolved_width_in_points = source_cell.resolved_width_in_points;
                    cell_fragment.applied_padding_left_in_points = source_cell.padding_left_in_points;
                    cell_fragment.applied_padding_right_in_points = source_cell.padding_right_in_points;
                    cell_fragment.applied_padding_top_in_points = source_cell.padding_top_in_points;
                    cell_fragment.applied_padding_bottom_in_points = source_cell.padding_bottom_in_points;
                    cell_fragment.content_vertical_offset_y_in_points = source_cell.content_vertical_offset_y_in_points;
                    cell_fragment.vertical_alignment = source_cell.vertical_alignment;
                    cell_fragment.shading_fill = source_cell.shading_fill;
                    cell_fragment.borders = source_cell.borders;
                    cell_fragment.is_first_fragment_of_cell = true;
                    cell_fragment.is_last_fragment_of_cell = true;
                    cell_fragment.is_cell_valid = source_cell.is_cell_valid;
                    cell_fragment.extension_attributes = source_cell.extension_attributes;

                    float unused_cell_height = 0.0f;
                    cell_fragment.placed_blocks = convert_band_measured_blocks_to_placed_blocks(
                        source_cell.measured_blocks,
                        out_floating_images,
                        unused_cell_height
                    );
                    row_fragment.cell_fragments.push_back(std::move(cell_fragment));
                }

                accumulated_rows_height = accumulated_rows_height + source_row.resolved_row_height_in_points;
                table_fragment.row_fragments.push_back(std::move(row_fragment));
            }

            table_fragment.fragment_rows_height_in_points = accumulated_rows_height;
            return table_fragment;
        }

        std::vector<PlacedContentBlock> convert_band_measured_blocks_to_placed_blocks(
            const std::vector<MeasuredBlock>& measured_blocks,
            std::vector<PaginatedFloatingImage>& out_floating_images,
            float& out_total_height_in_points
        ) {
            std::vector<PlacedContentBlock> placed_blocks;
            float running_offset_y = 0.0f;

            for (const MeasuredBlock& current_block : measured_blocks) {
                if (const auto* paragraph = std::get_if<MeasuredParagraph>(&current_block.block_element)) {
                    PaginatedParagraphFragment fragment;
                    fragment.lines = paragraph->measured_lines;
                    fragment.container_width_in_points = paragraph->container_width_in_points;
                    fragment.applied_space_before_in_points = paragraph->space_before_in_points;
                    fragment.fragment_lines_height_in_points = paragraph->total_lines_height_in_points;
                    fragment.applied_space_after_in_points = paragraph->space_after_in_points;
                    fragment.alignment_type = paragraph->alignment_type;
                    fragment.shading_fill = paragraph->shading_fill;
                    fragment.borders = paragraph->borders;
                    fragment.is_first_fragment = true;
                    fragment.is_last_fragment = true;
                    fragment.is_paragraph_valid = paragraph->is_paragraph_valid;
                    fragment.extension_attributes = paragraph->extension_attributes;

                    const float occupied_height = fragment.applied_space_before_in_points
                        + fragment.fragment_lines_height_in_points
                        + fragment.applied_space_after_in_points;

                    PlacedContentBlock placed;
                    placed.offset_from_container_top_in_points = running_offset_y;
                    placed.occupied_height_in_points = occupied_height;
                    placed.block_fragment = std::move(fragment);
                    placed_blocks.push_back(std::move(placed));
                    running_offset_y = running_offset_y + occupied_height;
                } else if (const auto* image = std::get_if<MeasuredImage>(&current_block.block_element)) {
                    if (image->is_floating == true) {
                        PaginatedFloatingImage floating_image;
                        floating_image.image_file_path = image->image_file_path;
                        floating_image.relative_coordinate_x = image->relative_coordinate_x;
                        floating_image.anchor_offset_from_content_top_in_points = running_offset_y;
                        floating_image.measured_width_in_points = image->measured_width_in_points;
                        floating_image.measured_height_in_points = image->measured_height_in_points;
                        floating_image.rotation_degrees = image->rotation_degrees;
                        if (image->floating_properties.has_value() == true) {
                            floating_image.floating_properties = *image->floating_properties;
                        }
                        floating_image.is_layout_valid = image->is_layout_valid;
                        floating_image.diagnostic_error_message = image->diagnostic_error_message;
                        floating_image.extension_attributes = image->extension_attributes;
                        out_floating_images.push_back(std::move(floating_image));
                        continue;
                    }

                    PaginatedImageBlock image_block;
                    image_block.image_file_path = image->image_file_path;
                    image_block.relative_coordinate_x = image->relative_coordinate_x;
                    image_block.measured_width_in_points = image->measured_width_in_points;
                    image_block.measured_height_in_points = image->measured_height_in_points;
                    image_block.applied_space_before_in_points = image->space_before_in_points;
                    image_block.applied_space_after_in_points = image->space_after_in_points;
                    image_block.rotation_degrees = image->rotation_degrees;
                    image_block.is_layout_valid = image->is_layout_valid;
                    image_block.diagnostic_error_message = image->diagnostic_error_message;
                    image_block.extension_attributes = image->extension_attributes;

                    const float occupied_height = image_block.applied_space_before_in_points
                        + image_block.measured_height_in_points
                        + image_block.applied_space_after_in_points;

                    PlacedContentBlock placed;
                    placed.offset_from_container_top_in_points = running_offset_y;
                    placed.occupied_height_in_points = occupied_height;
                    placed.block_fragment = std::move(image_block);
                    placed_blocks.push_back(std::move(placed));
                    running_offset_y = running_offset_y + occupied_height;
                } else if (const auto* table = std::get_if<MeasuredTable>(&current_block.block_element)) {
                    PaginatedTableFragment table_fragment = convert_band_measured_table_to_fragment(
                        *table,
                        out_floating_images
                    );
                    const float occupied_height = table_fragment.applied_space_before_in_points
                        + table_fragment.fragment_rows_height_in_points
                        + table_fragment.applied_space_after_in_points;

                    PlacedContentBlock placed;
                    placed.offset_from_container_top_in_points = running_offset_y;
                    placed.occupied_height_in_points = occupied_height;
                    placed.block_fragment = std::move(table_fragment);
                    placed_blocks.push_back(std::move(placed));
                    running_offset_y = running_offset_y + occupied_height;
                }
            }

            out_total_height_in_points = running_offset_y;
            return placed_blocks;
        }

        float measure_resolved_dynamic_field_width_in_points(
            const MeasuredTextRunFragment& source_fragment,
            const std::string& resolved_text_content,
            const LayoutMeasurer& layout_measurer
        ) {
            if (resolved_text_content.empty() == true) {
                return 0.0f;
            }

            NormalizedParagraph probe_paragraph;
            probe_paragraph.alignment_type = ParagraphFormat::AlignmentType::Left;
            probe_paragraph.line_spacing_rule = ParagraphFormat::LineSpacingRule::Proportional;
            probe_paragraph.line_spacing_multiplier = 1.0f;
            probe_paragraph.is_paragraph_valid = true;

            NormalizedTextRun probe_run;
            probe_run.text_content = resolved_text_content;
            probe_run.font_family = source_fragment.resolved_font_family.empty()
                ? source_fragment.original_requested_font_family
                : source_fragment.resolved_font_family;
            probe_run.font_size = source_fragment.effective_font_size_in_points;
            probe_run.is_bold = source_fragment.is_bold;
            probe_run.is_italic = source_fragment.is_italic;
            probe_run.is_underline = source_fragment.is_underline;
            probe_run.text_color = source_fragment.text_color;
            probe_run.dynamic_field_type = DynamicFieldType::None;
            probe_run.is_run_valid = true;

            if (source_fragment.character_spacing_in_points != 0.0f) {
                TextRunDecorationProperties decoration_properties;
                decoration_properties.character_spacing_in_points = source_fragment.character_spacing_in_points;
                probe_run.decoration_properties = decoration_properties;
            }

            probe_paragraph.text_runs.push_back(std::move(probe_run));

            std::vector<NormalizedBlock> probe_blocks;
            NormalizedBlock wrapper_block;
            wrapper_block.block_element = std::move(probe_paragraph);
            probe_blocks.push_back(std::move(wrapper_block));

            std::vector<LayoutDiagnosticRecord> scratch_diagnostic_records;
            const std::vector<MeasuredBlock> measured_probe_blocks = layout_measurer.measure_blocks(
                probe_blocks,
                10000.0f,
                10000.0f,
                scratch_diagnostic_records
            );

            if (measured_probe_blocks.empty() == false) {
                if (const auto* measured_probe_paragraph =
                        std::get_if<MeasuredParagraph>(&measured_probe_blocks.front().block_element)) {
                    if (measured_probe_paragraph->measured_lines.empty() == false) {
                        const MeasuredLine& probe_line = measured_probe_paragraph->measured_lines.front();
                        if (probe_line.text_fragments.empty() == false) {
                            const MeasuredTextRunFragment& first_probe_fragment = probe_line.text_fragments.front();
                            const MeasuredTextRunFragment& last_probe_fragment = probe_line.text_fragments.back();
                            const float measured_span_width = (last_probe_fragment.relative_coordinate_x
                                + last_probe_fragment.measured_width_in_points)
                                - first_probe_fragment.relative_coordinate_x;
                            if (measured_span_width > 0.0f) {
                                return measured_span_width;
                            }
                        }
                    }
                }
            }

            return source_fragment.measured_width_in_points;
        }

        float measure_space_width_in_points(
            const MeasuredTextRunFragment& source_fragment,
            const LayoutMeasurer& layout_measurer
        ) {
            NormalizedParagraph probe_paragraph;
            probe_paragraph.alignment_type = ParagraphFormat::AlignmentType::Left;
            probe_paragraph.line_spacing_rule = ParagraphFormat::LineSpacingRule::Proportional;
            probe_paragraph.line_spacing_multiplier = 1.0f;
            probe_paragraph.is_paragraph_valid = true;

            NormalizedTextRun probe_run;
            probe_run.text_content = "a a";
            probe_run.font_family = source_fragment.resolved_font_family.empty()
                ? source_fragment.original_requested_font_family
                : source_fragment.resolved_font_family;
            probe_run.font_size = source_fragment.effective_font_size_in_points;
            probe_run.is_bold = source_fragment.is_bold;
            probe_run.is_italic = source_fragment.is_italic;
            probe_run.is_underline = source_fragment.is_underline;
            probe_run.text_color = source_fragment.text_color;
            probe_run.dynamic_field_type = DynamicFieldType::None;
            probe_run.is_run_valid = true;

            if (source_fragment.character_spacing_in_points != 0.0f) {
                TextRunDecorationProperties decoration_properties;
                decoration_properties.character_spacing_in_points = source_fragment.character_spacing_in_points;
                probe_run.decoration_properties = decoration_properties;
            }

            probe_paragraph.text_runs.push_back(std::move(probe_run));

            std::vector<NormalizedBlock> probe_blocks;
            NormalizedBlock wrapper_block;
            wrapper_block.block_element = std::move(probe_paragraph);
            probe_blocks.push_back(std::move(wrapper_block));

            std::vector<LayoutDiagnosticRecord> scratch_diagnostic_records;
            const std::vector<MeasuredBlock> measured_probe_blocks = layout_measurer.measure_blocks(
                probe_blocks,
                10000.0f,
                10000.0f,
                scratch_diagnostic_records
            );

            if (measured_probe_blocks.empty() == false) {
                if (const auto* measured_probe_paragraph =
                        std::get_if<MeasuredParagraph>(&measured_probe_blocks.front().block_element)) {
                    if (measured_probe_paragraph->measured_lines.empty() == false) {
                        const MeasuredLine& probe_line = measured_probe_paragraph->measured_lines.front();
                        if (probe_line.text_fragments.size() >= 2) {
                            const MeasuredTextRunFragment& first_word_fragment = probe_line.text_fragments[0];
                            const MeasuredTextRunFragment& second_word_fragment = probe_line.text_fragments[1];
                            const float measured_space_gap_in_points = second_word_fragment.relative_coordinate_x
                                - (first_word_fragment.relative_coordinate_x
                                   + first_word_fragment.measured_width_in_points);
                            if (measured_space_gap_in_points > 0.0f) {
                                return measured_space_gap_in_points;
                            }
                        }
                    }
                }
            }

            return 0.0f;
        }

        // Khai báo trước để hỗ trợ xuất đệ quy bảng lồng bảng
        void emit_placed_blocks_to_output_page(
            const std::vector<PlacedContentBlock>& placed_blocks,
            float container_left_x,
            float container_top_pdf_y,
            ContentBlockOrigin block_origin,
            const DynamicFieldResolutionContext& field_context,
            const LayoutMeasurer& layout_measurer,
            EmitterExecutionContext& execution_context,
            OutputPage& target_output_page
        );

        void emit_paragraph_fragment(
            const PaginatedParagraphFragment& paragraph_fragment,
            float container_left_x,
            float block_top_pdf_y,
            ContentBlockOrigin block_origin,
            const DynamicFieldResolutionContext& field_context,
            const LayoutMeasurer& layout_measurer,
            OutputPage& target_output_page
        ) {
            const float lines_top_pdf_y = block_top_pdf_y - paragraph_fragment.applied_space_before_in_points;
            const float lines_bottom_pdf_y = lines_top_pdf_y - paragraph_fragment.fragment_lines_height_in_points;

            // Lớp 1: Nền đoạn văn (shading_fill) ôm đúng chiều cao mảnh trên trang hiện tại
            if (paragraph_fragment.shading_fill.empty() == false
                && paragraph_fragment.fragment_lines_height_in_points > 0.0f
                && paragraph_fragment.container_width_in_points > 0.0f) {
                append_filled_rectangle(
                    target_output_page,
                    container_left_x,
                    lines_bottom_pdf_y,
                    paragraph_fragment.container_width_in_points,
                    paragraph_fragment.fragment_lines_height_in_points,
                    paragraph_fragment.shading_fill
                );
            }

            // Viền đoạn văn: viền trên chỉ vẽ ở mảnh đầu, viền dưới chỉ vẽ ở mảnh cuối
            if (paragraph_fragment.borders.has_value() == true
                && paragraph_fragment.fragment_lines_height_in_points > 0.0f
                && paragraph_fragment.container_width_in_points > 0.0f) {
                const ParagraphBorders& borders = *paragraph_fragment.borders;
                const float right_edge_x = container_left_x + paragraph_fragment.container_width_in_points;

                if (paragraph_fragment.is_first_fragment == true && borders.top.has_border == true) {
                    append_deduplicated_line(
                        target_output_page,
                        container_left_x,
                        lines_top_pdf_y,
                        right_edge_x,
                        lines_top_pdf_y,
                        borders.top.thickness_in_points
                    );
                }
                if (paragraph_fragment.is_last_fragment == true && borders.bottom.has_border == true) {
                    append_deduplicated_line(
                        target_output_page,
                        container_left_x,
                        lines_bottom_pdf_y,
                        right_edge_x,
                        lines_bottom_pdf_y,
                        borders.bottom.thickness_in_points
                    );
                }
                if (borders.left.has_border == true) {
                    append_deduplicated_line(
                        target_output_page,
                        container_left_x,
                        lines_bottom_pdf_y,
                        container_left_x,
                        lines_top_pdf_y,
                        borders.left.thickness_in_points
                    );
                }
                if (borders.right.has_border == true) {
                    append_deduplicated_line(
                        target_output_page,
                        right_edge_x,
                        lines_bottom_pdf_y,
                        right_edge_x,
                        lines_top_pdf_y,
                        borders.right.thickness_in_points
                    );
                }
            }

            // Lớp 2 & 3: Nền/Highlight gộp liền mạch trên cùng dòng và xuất OutputTextBlock
            struct AdjustedFragmentGeometry {
                std::string resolved_text_content;
                float adjusted_relative_coordinate_x = 0.0f;
                float adjusted_width_in_points = 0.0f;
            };

            auto emit_merged_run_background_rectangles = [&](
                const MeasuredLine& source_line,
                const std::vector<AdjustedFragmentGeometry>& adjusted_fragments,
                float line_alignment_shift_x_in_points,
                float rectangle_bottom_pdf_y,
                float rectangle_height_in_points,
                bool use_highlight_color
            ) {
                const bool is_justified_line =
                    (paragraph_fragment.alignment_type == ParagraphFormat::AlignmentType::Justify)
                    && (source_line.ends_with_hard_line_break == false)
                    && (source_line.is_last_line_of_paragraph == false);

                std::string active_color;
                float group_start_x = 0.0f;
                float group_end_x = 0.0f;
                float previous_font_size = 0.0f;

                auto flush_active_background_group = [&]() {
                    if (active_color.empty() == false && group_end_x > group_start_x) {
                        append_filled_rectangle(
                            target_output_page,
                            group_start_x,
                            rectangle_bottom_pdf_y,
                            group_end_x - group_start_x,
                            rectangle_height_in_points,
                            active_color
                        );
                    }
                    active_color.clear();
                };

                for (std::size_t fragment_index = 0; fragment_index < source_line.text_fragments.size(); ++fragment_index) {
                    const MeasuredTextRunFragment& text_fragment = source_line.text_fragments[fragment_index];
                    const AdjustedFragmentGeometry& adjusted_geometry = adjusted_fragments[fragment_index];

                    std::string target_color;
                    if (use_highlight_color == true) {
                        if (text_fragment.highlight_color.empty() == false
                            && text_fragment.highlight_color != text_fragment.shading_fill) {
                            target_color = text_fragment.highlight_color;
                        }
                    } else {
                        target_color = text_fragment.shading_fill;
                    }

                    const float fragment_left_x = container_left_x
                        + adjusted_geometry.adjusted_relative_coordinate_x
                        + line_alignment_shift_x_in_points;
                    const float fragment_right_x = fragment_left_x + adjusted_geometry.adjusted_width_in_points;

                    if (target_color.empty() == true || text_fragment.is_list_marker_fragment == true) {
                        flush_active_background_group();
                        continue;
                    }

                    const float horizontal_gap = fragment_left_x - group_end_x;
                    const float maximum_contiguous_gap = is_justified_line
                        ? 48.0f
                        : std::max(14.0f, previous_font_size * 1.4f);

                    const bool can_extend_active_group =
                        (active_color == target_color)
                        && (horizontal_gap >= -0.5f)
                        && (horizontal_gap <= maximum_contiguous_gap);

                    if (can_extend_active_group == true) {
                        group_end_x = std::max(group_end_x, fragment_right_x);
                        previous_font_size = std::max(previous_font_size, text_fragment.effective_font_size_in_points);
                    } else {
                        flush_active_background_group();
                        active_color = target_color;
                        group_start_x = fragment_left_x;
                        group_end_x = fragment_right_x;
                        previous_font_size = text_fragment.effective_font_size_in_points;
                    }
                }

                flush_active_background_group();
            };

            struct CachedSpaceWidthEntry {
                std::string font_family;
                float font_size_in_points = 0.0f;
                bool is_bold = false;
                bool is_italic = false;
                float character_spacing_in_points = 0.0f;
                float measured_space_width_in_points = 0.0f;
            };
            std::vector<CachedSpaceWidthEntry> cached_space_width_entries;

            auto resolve_cached_space_width_in_points = [&](const MeasuredTextRunFragment& source_fragment) -> float {
                const std::string resolved_family_name = source_fragment.resolved_font_family.empty()
                    ? source_fragment.original_requested_font_family
                    : source_fragment.resolved_font_family;

                for (const CachedSpaceWidthEntry& cached_entry : cached_space_width_entries) {
                    if (cached_entry.font_family == resolved_family_name
                        && std::abs(cached_entry.font_size_in_points - source_fragment.effective_font_size_in_points) <= 0.01f
                        && cached_entry.is_bold == source_fragment.is_bold
                        && cached_entry.is_italic == source_fragment.is_italic
                        && std::abs(cached_entry.character_spacing_in_points - source_fragment.character_spacing_in_points) <= 0.01f) {
                        return cached_entry.measured_space_width_in_points;
                    }
                }

                const float newly_measured_space_width = measure_space_width_in_points(
                    source_fragment,
                    layout_measurer
                );
                CachedSpaceWidthEntry new_cached_entry;
                new_cached_entry.font_family = resolved_family_name;
                new_cached_entry.font_size_in_points = source_fragment.effective_font_size_in_points;
                new_cached_entry.is_bold = source_fragment.is_bold;
                new_cached_entry.is_italic = source_fragment.is_italic;
                new_cached_entry.character_spacing_in_points = source_fragment.character_spacing_in_points;
                new_cached_entry.measured_space_width_in_points = newly_measured_space_width;
                cached_space_width_entries.push_back(std::move(new_cached_entry));
                return newly_measured_space_width;
            };

            float current_line_top_pdf_y = lines_top_pdf_y;
            for (const MeasuredLine& measured_line : paragraph_fragment.lines) {
                const float line_bottom_pdf_y = current_line_top_pdf_y - measured_line.line_height_in_points;
                const float line_baseline_pdf_y =
                    current_line_top_pdf_y - measured_line.baseline_offset_from_line_top_in_points;

                const float resolved_line_ascent = (measured_line.line_ascent_in_points > 0.0f)
                    ? measured_line.line_ascent_in_points
                    : (measured_line.line_height_in_points * 0.8f);
                const float resolved_line_descent_magnitude = (measured_line.line_descent_in_points < 0.0f)
                    ? -measured_line.line_descent_in_points
                    : (measured_line.line_height_in_points * 0.2f);
                const float line_glyph_box_height_in_points = std::max(
                    0.0f,
                    resolved_line_ascent + resolved_line_descent_magnitude
                );
                const float highlight_bottom_pdf_y = line_baseline_pdf_y - resolved_line_descent_magnitude;

                std::vector<AdjustedFragmentGeometry> adjusted_fragments;
                adjusted_fragments.reserve(measured_line.text_fragments.size());

                float accumulated_width_delta_in_points = 0.0f;
                for (const MeasuredTextRunFragment& text_fragment : measured_line.text_fragments) {
                    AdjustedFragmentGeometry adjusted_geometry;
                    adjusted_geometry.resolved_text_content = (text_fragment.dynamic_field_type != DynamicFieldType::None)
                        ? resolve_dynamic_field_string(
                              text_fragment.dynamic_field_type,
                              field_context,
                              text_fragment.rendered_text_content
                          )
                        : text_fragment.rendered_text_content;

                    adjusted_geometry.adjusted_relative_coordinate_x =
                        text_fragment.relative_coordinate_x + accumulated_width_delta_in_points;

                    if (text_fragment.dynamic_field_type != DynamicFieldType::None
                        && adjusted_geometry.resolved_text_content != text_fragment.rendered_text_content) {
                        const float recomputed_width_in_points = measure_resolved_dynamic_field_width_in_points(
                            text_fragment,
                            adjusted_geometry.resolved_text_content,
                            layout_measurer
                        );
                        adjusted_geometry.adjusted_width_in_points = recomputed_width_in_points;
                        accumulated_width_delta_in_points = accumulated_width_delta_in_points
                            + (recomputed_width_in_points - text_fragment.measured_width_in_points);
                    } else {
                        adjusted_geometry.adjusted_width_in_points = text_fragment.measured_width_in_points;
                    }

                    adjusted_fragments.push_back(std::move(adjusted_geometry));
                }

                float line_alignment_shift_x_in_points = 0.0f;
                if (std::abs(accumulated_width_delta_in_points) > COORDINATE_COMPARISON_EPSILON) {
                    if (paragraph_fragment.alignment_type == ParagraphFormat::AlignmentType::Center) {
                        line_alignment_shift_x_in_points = -0.5f * accumulated_width_delta_in_points;
                    } else if (paragraph_fragment.alignment_type == ParagraphFormat::AlignmentType::Right) {
                        line_alignment_shift_x_in_points = -accumulated_width_delta_in_points;
                    }
                }

                emit_merged_run_background_rectangles(
                    measured_line,
                    adjusted_fragments,
                    line_alignment_shift_x_in_points,
                    highlight_bottom_pdf_y,
                    line_glyph_box_height_in_points,
                    false
                );
                emit_merged_run_background_rectangles(
                    measured_line,
                    adjusted_fragments,
                    line_alignment_shift_x_in_points,
                    highlight_bottom_pdf_y,
                    line_glyph_box_height_in_points,
                    true
                );

                const bool is_justified_line =
                    (paragraph_fragment.alignment_type == ParagraphFormat::AlignmentType::Justify)
                    && (measured_line.ends_with_hard_line_break == false)
                    && (measured_line.is_last_line_of_paragraph == false);

                bool has_pending_merged_block = false;
                OutputTextBlock pending_merged_text_block;
                MeasuredTextRunFragment pending_last_source_fragment;

                auto flush_pending_merged_text_block = [&]() {
                    if (has_pending_merged_block == true) {
                        target_output_page.text_blocks.push_back(std::move(pending_merged_text_block));
                        has_pending_merged_block = false;
                    }
                };

                for (std::size_t fragment_index = 0; fragment_index < measured_line.text_fragments.size(); ++fragment_index) {
                    const MeasuredTextRunFragment& text_fragment = measured_line.text_fragments[fragment_index];
                    const AdjustedFragmentGeometry& adjusted_geometry = adjusted_fragments[fragment_index];
                    const float fragment_left_x = container_left_x
                        + adjusted_geometry.adjusted_relative_coordinate_x
                        + line_alignment_shift_x_in_points;

                    if (text_fragment.extension_attributes.get_boolean_or("is_omml_math", false)) {
                        flush_pending_merged_text_block();
                        const float formula_baseline_pdf_y =
                            line_baseline_pdf_y + text_fragment.baseline_offset_y_in_points;
                        MathLayoutEngine::emit_rendered_math_primitives(
                            text_fragment,
                            fragment_left_x,
                            formula_baseline_pdf_y,
                            block_origin,
                            target_output_page
                        );
                        continue;
                    }

                    OutputTextBlock current_output_text;
                    current_output_text.text_content = adjusted_geometry.resolved_text_content;
                    current_output_text.font_family = text_fragment.resolved_font_family.empty()
                        ? text_fragment.original_requested_font_family
                        : text_fragment.resolved_font_family;
                    current_output_text.font_size = text_fragment.effective_font_size_in_points;
                    current_output_text.is_bold = text_fragment.is_bold;
                    current_output_text.is_italic = text_fragment.is_italic;
                    current_output_text.is_underline =
                        text_fragment.is_underline || (text_fragment.underline_style != UnderlineStyle::None);
                    current_output_text.text_color = text_fragment.text_color;
                    current_output_text.is_strikethrough = text_fragment.is_strikethrough;
                    current_output_text.character_spacing_in_points = text_fragment.character_spacing_in_points;
                    current_output_text.coordinate_x = fragment_left_x;
                    current_output_text.coordinate_y = line_baseline_pdf_y + text_fragment.baseline_offset_y_in_points;
                    current_output_text.layout_width_in_points = adjusted_geometry.adjusted_width_in_points;
                    current_output_text.layout_height_in_points = line_glyph_box_height_in_points;
                    current_output_text.font_file_path = text_fragment.font_file_path;
                    current_output_text.block_origin = block_origin;
                    current_output_text.is_layout_valid = text_fragment.is_layout_valid;
                    current_output_text.diagnostic_error_message = text_fragment.diagnostic_error_message;

                    if (is_justified_line == false
                        && has_pending_merged_block == true
                        && pending_merged_text_block.is_layout_valid == true
                        && current_output_text.is_layout_valid == true
                        && pending_last_source_fragment.is_list_marker_fragment == false
                        && text_fragment.is_list_marker_fragment == false
                        && pending_last_source_fragment.extension_attributes.get_boolean_or("is_tab_leader_fragment", false) == false
                        && text_fragment.extension_attributes.get_boolean_or("is_tab_leader_fragment", false) == false
                        && pending_last_source_fragment.dynamic_field_type == DynamicFieldType::None
                        && text_fragment.dynamic_field_type == DynamicFieldType::None
                        && pending_merged_text_block.font_file_path == current_output_text.font_file_path
                        && pending_merged_text_block.font_family == current_output_text.font_family
                        && std::abs(pending_merged_text_block.font_size - current_output_text.font_size) <= 0.01f
                        && pending_merged_text_block.is_bold == current_output_text.is_bold
                        && pending_merged_text_block.is_italic == current_output_text.is_italic
                        && pending_merged_text_block.is_underline == current_output_text.is_underline
                        && pending_merged_text_block.is_strikethrough == current_output_text.is_strikethrough
                        && pending_merged_text_block.text_color == current_output_text.text_color
                        && std::abs(pending_merged_text_block.character_spacing_in_points - current_output_text.character_spacing_in_points) <= 0.01f
                        && std::abs(pending_last_source_fragment.baseline_offset_y_in_points - text_fragment.baseline_offset_y_in_points) <= 0.01f) {
                        const float pending_right_x =
                            pending_merged_text_block.coordinate_x + pending_merged_text_block.layout_width_in_points;
                        const float horizontal_gap = current_output_text.coordinate_x - pending_right_x;

                        if (std::abs(horizontal_gap) <= 0.25f) {
                            pending_merged_text_block.text_content += current_output_text.text_content;
                            pending_merged_text_block.layout_width_in_points =
                                (current_output_text.coordinate_x + current_output_text.layout_width_in_points)
                                - pending_merged_text_block.coordinate_x;
                            pending_last_source_fragment = text_fragment;
                            continue;
                        }

                        if (horizontal_gap > 0.25f) {
                            const float measured_space_width = resolve_cached_space_width_in_points(
                                pending_last_source_fragment
                            );
                            const float expected_space_width = (measured_space_width > 0.0f)
                                ? measured_space_width
                                : (pending_merged_text_block.font_size * 0.26f);
                            const float space_width_tolerance = std::max(0.5f, expected_space_width * 0.25f);

                            if (std::abs(horizontal_gap - expected_space_width) <= space_width_tolerance) {
                                pending_merged_text_block.text_content += " ";
                                pending_merged_text_block.text_content += current_output_text.text_content;
                                pending_merged_text_block.layout_width_in_points =
                                    (current_output_text.coordinate_x + current_output_text.layout_width_in_points)
                                    - pending_merged_text_block.coordinate_x;
                                pending_last_source_fragment = text_fragment;
                                continue;
                            }
                        }
                    }

                    if (is_justified_line == true
                        && has_pending_merged_block == true
                        && pending_merged_text_block.is_layout_valid == true
                        && current_output_text.is_layout_valid == true
                        && pending_last_source_fragment.is_list_marker_fragment == false
                        && text_fragment.is_list_marker_fragment == false
                        && pending_last_source_fragment.extension_attributes.get_boolean_or("is_tab_leader_fragment", false) == false
                        && text_fragment.extension_attributes.get_boolean_or("is_tab_leader_fragment", false) == false
                        && std::abs(pending_last_source_fragment.baseline_offset_y_in_points - text_fragment.baseline_offset_y_in_points) <= 0.01f) {
                        const float gap_start_x =
                            pending_merged_text_block.coordinate_x + pending_merged_text_block.layout_width_in_points;
                        const float gap_end_x = current_output_text.coordinate_x;
                        const float gap_width = gap_end_x - gap_start_x;
                        if (gap_width > 0.1f && gap_width <= 48.0f) {
                            const float line_stroke_thickness =
                                std::max(0.5f, 0.06f * pending_merged_text_block.font_size);
                            if (pending_merged_text_block.is_underline == true && current_output_text.is_underline == true) {
                                const float underline_pdf_y = current_output_text.coordinate_y
                                    - (0.12f * pending_merged_text_block.font_size);
                                append_deduplicated_line(
                                    target_output_page,
                                    gap_start_x,
                                    underline_pdf_y,
                                    gap_end_x,
                                    underline_pdf_y,
                                    line_stroke_thickness
                                );
                            }
                            if (pending_merged_text_block.is_strikethrough == true && current_output_text.is_strikethrough == true) {
                                const float strikethrough_pdf_y = current_output_text.coordinate_y
                                    + (0.30f * pending_merged_text_block.font_size);
                                append_deduplicated_line(
                                    target_output_page,
                                    gap_start_x,
                                    strikethrough_pdf_y,
                                    gap_end_x,
                                    strikethrough_pdf_y,
                                    line_stroke_thickness
                                );
                            }
                        }
                    }

                    flush_pending_merged_text_block();
                    pending_merged_text_block = std::move(current_output_text);
                    pending_last_source_fragment = text_fragment;
                    has_pending_merged_block = true;
                }

                flush_pending_merged_text_block();
                current_line_top_pdf_y = line_bottom_pdf_y;
            }
        }

        void emit_inline_image_block(
            const PaginatedImageBlock& image_block,
            float container_left_x,
            float block_top_pdf_y,
            OutputPage& target_output_page
        ) {
            const float image_top_pdf_y = block_top_pdf_y - image_block.applied_space_before_in_points;
            const float image_bottom_pdf_y = image_top_pdf_y - image_block.measured_height_in_points;

            OutputImage output_image;
            output_image.image_file_path = image_block.image_file_path;
            output_image.coordinate_x = container_left_x + image_block.relative_coordinate_x;
            output_image.coordinate_y = image_bottom_pdf_y;
            output_image.width_in_points = image_block.measured_width_in_points;
            output_image.height_in_points = image_block.measured_height_in_points;
            output_image.rotation_degrees = image_block.rotation_degrees;
            output_image.is_floating = false;
            output_image.is_layout_valid = image_block.is_layout_valid;
            output_image.diagnostic_error_message = image_block.diagnostic_error_message;
            target_output_page.image_blocks.push_back(std::move(output_image));
        }

        void emit_floating_image(
            const PaginatedFloatingImage& floating_image,
            float container_left_x,
            float container_top_pdf_y,
            OutputPage& target_output_page
        ) {
            const float image_left_x = container_left_x
                + floating_image.relative_coordinate_x
                + floating_image.floating_properties.offset_x_in_points;
            const float image_top_pdf_y = container_top_pdf_y
                - floating_image.anchor_offset_from_content_top_in_points
                - floating_image.floating_properties.offset_y_in_points;
            const float image_bottom_pdf_y = image_top_pdf_y - floating_image.measured_height_in_points;

            OutputImage output_image;
            output_image.image_file_path = floating_image.image_file_path;
            output_image.coordinate_x = image_left_x;
            output_image.coordinate_y = image_bottom_pdf_y;
            output_image.width_in_points = floating_image.measured_width_in_points;
            output_image.height_in_points = floating_image.measured_height_in_points;
            output_image.rotation_degrees = floating_image.rotation_degrees;
            output_image.is_floating = true;
            output_image.is_layout_valid = floating_image.is_layout_valid;
            output_image.diagnostic_error_message = floating_image.diagnostic_error_message;
            target_output_page.image_blocks.push_back(std::move(output_image));
        }

        void emit_table_fragment(
            const PaginatedTableFragment& table_fragment,
            float container_left_x,
            float block_top_pdf_y,
            ContentBlockOrigin block_origin,
            const DynamicFieldResolutionContext& field_context,
            const LayoutMeasurer& layout_measurer,
            EmitterExecutionContext& execution_context,
            OutputPage& target_output_page
        ) {
            const std::size_t row_count = table_fragment.row_fragments.size();
            if (row_count == 0) {
                return;
            }

            const float table_left_x = container_left_x + table_fragment.relative_coordinate_x;
            const float rows_top_pdf_y = block_top_pdf_y - table_fragment.applied_space_before_in_points;

            // Tinh truoc toa do dinh PDF cua tung hang va so cot luoi lon nhat tren trang hien tai
            std::vector<float> row_top_pdf_y_positions(row_count, 0.0f);
            float running_row_top_pdf_y = rows_top_pdf_y;
            std::size_t maximum_grid_column_count = 0;

            for (std::size_t row_index = 0; row_index < row_count; ++row_index) {
                row_top_pdf_y_positions[row_index] = running_row_top_pdf_y;
                const PaginatedTableRowFragment& current_row = table_fragment.row_fragments[row_index];
                running_row_top_pdf_y = running_row_top_pdf_y - current_row.resolved_row_fragment_height_in_points;

                for (const PaginatedTableCellFragment& cell_fragment : current_row.cell_fragments) {
                    const std::size_t exclusive_end_column =
                        cell_fragment.grid_column_start_index + static_cast<std::size_t>(std::max(1, cell_fragment.column_span));
                    if (exclusive_end_column > maximum_grid_column_count) {
                        maximum_grid_column_count = exclusive_end_column;
                    }
                }
            }

            std::vector<std::vector<bool>> cell_slot_covered_by_upper_span(
                row_count,
                std::vector<bool>(maximum_grid_column_count, false)
            );

            auto mark_cell_grid_slots_covered = [&](
                std::size_t start_row_index,
                std::size_t spanned_row_count,
                std::size_t start_column_index,
                std::size_t spanned_column_count
            ) {
                for (std::size_t row_offset = 0; row_offset < spanned_row_count && (start_row_index + row_offset) < row_count; ++row_offset) {
                    for (std::size_t column_offset = 0;
                         column_offset < spanned_column_count && (start_column_index + column_offset) < maximum_grid_column_count;
                         ++column_offset) {
                        cell_slot_covered_by_upper_span[start_row_index + row_offset][start_column_index + column_offset] = true;
                    }
                }
            };

            // Luot 1: Xuat nen o bang va vien o bang (bo qua o noi tiep row_span == 0 da duoc phu boi o goc tren cung trang)
            for (std::size_t row_index = 0; row_index < row_count; ++row_index) {
                const PaginatedTableRowFragment& row_fragment = table_fragment.row_fragments[row_index];
                const float cell_top_pdf_y = row_top_pdf_y_positions[row_index];

                for (const PaginatedTableCellFragment& cell_fragment : row_fragment.cell_fragments) {
                    const std::size_t column_span_count = static_cast<std::size_t>(std::max(1, cell_fragment.column_span));
                    std::size_t spanned_rows_covered = 0;
                    float cell_visual_height = 0.0f;

                    if (cell_fragment.row_span == 0) {
                        if (cell_fragment.grid_column_start_index < maximum_grid_column_count
                            && cell_slot_covered_by_upper_span[row_index][cell_fragment.grid_column_start_index] == true) {
                            continue;
                        }

                        // O noi tiep mo coi o dau trang moi sau khi cum row_span bi ep tach qua trang:
                        // gom cac hang noi tiep lien ke cung cot thanh mot khung khong bi hong vien
                        for (std::size_t continuation_row_index = row_index;
                             continuation_row_index < row_count;
                             ++continuation_row_index) {
                            const PaginatedTableRowFragment& candidate_row = table_fragment.row_fragments[continuation_row_index];
                            if (continuation_row_index > row_index
                                && candidate_row.is_repeated_header_row != row_fragment.is_repeated_header_row) {
                                break;
                            }

                            bool found_matching_continuation_cell = false;
                            for (const PaginatedTableCellFragment& candidate_cell : candidate_row.cell_fragments) {
                                if (candidate_cell.grid_column_start_index == cell_fragment.grid_column_start_index
                                    && candidate_cell.row_span == 0) {
                                    found_matching_continuation_cell = true;
                                    break;
                                }
                            }
                            if (found_matching_continuation_cell == false) {
                                break;
                            }

                            cell_visual_height = cell_visual_height + candidate_row.resolved_row_fragment_height_in_points;
                            spanned_rows_covered = spanned_rows_covered + 1;
                        }

                        if (spanned_rows_covered == 0) {
                            spanned_rows_covered = 1;
                            cell_visual_height = row_fragment.resolved_row_fragment_height_in_points;
                        }
                        mark_cell_grid_slots_covered(
                            row_index,
                            spanned_rows_covered,
                            cell_fragment.grid_column_start_index,
                            column_span_count
                        );
                    } else {
                        const std::size_t requested_span = static_cast<std::size_t>(std::max(1, cell_fragment.row_span));
                        for (std::size_t span_offset = 0;
                             span_offset < requested_span && (row_index + span_offset) < row_count;
                             ++span_offset) {
                            const PaginatedTableRowFragment& spanned_row =
                                table_fragment.row_fragments[row_index + span_offset];
                            if (span_offset > 0
                                && spanned_row.is_repeated_header_row != row_fragment.is_repeated_header_row) {
                                break;
                            }
                            cell_visual_height = cell_visual_height + spanned_row.resolved_row_fragment_height_in_points;
                            spanned_rows_covered = spanned_rows_covered + 1;
                        }

                        if (spanned_rows_covered == 0) {
                            spanned_rows_covered = 1;
                            cell_visual_height = row_fragment.resolved_row_fragment_height_in_points;
                        }
                        mark_cell_grid_slots_covered(
                            row_index,
                            spanned_rows_covered,
                            cell_fragment.grid_column_start_index,
                            column_span_count
                        );
                    }

                    const float cell_left_x = table_left_x + cell_fragment.relative_coordinate_x;
                    const float cell_right_x = cell_left_x + cell_fragment.resolved_width_in_points;
                    const float cell_bottom_pdf_y = cell_top_pdf_y - cell_visual_height;

                    if (cell_fragment.shading_fill.empty() == false) {
                        append_filled_rectangle(
                            target_output_page,
                            cell_left_x,
                            cell_bottom_pdf_y,
                            cell_fragment.resolved_width_in_points,
                            cell_visual_height,
                            cell_fragment.shading_fill
                        );
                    }

                    const float top_thickness = resolve_effective_cell_border_thickness(
                        cell_fragment.borders.top,
                        table_fragment.borders.top,
                        table_fragment.has_border_lines,
                        table_fragment.border_line_thickness
                    );
                    const float bottom_thickness = resolve_effective_cell_border_thickness(
                        cell_fragment.borders.bottom,
                        table_fragment.borders.bottom,
                        table_fragment.has_border_lines,
                        table_fragment.border_line_thickness
                    );
                    const float left_thickness = resolve_effective_cell_border_thickness(
                        cell_fragment.borders.left,
                        table_fragment.borders.left,
                        table_fragment.has_border_lines,
                        table_fragment.border_line_thickness
                    );
                    const float right_thickness = resolve_effective_cell_border_thickness(
                        cell_fragment.borders.right,
                        table_fragment.borders.right,
                        table_fragment.has_border_lines,
                        table_fragment.border_line_thickness
                    );

                    append_deduplicated_line(
                        target_output_page,
                        cell_left_x,
                        cell_top_pdf_y,
                        cell_right_x,
                        cell_top_pdf_y,
                        top_thickness
                    );
                    append_deduplicated_line(
                        target_output_page,
                        cell_left_x,
                        cell_bottom_pdf_y,
                        cell_right_x,
                        cell_bottom_pdf_y,
                        bottom_thickness
                    );
                    append_deduplicated_line(
                        target_output_page,
                        cell_left_x,
                        cell_bottom_pdf_y,
                        cell_left_x,
                        cell_top_pdf_y,
                        left_thickness
                    );
                    append_deduplicated_line(
                        target_output_page,
                        cell_right_x,
                        cell_bottom_pdf_y,
                        cell_right_x,
                        cell_top_pdf_y,
                        right_thickness
                    );
                }
            }

            // Emit cell contents only after all cell backgrounds have been drawn.
            for (std::size_t row_index = 0; row_index < row_count; ++row_index) {
                const PaginatedTableRowFragment& row_fragment = table_fragment.row_fragments[row_index];
                const float cell_top_pdf_y = row_top_pdf_y_positions[row_index];

                for (const PaginatedTableCellFragment& cell_fragment : row_fragment.cell_fragments) {
                    if (cell_fragment.row_span == 0) {
                        continue;
                    }

                    const float cell_left_x = table_left_x + cell_fragment.relative_coordinate_x;
                    const float cell_right_x = cell_left_x + cell_fragment.resolved_width_in_points;
                    const float cell_content_left_x =
                        cell_left_x + cell_fragment.applied_padding_left_in_points;
                    const float cell_content_top_pdf_y = cell_top_pdf_y
                        - cell_fragment.applied_padding_top_in_points
                        - cell_fragment.content_vertical_offset_y_in_points;

                    const std::size_t text_blocks_start_index = target_output_page.text_blocks.size();
                    const std::size_t line_blocks_start_index = target_output_page.line_blocks.size();

                    emit_placed_blocks_to_output_page(
                        cell_fragment.placed_blocks,
                        cell_content_left_x,
                        cell_content_top_pdf_y,
                        block_origin,
                        field_context,
                        layout_measurer,
                        execution_context,
                        target_output_page
                    );

                    float maximum_emitted_right_x = cell_right_x;
                    for (std::size_t index = text_blocks_start_index;
                         index < target_output_page.text_blocks.size();
                         ++index) {
                        const OutputTextBlock& emitted_text = target_output_page.text_blocks[index];
                        maximum_emitted_right_x = std::max(
                            maximum_emitted_right_x,
                            emitted_text.coordinate_x + emitted_text.layout_width_in_points
                        );
                    }
                    for (std::size_t index = line_blocks_start_index;
                         index < target_output_page.line_blocks.size();
                         ++index) {
                        const OutputLine& emitted_line = target_output_page.line_blocks[index];
                        maximum_emitted_right_x = std::max(
                            maximum_emitted_right_x,
                            std::max(emitted_line.start_coordinate_x, emitted_line.end_coordinate_x)
                        );
                    }

                    if (maximum_emitted_right_x > cell_right_x + COORDINATE_COMPARISON_EPSILON) {
                        execution_context.record_diagnostic(
                            DiagnosticSeverityLevel::Warning,
                            "LayoutEmitter",
                            "Table cell content overflowed right cell boundary (" +
                            std::to_string(maximum_emitted_right_x) + " pt > " +
                            std::to_string(cell_right_x) + " pt) at row " +
                            std::to_string(row_fragment.original_row_index) + ", column " +
                            std::to_string(cell_fragment.grid_column_start_index) + ".",
                            maximum_emitted_right_x,
                            cell_top_pdf_y
                        );
                    }
                }
            }
        }

        void emit_placed_blocks_to_output_page(
            const std::vector<PlacedContentBlock>& placed_blocks,
            float container_left_x,
            float container_top_pdf_y,
            ContentBlockOrigin block_origin,
            const DynamicFieldResolutionContext& field_context,
            const LayoutMeasurer& layout_measurer,
            EmitterExecutionContext& execution_context,
            OutputPage& target_output_page
        ) {
            for (const PlacedContentBlock& placed_block : placed_blocks) {
                const float block_top_pdf_y = container_top_pdf_y - placed_block.offset_from_container_top_in_points;

                if (const auto* paragraph_fragment = std::get_if<PaginatedParagraphFragment>(&placed_block.block_fragment)) {
                    emit_paragraph_fragment(
                        *paragraph_fragment,
                        container_left_x,
                        block_top_pdf_y,
                        block_origin,
                        field_context,
                        layout_measurer,
                        target_output_page
                    );
                } else if (const auto* image_block = std::get_if<PaginatedImageBlock>(&placed_block.block_fragment)) {
                    emit_inline_image_block(
                        *image_block,
                        container_left_x,
                        block_top_pdf_y,
                        target_output_page
                    );
                } else if (const auto* table_fragment = std::get_if<PaginatedTableFragment>(&placed_block.block_fragment)) {
                    emit_table_fragment(
                        *table_fragment,
                        container_left_x,
                        block_top_pdf_y,
                        block_origin,
                        field_context,
                        layout_measurer,
                        execution_context,
                        target_output_page
                    );
                }
            }
        }

        float compute_floating_box_left_x(
            const PaginatedFloatingTextBoxParagraph& floating_paragraph,
            const PaginatedPage& paginated_page,
            float content_left_x
        ) {
            float reference_left_x = content_left_x;
            float reference_right_x = content_left_x + paginated_page.content_area_width_in_points;
            const std::string& horizontal_origin = floating_paragraph.relative_from_horizontal;

            if (horizontal_origin == "page") {
                reference_left_x = 0.0f;
                reference_right_x = paginated_page.page_setup.page_width_in_points;
            } else if (horizontal_origin == "leftMargin") {
                reference_left_x = 0.0f;
                reference_right_x = paginated_page.page_setup.margin_left_in_points;
            } else if (horizontal_origin == "rightMargin") {
                reference_left_x =
                    paginated_page.page_setup.page_width_in_points
                    - paginated_page.page_setup.margin_right_in_points;
                reference_right_x = paginated_page.page_setup.page_width_in_points;
            } else if (horizontal_origin == "insideMargin") {
                if (paginated_page.is_even_page) {
                    reference_left_x =
                        paginated_page.page_setup.page_width_in_points
                        - paginated_page.page_setup.margin_right_in_points;
                    reference_right_x = paginated_page.page_setup.page_width_in_points;
                } else {
                    reference_left_x = 0.0f;
                    reference_right_x = paginated_page.page_setup.margin_left_in_points;
                }
            } else if (horizontal_origin == "outsideMargin") {
                if (paginated_page.is_even_page) {
                    reference_left_x = 0.0f;
                    reference_right_x = paginated_page.page_setup.margin_left_in_points;
                } else {
                    reference_left_x =
                        paginated_page.page_setup.page_width_in_points
                        - paginated_page.page_setup.margin_right_in_points;
                    reference_right_x = paginated_page.page_setup.page_width_in_points;
                }
            }

            const std::string& alignment = floating_paragraph.align_horizontal;
            if (alignment.empty() == false) {
                if (alignment == "left") {
                    return reference_left_x;
                }
                if (alignment == "center") {
                    return reference_left_x
                        + ((reference_right_x - reference_left_x) - floating_paragraph.box_width_in_points) * 0.5f;
                }
                if (alignment == "right") {
                    return reference_right_x - floating_paragraph.box_width_in_points;
                }
                if (alignment == "inside") {
                    return paginated_page.is_even_page
                        ? (reference_right_x - floating_paragraph.box_width_in_points)
                        : reference_left_x;
                }
                if (alignment == "outside") {
                    return paginated_page.is_even_page
                        ? reference_left_x
                        : (reference_right_x - floating_paragraph.box_width_in_points);
                }
            }

            return reference_left_x + floating_paragraph.offset_x_in_points;
        }

        float compute_floating_box_top_pdf_y(
            const PaginatedFloatingTextBoxParagraph& floating_paragraph,
            const PaginatedPage& paginated_page,
            float content_top_pdf_y
        ) {
            float reference_top_pdf_y = content_top_pdf_y - floating_paragraph.anchor_offset_from_content_top_in_points;
            float reference_bottom_pdf_y = paginated_page.page_setup.margin_bottom_in_points;
            const std::string& vertical_origin = floating_paragraph.relative_from_vertical;

            if (vertical_origin == "page") {
                reference_top_pdf_y = paginated_page.page_setup.page_height_in_points;
                reference_bottom_pdf_y = 0.0f;
            } else if (vertical_origin == "margin") {
                reference_top_pdf_y = content_top_pdf_y;
                reference_bottom_pdf_y = paginated_page.page_setup.margin_bottom_in_points;
            } else if (vertical_origin == "topMargin") {
                reference_top_pdf_y = paginated_page.page_setup.page_height_in_points;
                reference_bottom_pdf_y = content_top_pdf_y;
            } else if (vertical_origin == "bottomMargin") {
                reference_top_pdf_y = paginated_page.page_setup.margin_bottom_in_points;
                reference_bottom_pdf_y = 0.0f;
            } else if (vertical_origin == "insideMargin" || vertical_origin == "outsideMargin") {
                reference_top_pdf_y = paginated_page.page_setup.page_height_in_points;
                reference_bottom_pdf_y = 0.0f;
            }

            const std::string& alignment = floating_paragraph.align_vertical;
            if (alignment.empty() == false) {
                if (alignment == "top") {
                    return reference_top_pdf_y;
                }
                if (alignment == "center") {
                    return reference_top_pdf_y
                        - ((reference_top_pdf_y - reference_bottom_pdf_y) - floating_paragraph.box_height_in_points) * 0.5f;
                }
                if (alignment == "bottom") {
                    return reference_bottom_pdf_y + floating_paragraph.box_height_in_points;
                }
            }

            return reference_top_pdf_y - floating_paragraph.offset_y_in_points;
        }

    } // namespace

    LayoutEmitter::LayoutEmitter(const LayoutMeasurer& layout_measurer)
        : layout_measurer_reference(layout_measurer) {
    }

    DocumentDataOutput LayoutEmitter::emit_paginated_document(
        const PaginatedDocument& paginated_document
    ) const {
        DocumentDataOutput output;
        output.diagnostic_records = paginated_document.diagnostic_records;

        EmitterExecutionContext execution_context{ output, 1 };

        if (paginated_document.has_critical_errors == true) {
            execution_context.record_diagnostic(
                DiagnosticSeverityLevel::Warning,
                "LayoutEmitter",
                "Skipping PDF-coordinate emission because an earlier phase reported a critical document error."
            );
            return output;
        }

        output.output_pages.reserve(paginated_document.pages.size());

        for (const PaginatedPage& paginated_page : paginated_document.pages) {
            execution_context.current_page_number = paginated_page.global_page_number;

            OutputPage output_page;
            output_page.page_width_in_points = paginated_page.page_setup.page_width_in_points;
            output_page.page_height_in_points = paginated_page.page_setup.page_height_in_points;

            const DynamicFieldResolutionContext field_context{
                paginated_page.global_page_number,
                paginated_document.total_page_count,
                paginated_page.total_pages_within_section
            };

            const float content_left_x = paginated_page.page_setup.margin_left_in_points;
            const float content_top_pdf_y =
                paginated_page.page_setup.page_height_in_points - paginated_page.page_setup.margin_top_in_points;

            // 1. Kết xuất nội dung thân bài
            emit_placed_blocks_to_output_page(
                paginated_page.placed_blocks,
                content_left_x,
                content_top_pdf_y,
                ContentBlockOrigin::DocumentBody,
                field_context,
                layout_measurer_reference,
                execution_context,
                output_page
            );

            emit_page_borders_to_output_page(paginated_page, output_page);

            for (const PaginatedFloatingImage& floating_image : paginated_page.floating_images) {
                emit_floating_image(
                    floating_image,
                    content_left_x,
                    content_top_pdf_y,
                    output_page
                );
            }

            std::unordered_map<int, float> accumulated_height_by_textbox_group;
            for (const PaginatedFloatingTextBoxParagraph& floating_paragraph : paginated_page.floating_paragraphs) {
                const float box_left_x = compute_floating_box_left_x(
                    floating_paragraph,
                    paginated_page,
                    content_left_x
                );
                const float box_top_pdf_y = compute_floating_box_top_pdf_y(
                    floating_paragraph,
                    paginated_page,
                    content_top_pdf_y
                );

                const float text_container_left_x = box_left_x + floating_paragraph.inset_left_in_points;
                const float paragraph_top_pdf_y =
                    box_top_pdf_y
                    - floating_paragraph.inset_top_in_points
                    - accumulated_height_by_textbox_group[floating_paragraph.textbox_group_id];

                emit_paragraph_fragment(
                    floating_paragraph.paragraph_fragment,
                    text_container_left_x,
                    paragraph_top_pdf_y,
                    ContentBlockOrigin::DocumentBody,
                    field_context,
                    layout_measurer_reference,
                    output_page
                );

                accumulated_height_by_textbox_group[floating_paragraph.textbox_group_id] +=
                    floating_paragraph.paragraph_fragment.applied_space_before_in_points
                    + floating_paragraph.paragraph_fragment.fragment_lines_height_in_points
                    + floating_paragraph.paragraph_fragment.applied_space_after_in_points;
            }

            // 2. Chọn khe, điền số trang, đo lại và kết xuất dải Đầu trang (HeaderBand)
            const bool different_first_page = is_different_first_page_enabled(paginated_page);
            const NormalizedHeaderFooterBand* selected_header = select_header_band_for_page(
                paginated_page.section_header_footer_slots,
                paginated_page.is_first_page_of_section,
                paginated_page.is_even_page,
                different_first_page
            );
            if (selected_header != nullptr && selected_header->content_blocks.empty() == false) {
                std::vector<NormalizedBlock> header_blocks_copy = selected_header->content_blocks;
                substitute_dynamic_fields_in_normalized_blocks(header_blocks_copy, field_context);

                const float maximum_header_height = std::max(
                    0.0f,
                    paginated_page.page_setup.page_height_in_points
                        - paginated_page.page_setup.header_distance_in_points
                );
                const std::vector<MeasuredBlock> measured_header_blocks = layout_measurer_reference.measure_blocks(
                    header_blocks_copy,
                    paginated_page.content_area_width_in_points,
                    maximum_header_height,
                    output.diagnostic_records
                );

                std::vector<PaginatedFloatingImage> header_floating_images;
                float total_header_height = 0.0f;
                const std::vector<PlacedContentBlock> placed_header_blocks = convert_band_measured_blocks_to_placed_blocks(
                    measured_header_blocks,
                    header_floating_images,
                    total_header_height
                );

                const float header_top_pdf_y =
                    paginated_page.page_setup.page_height_in_points - paginated_page.page_setup.header_distance_in_points;

                if (header_top_pdf_y - total_header_height < content_top_pdf_y - COORDINATE_COMPARISON_EPSILON) {
                    execution_context.record_diagnostic(
                        DiagnosticSeverityLevel::Warning,
                        "LayoutEmitter",
                        "Noi dung dai Header cao hon vung le tren, co nguy co cham vao than trang.",
                        content_left_x,
                        header_top_pdf_y - total_header_height
                    );
                }

                emit_placed_blocks_to_output_page(
                    placed_header_blocks,
                    content_left_x,
                    header_top_pdf_y,
                    ContentBlockOrigin::HeaderBand,
                    field_context,
                    layout_measurer_reference,
                    execution_context,
                    output_page
                );

                for (const PaginatedFloatingImage& header_floating : header_floating_images) {
                    emit_floating_image(header_floating, content_left_x, header_top_pdf_y, output_page);
                }
            }

            // 3. Chọn khe, điền số trang, đo lại và kết xuất dải Chân trang (FooterBand)
            const NormalizedHeaderFooterBand* selected_footer = select_footer_band_for_page(
                paginated_page.section_header_footer_slots,
                paginated_page.is_first_page_of_section,
                paginated_page.is_even_page,
                different_first_page
            );
            if (selected_footer != nullptr && selected_footer->content_blocks.empty() == false) {
                std::vector<NormalizedBlock> footer_blocks_copy = selected_footer->content_blocks;
                substitute_dynamic_fields_in_normalized_blocks(footer_blocks_copy, field_context);

                const float maximum_footer_height = std::max(
                    0.0f,
                    paginated_page.page_setup.page_height_in_points
                        - paginated_page.page_setup.footer_distance_in_points
                );
                const std::vector<MeasuredBlock> measured_footer_blocks = layout_measurer_reference.measure_blocks(
                    footer_blocks_copy,
                    paginated_page.content_area_width_in_points,
                    maximum_footer_height,
                    output.diagnostic_records
                );

                std::vector<PaginatedFloatingImage> footer_floating_images;
                float total_footer_height = 0.0f;
                const std::vector<PlacedContentBlock> placed_footer_blocks = convert_band_measured_blocks_to_placed_blocks(
                    measured_footer_blocks,
                    footer_floating_images,
                    total_footer_height
                );

                // Theo chuẩn OpenXML: footer_distance tính từ mép đáy trang đến cạnh đáy của dải Footer
                const float footer_top_pdf_y =
                    paginated_page.page_setup.footer_distance_in_points + total_footer_height;

                if (footer_top_pdf_y > paginated_page.page_setup.margin_bottom_in_points + COORDINATE_COMPARISON_EPSILON) {
                    execution_context.record_diagnostic(
                        DiagnosticSeverityLevel::Warning,
                        "LayoutEmitter",
                        "Noi dung dai Footer cao hon vung le duoi, co nguy co cham vao than trang.",
                        content_left_x,
                        footer_top_pdf_y
                    );
                }

                emit_placed_blocks_to_output_page(
                    placed_footer_blocks,
                    content_left_x,
                    footer_top_pdf_y,
                    ContentBlockOrigin::FooterBand,
                    field_context,
                    layout_measurer_reference,
                    execution_context,
                    output_page
                );

                for (const PaginatedFloatingImage& footer_floating : footer_floating_images) {
                    emit_floating_image(footer_floating, content_left_x, footer_top_pdf_y, output_page);
                }
            }

            output.output_pages.push_back(std::move(output_page));
        }

        std::ostringstream metric_stream;
        metric_stream << "EmittedPages: " << output.output_pages.size()
                      << " | TotalDiagnostics: " << output.diagnostic_records.size();
        LayoutLogger::get_global_logger_instance().log_metric_entry("METRIC_EMITTER", metric_stream.str());

        return output;
    }

} // namespace CoreLogic