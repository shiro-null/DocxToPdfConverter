#include "core/d2p/LayoutMeasurer.h"

#include <algorithm>
#include <cstddef>
#include <vector>

namespace CoreLogic {
namespace {

    float compute_measured_blocks_total_height(const std::vector<MeasuredBlock>& blocks) {
        float total_height = 0.0f;
        for (const MeasuredBlock& block : blocks) {
            if (const auto* paragraph_pointer = std::get_if<MeasuredParagraph>(&block.block_element)) {
                total_height += paragraph_pointer->total_height_including_spacing_in_points;
            } else if (const auto* image_pointer = std::get_if<MeasuredImage>(&block.block_element)) {
                total_height += image_pointer->total_flow_height_in_points;
            } else if (const auto* table_pointer = std::get_if<MeasuredTable>(&block.block_element)) {
                total_height += table_pointer->space_before_in_points +
                                table_pointer->total_table_height_in_points +
                                table_pointer->space_after_in_points;
            }
        }
        return total_height;
    }

    std::vector<float> resolve_table_column_grid(const NormalizedTable& normalized_table) {
        if (!normalized_table.grid_column_widths.empty()) {
            return normalized_table.grid_column_widths;
        }

        std::size_t maximum_columns = 0;
        const NormalizedTableRow* widest_column_row = nullptr;
        for (const NormalizedTableRow& row : normalized_table.table_rows) {
            std::size_t row_columns = 0;
            for (const NormalizedTableCell& cell : row.table_cells) {
                row_columns += static_cast<std::size_t>(std::max(1, cell.column_span));
            }
            if (row_columns > maximum_columns) {
                maximum_columns = row_columns;
                widest_column_row = &row;
            }
        }

        std::vector<float> column_widths(maximum_columns, 0.0f);
        if (widest_column_row != nullptr) {
            std::size_t column_cursor = 0;
            for (const NormalizedTableCell& cell : widest_column_row->table_cells) {
                const int span = std::max(1, cell.column_span);
                const float per_column_width =
                    (cell.resolved_width_in_points > 0.0f)
                        ? (cell.resolved_width_in_points / static_cast<float>(span))
                        : 0.0f;
                for (int offset = 0; offset < span && column_cursor < maximum_columns; ++offset) {
                    column_widths[column_cursor++] = per_column_width;
                }
            }
        }

        return column_widths;
    }

} // namespace

    MeasuredTable LayoutMeasurer::measure_table_internal(
        const NormalizedTable& normalized_table,
        float available_width_in_points,
        float available_height_in_points,
        MeasurementDiagnosticTracker& diagnostic_tracker,
        const LayoutViewportSandbox& viewport_sandbox
    ) const {
        float effective_available_width_in_points = available_width_in_points;
        if (viewport_sandbox.is_table_cell_viewport &&
            viewport_sandbox.maximum_available_width_in_points > 0.0f) {
            effective_available_width_in_points = std::min(
                effective_available_width_in_points,
                viewport_sandbox.maximum_available_width_in_points
            );
        }

        MeasuredTable measured_table;
        measured_table.space_before_in_points = normalized_table.resolved_space_before_in_points;
        measured_table.space_after_in_points = normalized_table.resolved_space_after_in_points;
        measured_table.resolved_cell_spacing_in_points = normalized_table.resolved_cell_spacing_in_points;
        measured_table.has_border_lines = normalized_table.has_border_lines;
        measured_table.border_line_thickness = normalized_table.border_line_thickness;
        measured_table.borders = normalized_table.borders;
        measured_table.is_table_valid = normalized_table.is_table_valid;
        measured_table.extension_attributes = normalized_table.extension_attributes;

        if (normalized_table.table_rows.empty()) {
            return measured_table;
        }

        measured_table.resolved_column_widths = resolve_table_column_grid(normalized_table);
        const float cell_spacing = normalized_table.resolved_cell_spacing_in_points;

        // Tính tổng chiều rộng bảng
        float grid_total_width = 0.0f;
        for (float col_width : measured_table.resolved_column_widths) {
            grid_total_width += col_width;
        }
        if (measured_table.resolved_column_widths.size() > 1) {
            grid_total_width +=
                static_cast<float>(measured_table.resolved_column_widths.size() - 1) * cell_spacing;
        }

        float max_row_width = 0.0f;
        for (const NormalizedTableRow& row : normalized_table.table_rows) {
            float row_width = 0.0f;
            for (const NormalizedTableCell& cell : row.table_cells) {
                row_width += cell.resolved_width_in_points;
            }
            if (row.table_cells.size() > 1) {
                row_width += static_cast<float>(row.table_cells.size() - 1) * cell_spacing;
            }
            if (row_width > max_row_width) {
                max_row_width = row_width;
            }
        }

        measured_table.total_table_width_in_points =
            (max_row_width > 0.0f) ? max_row_width : grid_total_width;

        if (normalized_table.table_alignment == ParagraphFormat::AlignmentType::Center) {
            measured_table.relative_coordinate_x =
                (effective_available_width_in_points - measured_table.total_table_width_in_points) * 0.5f;
        } else if (normalized_table.table_alignment == ParagraphFormat::AlignmentType::Right) {
            measured_table.relative_coordinate_x =
                effective_available_width_in_points - measured_table.total_table_width_in_points;
        } else {
            measured_table.relative_coordinate_x = normalized_table.table_indent_in_points;
        }

        // Đo nội dung từng ô đúng 1 lần duy nhất trong sandbox cục bộ của chính ô đó
        measured_table.measured_rows.reserve(normalized_table.table_rows.size());
        for (std::size_t row_index = 0; row_index < normalized_table.table_rows.size(); ++row_index) {
            const NormalizedTableRow& source_row = normalized_table.table_rows[row_index];

            MeasuredTableRow measured_row;
            measured_row.row_index = row_index;
            measured_row.height_rule = source_row.height_rule;
            measured_row.is_header_row = source_row.is_header_row;
            measured_row.cannot_split_across_pages = source_row.cannot_split_across_pages;
            measured_row.is_row_valid = source_row.is_row_valid;
            measured_row.extension_attributes = source_row.extension_attributes;

            float running_cell_x = 0.0f;
            std::size_t grid_column_cursor = 0;

            measured_row.measured_cells.reserve(source_row.table_cells.size());
            for (std::size_t cell_index = 0; cell_index < source_row.table_cells.size(); ++cell_index) {
                const NormalizedTableCell& source_cell = source_row.table_cells[cell_index];

                const bool is_vertical_merge_continuation_cell = (source_cell.row_span == 0);

                MeasuredTableCell measured_cell;
                measured_cell.grid_column_start_index = grid_column_cursor;
                measured_cell.column_span = std::max(1, source_cell.column_span);
                measured_cell.row_span = is_vertical_merge_continuation_cell ? 0 : std::max(1, source_cell.row_span);
                measured_cell.relative_coordinate_x = running_cell_x;
                measured_cell.resolved_width_in_points = source_cell.resolved_width_in_points;
                measured_cell.padding_left_in_points = source_cell.padding_left_in_points;
                measured_cell.padding_right_in_points = source_cell.padding_right_in_points;
                measured_cell.padding_top_in_points = source_cell.padding_top_in_points;
                measured_cell.padding_bottom_in_points = source_cell.padding_bottom_in_points;
                measured_cell.vertical_alignment = source_cell.vertical_alignment;
                measured_cell.shading_fill = source_cell.shading_fill;
                measured_cell.borders = source_cell.borders;
                measured_cell.is_cell_valid = source_cell.is_cell_valid;
                measured_cell.extension_attributes = source_cell.extension_attributes;

                if (is_vertical_merge_continuation_cell) {
                    measured_row.has_active_row_span_continuation = true;
                    measured_cell.measured_content_height_in_points = 0.0f;
                    measured_cell.natural_cell_height_in_points = 0.0f;
                    measured_cell.content_vertical_offset_y_in_points = 0.0f;
                } else {
                    const float available_cell_text_width =
                        measured_cell.resolved_width_in_points -
                        measured_cell.padding_left_in_points -
                        measured_cell.padding_right_in_points;

                    if (available_cell_text_width <= 0.0f) {
                        diagnostic_tracker.record_always(
                            DiagnosticSeverityLevel::Warning,
                            "TableLayoutMeasurer",
                            "Row[" + std::to_string(row_index) + "]/Cell[" + std::to_string(cell_index) +
                            "]: Available cell width is <= 0.0f (" + std::to_string(available_cell_text_width) + " pt)."
                        );
                        measured_cell.is_cell_valid = false;
                        measured_cell.measured_content_height_in_points = 0.0f;
                    } else {
                        const float inner_available_height =
                            (available_height_in_points > 0.0f)
                                ? std::max(0.0f, available_height_in_points -
                                                     measured_cell.padding_top_in_points -
                                                     measured_cell.padding_bottom_in_points)
                                : 0.0f;

                        LayoutViewportSandbox cell_viewport_sandbox;
                        cell_viewport_sandbox.is_table_cell_viewport = true;
                        cell_viewport_sandbox.maximum_available_width_in_points = available_cell_text_width;
                        cell_viewport_sandbox.maximum_available_height_in_points = inner_available_height;
                        cell_viewport_sandbox.clamp_negative_horizontal_indents = true;

                        measured_cell.measured_blocks = measure_blocks_internal(
                            source_cell.cell_blocks,
                            available_cell_text_width,
                            inner_available_height,
                            diagnostic_tracker,
                            cell_viewport_sandbox
                        );
                        measured_cell.measured_content_height_in_points =
                            compute_measured_blocks_total_height(measured_cell.measured_blocks);
                    }

                    measured_cell.natural_cell_height_in_points =
                        measured_cell.padding_top_in_points +
                        measured_cell.measured_content_height_in_points +
                        measured_cell.padding_bottom_in_points;
                }

                running_cell_x += measured_cell.resolved_width_in_points + cell_spacing;
                grid_column_cursor += static_cast<std::size_t>(measured_cell.column_span);
                measured_row.measured_cells.push_back(std::move(measured_cell));
            }

            measured_table.measured_rows.push_back(std::move(measured_row));
        }

        const std::size_t total_rows = measured_table.measured_rows.size();

        // Lượt 1: Chiều cao sơ bộ từ các ô row_span == 1 và luật chiều cao hàng
        for (std::size_t row_index = 0; row_index < total_rows; ++row_index) {
            const NormalizedTableRow& source_row = normalized_table.table_rows[row_index];
            MeasuredTableRow& measured_row = measured_table.measured_rows[row_index];

            if (source_row.height_rule == TableRow::HeightRule::Exact) {
                measured_row.resolved_row_height_in_points =
                    (source_row.height_in_points > 0.0f) ? source_row.height_in_points : 0.0f;
            } else {
                float row_height = (source_row.height_rule == TableRow::HeightRule::AtLeast &&
                                    source_row.height_in_points > 0.0f)
                    ? source_row.height_in_points
                    : 0.0f;

                for (const MeasuredTableCell& cell : measured_row.measured_cells) {
                    if (cell.row_span == 1 && cell.natural_cell_height_in_points > row_height) {
                        row_height = cell.natural_cell_height_in_points;
                    }
                }
                measured_row.resolved_row_height_in_points = row_height;
            }
        }

        // Lượt 2: Xử lý row_span > 1 và mở rộng hàng cuối vùng gộp nếu còn thiếu
        for (std::size_t row_index = 0; row_index < total_rows; ++row_index) {
            const MeasuredTableRow& measured_row = measured_table.measured_rows[row_index];
            for (const MeasuredTableCell& cell : measured_row.measured_cells) {
                if (cell.row_span <= 1) {
                    continue;
                }

                const std::size_t span_end_row = std::min(
                    row_index + static_cast<std::size_t>(cell.row_span - 1),
                    total_rows - 1
                );

                for (std::size_t continuation_row = row_index + 1;
                     continuation_row <= span_end_row;
                     ++continuation_row) {
                    MeasuredTableRow& target_continuation_row = measured_table.measured_rows[continuation_row];
                    target_continuation_row.has_active_row_span_continuation = true;

                    for (MeasuredTableCell& continuation_cell : target_continuation_row.measured_cells) {
                        if (continuation_cell.row_span == 0 &&
                            continuation_cell.grid_column_start_index == cell.grid_column_start_index) {
                            if (continuation_cell.shading_fill.empty() && !cell.shading_fill.empty()) {
                                continuation_cell.shading_fill = cell.shading_fill;
                            }
                            if (!continuation_cell.borders.top.has_border && cell.borders.top.has_border) {
                                continuation_cell.borders.top = cell.borders.top;
                            }
                            if (!continuation_cell.borders.bottom.has_border && cell.borders.bottom.has_border) {
                                continuation_cell.borders.bottom = cell.borders.bottom;
                            }
                            if (!continuation_cell.borders.left.has_border && cell.borders.left.has_border) {
                                continuation_cell.borders.left = cell.borders.left;
                            }
                            if (!continuation_cell.borders.right.has_border && cell.borders.right.has_border) {
                                continuation_cell.borders.right = cell.borders.right;
                            }
                        }
                    }
                }

                float spanned_height = 0.0f;
                for (std::size_t span_row = row_index; span_row <= span_end_row; ++span_row) {
                    spanned_height += measured_table.measured_rows[span_row].resolved_row_height_in_points;
                }
                if (span_end_row > row_index) {
                    spanned_height += static_cast<float>(span_end_row - row_index) * cell_spacing;
                }

                if (spanned_height < cell.natural_cell_height_in_points &&
                    measured_table.measured_rows[span_end_row].height_rule != TableRow::HeightRule::Exact) {
                    measured_table.measured_rows[span_end_row].resolved_row_height_in_points +=
                        (cell.natural_cell_height_in_points - spanned_height);
                }
            }
        }

        // Lượt 3: Tính content_vertical_offset_y_in_points theo vertical_alignment
        for (std::size_t row_index = 0; row_index < total_rows; ++row_index) {
            MeasuredTableRow& measured_row = measured_table.measured_rows[row_index];
            for (MeasuredTableCell& cell : measured_row.measured_cells) {
                if (cell.row_span == 0) {
                    cell.content_vertical_offset_y_in_points = 0.0f;
                    continue;
                }
                const std::size_t span_end_row = std::min(
                    row_index + static_cast<std::size_t>(std::max(1, cell.row_span) - 1),
                    total_rows - 1
                );

                float allocated_cell_height = 0.0f;
                for (std::size_t span_row = row_index; span_row <= span_end_row; ++span_row) {
                    allocated_cell_height += measured_table.measured_rows[span_row].resolved_row_height_in_points;
                }
                if (span_end_row > row_index) {
                    allocated_cell_height += static_cast<float>(span_end_row - row_index) * cell_spacing;
                }

                const float free_vertical_space =
                    std::max(0.0f, allocated_cell_height - cell.natural_cell_height_in_points);
                if (cell.vertical_alignment == TableCell::VerticalAlignment::Middle) {
                    cell.content_vertical_offset_y_in_points = free_vertical_space * 0.5f;
                } else if (cell.vertical_alignment == TableCell::VerticalAlignment::Bottom) {
                    cell.content_vertical_offset_y_in_points = free_vertical_space;
                } else {
                    cell.content_vertical_offset_y_in_points = 0.0f;
                }
            }
        }

        float total_table_height = 0.0f;
        for (const MeasuredTableRow& measured_row : measured_table.measured_rows) {
            total_table_height += measured_row.resolved_row_height_in_points;
        }
        if (total_rows > 1) {
            total_table_height += static_cast<float>(total_rows - 1) * cell_spacing;
        }
        measured_table.total_table_height_in_points = total_table_height;

        return measured_table;
    }

} // namespace CoreLogic