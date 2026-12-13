#include "core/d2p/LayoutPaginator.h"
#include "core/d2p/LayoutLogger.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <sstream>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace CoreLogic {

    namespace {

        constexpr float PAGINATION_HEIGHT_EPSILON_IN_POINTS = 0.01f;
        constexpr float MAXIMUM_REPEATED_HEADER_HEIGHT_RATIO = 0.75f;

        struct PaginationExecutionContext {
            PaginatedDocument& paginated_document;
            std::size_t current_page_number_hint = 1;

            void record_diagnostic(
                DiagnosticSeverityLevel severity_level,
                const std::string& component_name,
                const std::string& error_message
            ) {
                LayoutDiagnosticRecord diagnostic_record;
                diagnostic_record.severity_level = severity_level;
                diagnostic_record.component_name = component_name;
                diagnostic_record.error_message = error_message;
                diagnostic_record.page_index = current_page_number_hint;
                diagnostic_record.coordinate_x = 0.0f;
                diagnostic_record.coordinate_y = 0.0f;
                paginated_document.diagnostic_records.push_back(diagnostic_record);

                if (severity_level == DiagnosticSeverityLevel::Critical) {
                    paginated_document.has_critical_errors = true;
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

        float extract_consumed_space_after_from_placed_block(const PlacedContentBlock& placed_block) {
            if (const auto* paragraph_fragment = std::get_if<PaginatedParagraphFragment>(&placed_block.block_fragment)) {
                const float content_plus_before =
                    paragraph_fragment->applied_space_before_in_points
                    + paragraph_fragment->fragment_lines_height_in_points;
                return std::max(0.0f, placed_block.occupied_height_in_points - content_plus_before);
            }
            if (const auto* image_block = std::get_if<PaginatedImageBlock>(&placed_block.block_fragment)) {
                const float content_plus_before =
                    image_block->applied_space_before_in_points
                    + image_block->measured_height_in_points;
                return std::max(0.0f, placed_block.occupied_height_in_points - content_plus_before);
            }
            if (const auto* table_fragment = std::get_if<PaginatedTableFragment>(&placed_block.block_fragment)) {
                const float content_plus_before =
                    table_fragment->applied_space_before_in_points
                    + table_fragment->fragment_rows_height_in_points;
                return std::max(0.0f, placed_block.occupied_height_in_points - content_plus_before);
            }
            return 0.0f;
        }

        bool is_paragraph_visually_empty(const MeasuredParagraph& paragraph) {
            for (const MeasuredLine& measured_line : paragraph.measured_lines) {
                if (measured_line.is_empty_line == false) {
                    return false;
                }
            }
            return true;
        }

        struct SectionPageCursorState {
            const MeasuredSection& source_section;
            std::vector<PaginatedPage> section_pages;
            bool current_page_started_by_automatic_overflow = false;
            bool pending_page_break_before_next_block = false;

            explicit SectionPageCursorState(const MeasuredSection& input_section)
                : source_section(input_section) {
                start_new_page(false);
            }

            void start_new_page(bool started_by_automatic_overflow) {
                PaginatedPage created_page;
                created_page.section_index = source_section.section_index;
                created_page.page_number_within_section = section_pages.size() + 1;
                created_page.is_first_page_of_section = section_pages.empty();
                created_page.page_setup = source_section.page_setup;
                created_page.content_area_width_in_points = source_section.content_area_width_in_points;
                created_page.content_area_height_in_points = source_section.content_area_height_in_points;
                created_page.used_content_height_in_points = 0.0f;
                created_page.section_header_footer_slots = source_section.header_footer_slots;
                created_page.section_extension_attributes = source_section.extension_attributes;
                section_pages.push_back(std::move(created_page));

                current_page_started_by_automatic_overflow = started_by_automatic_overflow;
                pending_page_break_before_next_block = false;
            }

            PaginatedPage& get_current_page() {
                return section_pages.back();
            }

            const PaginatedPage& get_current_page() const {
                return section_pages.back();
            }

            bool is_current_page_empty_of_flow_blocks() const {
                return section_pages.back().placed_blocks.empty();
            }

            bool should_collapse_space_before_at_top() const {
                return is_current_page_empty_of_flow_blocks();
            }

            float get_last_placed_block_space_after_in_points() const {
                const PaginatedPage& current_page = section_pages.back();
                if (current_page.placed_blocks.empty() == true) {
                    return 0.0f;
                }
                return extract_consumed_space_after_from_placed_block(current_page.placed_blocks.back());
            }

            float resolve_effective_space_before_in_points(float requested_space_before_in_points) const {
                if (should_collapse_space_before_at_top() == true) {
                    return 0.0f;
                }
                const float previous_space_after = get_last_placed_block_space_after_in_points();
                return std::max(0.0f, requested_space_before_in_points - previous_space_after);
            }

            float get_remaining_height_in_points() const {
                const float remaining_height = source_section.content_area_height_in_points
                    - section_pages.back().used_content_height_in_points;
                return std::max(0.0f, remaining_height);
            }

            void flush_pending_page_break_if_needed() {
                if (pending_page_break_before_next_block == true) {
                    if (is_current_page_empty_of_flow_blocks() == false) {
                        start_new_page(false);
                    } else {
                        pending_page_break_before_next_block = false;
                    }
                }
            }
        };

        struct ParagraphSplitDecision {
            std::size_t fitted_line_count = 0;
            bool move_whole_paragraph_to_next_page = false;
            bool forced_forward_progress = false;
        };

        struct BlockListSplitResult {
            std::vector<PlacedContentBlock> top_placed_blocks;
            std::vector<MeasuredBlock> remaining_blocks;
            float consumed_top_height_in_points = 0.0f;
            bool placed_any_content = false;
        };

        struct SynchronousRowSplitResult {
            PaginatedTableRowFragment top_row_fragment;
            std::optional<MeasuredTableRow> remaining_row;
            bool placed_any_content = false;
        };

        struct TableRowGroup {
            std::vector<std::size_t> row_indices;
            float total_group_height_in_points = 0.0f;
            bool contains_row_span_continuation = false;
        };

        float calculate_sum_of_line_heights(
            const std::vector<MeasuredLine>& measured_lines,
            std::size_t start_line_index,
            std::size_t exclusive_end_line_index
        ) {
            float accumulated_height = 0.0f;
            for (std::size_t line_index = start_line_index; line_index < exclusive_end_line_index; ++line_index) {
                accumulated_height = accumulated_height + measured_lines[line_index].line_height_in_points;
            }
            return accumulated_height;
        }

        ParagraphSplitDecision decide_paragraph_line_split(
            const MeasuredParagraph& paragraph,
            float effective_space_before_in_points,
            float available_height_in_points,
            bool is_at_top_of_empty_container,
            bool apply_keep_and_widow_rules,
            bool allow_forced_forward_progress
        ) {
            ParagraphSplitDecision decision;
            const std::size_t total_line_count = paragraph.measured_lines.size();

            if (total_line_count == 0) {
                decision.fitted_line_count = 0;
                return decision;
            }

            const float available_for_lines = available_height_in_points - effective_space_before_in_points;
            std::size_t raw_fitted_line_count = 0;
            float accumulated_lines_height = 0.0f;

            for (std::size_t line_index = 0; line_index < total_line_count; ++line_index) {
                const float candidate_line_height = paragraph.measured_lines[line_index].line_height_in_points;
                if (accumulated_lines_height + candidate_line_height <= available_for_lines + PAGINATION_HEIGHT_EPSILON_IN_POINTS) {
                    accumulated_lines_height = accumulated_lines_height + candidate_line_height;
                    raw_fitted_line_count = raw_fitted_line_count + 1;
                } else {
                    break;
                }
            }

            if (raw_fitted_line_count == total_line_count) {
                decision.fitted_line_count = total_line_count;
                return decision;
            }

            const bool keep_lines_enabled = apply_keep_and_widow_rules
                && paragraph.pagination_rules.has_value()
                && paragraph.pagination_rules->keep_lines == true;

            const bool widow_orphan_enabled = apply_keep_and_widow_rules
                && paragraph.pagination_rules.has_value()
                && paragraph.pagination_rules->widow_orphan_control == true;

            if (keep_lines_enabled == true && is_at_top_of_empty_container == false) {
                decision.move_whole_paragraph_to_next_page = true;
                return decision;
            }

            std::size_t adjusted_line_count = raw_fitted_line_count;

            if (widow_orphan_enabled == true) {
                if (total_line_count <= 3) {
                    if (is_at_top_of_empty_container == false) {
                        decision.move_whole_paragraph_to_next_page = true;
                        return decision;
                    }
                } else {
                    if (adjusted_line_count < 2) {
                        if (is_at_top_of_empty_container == false) {
                            decision.move_whole_paragraph_to_next_page = true;
                            return decision;
                        }
                    } else if (total_line_count - adjusted_line_count == 1) {
                        adjusted_line_count = adjusted_line_count - 1;
                    }
                }
            }

            if (adjusted_line_count == 0) {
                if (is_at_top_of_empty_container == true && allow_forced_forward_progress == true) {
                    decision.fitted_line_count = 1;
                    decision.forced_forward_progress = true;
                    return decision;
                }
                decision.move_whole_paragraph_to_next_page = true;
                return decision;
            }

            decision.fitted_line_count = adjusted_line_count;
            if (is_at_top_of_empty_container == true && (keep_lines_enabled == true || (widow_orphan_enabled == true && total_line_count <= 3))) {
                decision.forced_forward_progress = true;
            }
            return decision;
        }

        PaginatedParagraphFragment build_paragraph_fragment(
            const MeasuredParagraph& source_paragraph,
            std::size_t start_line_index,
            std::size_t exclusive_end_line_index,
            float applied_space_before_in_points,
            float applied_space_after_in_points,
            bool is_first_fragment,
            bool is_last_fragment
        ) {
            PaginatedParagraphFragment fragment;
            fragment.container_width_in_points = source_paragraph.container_width_in_points;
            fragment.applied_space_before_in_points = applied_space_before_in_points;
            fragment.applied_space_after_in_points = applied_space_after_in_points;
            fragment.alignment_type = source_paragraph.alignment_type;
            fragment.shading_fill = source_paragraph.shading_fill;
            fragment.borders = source_paragraph.borders;
            fragment.is_first_fragment = is_first_fragment;
            fragment.is_last_fragment = is_last_fragment;
            fragment.is_paragraph_valid = source_paragraph.is_paragraph_valid;
            fragment.extension_attributes = source_paragraph.extension_attributes;

            fragment.lines.reserve(exclusive_end_line_index - start_line_index);
            float lines_height_sum = 0.0f;
            for (std::size_t line_index = start_line_index; line_index < exclusive_end_line_index; ++line_index) {
                fragment.lines.push_back(source_paragraph.measured_lines[line_index]);
                lines_height_sum = lines_height_sum + source_paragraph.measured_lines[line_index].line_height_in_points;
            }
            fragment.fragment_lines_height_in_points = lines_height_sum;
            return fragment;
        }

        MeasuredParagraph build_remaining_paragraph(
            const MeasuredParagraph& source_paragraph,
            std::size_t start_line_index
        ) {
            MeasuredParagraph remainder = source_paragraph;
            remainder.measured_lines.assign(
                source_paragraph.measured_lines.begin() + static_cast<std::ptrdiff_t>(start_line_index),
                source_paragraph.measured_lines.end()
            );
            remainder.space_before_in_points = 0.0f;
            remainder.total_lines_height_in_points = calculate_sum_of_line_heights(
                remainder.measured_lines,
                0,
                remainder.measured_lines.size()
            );
            remainder.total_height_including_spacing_in_points =
                remainder.total_lines_height_in_points + remainder.space_after_in_points;

            if (remainder.pagination_rules.has_value() == true) {
                remainder.pagination_rules->page_break_before = false;
            }
            return remainder;
        }

        PaginatedImageBlock build_paginated_image_block(
            const MeasuredImage& source_image,
            float applied_space_before_in_points,
            float applied_space_after_in_points
        ) {
            PaginatedImageBlock image_block;
            image_block.image_file_path = source_image.image_file_path;
            image_block.relative_coordinate_x = source_image.relative_coordinate_x;
            image_block.measured_width_in_points = source_image.measured_width_in_points;
            image_block.measured_height_in_points = source_image.measured_height_in_points;
            image_block.applied_space_before_in_points = applied_space_before_in_points;
            image_block.applied_space_after_in_points = applied_space_after_in_points;
            image_block.rotation_degrees = source_image.rotation_degrees;
            image_block.is_layout_valid = source_image.is_layout_valid;
            image_block.diagnostic_error_message = source_image.diagnostic_error_message;
            image_block.extension_attributes = source_image.extension_attributes;
            return image_block;
        }

        BlockListSplitResult split_measured_block_list_for_height(
            const std::vector<MeasuredBlock>& source_blocks,
            float available_height_in_points,
            bool is_first_slice_of_container,
            bool force_forward_progress,
            PaginationExecutionContext& execution_context
        );

        std::vector<PlacedContentBlock> convert_measured_blocks_without_splitting(
            const std::vector<MeasuredBlock>& source_blocks,
            float& out_total_height_in_points
        );

        PaginatedTableRowFragment convert_unsplit_table_row_to_fragment(
            const MeasuredTableRow& source_row,
            bool is_repeated_header_row
        ) {
            PaginatedTableRowFragment row_fragment;
            row_fragment.original_row_index = source_row.row_index;
            row_fragment.resolved_row_fragment_height_in_points = source_row.resolved_row_height_in_points;
            row_fragment.is_repeated_header_row = is_repeated_header_row;
            row_fragment.is_first_fragment_of_row = true;
            row_fragment.is_last_fragment_of_row = true;
            row_fragment.is_row_valid = source_row.is_row_valid;
            row_fragment.extension_attributes = source_row.extension_attributes;

            row_fragment.cell_fragments.reserve(source_row.measured_cells.size());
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

                float unused_content_height = 0.0f;
                cell_fragment.placed_blocks = convert_measured_blocks_without_splitting(
                    source_cell.measured_blocks,
                    unused_content_height
                );
                row_fragment.cell_fragments.push_back(std::move(cell_fragment));
            }
            return row_fragment;
        }

        PaginatedTableFragment convert_unsplit_table_to_fragment(
            const MeasuredTable& source_table,
            float applied_space_before_in_points,
            float applied_space_after_in_points
        ) {
            PaginatedTableFragment table_fragment;
            table_fragment.relative_coordinate_x = source_table.relative_coordinate_x;
            table_fragment.total_table_width_in_points = source_table.total_table_width_in_points;
            table_fragment.applied_space_before_in_points = applied_space_before_in_points;
            table_fragment.applied_space_after_in_points = applied_space_after_in_points;
            table_fragment.resolved_cell_spacing_in_points = source_table.resolved_cell_spacing_in_points;
            table_fragment.has_border_lines = source_table.has_border_lines;
            table_fragment.border_line_thickness = source_table.border_line_thickness;
            table_fragment.borders = source_table.borders;
            table_fragment.resolved_column_widths = source_table.resolved_column_widths;
            table_fragment.is_first_fragment_of_table = true;
            table_fragment.is_last_fragment_of_table = true;
            table_fragment.is_table_valid = source_table.is_table_valid;
            table_fragment.extension_attributes = source_table.extension_attributes;

            float total_rows_height = 0.0f;
            table_fragment.row_fragments.reserve(source_table.measured_rows.size());
            for (const MeasuredTableRow& source_row : source_table.measured_rows) {
                total_rows_height = total_rows_height + source_row.resolved_row_height_in_points;
                table_fragment.row_fragments.push_back(convert_unsplit_table_row_to_fragment(source_row, false));
            }
            table_fragment.fragment_rows_height_in_points = total_rows_height;
            return table_fragment;
        }

        std::vector<PlacedContentBlock> convert_measured_blocks_without_splitting(
            const std::vector<MeasuredBlock>& source_blocks,
            float& out_total_height_in_points
        ) {
            std::vector<PlacedContentBlock> placed_blocks;
            float running_offset_y = 0.0f;
            float previous_space_after_in_points = 0.0f;

            for (const MeasuredBlock& current_block : source_blocks) {
                if (const auto* paragraph = std::get_if<MeasuredParagraph>(&current_block.block_element)) {
                    const float effective_space_before = placed_blocks.empty()
                        ? paragraph->space_before_in_points
                        : std::max(0.0f, paragraph->space_before_in_points - previous_space_after_in_points);
                    PaginatedParagraphFragment fragment = build_paragraph_fragment(
                        *paragraph,
                        0,
                        paragraph->measured_lines.size(),
                        effective_space_before,
                        paragraph->space_after_in_points,
                        true,
                        true
                    );
                    const float occupied_height = fragment.applied_space_before_in_points
                        + fragment.fragment_lines_height_in_points
                        + fragment.applied_space_after_in_points;
                    previous_space_after_in_points = fragment.applied_space_after_in_points;

                    PlacedContentBlock placed;
                    placed.offset_from_container_top_in_points = running_offset_y;
                    placed.occupied_height_in_points = occupied_height;
                    placed.block_fragment = std::move(fragment);
                    placed_blocks.push_back(std::move(placed));
                    running_offset_y = running_offset_y + occupied_height;
                } else if (const auto* image = std::get_if<MeasuredImage>(&current_block.block_element)) {
                    if (image->is_floating == true) {
                        continue;
                    }
                    const float effective_space_before = placed_blocks.empty()
                        ? image->space_before_in_points
                        : std::max(0.0f, image->space_before_in_points - previous_space_after_in_points);
                    PaginatedImageBlock image_block = build_paginated_image_block(
                        *image,
                        effective_space_before,
                        image->space_after_in_points
                    );
                    const float occupied_height = image_block.applied_space_before_in_points
                        + image_block.measured_height_in_points
                        + image_block.applied_space_after_in_points;
                    previous_space_after_in_points = image_block.applied_space_after_in_points;

                    PlacedContentBlock placed;
                    placed.offset_from_container_top_in_points = running_offset_y;
                    placed.occupied_height_in_points = occupied_height;
                    placed.block_fragment = std::move(image_block);
                    placed_blocks.push_back(std::move(placed));
                    running_offset_y = running_offset_y + occupied_height;
                } else if (const auto* table = std::get_if<MeasuredTable>(&current_block.block_element)) {
                    const float effective_space_before = placed_blocks.empty()
                        ? table->space_before_in_points
                        : std::max(0.0f, table->space_before_in_points - previous_space_after_in_points);
                    PaginatedTableFragment table_fragment = convert_unsplit_table_to_fragment(
                        *table,
                        effective_space_before,
                        table->space_after_in_points
                    );
                    const float occupied_height = table_fragment.applied_space_before_in_points
                        + table_fragment.fragment_rows_height_in_points
                        + table_fragment.applied_space_after_in_points;
                    previous_space_after_in_points = table_fragment.applied_space_after_in_points;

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

        float calculate_measured_blocks_total_height_in_points(
            const std::vector<MeasuredBlock>& measured_blocks
        ) {
            float accumulated_height = 0.0f;
            float previous_space_after_in_points = 0.0f;
            bool has_previous_flow_block = false;

            for (const MeasuredBlock& current_block : measured_blocks) {
                if (const auto* paragraph = std::get_if<MeasuredParagraph>(&current_block.block_element)) {
                    const float effective_before = has_previous_flow_block
                        ? std::max(0.0f, paragraph->space_before_in_points - previous_space_after_in_points)
                        : paragraph->space_before_in_points;
                    accumulated_height = accumulated_height
                        + effective_before
                        + paragraph->total_lines_height_in_points
                        + paragraph->space_after_in_points;
                    previous_space_after_in_points = paragraph->space_after_in_points;
                    has_previous_flow_block = true;
                } else if (const auto* image = std::get_if<MeasuredImage>(&current_block.block_element)) {
                    if (image->is_floating == true) {
                        continue;
                    }
                    const float effective_before = has_previous_flow_block
                        ? std::max(0.0f, image->space_before_in_points - previous_space_after_in_points)
                        : image->space_before_in_points;
                    accumulated_height = accumulated_height
                        + effective_before
                        + image->measured_height_in_points
                        + image->space_after_in_points;
                    previous_space_after_in_points = image->space_after_in_points;
                    has_previous_flow_block = true;
                } else if (const auto* table = std::get_if<MeasuredTable>(&current_block.block_element)) {
                    const float effective_before = has_previous_flow_block
                        ? std::max(0.0f, table->space_before_in_points - previous_space_after_in_points)
                        : table->space_before_in_points;
                    accumulated_height = accumulated_height
                        + effective_before
                        + table->total_table_height_in_points
                        + table->space_after_in_points;
                    previous_space_after_in_points = table->space_after_in_points;
                    has_previous_flow_block = true;
                }
            }
            return accumulated_height;
        }

        SynchronousRowSplitResult split_table_row_synchronously(
            const MeasuredTableRow& source_row,
            float available_row_height_in_points,
            bool is_first_fragment_of_row,
            bool force_forward_progress,
            PaginationExecutionContext& execution_context
        ) {
            SynchronousRowSplitResult split_result;
            split_result.top_row_fragment.original_row_index = source_row.row_index;
            split_result.top_row_fragment.is_repeated_header_row = false;
            split_result.top_row_fragment.is_first_fragment_of_row = is_first_fragment_of_row;
            split_result.top_row_fragment.is_row_valid = source_row.is_row_valid;
            split_result.top_row_fragment.extension_attributes = source_row.extension_attributes;

            MeasuredTableRow remainder_row = source_row;
            remainder_row.measured_cells.clear();
            remainder_row.measured_cells.reserve(source_row.measured_cells.size());

            bool any_cell_has_remaining_blocks = false;
            bool any_cell_placed_content = false;
            bool all_cells_were_empty = true;
            float maximum_top_cell_height = 0.0f;
            float maximum_remainder_cell_height = 0.0f;

            for (const MeasuredTableCell& source_cell : source_row.measured_cells) {
                if (source_cell.row_span == 0) {
                    PaginatedTableCellFragment continuation_top_cell;
                    continuation_top_cell.grid_column_start_index = source_cell.grid_column_start_index;
                    continuation_top_cell.column_span = source_cell.column_span;
                    continuation_top_cell.row_span = 0;
                    continuation_top_cell.relative_coordinate_x = source_cell.relative_coordinate_x;
                    continuation_top_cell.resolved_width_in_points = source_cell.resolved_width_in_points;
                    continuation_top_cell.applied_padding_left_in_points = source_cell.padding_left_in_points;
                    continuation_top_cell.applied_padding_right_in_points = source_cell.padding_right_in_points;
                    continuation_top_cell.applied_padding_top_in_points = 0.0f;
                    continuation_top_cell.applied_padding_bottom_in_points = 0.0f;
                    continuation_top_cell.content_vertical_offset_y_in_points = 0.0f;
                    continuation_top_cell.vertical_alignment = source_cell.vertical_alignment;
                    continuation_top_cell.shading_fill = source_cell.shading_fill;
                    continuation_top_cell.borders = source_cell.borders;
                    continuation_top_cell.is_first_fragment_of_cell = is_first_fragment_of_row;
                    continuation_top_cell.is_last_fragment_of_cell = true;
                    continuation_top_cell.is_cell_valid = source_cell.is_cell_valid;
                    continuation_top_cell.extension_attributes = source_cell.extension_attributes;
                    split_result.top_row_fragment.cell_fragments.push_back(std::move(continuation_top_cell));

                    MeasuredTableCell continuation_remainder_cell = source_cell;
                    continuation_remainder_cell.measured_blocks.clear();
                    continuation_remainder_cell.content_vertical_offset_y_in_points = 0.0f;
                    remainder_row.measured_cells.push_back(std::move(continuation_remainder_cell));
                    continue;
                }

                if (source_cell.measured_blocks.empty() == false) {
                    all_cells_were_empty = false;
                }

                const float applied_top_padding = source_cell.padding_top_in_points;
                const float reserved_bottom_padding = source_cell.padding_bottom_in_points;
                const float available_cell_content_height = std::max(
                    0.0f,
                    available_row_height_in_points - applied_top_padding - reserved_bottom_padding
                );

                BlockListSplitResult cell_split = split_measured_block_list_for_height(
                    source_cell.measured_blocks,
                    available_cell_content_height,
                    is_first_fragment_of_row,
                    force_forward_progress,
                    execution_context
                );

                if (cell_split.placed_any_content == true) {
                    any_cell_placed_content = true;
                }

                const bool cell_has_remainder = (cell_split.remaining_blocks.empty() == false);
                if (cell_has_remainder == true) {
                    any_cell_has_remaining_blocks = true;
                }

                const float applied_bottom_padding = cell_split.placed_any_content
                    ? reserved_bottom_padding
                    : 0.0f;

                if (cell_split.placed_any_content == true) {
                    const float cell_top_total_height = applied_top_padding
                        + cell_split.consumed_top_height_in_points
                        + applied_bottom_padding;
                    if (cell_top_total_height > maximum_top_cell_height) {
                        maximum_top_cell_height = cell_top_total_height;
                    }
                }

                PaginatedTableCellFragment top_cell_fragment;
                top_cell_fragment.grid_column_start_index = source_cell.grid_column_start_index;
                top_cell_fragment.column_span = source_cell.column_span;
                top_cell_fragment.row_span = source_cell.row_span;
                top_cell_fragment.relative_coordinate_x = source_cell.relative_coordinate_x;
                top_cell_fragment.resolved_width_in_points = source_cell.resolved_width_in_points;
                top_cell_fragment.applied_padding_left_in_points = source_cell.padding_left_in_points;
                top_cell_fragment.applied_padding_right_in_points = source_cell.padding_right_in_points;
                top_cell_fragment.applied_padding_top_in_points = applied_top_padding;
                top_cell_fragment.applied_padding_bottom_in_points = applied_bottom_padding;
                top_cell_fragment.content_vertical_offset_y_in_points = 0.0f;
                top_cell_fragment.vertical_alignment = source_cell.vertical_alignment;
                top_cell_fragment.shading_fill = source_cell.shading_fill;
                top_cell_fragment.borders = source_cell.borders;
                top_cell_fragment.placed_blocks = std::move(cell_split.top_placed_blocks);
                top_cell_fragment.is_first_fragment_of_cell = is_first_fragment_of_row;
                top_cell_fragment.is_last_fragment_of_cell = !cell_has_remainder;
                top_cell_fragment.is_cell_valid = source_cell.is_cell_valid;
                top_cell_fragment.extension_attributes = source_cell.extension_attributes;
                split_result.top_row_fragment.cell_fragments.push_back(std::move(top_cell_fragment));

                MeasuredTableCell remainder_cell = source_cell;
                remainder_cell.content_vertical_offset_y_in_points = 0.0f;
                remainder_cell.measured_blocks = std::move(cell_split.remaining_blocks);
                if (remainder_cell.measured_blocks.empty() == false) {
                    const float remaining_blocks_height =
                        calculate_measured_blocks_total_height_in_points(remainder_cell.measured_blocks);
                    const float natural_remainder_height = remainder_cell.padding_top_in_points
                        + remaining_blocks_height
                        + remainder_cell.padding_bottom_in_points;
                    if (natural_remainder_height > maximum_remainder_cell_height) {
                        maximum_remainder_cell_height = natural_remainder_height;
                    }
                }
                remainder_row.measured_cells.push_back(std::move(remainder_cell));
            }

            if (all_cells_were_empty == false && any_cell_placed_content == false && force_forward_progress == false) {
                split_result.placed_any_content = false;
                return split_result;
            }

            if (any_cell_has_remaining_blocks == false
                && source_row.resolved_row_height_in_points > available_row_height_in_points + PAGINATION_HEIGHT_EPSILON_IN_POINTS) {
                if (force_forward_progress == false) {
                    split_result.placed_any_content = false;
                    return split_result;
                }

                if (available_row_height_in_points > PAGINATION_HEIGHT_EPSILON_IN_POINTS) {
                    const float sliced_top_height = std::max(maximum_top_cell_height, available_row_height_in_points);
                    if (sliced_top_height < source_row.resolved_row_height_in_points - PAGINATION_HEIGHT_EPSILON_IN_POINTS) {
                        split_result.placed_any_content = true;
                        split_result.top_row_fragment.is_last_fragment_of_row = false;
                        split_result.top_row_fragment.resolved_row_fragment_height_in_points = sliced_top_height;
                        for (PaginatedTableCellFragment& cell_fragment : split_result.top_row_fragment.cell_fragments) {
                            cell_fragment.is_last_fragment_of_cell = false;
                        }
                        remainder_row.resolved_row_height_in_points =
                            source_row.resolved_row_height_in_points - sliced_top_height;
                        split_result.remaining_row = std::move(remainder_row);
                        return split_result;
                    }
                }
            }

            split_result.placed_any_content = true;
            split_result.top_row_fragment.is_last_fragment_of_row = !any_cell_has_remaining_blocks;

            float resolved_top_height = maximum_top_cell_height;
            if (any_cell_has_remaining_blocks == true) {
                if (resolved_top_height <= 0.0f) {
                    resolved_top_height = std::min(available_row_height_in_points, source_row.resolved_row_height_in_points);
                }
            } else {
                resolved_top_height = std::max(resolved_top_height, source_row.resolved_row_height_in_points);
            }
            split_result.top_row_fragment.resolved_row_fragment_height_in_points = resolved_top_height;

            if (any_cell_has_remaining_blocks == true) {
                const float remaining_declared_height = std::max(
                    0.0f,
                    source_row.resolved_row_height_in_points - resolved_top_height
                );
                remainder_row.resolved_row_height_in_points = std::max(
                    remaining_declared_height,
                    maximum_remainder_cell_height
                );
                split_result.remaining_row = std::move(remainder_row);
            }

            return split_result;
        }

        BlockListSplitResult split_measured_block_list_for_height(
            const std::vector<MeasuredBlock>& source_blocks,
            float available_height_in_points,
            bool is_first_slice_of_container,
            bool force_forward_progress,
            PaginationExecutionContext& execution_context
        ) {
            BlockListSplitResult result;
            float running_offset_y = 0.0f;

            auto resolve_cell_block_space_before = [&](float requested_space_before) -> float {
                if (result.top_placed_blocks.empty() == true) {
                    return is_first_slice_of_container ? requested_space_before : 0.0f;
                }
                const float previous_space_after =
                    extract_consumed_space_after_from_placed_block(result.top_placed_blocks.back());
                return std::max(0.0f, requested_space_before - previous_space_after);
            };

            for (std::size_t block_index = 0; block_index < source_blocks.size(); ++block_index) {
                const MeasuredBlock& current_block = source_blocks[block_index];
                const bool is_at_top_of_empty_slice = result.top_placed_blocks.empty();
                const float remaining_height = std::max(0.0f, available_height_in_points - running_offset_y);

                if (const auto* paragraph = std::get_if<MeasuredParagraph>(&current_block.block_element)) {
                    const float effective_space_before =
                        resolve_cell_block_space_before(paragraph->space_before_in_points);

                    const ParagraphSplitDecision split_decision = decide_paragraph_line_split(
                        *paragraph,
                        effective_space_before,
                        remaining_height,
                        is_at_top_of_empty_slice,
                        true,
                        force_forward_progress
                    );

                    if (split_decision.move_whole_paragraph_to_next_page == true) {
                        for (std::size_t remainder_index = block_index; remainder_index < source_blocks.size(); ++remainder_index) {
                            result.remaining_blocks.push_back(source_blocks[remainder_index]);
                        }
                        break;
                    }

                    if (split_decision.forced_forward_progress == true) {
                        execution_context.record_diagnostic(
                            DiagnosticSeverityLevel::Warning,
                            "LayoutPaginator",
                            "A paragraph inside a table cell exceeds the available height; forcing a split to ensure progress."
                        );
                    }

                    const std::size_t total_lines = paragraph->measured_lines.size();
                    const bool is_complete = (split_decision.fitted_line_count == total_lines);
                    const float applied_space_after = is_complete ? paragraph->space_after_in_points : 0.0f;

                    PaginatedParagraphFragment fragment = build_paragraph_fragment(
                        *paragraph,
                        0,
                        split_decision.fitted_line_count,
                        effective_space_before,
                        applied_space_after,
                        true,
                        is_complete
                    );

                    const float content_plus_before =
                        fragment.applied_space_before_in_points + fragment.fragment_lines_height_in_points;
                    const float occupied_height = std::min(
                        std::max(remaining_height, content_plus_before),
                        content_plus_before + fragment.applied_space_after_in_points
                    );

                    PlacedContentBlock placed;
                    placed.offset_from_container_top_in_points = running_offset_y;
                    placed.occupied_height_in_points = occupied_height;
                    placed.block_fragment = std::move(fragment);
                    result.top_placed_blocks.push_back(std::move(placed));
                    result.placed_any_content = true;
                    running_offset_y = running_offset_y + occupied_height;

                    if (is_complete == false) {
                        MeasuredBlock remainder_block;
                        remainder_block.block_element = build_remaining_paragraph(*paragraph, split_decision.fitted_line_count);
                        result.remaining_blocks.push_back(std::move(remainder_block));
                        for (std::size_t remainder_index = block_index + 1; remainder_index < source_blocks.size(); ++remainder_index) {
                            result.remaining_blocks.push_back(source_blocks[remainder_index]);
                        }
                        break;
                    }
                } else if (const auto* image = std::get_if<MeasuredImage>(&current_block.block_element)) {
                    if (image->is_floating == true) {
                        continue;
                    }

                    const float effective_space_before =
                        resolve_cell_block_space_before(image->space_before_in_points);
                    const float required_content_height = effective_space_before + image->measured_height_in_points;

                    if (required_content_height > remaining_height + PAGINATION_HEIGHT_EPSILON_IN_POINTS) {
                        if (is_at_top_of_empty_slice == true && force_forward_progress == true) {
                            execution_context.record_diagnostic(
                                DiagnosticSeverityLevel::Warning,
                                "LayoutPaginator",
                                "An image inside a table cell exceeds the available height; forcing placement to ensure progress."
                            );
                        } else {
                            for (std::size_t remainder_index = block_index; remainder_index < source_blocks.size(); ++remainder_index) {
                                result.remaining_blocks.push_back(source_blocks[remainder_index]);
                            }
                            break;
                        }
                    }

                    PaginatedImageBlock image_block = build_paginated_image_block(
                        *image,
                        effective_space_before,
                        image->space_after_in_points
                    );
                    const float occupied_height = std::min(
                        std::max(remaining_height, required_content_height),
                        required_content_height + image_block.applied_space_after_in_points
                    );

                    PlacedContentBlock placed;
                    placed.offset_from_container_top_in_points = running_offset_y;
                    placed.occupied_height_in_points = occupied_height;
                    placed.block_fragment = std::move(image_block);
                    result.top_placed_blocks.push_back(std::move(placed));
                    result.placed_any_content = true;
                    running_offset_y = running_offset_y + occupied_height;
                } else if (const auto* nested_table = std::get_if<MeasuredTable>(&current_block.block_element)) {
                    const float effective_space_before =
                        resolve_cell_block_space_before(nested_table->space_before_in_points);

                    PaginatedTableFragment nested_fragment;
                    nested_fragment.relative_coordinate_x = nested_table->relative_coordinate_x;
                    nested_fragment.total_table_width_in_points = nested_table->total_table_width_in_points;
                    nested_fragment.applied_space_before_in_points = effective_space_before;
                    nested_fragment.resolved_cell_spacing_in_points = nested_table->resolved_cell_spacing_in_points;
                    nested_fragment.has_border_lines = nested_table->has_border_lines;
                    nested_fragment.border_line_thickness = nested_table->border_line_thickness;
                    nested_fragment.borders = nested_table->borders;
                    nested_fragment.resolved_column_widths = nested_table->resolved_column_widths;
                    nested_fragment.is_first_fragment_of_table = true;
                    nested_fragment.is_table_valid = nested_table->is_table_valid;
                    nested_fragment.extension_attributes = nested_table->extension_attributes;

                    float nested_rows_height = 0.0f;
                    std::size_t split_row_index = nested_table->measured_rows.size();
                    std::optional<MeasuredTableRow> partial_remainder_row;

                    for (std::size_t row_index = 0; row_index < nested_table->measured_rows.size(); ++row_index) {
                        const MeasuredTableRow& nested_row = nested_table->measured_rows[row_index];
                        const float available_for_nested_row = std::max(
                            0.0f,
                            remaining_height - effective_space_before - nested_rows_height
                        );

                        if (nested_row.resolved_row_height_in_points <= available_for_nested_row + PAGINATION_HEIGHT_EPSILON_IN_POINTS) {
                            nested_fragment.row_fragments.push_back(convert_unsplit_table_row_to_fragment(nested_row, false));
                            nested_rows_height = nested_rows_height + nested_row.resolved_row_height_in_points;
                        } else if (nested_row.cannot_split_across_pages == false
                                   && available_for_nested_row > PAGINATION_HEIGHT_EPSILON_IN_POINTS) {
                            const bool force_nested = (is_at_top_of_empty_slice == true
                                && nested_fragment.row_fragments.empty() == true
                                && force_forward_progress == true);
                            SynchronousRowSplitResult nested_split = split_table_row_synchronously(
                                nested_row,
                                available_for_nested_row,
                                true,
                                force_nested,
                                execution_context
                            );
                            if (nested_split.placed_any_content == true) {
                                nested_rows_height = nested_rows_height
                                    + nested_split.top_row_fragment.resolved_row_fragment_height_in_points;
                                nested_fragment.row_fragments.push_back(std::move(nested_split.top_row_fragment));
                                partial_remainder_row = std::move(nested_split.remaining_row);
                                split_row_index = row_index + 1;
                                break;
                            } else {
                                split_row_index = row_index;
                                break;
                            }
                        } else if (is_at_top_of_empty_slice == true
                                   && nested_fragment.row_fragments.empty() == true
                                   && force_forward_progress == true) {
                            execution_context.record_diagnostic(
                                DiagnosticSeverityLevel::Warning,
                                "LayoutPaginator",
                                "A nested table row exceeds the available height; forcing placement to ensure progress."
                            );
                            nested_fragment.row_fragments.push_back(convert_unsplit_table_row_to_fragment(nested_row, false));
                            nested_rows_height = nested_rows_height + nested_row.resolved_row_height_in_points;
                            split_row_index = row_index + 1;
                            break;
                        } else {
                            split_row_index = row_index;
                            break;
                        }
                    }

                    if (nested_fragment.row_fragments.empty() == true && nested_table->measured_rows.empty() == false) {
                        for (std::size_t remainder_index = block_index; remainder_index < source_blocks.size(); ++remainder_index) {
                            result.remaining_blocks.push_back(source_blocks[remainder_index]);
                        }
                        break;
                    }

                    const bool is_nested_table_complete =
                        (split_row_index >= nested_table->measured_rows.size())
                        && (partial_remainder_row.has_value() == false);

                    nested_fragment.fragment_rows_height_in_points = nested_rows_height;
                    nested_fragment.applied_space_after_in_points =
                        is_nested_table_complete ? nested_table->space_after_in_points : 0.0f;
                    nested_fragment.is_last_fragment_of_table = is_nested_table_complete;

                    const float content_plus_before = effective_space_before + nested_rows_height;
                    const float occupied_height = std::min(
                        std::max(remaining_height, content_plus_before),
                        content_plus_before + nested_fragment.applied_space_after_in_points
                    );

                    PlacedContentBlock placed;
                    placed.offset_from_container_top_in_points = running_offset_y;
                    placed.occupied_height_in_points = occupied_height;
                    placed.block_fragment = std::move(nested_fragment);
                    result.top_placed_blocks.push_back(std::move(placed));
                    result.placed_any_content = true;
                    running_offset_y = running_offset_y + occupied_height;

                    if (is_nested_table_complete == false) {
                        MeasuredTable remainder_table = *nested_table;
                        remainder_table.space_before_in_points = 0.0f;
                        remainder_table.measured_rows.clear();
                        if (partial_remainder_row.has_value() == true) {
                            remainder_table.measured_rows.push_back(std::move(*partial_remainder_row));
                        }
                        for (std::size_t next_row_index = split_row_index; next_row_index < nested_table->measured_rows.size(); ++next_row_index) {
                            remainder_table.measured_rows.push_back(nested_table->measured_rows[next_row_index]);
                        }

                        float recalculated_remainder_table_height = 0.0f;
                        for (const MeasuredTableRow& remainder_table_row : remainder_table.measured_rows) {
                            recalculated_remainder_table_height = recalculated_remainder_table_height
                                + remainder_table_row.resolved_row_height_in_points;
                        }
                        if (remainder_table.measured_rows.size() > 1) {
                            recalculated_remainder_table_height = recalculated_remainder_table_height
                                + static_cast<float>(remainder_table.measured_rows.size() - 1)
                                * remainder_table.resolved_cell_spacing_in_points;
                        }
                        remainder_table.total_table_height_in_points = recalculated_remainder_table_height;

                        MeasuredBlock remainder_block;
                        remainder_block.block_element = std::move(remainder_table);
                        result.remaining_blocks.push_back(std::move(remainder_block));
                        for (std::size_t remainder_index = block_index + 1; remainder_index < source_blocks.size(); ++remainder_index) {
                            result.remaining_blocks.push_back(source_blocks[remainder_index]);
                        }
                        break;
                    }
                }
            }

            result.consumed_top_height_in_points = running_offset_y;
            return result;
        }

        float calculate_minimum_first_slice_height_for_paragraph(
            const MeasuredParagraph& paragraph,
            float effective_space_before_in_points
        ) {
            const std::size_t total_lines = paragraph.measured_lines.size();
            if (total_lines == 0) {
                return effective_space_before_in_points;
            }

            const bool keep_lines_enabled = paragraph.pagination_rules.has_value()
                && paragraph.pagination_rules->keep_lines == true;
            const bool widow_orphan_enabled = paragraph.pagination_rules.has_value()
                && paragraph.pagination_rules->widow_orphan_control == true;

            if (keep_lines_enabled == true || (widow_orphan_enabled == true && total_lines <= 3)) {
                return effective_space_before_in_points + paragraph.total_lines_height_in_points;
            }

            const std::size_t minimum_lines_required = (widow_orphan_enabled == true && total_lines >= 2) ? 2 : 1;
            return effective_space_before_in_points
                + calculate_sum_of_line_heights(paragraph.measured_lines, 0, minimum_lines_required);
        }

        float calculate_minimum_first_slice_height_for_table(
            const MeasuredTable& table,
            float effective_space_before_in_points
        ) {
            if (table.measured_rows.empty() == true) {
                return effective_space_before_in_points;
            }

            float minimum_height = effective_space_before_in_points;
            std::size_t first_body_row_index = 0;
            while (first_body_row_index < table.measured_rows.size()
                   && table.measured_rows[first_body_row_index].is_header_row == true) {
                minimum_height = minimum_height + table.measured_rows[first_body_row_index].resolved_row_height_in_points;
                first_body_row_index = first_body_row_index + 1;
            }

            if (first_body_row_index < table.measured_rows.size()) {
                std::size_t scan_continuation_index = first_body_row_index + 1;
                if (scan_continuation_index < table.measured_rows.size()
                    && table.measured_rows[scan_continuation_index].has_active_row_span_continuation == true) {
                    float spanned_group_total_height =
                        table.measured_rows[first_body_row_index].resolved_row_height_in_points;
                    while (scan_continuation_index < table.measured_rows.size()
                           && table.measured_rows[scan_continuation_index].has_active_row_span_continuation == true) {
                        spanned_group_total_height = spanned_group_total_height
                            + table.measured_rows[scan_continuation_index].resolved_row_height_in_points;
                        scan_continuation_index = scan_continuation_index + 1;
                    }
                    minimum_height = minimum_height + spanned_group_total_height;
                } else {
                    const MeasuredTableRow& first_body_row = table.measured_rows[first_body_row_index];
                    if (first_body_row.cannot_split_across_pages == true) {
                        minimum_height = minimum_height + first_body_row.resolved_row_height_in_points;
                    } else {
                        float minimum_row_first_line = 0.0f;
                        for (const MeasuredTableCell& cell : first_body_row.measured_cells) {
                            if (cell.row_span == 0) {
                                continue;
                            }
                            float cell_minimum = cell.padding_top_in_points + cell.padding_bottom_in_points;
                            if (cell.measured_blocks.empty() == false) {
                                if (const auto* cell_paragraph = std::get_if<MeasuredParagraph>(&cell.measured_blocks.front().block_element)) {
                                    cell_minimum = cell_minimum
                                        + calculate_minimum_first_slice_height_for_paragraph(*cell_paragraph, cell_paragraph->space_before_in_points);
                                } else if (const auto* cell_image = std::get_if<MeasuredImage>(&cell.measured_blocks.front().block_element)) {
                                    if (cell_image->is_floating == false) {
                                        cell_minimum = cell_minimum + cell_image->space_before_in_points + cell_image->measured_height_in_points;
                                    }
                                }
                            }
                            if (cell_minimum > minimum_row_first_line) {
                                minimum_row_first_line = cell_minimum;
                            }
                        }
                        if (minimum_row_first_line <= 0.0f) {
                            minimum_row_first_line = first_body_row.resolved_row_height_in_points;
                        }
                        minimum_height = minimum_height
                            + std::min(first_body_row.resolved_row_height_in_points, minimum_row_first_line);
                    }
                }
            }
            return minimum_height;
        }

        bool should_push_keep_with_next_chain_to_new_page(
            const std::vector<MeasuredBlock>& body_blocks,
            std::size_t start_block_index,
            const SectionPageCursorState& cursor_state
        ) {
            if (cursor_state.is_current_page_empty_of_flow_blocks() == true) {
                return false;
            }

            const float remaining_height = cursor_state.get_remaining_height_in_points();
            const float page_last_space_after = cursor_state.get_last_placed_block_space_after_in_points();

            const auto* start_paragraph = std::get_if<MeasuredParagraph>(&body_blocks[start_block_index].block_element);
            const auto* start_image = std::get_if<MeasuredImage>(&body_blocks[start_block_index].block_element);

            if (start_paragraph != nullptr) {
                if (start_paragraph->pagination_rules.has_value() == false
                    || start_paragraph->pagination_rules->keep_with_next == false
                    || start_paragraph->pagination_rules->page_break_before == true) {
                    return false;
                }
                const float start_effective_before =
                    std::max(0.0f, start_paragraph->space_before_in_points - page_last_space_after);
                const float start_full_content_height =
                    start_effective_before + start_paragraph->total_lines_height_in_points;
                if (start_full_content_height > remaining_height + PAGINATION_HEIGHT_EPSILON_IN_POINTS) {
                    return false;
                }
            } else if (start_image != nullptr) {
                if (start_image->is_floating == true
                    || start_image->extension_attributes.get_boolean_or("keep_with_next", false) == false
                    || start_image->extension_attributes.get_boolean_or("page_break_before", false) == true) {
                    return false;
                }
                const float start_effective_before =
                    std::max(0.0f, start_image->space_before_in_points - page_last_space_after);
                const float start_full_content_height =
                    start_effective_before + start_image->measured_height_in_points;
                if (start_full_content_height > remaining_height + PAGINATION_HEIGHT_EPSILON_IN_POINTS) {
                    return false;
                }
            } else {
                return false;
            }

            float chain_required_height = 0.0f;
            float previous_space_after_in_chain = page_last_space_after;
            bool found_following_anchor = false;

            for (std::size_t candidate_index = start_block_index; candidate_index < body_blocks.size(); ++candidate_index) {
                const MeasuredBlock& candidate_block = body_blocks[candidate_index];

                if (const auto* candidate_paragraph = std::get_if<MeasuredParagraph>(&candidate_block.block_element)) {
                    if (candidate_index > start_block_index
                        && candidate_paragraph->pagination_rules.has_value()
                        && candidate_paragraph->pagination_rules->page_break_before == true) {
                        break;
                    }

                    const float effective_before =
                        std::max(0.0f, candidate_paragraph->space_before_in_points - previous_space_after_in_chain);

                    const bool continues_chain = candidate_paragraph->pagination_rules.has_value()
                        && candidate_paragraph->pagination_rules->keep_with_next == true
                        && candidate_paragraph->pagination_rules->page_break_after == false
                        && (candidate_index + 1 < body_blocks.size());

                    if (continues_chain == true) {
                        chain_required_height = chain_required_height
                            + effective_before
                            + candidate_paragraph->total_lines_height_in_points
                            + candidate_paragraph->space_after_in_points;
                        previous_space_after_in_chain = candidate_paragraph->space_after_in_points;
                    } else {
                        chain_required_height = chain_required_height
                            + calculate_minimum_first_slice_height_for_paragraph(*candidate_paragraph, effective_before);
                        found_following_anchor = true;
                        break;
                    }
                } else if (const auto* candidate_image = std::get_if<MeasuredImage>(&candidate_block.block_element)) {
                    if (candidate_image->is_floating == true) {
                        continue;
                    }
                    if (candidate_index > start_block_index
                        && candidate_image->extension_attributes.get_boolean_or("page_break_before", false) == true) {
                        break;
                    }

                    const float effective_before =
                        std::max(0.0f, candidate_image->space_before_in_points - previous_space_after_in_chain);

                    const bool continues_chain =
                        candidate_image->extension_attributes.get_boolean_or("keep_with_next", false) == true
                        && candidate_image->extension_attributes.get_boolean_or("page_break_after", false) == false
                        && (candidate_index + 1 < body_blocks.size());

                    if (continues_chain == true) {
                        chain_required_height = chain_required_height
                            + effective_before
                            + candidate_image->measured_height_in_points
                            + candidate_image->space_after_in_points;
                        previous_space_after_in_chain = candidate_image->space_after_in_points;
                    } else {
                        chain_required_height = chain_required_height
                            + effective_before
                            + candidate_image->measured_height_in_points;
                        found_following_anchor = true;
                        break;
                    }
                } else if (const auto* candidate_table = std::get_if<MeasuredTable>(&candidate_block.block_element)) {
                    const float effective_before =
                        std::max(0.0f, candidate_table->space_before_in_points - previous_space_after_in_chain);
                    chain_required_height = chain_required_height
                        + calculate_minimum_first_slice_height_for_table(*candidate_table, effective_before);
                    found_following_anchor = true;
                    break;
                }
            }

            if (found_following_anchor == false) {
                return false;
            }

            return chain_required_height > remaining_height + PAGINATION_HEIGHT_EPSILON_IN_POINTS;
        }

        void paginate_body_paragraph(
            const MeasuredParagraph& source_paragraph,
            SectionPageCursorState& cursor_state,
            PaginationExecutionContext& execution_context
        ) {
            cursor_state.flush_pending_page_break_if_needed();

            const bool has_page_break_before = source_paragraph.pagination_rules.has_value()
                && source_paragraph.pagination_rules->page_break_before == true;
            if (has_page_break_before == true && cursor_state.is_current_page_empty_of_flow_blocks() == false) {
                cursor_state.start_new_page(false);
            }

            if (source_paragraph.extension_attributes.get_boolean_or("is_floating_textbox", false) == true) {
                PaginatedFloatingTextBoxParagraph floating_paragraph_entry;
                floating_paragraph_entry.paragraph_fragment = build_paragraph_fragment(
                    source_paragraph,
                    0,
                    source_paragraph.measured_lines.size(),
                    source_paragraph.space_before_in_points,
                    source_paragraph.space_after_in_points,
                    true,
                    true
                );
                floating_paragraph_entry.anchor_offset_from_content_top_in_points =
                    cursor_state.get_current_page().used_content_height_in_points;
                floating_paragraph_entry.textbox_group_id =
                    source_paragraph.extension_attributes.get_integer_or("floating_textbox_group_id", 0);
                floating_paragraph_entry.offset_x_in_points =
                    source_paragraph.extension_attributes.get_float_or("floating_offset_x_in_points", 0.0f);
                floating_paragraph_entry.offset_y_in_points =
                    source_paragraph.extension_attributes.get_float_or("floating_offset_y_in_points", 0.0f);
                floating_paragraph_entry.box_width_in_points =
                    source_paragraph.extension_attributes.get_float_or("floating_width_in_points", 0.0f);
                floating_paragraph_entry.box_height_in_points =
                    source_paragraph.extension_attributes.get_float_or("floating_height_in_points", 0.0f);
                floating_paragraph_entry.relative_from_horizontal =
                    source_paragraph.extension_attributes.get_string_or("floating_relative_from_horizontal", "column");
                floating_paragraph_entry.relative_from_vertical =
                    source_paragraph.extension_attributes.get_string_or("floating_relative_from_vertical", "paragraph");
                floating_paragraph_entry.inset_left_in_points =
                    source_paragraph.extension_attributes.get_float_or("floating_inset_left_in_points", 0.0f);
                floating_paragraph_entry.inset_right_in_points =
                    source_paragraph.extension_attributes.get_float_or("floating_inset_right_in_points", 0.0f);
                floating_paragraph_entry.inset_top_in_points =
                    source_paragraph.extension_attributes.get_float_or("floating_inset_top_in_points", 0.0f);
                floating_paragraph_entry.inset_bottom_in_points =
                    source_paragraph.extension_attributes.get_float_or("floating_inset_bottom_in_points", 0.0f);
                floating_paragraph_entry.align_horizontal =
                    source_paragraph.extension_attributes.get_string_or("floating_align_horizontal", "");
                floating_paragraph_entry.align_vertical =
                    source_paragraph.extension_attributes.get_string_or("floating_align_vertical", "");

                cursor_state.get_current_page().floating_paragraphs.push_back(std::move(floating_paragraph_entry));
                return;
            }

            const bool has_page_break_after = source_paragraph.pagination_rules.has_value()
                && source_paragraph.pagination_rules->page_break_after == true;
            const bool paragraph_is_visually_empty = is_paragraph_visually_empty(source_paragraph);

            // Tránh sinh trang trắng khi một đoạn trống chỉ chứa ngắt trang vừa tràn sang đầu trang mới
            if (paragraph_is_visually_empty == true
                && has_page_break_after == true
                && cursor_state.is_current_page_empty_of_flow_blocks() == true
                && cursor_state.current_page_started_by_automatic_overflow == true) {
                return;
            }

            MeasuredParagraph working_paragraph = source_paragraph;
            bool is_first_fragment = true;

            while (true) {
                execution_context.current_page_number_hint =
                    execution_context.paginated_document.pages.size() + cursor_state.section_pages.size();

                const bool is_empty_page = cursor_state.is_current_page_empty_of_flow_blocks();
                const float remaining_height = cursor_state.get_remaining_height_in_points();
                const float effective_space_before =
                    (is_first_fragment == false)
                        ? 0.0f
                        : cursor_state.resolve_effective_space_before_in_points(working_paragraph.space_before_in_points);

                if (working_paragraph.measured_lines.empty() == true) {
                    PaginatedParagraphFragment empty_fragment = build_paragraph_fragment(
                        working_paragraph,
                        0,
                        0,
                        effective_space_before,
                        working_paragraph.space_after_in_points,
                        is_first_fragment,
                        true
                    );
                    const float occupied_height = std::min(
                        remaining_height,
                        effective_space_before + working_paragraph.space_after_in_points
                    );
                    PlacedContentBlock placed;
                    placed.offset_from_container_top_in_points = cursor_state.get_current_page().used_content_height_in_points;
                    placed.occupied_height_in_points = occupied_height;
                    placed.block_fragment = std::move(empty_fragment);
                    cursor_state.get_current_page().placed_blocks.push_back(std::move(placed));
                    cursor_state.get_current_page().used_content_height_in_points =
                        cursor_state.get_current_page().used_content_height_in_points + occupied_height;
                    break;
                }

                const ParagraphSplitDecision split_decision = decide_paragraph_line_split(
                    working_paragraph,
                    effective_space_before,
                    remaining_height,
                    is_empty_page,
                    true,
                    true
                );

                if (split_decision.move_whole_paragraph_to_next_page == true) {
                    cursor_state.start_new_page(true);
                    if (paragraph_is_visually_empty == true && has_page_break_after == true) {
                        return;
                    }
                    continue;
                }

                if (split_decision.forced_forward_progress == true) {
                    execution_context.record_diagnostic(
                        DiagnosticSeverityLevel::Warning,
                        "LayoutPaginator",
                        "A paragraph line or keep-together group exceeds the page height; forcing a split to prevent an infinite loop."
                    );
                }

                const std::size_t total_lines = working_paragraph.measured_lines.size();
                const bool is_last_fragment = (split_decision.fitted_line_count == total_lines);
                const float applied_space_after = is_last_fragment ? working_paragraph.space_after_in_points : 0.0f;

                PaginatedParagraphFragment fragment = build_paragraph_fragment(
                    working_paragraph,
                    0,
                    split_decision.fitted_line_count,
                    effective_space_before,
                    applied_space_after,
                    is_first_fragment,
                    is_last_fragment
                );

                const float content_plus_before =
                    fragment.applied_space_before_in_points + fragment.fragment_lines_height_in_points;
                const float occupied_height = std::min(
                    std::max(remaining_height, content_plus_before),
                    content_plus_before + fragment.applied_space_after_in_points
                );

                PlacedContentBlock placed;
                placed.offset_from_container_top_in_points = cursor_state.get_current_page().used_content_height_in_points;
                placed.occupied_height_in_points = occupied_height;
                placed.block_fragment = std::move(fragment);
                cursor_state.get_current_page().placed_blocks.push_back(std::move(placed));
                cursor_state.get_current_page().used_content_height_in_points =
                    cursor_state.get_current_page().used_content_height_in_points + occupied_height;

                if (is_last_fragment == true) {
                    break;
                }

                working_paragraph = build_remaining_paragraph(working_paragraph, split_decision.fitted_line_count);
                is_first_fragment = false;
                cursor_state.start_new_page(true);
            }

            if (has_page_break_after == true) {
                cursor_state.pending_page_break_before_next_block = true;
            }
        }

        void paginate_body_image(
            const MeasuredImage& source_image,
            SectionPageCursorState& cursor_state,
            PaginationExecutionContext& execution_context
        ) {
            cursor_state.flush_pending_page_break_if_needed();

            const bool has_page_break_before =
                source_image.extension_attributes.get_boolean_or("page_break_before", false);
            if (has_page_break_before == true
                && source_image.is_floating == false
                && cursor_state.is_current_page_empty_of_flow_blocks() == false) {
                cursor_state.start_new_page(false);
            }

            execution_context.current_page_number_hint =
                execution_context.paginated_document.pages.size() + cursor_state.section_pages.size();

            if (source_image.is_floating == true) {
                PaginatedFloatingImage floating_image;
                floating_image.image_file_path = source_image.image_file_path;
                floating_image.relative_coordinate_x = source_image.relative_coordinate_x;
                floating_image.anchor_offset_from_content_top_in_points =
                    cursor_state.get_current_page().used_content_height_in_points;
                floating_image.measured_width_in_points = source_image.measured_width_in_points;
                floating_image.measured_height_in_points = source_image.measured_height_in_points;
                floating_image.rotation_degrees = source_image.rotation_degrees;
                if (source_image.floating_properties.has_value() == true) {
                    floating_image.floating_properties = *source_image.floating_properties;
                }
                floating_image.is_layout_valid = source_image.is_layout_valid;
                floating_image.diagnostic_error_message = source_image.diagnostic_error_message;
                floating_image.extension_attributes = source_image.extension_attributes;
                cursor_state.get_current_page().floating_images.push_back(std::move(floating_image));
                return;
            }

            float effective_space_before =
                cursor_state.resolve_effective_space_before_in_points(source_image.space_before_in_points);
            float remaining_height = cursor_state.get_remaining_height_in_points();
            float required_content_height = effective_space_before + source_image.measured_height_in_points;

            if (required_content_height > remaining_height + PAGINATION_HEIGHT_EPSILON_IN_POINTS) {
                if (cursor_state.is_current_page_empty_of_flow_blocks() == false) {
                    cursor_state.start_new_page(true);
                    effective_space_before = 0.0f;
                    remaining_height = cursor_state.get_remaining_height_in_points();
                    required_content_height = source_image.measured_height_in_points;
                }
                if (required_content_height > remaining_height + PAGINATION_HEIGHT_EPSILON_IN_POINTS) {
                    execution_context.record_diagnostic(
                        DiagnosticSeverityLevel::Warning,
                        "LayoutPaginator",
                        "An image exceeds the page content height; forcing placement at the top of a new page."
                    );
                }
            }

            PaginatedImageBlock image_block = build_paginated_image_block(
                source_image,
                effective_space_before,
                source_image.space_after_in_points
            );
            const float occupied_height = std::min(
                std::max(remaining_height, required_content_height),
                required_content_height + image_block.applied_space_after_in_points
            );

            PlacedContentBlock placed;
            placed.offset_from_container_top_in_points = cursor_state.get_current_page().used_content_height_in_points;
            placed.occupied_height_in_points = occupied_height;
            placed.block_fragment = std::move(image_block);
            cursor_state.get_current_page().placed_blocks.push_back(std::move(placed));
            cursor_state.get_current_page().used_content_height_in_points =
                cursor_state.get_current_page().used_content_height_in_points + occupied_height;

            if (source_image.extension_attributes.get_boolean_or("page_break_after", false) == true) {
                cursor_state.pending_page_break_before_next_block = true;
            }
        }

        PaginatedTableFragment create_empty_table_fragment_shell(
            const MeasuredTable& source_table,
            float applied_space_before_in_points,
            bool is_first_fragment_of_table
        ) {
            PaginatedTableFragment shell;
            shell.relative_coordinate_x = source_table.relative_coordinate_x;
            shell.total_table_width_in_points = source_table.total_table_width_in_points;
            shell.applied_space_before_in_points = applied_space_before_in_points;
            shell.fragment_rows_height_in_points = 0.0f;
            shell.applied_space_after_in_points = 0.0f;
            shell.resolved_cell_spacing_in_points = source_table.resolved_cell_spacing_in_points;
            shell.has_border_lines = source_table.has_border_lines;
            shell.border_line_thickness = source_table.border_line_thickness;
            shell.borders = source_table.borders;
            shell.resolved_column_widths = source_table.resolved_column_widths;
            shell.is_first_fragment_of_table = is_first_fragment_of_table;
            shell.is_last_fragment_of_table = false;
            shell.is_table_valid = source_table.is_table_valid;
            shell.extension_attributes = source_table.extension_attributes;
            return shell;
        }

        void commit_table_fragment_to_current_page(
            PaginatedTableFragment&& table_fragment,
            bool is_last_fragment_of_table,
            float table_space_after_in_points,
            SectionPageCursorState& cursor_state
        ) {
            table_fragment.is_last_fragment_of_table = is_last_fragment_of_table;
            table_fragment.applied_space_after_in_points =
                is_last_fragment_of_table ? table_space_after_in_points : 0.0f;

            const float remaining_height = cursor_state.get_remaining_height_in_points();
            const float content_plus_before =
                table_fragment.applied_space_before_in_points + table_fragment.fragment_rows_height_in_points;
            const float occupied_height = std::min(
                std::max(remaining_height, content_plus_before),
                content_plus_before + table_fragment.applied_space_after_in_points
            );

            PlacedContentBlock placed;
            placed.offset_from_container_top_in_points = cursor_state.get_current_page().used_content_height_in_points;
            placed.occupied_height_in_points = occupied_height;
            placed.block_fragment = std::move(table_fragment);
            cursor_state.get_current_page().placed_blocks.push_back(std::move(placed));
            cursor_state.get_current_page().used_content_height_in_points =
                cursor_state.get_current_page().used_content_height_in_points + occupied_height;
        }

        void paginate_body_table(
            const MeasuredTable& source_table,
            SectionPageCursorState& cursor_state,
            PaginationExecutionContext& execution_context
        ) {
            cursor_state.flush_pending_page_break_if_needed();
            execution_context.current_page_number_hint =
                execution_context.paginated_document.pages.size() + cursor_state.section_pages.size();

            if (source_table.measured_rows.empty() == true) {
                return;
            }

            const float full_page_content_height = cursor_state.source_section.content_area_height_in_points;

            std::size_t header_row_count = 0;
            float header_rows_total_height = 0.0f;
            while (header_row_count < source_table.measured_rows.size()
                   && source_table.measured_rows[header_row_count].is_header_row == true) {
                header_rows_total_height = header_rows_total_height
                    + source_table.measured_rows[header_row_count].resolved_row_height_in_points;
                header_row_count = header_row_count + 1;
            }

            bool repeat_header_rows_on_continuation = (header_row_count > 0)
                && (header_row_count < source_table.measured_rows.size());
            if (repeat_header_rows_on_continuation == true
                && source_table.measured_rows[header_row_count].has_active_row_span_continuation == true) {
                repeat_header_rows_on_continuation = false;
                execution_context.record_diagnostic(
                    DiagnosticSeverityLevel::Warning,
                    "LayoutPaginator",
                    "A table header row is vertically merged (row_span) with a data row; disabling header repetition on subsequent pages."
                );
            }
            if (repeat_header_rows_on_continuation == true
                && header_rows_total_height >= full_page_content_height * MAXIMUM_REPEATED_HEADER_HEIGHT_RATIO) {
                repeat_header_rows_on_continuation = false;
                execution_context.record_diagnostic(
                    DiagnosticSeverityLevel::Warning,
                    "LayoutPaginator",
                    "The table header group exceeds 75% of the page height; disabling header repetition to preserve space for data."
                );
            }

            float initial_space_before =
                cursor_state.resolve_effective_space_before_in_points(source_table.space_before_in_points);
            if (cursor_state.is_current_page_empty_of_flow_blocks() == false) {
                const float minimum_table_start_height =
                    calculate_minimum_first_slice_height_for_table(source_table, initial_space_before);
                if (minimum_table_start_height > cursor_state.get_remaining_height_in_points() + PAGINATION_HEIGHT_EPSILON_IN_POINTS) {
                    cursor_state.start_new_page(true);
                    initial_space_before = 0.0f;
                }
            }

            std::vector<TableRowGroup> row_groups;
            std::size_t scan_row_index = 0;
            while (scan_row_index < source_table.measured_rows.size()) {
                TableRowGroup group;
                group.row_indices.push_back(scan_row_index);
                group.total_group_height_in_points = source_table.measured_rows[scan_row_index].resolved_row_height_in_points;
                scan_row_index = scan_row_index + 1;

                while (scan_row_index < source_table.measured_rows.size()
                       && source_table.measured_rows[scan_row_index].has_active_row_span_continuation == true) {
                    group.row_indices.push_back(scan_row_index);
                    group.total_group_height_in_points = group.total_group_height_in_points
                        + source_table.measured_rows[scan_row_index].resolved_row_height_in_points;
                    group.contains_row_span_continuation = true;
                    scan_row_index = scan_row_index + 1;
                }
                row_groups.push_back(std::move(group));
            }

            PaginatedTableFragment active_table_fragment =
                create_empty_table_fragment_shell(source_table, initial_space_before, true);
            bool active_fragment_has_non_repeated_rows = false;
            bool is_first_table_fragment = true;

            auto get_available_height_in_active_fragment = [&]() -> float {
                const float used_by_active_fragment = active_table_fragment.applied_space_before_in_points
                    + active_table_fragment.fragment_rows_height_in_points;
                return std::max(0.0f, cursor_state.get_remaining_height_in_points() - used_by_active_fragment);
            };

            auto advance_to_next_page_for_table = [&](bool should_attach_repeated_headers) {
                if (active_table_fragment.row_fragments.empty() == false) {
                    commit_table_fragment_to_current_page(
                        std::move(active_table_fragment),
                        false,
                        0.0f,
                        cursor_state
                    );
                    is_first_table_fragment = false;
                }
                cursor_state.start_new_page(true);
                execution_context.current_page_number_hint =
                    execution_context.paginated_document.pages.size() + cursor_state.section_pages.size();

                active_table_fragment = create_empty_table_fragment_shell(source_table, 0.0f, is_first_table_fragment);
                active_fragment_has_non_repeated_rows = false;

                if (should_attach_repeated_headers == true && repeat_header_rows_on_continuation == true) {
                    for (std::size_t header_index = 0; header_index < header_row_count; ++header_index) {
                        const MeasuredTableRow& header_row = source_table.measured_rows[header_index];
                        active_table_fragment.row_fragments.push_back(
                            convert_unsplit_table_row_to_fragment(header_row, true)
                        );
                        active_table_fragment.fragment_rows_height_in_points =
                            active_table_fragment.fragment_rows_height_in_points
                            + header_row.resolved_row_height_in_points;
                    }
                }
            };

            auto place_single_row_with_synchronous_splitting = [&](
                const MeasuredTableRow& source_row,
                bool mark_top_forced_row_span_break,
                bool mark_bottom_forced_row_span_break,
                bool is_part_of_initial_header_block
            ) {
                MeasuredTableRow working_row = source_row;
                bool is_first_fragment_of_row = true;

                while (true) {
                    const float available_row_height = get_available_height_in_active_fragment();
                    const bool is_fresh_page_for_table =
                        cursor_state.is_current_page_empty_of_flow_blocks()
                        && (active_fragment_has_non_repeated_rows == false);

                    if (working_row.resolved_row_height_in_points <= available_row_height + PAGINATION_HEIGHT_EPSILON_IN_POINTS) {
                        PaginatedTableRowFragment row_fragment = convert_unsplit_table_row_to_fragment(working_row, false);
                        row_fragment.is_first_fragment_of_row = is_first_fragment_of_row;
                        row_fragment.is_last_fragment_of_row = true;
                        row_fragment.has_forced_row_span_break_at_top =
                            mark_top_forced_row_span_break && is_first_fragment_of_row;
                        row_fragment.has_forced_row_span_break_at_bottom = mark_bottom_forced_row_span_break;

                        active_table_fragment.fragment_rows_height_in_points =
                            active_table_fragment.fragment_rows_height_in_points
                            + row_fragment.resolved_row_fragment_height_in_points;
                        active_table_fragment.row_fragments.push_back(std::move(row_fragment));
                        active_fragment_has_non_repeated_rows = true;
                        break;
                    }

                    if (working_row.cannot_split_across_pages == true) {
                        if (is_fresh_page_for_table == false) {
                            advance_to_next_page_for_table(!is_part_of_initial_header_block);
                            continue;
                        }
                        execution_context.record_diagnostic(
                            DiagnosticSeverityLevel::Warning,
                            "LayoutPaginator",
                            "A table row marked cannot_split_across_pages exceeds the page height; forcing a synchronized split to ensure progress."
                        );
                    }

                    SynchronousRowSplitResult row_split = split_table_row_synchronously(
                        working_row,
                        available_row_height,
                        is_first_fragment_of_row,
                        is_fresh_page_for_table,
                        execution_context
                    );

                    if (row_split.placed_any_content == false) {
                        if (is_fresh_page_for_table == false) {
                            advance_to_next_page_for_table(!is_part_of_initial_header_block);
                            continue;
                        }
                        execution_context.record_diagnostic(
                            DiagnosticSeverityLevel::Warning,
                            "LayoutPaginator",
                            "A table row cannot be split further on an empty page; forcing the entire row to be placed."
                        );
                        PaginatedTableRowFragment forced_fragment = convert_unsplit_table_row_to_fragment(working_row, false);
                        forced_fragment.is_first_fragment_of_row = is_first_fragment_of_row;
                        forced_fragment.is_last_fragment_of_row = true;
                        active_table_fragment.fragment_rows_height_in_points =
                            active_table_fragment.fragment_rows_height_in_points
                            + forced_fragment.resolved_row_fragment_height_in_points;
                        active_table_fragment.row_fragments.push_back(std::move(forced_fragment));
                        active_fragment_has_non_repeated_rows = true;
                        break;
                    }

                    row_split.top_row_fragment.has_forced_row_span_break_at_top =
                        mark_top_forced_row_span_break && is_first_fragment_of_row;
                    row_split.top_row_fragment.has_forced_row_span_break_at_bottom =
                        mark_bottom_forced_row_span_break && (row_split.remaining_row.has_value() == false);

                    active_table_fragment.fragment_rows_height_in_points =
                        active_table_fragment.fragment_rows_height_in_points
                        + row_split.top_row_fragment.resolved_row_fragment_height_in_points;
                    active_table_fragment.row_fragments.push_back(std::move(row_split.top_row_fragment));
                    active_fragment_has_non_repeated_rows = true;

                    if (row_split.remaining_row.has_value() == false) {
                        break;
                    }

                    working_row = std::move(*row_split.remaining_row);
                    is_first_fragment_of_row = false;
                    advance_to_next_page_for_table(!is_part_of_initial_header_block);
                }
            };

            const float usable_height_on_continuation_page = repeat_header_rows_on_continuation
                ? std::max(0.0f, full_page_content_height - header_rows_total_height)
                : full_page_content_height;

            for (const TableRowGroup& current_group : row_groups) {
                const bool is_part_of_initial_header =
                    (current_group.row_indices.front() < header_row_count);

                if (current_group.row_indices.size() == 1) {
                    const MeasuredTableRow& single_row = source_table.measured_rows[current_group.row_indices.front()];
                    place_single_row_with_synchronous_splitting(
                        single_row,
                        false,
                        false,
                        is_part_of_initial_header
                    );
                    continue;
                }

                const float available_for_group = get_available_height_in_active_fragment();
                if (current_group.total_group_height_in_points <= available_for_group + PAGINATION_HEIGHT_EPSILON_IN_POINTS) {
                    for (std::size_t row_index : current_group.row_indices) {
                        const MeasuredTableRow& group_row = source_table.measured_rows[row_index];
                        active_table_fragment.row_fragments.push_back(
                            convert_unsplit_table_row_to_fragment(group_row, false)
                        );
                        active_table_fragment.fragment_rows_height_in_points =
                            active_table_fragment.fragment_rows_height_in_points
                            + group_row.resolved_row_height_in_points;
                        active_fragment_has_non_repeated_rows = true;
                    }
                    continue;
                }

                const bool is_fresh_page_for_table =
                    cursor_state.is_current_page_empty_of_flow_blocks()
                    && (active_fragment_has_non_repeated_rows == false);

                if (is_fresh_page_for_table == false
                    && current_group.total_group_height_in_points <= usable_height_on_continuation_page + PAGINATION_HEIGHT_EPSILON_IN_POINTS) {
                    advance_to_next_page_for_table(!is_part_of_initial_header);
                    for (std::size_t row_index : current_group.row_indices) {
                        const MeasuredTableRow& group_row = source_table.measured_rows[row_index];
                        active_table_fragment.row_fragments.push_back(
                            convert_unsplit_table_row_to_fragment(group_row, false)
                        );
                        active_table_fragment.fragment_rows_height_in_points =
                            active_table_fragment.fragment_rows_height_in_points
                            + group_row.resolved_row_height_in_points;
                        active_fragment_has_non_repeated_rows = true;
                    }
                    continue;
                }

                execution_context.record_diagnostic(
                    DiagnosticSeverityLevel::Warning,
                    "LayoutPaginator",
                    "A vertically merged row group (row_span) exceeds an entire page; forcing a cross-page split and marking the boundary."
                );

                for (std::size_t position_in_group = 0; position_in_group < current_group.row_indices.size(); ++position_in_group) {
                    const std::size_t row_index = current_group.row_indices[position_in_group];
                    const MeasuredTableRow& group_row = source_table.measured_rows[row_index];
                    const std::size_t page_count_before = cursor_state.section_pages.size();

                    place_single_row_with_synchronous_splitting(
                        group_row,
                        false,
                        false,
                        is_part_of_initial_header
                    );

                    if (cursor_state.section_pages.size() > page_count_before
                        && position_in_group > 0
                        && active_table_fragment.row_fragments.empty() == false) {
                        for (PaginatedTableRowFragment& placed_row_fragment : active_table_fragment.row_fragments) {
                            if (placed_row_fragment.is_repeated_header_row == false
                                && placed_row_fragment.original_row_index == group_row.row_index) {
                                placed_row_fragment.has_forced_row_span_break_at_top = true;
                                break;
                            }
                        }
                    }
                }
            }

            if (active_table_fragment.row_fragments.empty() == false) {
                commit_table_fragment_to_current_page(
                    std::move(active_table_fragment),
                    true,
                    source_table.space_after_in_points,
                    cursor_state
                );
            }
        }

    } // namespace

    PaginatedDocument LayoutPaginator::paginate_measured_document(
        const MeasuredDocument& measured_document
    ) const {
        PaginatedDocument paginated_document;
        paginated_document.diagnostic_records = measured_document.diagnostic_records;
        paginated_document.has_critical_errors = measured_document.has_critical_errors;
        paginated_document.extension_attributes = measured_document.extension_attributes;

        PaginationExecutionContext execution_context{ paginated_document, 1 };

        if (measured_document.has_critical_errors == true) {
            execution_context.record_diagnostic(
                DiagnosticSeverityLevel::Warning,
                "LayoutPaginator",
                "Skipping pagination because an earlier phase reported a critical document error."
            );
            return paginated_document;
        }

        for (const MeasuredSection& current_section : measured_document.sections) {
            if (current_section.is_section_valid == false
                || current_section.content_area_width_in_points <= 0.0f
                || current_section.content_area_height_in_points <= 0.0f) {
                execution_context.record_diagnostic(
                    DiagnosticSeverityLevel::Critical,
                    "LayoutPaginator",
                    "The section is invalid or its content area is <= 0.0f; pagination is not possible."
                );
                continue;
            }

            SectionPageCursorState cursor_state(current_section);
            const std::vector<MeasuredBlock>& body_blocks = current_section.measured_body_blocks;

            for (std::size_t block_index = 0; block_index < body_blocks.size(); ++block_index) {
                cursor_state.flush_pending_page_break_if_needed();

                if (should_push_keep_with_next_chain_to_new_page(body_blocks, block_index, cursor_state) == true) {
                    cursor_state.start_new_page(true);
                }

                const MeasuredBlock& current_block = body_blocks[block_index];
                if (const auto* paragraph = std::get_if<MeasuredParagraph>(&current_block.block_element)) {
                    paginate_body_paragraph(*paragraph, cursor_state, execution_context);
                } else if (const auto* image = std::get_if<MeasuredImage>(&current_block.block_element)) {
                    paginate_body_image(*image, cursor_state, execution_context);
                } else if (const auto* table = std::get_if<MeasuredTable>(&current_block.block_element)) {
                    paginate_body_table(*table, cursor_state, execution_context);
                }
            }

            const std::size_t section_total_pages = cursor_state.section_pages.size();
            for (PaginatedPage& finalized_section_page : cursor_state.section_pages) {
                finalized_section_page.total_pages_within_section = section_total_pages;
                paginated_document.pages.push_back(std::move(finalized_section_page));
            }
        }

        paginated_document.total_page_count = paginated_document.pages.size();
        for (std::size_t page_index = 0; page_index < paginated_document.pages.size(); ++page_index) {
            PaginatedPage& current_page = paginated_document.pages[page_index];
            current_page.global_page_number = page_index + 1;
            current_page.is_even_page = ((current_page.global_page_number % 2) == 0);
        }

        std::ostringstream metric_stream;
        metric_stream << "TotalSections: " << measured_document.sections.size()
                      << " | TotalPages: " << paginated_document.total_page_count
                      << " | TotalDiagnostics: " << paginated_document.diagnostic_records.size();
        LayoutLogger::get_global_logger_instance().log_metric_entry("METRIC_PAGINATOR", metric_stream.str());

        return paginated_document;
    }

} // namespace CoreLogic