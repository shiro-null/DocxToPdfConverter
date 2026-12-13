#include "GeometryInvariantChecker.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>
#include <vector>

namespace VisualHarness {

    namespace {

        void append_violation(
            GeometryInvariantReport& report,
            std::size_t page_index,
            const std::string& element_type,
            std::size_t element_index,
            const std::string& message
        ) {
            report.passed = false;
            GeometryInvariantViolation violation;
            violation.page_index = page_index;
            violation.element_type = element_type;
            violation.element_index = element_index;
            violation.violation_message = message;
            report.violations.push_back(std::move(violation));
        }

        void check_finite_value(
            GeometryInvariantReport& report,
            float value,
            std::size_t page_index,
            const std::string& element_type,
            std::size_t element_index,
            const std::string& field_name
        ) {
            if (!std::isfinite(value)) {
                append_violation(
                    report,
                    page_index,
                    element_type,
                    element_index,
                    "Field '" + field_name + "' contains a non-finite value (NaN/Inf)."
                );
            }
        }

    } // namespace

    GeometryInvariantReport GeometryInvariantChecker::validate_document_output(
        const CoreLogic::DocumentDataOutput& document_output,
        bool expect_no_unexpected_critical_errors,
        bool allow_intentional_oversized_overflow
    ) const {
        constexpr float PAGE_BOUNDARY_TOLERANCE_IN_POINTS = 0.5f;
        GeometryInvariantReport report;

        if (expect_no_unexpected_critical_errors) {
            for (std::size_t diagnostic_index = 0;
                 diagnostic_index < document_output.diagnostic_records.size();
                 ++diagnostic_index) {
                const CoreLogic::LayoutDiagnosticRecord& record =
                    document_output.diagnostic_records[diagnostic_index];
                if (record.severity_level == CoreLogic::DiagnosticSeverityLevel::Critical) {
                    append_violation(
                        report,
                        record.page_index,
                        "DiagnosticRecord",
                        diagnostic_index,
                        "Unexpected Critical diagnostic from [" + record.component_name + "]: " +
                            record.error_message
                    );
                }
            }

            if (document_output.output_pages.empty()) {
                append_violation(
                    report,
                    0,
                    "Document",
                    0,
                    "Valid scenario produced no output pages (output_pages is empty)."
                );
            }
        }

        for (std::size_t page_index = 0; page_index < document_output.output_pages.size(); ++page_index) {
            const CoreLogic::OutputPage& page = document_output.output_pages[page_index];
            const std::size_t human_page_number = page_index + 1U;

            check_finite_value(
                report, page.page_width_in_points, human_page_number, "Page", page_index, "page_width_in_points"
            );
            check_finite_value(
                report, page.page_height_in_points, human_page_number, "Page", page_index, "page_height_in_points"
            );

            if (std::isfinite(page.page_width_in_points) && page.page_width_in_points <= 0.0f) {
                append_violation(
                    report, human_page_number, "Page", page_index, "page_width_in_points <= 0.0f."
                );
            }
            if (std::isfinite(page.page_height_in_points) && page.page_height_in_points <= 0.0f) {
                append_violation(
                    report, human_page_number, "Page", page_index, "page_height_in_points <= 0.0f."
                );
            }

            const bool has_valid_page_bounds =
                !allow_intentional_oversized_overflow &&
                std::isfinite(page.page_width_in_points) && page.page_width_in_points > 0.0f &&
                std::isfinite(page.page_height_in_points) && page.page_height_in_points > 0.0f;

            for (std::size_t rect_index = 0; rect_index < page.rectangle_blocks.size(); ++rect_index) {
                const CoreLogic::OutputRectangle& rectangle = page.rectangle_blocks[rect_index];
                check_finite_value(report, rectangle.coordinate_x, human_page_number, "OutputRectangle", rect_index, "coordinate_x");
                check_finite_value(report, rectangle.coordinate_y, human_page_number, "OutputRectangle", rect_index, "coordinate_y");
                check_finite_value(report, rectangle.width_in_points, human_page_number, "OutputRectangle", rect_index, "width_in_points");
                check_finite_value(report, rectangle.height_in_points, human_page_number, "OutputRectangle", rect_index, "height_in_points");

                if (std::isfinite(rectangle.width_in_points) && rectangle.width_in_points < 0.0f) {
                    append_violation(
                        report, human_page_number, "OutputRectangle", rect_index, "width_in_points < 0.0f."
                    );
                }
                if (std::isfinite(rectangle.height_in_points) && rectangle.height_in_points < 0.0f) {
                    append_violation(
                        report, human_page_number, "OutputRectangle", rect_index, "height_in_points < 0.0f."
                    );
                }

                if (has_valid_page_bounds &&
                    std::isfinite(rectangle.coordinate_x) && std::isfinite(rectangle.coordinate_y) &&
                    std::isfinite(rectangle.width_in_points) && std::isfinite(rectangle.height_in_points)) {
                    if (rectangle.coordinate_x < -PAGE_BOUNDARY_TOLERANCE_IN_POINTS ||
                        rectangle.coordinate_x + rectangle.width_in_points > page.page_width_in_points + PAGE_BOUNDARY_TOLERANCE_IN_POINTS ||
                        rectangle.coordinate_y < -PAGE_BOUNDARY_TOLERANCE_IN_POINTS ||
                        rectangle.coordinate_y + rectangle.height_in_points > page.page_height_in_points + PAGE_BOUNDARY_TOLERANCE_IN_POINTS) {
                        append_violation(
                            report,
                            human_page_number,
                            "OutputRectangle",
                            rect_index,
                            "Rectangle exceeds page bounds (x=" + std::to_string(rectangle.coordinate_x) +
                                ", y=" + std::to_string(rectangle.coordinate_y) +
                                ", w=" + std::to_string(rectangle.width_in_points) +
                                ", h=" + std::to_string(rectangle.height_in_points) +
                                ", page=" + std::to_string(page.page_width_in_points) + "x" +
                                std::to_string(page.page_height_in_points) + ")."
                        );
                    }
                }
            }

            for (std::size_t image_index = 0; image_index < page.image_blocks.size(); ++image_index) {
                const CoreLogic::OutputImage& image = page.image_blocks[image_index];
                check_finite_value(report, image.coordinate_x, human_page_number, "OutputImage", image_index, "coordinate_x");
                check_finite_value(report, image.coordinate_y, human_page_number, "OutputImage", image_index, "coordinate_y");
                check_finite_value(report, image.width_in_points, human_page_number, "OutputImage", image_index, "width_in_points");
                check_finite_value(report, image.height_in_points, human_page_number, "OutputImage", image_index, "height_in_points");
                check_finite_value(report, image.rotation_degrees, human_page_number, "OutputImage", image_index, "rotation_degrees");

                if (std::isfinite(image.width_in_points) && image.width_in_points < 0.0f) {
                    append_violation(
                        report, human_page_number, "OutputImage", image_index, "width_in_points < 0.0f."
                    );
                }
                if (std::isfinite(image.height_in_points) && image.height_in_points < 0.0f) {
                    append_violation(
                        report, human_page_number, "OutputImage", image_index, "height_in_points < 0.0f."
                    );
                }

                if (has_valid_page_bounds &&
                    std::isfinite(image.coordinate_x) && std::isfinite(image.coordinate_y) &&
                    std::isfinite(image.width_in_points) && std::isfinite(image.height_in_points)) {
                    if (image.coordinate_x < -PAGE_BOUNDARY_TOLERANCE_IN_POINTS ||
                        image.coordinate_x + image.width_in_points > page.page_width_in_points + PAGE_BOUNDARY_TOLERANCE_IN_POINTS ||
                        image.coordinate_y < -PAGE_BOUNDARY_TOLERANCE_IN_POINTS ||
                        image.coordinate_y + image.height_in_points > page.page_height_in_points + PAGE_BOUNDARY_TOLERANCE_IN_POINTS) {
                        append_violation(
                            report,
                            human_page_number,
                            "OutputImage",
                            image_index,
                            "Image exceeds page bounds (x=" + std::to_string(image.coordinate_x) +
                                ", y=" + std::to_string(image.coordinate_y) +
                                ", w=" + std::to_string(image.width_in_points) +
                                ", h=" + std::to_string(image.height_in_points) +
                                ", page=" + std::to_string(page.page_width_in_points) + "x" +
                                std::to_string(page.page_height_in_points) + ")."
                        );
                    }
                }
            }

            for (std::size_t line_index = 0; line_index < page.line_blocks.size(); ++line_index) {
                const CoreLogic::OutputLine& line = page.line_blocks[line_index];
                check_finite_value(report, line.start_coordinate_x, human_page_number, "OutputLine", line_index, "start_coordinate_x");
                check_finite_value(report, line.start_coordinate_y, human_page_number, "OutputLine", line_index, "start_coordinate_y");
                check_finite_value(report, line.end_coordinate_x, human_page_number, "OutputLine", line_index, "end_coordinate_x");
                check_finite_value(report, line.end_coordinate_y, human_page_number, "OutputLine", line_index, "end_coordinate_y");
                check_finite_value(report, line.line_thickness, human_page_number, "OutputLine", line_index, "line_thickness");

                if (std::isfinite(line.line_thickness) && line.line_thickness <= 0.0f) {
                    append_violation(
                        report, human_page_number, "OutputLine", line_index, "line_thickness <= 0.0f."
                    );
                }

                if (has_valid_page_bounds &&
                    std::isfinite(line.start_coordinate_x) && std::isfinite(line.start_coordinate_y) &&
                    std::isfinite(line.end_coordinate_x) && std::isfinite(line.end_coordinate_y)) {
                    if (line.start_coordinate_x < -PAGE_BOUNDARY_TOLERANCE_IN_POINTS ||
                        line.start_coordinate_x > page.page_width_in_points + PAGE_BOUNDARY_TOLERANCE_IN_POINTS ||
                        line.end_coordinate_x < -PAGE_BOUNDARY_TOLERANCE_IN_POINTS ||
                        line.end_coordinate_x > page.page_width_in_points + PAGE_BOUNDARY_TOLERANCE_IN_POINTS ||
                        line.start_coordinate_y < -PAGE_BOUNDARY_TOLERANCE_IN_POINTS ||
                        line.start_coordinate_y > page.page_height_in_points + PAGE_BOUNDARY_TOLERANCE_IN_POINTS ||
                        line.end_coordinate_y < -PAGE_BOUNDARY_TOLERANCE_IN_POINTS ||
                        line.end_coordinate_y > page.page_height_in_points + PAGE_BOUNDARY_TOLERANCE_IN_POINTS) {
                        append_violation(
                            report,
                            human_page_number,
                            "OutputLine",
                            line_index,
                            "Line exceeds page bounds (start=(" + std::to_string(line.start_coordinate_x) + ", " +
                                std::to_string(line.start_coordinate_y) + "), end=(" +
                                std::to_string(line.end_coordinate_x) + ", " +
                                std::to_string(line.end_coordinate_y) + "), page=" +
                                std::to_string(page.page_width_in_points) + "x" +
                                std::to_string(page.page_height_in_points) + ")."
                        );
                    }
                }
            }

            for (std::size_t text_index = 0; text_index < page.text_blocks.size(); ++text_index) {
                const CoreLogic::OutputTextBlock& text_block = page.text_blocks[text_index];
                check_finite_value(report, text_block.font_size, human_page_number, "OutputTextBlock", text_index, "font_size");
                check_finite_value(report, text_block.character_spacing_in_points, human_page_number, "OutputTextBlock", text_index, "character_spacing_in_points");
                check_finite_value(report, text_block.coordinate_x, human_page_number, "OutputTextBlock", text_index, "coordinate_x");
                check_finite_value(report, text_block.coordinate_y, human_page_number, "OutputTextBlock", text_index, "coordinate_y");
                check_finite_value(report, text_block.layout_width_in_points, human_page_number, "OutputTextBlock", text_index, "layout_width_in_points");
                check_finite_value(report, text_block.layout_height_in_points, human_page_number, "OutputTextBlock", text_index, "layout_height_in_points");

                if (std::isfinite(text_block.layout_width_in_points) && text_block.layout_width_in_points < 0.0f) {
                    append_violation(
                        report, human_page_number, "OutputTextBlock", text_index, "layout_width_in_points < 0.0f."
                    );
                }
                if (std::isfinite(text_block.layout_height_in_points) && text_block.layout_height_in_points < 0.0f) {
                    append_violation(
                        report, human_page_number, "OutputTextBlock", text_index, "layout_height_in_points < 0.0f."
                    );
                }

                // Ke ca khi bat co ep tran stress, toa do Y (PDF baseline) tuyet doi khong duoc am
                if (std::isfinite(text_block.coordinate_y) && text_block.coordinate_y < -PAGE_BOUNDARY_TOLERANCE_IN_POINTS) {
                    append_violation(
                        report,
                        human_page_number,
                        "OutputTextBlock",
                        text_index,
                        "Toa do Y cua khoi chu bi am (" + std::to_string(text_block.coordinate_y) + ")."
                    );
                }

                if (has_valid_page_bounds &&
                    std::isfinite(text_block.coordinate_x) && std::isfinite(text_block.coordinate_y) &&
                    std::isfinite(text_block.layout_width_in_points) && std::isfinite(text_block.layout_height_in_points)) {
                    const float estimated_box_bottom_y =
                        text_block.coordinate_y - (text_block.layout_height_in_points * 0.30f);
                    const float estimated_box_top_y =
                        text_block.coordinate_y + (text_block.layout_height_in_points * 0.90f);

                    if (text_block.coordinate_x < -PAGE_BOUNDARY_TOLERANCE_IN_POINTS ||
                        text_block.coordinate_x + text_block.layout_width_in_points > page.page_width_in_points + PAGE_BOUNDARY_TOLERANCE_IN_POINTS ||
                        estimated_box_bottom_y < -PAGE_BOUNDARY_TOLERANCE_IN_POINTS ||
                        estimated_box_top_y > page.page_height_in_points + PAGE_BOUNDARY_TOLERANCE_IN_POINTS) {
                        append_violation(
                            report,
                            human_page_number,
                            "OutputTextBlock",
                            text_index,
                            "Text block exceeds page bounds (x=" + std::to_string(text_block.coordinate_x) +
                                ", y=" + std::to_string(text_block.coordinate_y) +
                                ", w=" + std::to_string(text_block.layout_width_in_points) +
                                ", h=" + std::to_string(text_block.layout_height_in_points) +
                                ", page=" + std::to_string(page.page_width_in_points) + "x" +
                                std::to_string(page.page_height_in_points) + ")."
                        );
                    }
                }
            }

            // Kiem tra chong lan chu theo chieu ngang tren cung vung va cung dong (|y1 - y2| <= 1.0pt)
            struct IndexedTextRun {
                std::size_t original_index = 0;
                const CoreLogic::OutputTextBlock* text_block_pointer = nullptr;
            };

            const CoreLogic::ContentBlockOrigin origins_to_check[3] = {
                CoreLogic::ContentBlockOrigin::DocumentBody,
                CoreLogic::ContentBlockOrigin::HeaderBand,
                CoreLogic::ContentBlockOrigin::FooterBand
            };

            for (CoreLogic::ContentBlockOrigin target_origin : origins_to_check) {
                std::vector<IndexedTextRun> origin_runs;
                for (std::size_t text_index = 0; text_index < page.text_blocks.size(); ++text_index) {
                    const CoreLogic::OutputTextBlock& text_block = page.text_blocks[text_index];
                    if (text_block.block_origin == target_origin &&
                        std::isfinite(text_block.coordinate_x) &&
                        std::isfinite(text_block.coordinate_y) &&
                        std::isfinite(text_block.layout_width_in_points)) {
                        origin_runs.push_back({ text_index, &text_block });
                    }
                }

                std::vector<bool> assigned_to_line(origin_runs.size(), false);
                for (std::size_t seed_index = 0; seed_index < origin_runs.size(); ++seed_index) {
                    if (assigned_to_line[seed_index]) {
                        continue;
                    }
                    assigned_to_line[seed_index] = true;
                    const float reference_baseline_y = origin_runs[seed_index].text_block_pointer->coordinate_y;
                    std::vector<IndexedTextRun> line_runs;
                    line_runs.push_back(origin_runs[seed_index]);

                    for (std::size_t candidate_index = seed_index + 1; candidate_index < origin_runs.size(); ++candidate_index) {
                        if (assigned_to_line[candidate_index]) {
                            continue;
                        }
                        if (std::fabs(origin_runs[candidate_index].text_block_pointer->coordinate_y - reference_baseline_y) <= 1.0f) {
                            assigned_to_line[candidate_index] = true;
                            line_runs.push_back(origin_runs[candidate_index]);
                        }
                    }

                    if (line_runs.size() < 2) {
                        continue;
                    }

                    std::sort(line_runs.begin(), line_runs.end(), [](const IndexedTextRun& left_run, const IndexedTextRun& right_run) {
                        if (std::fabs(left_run.text_block_pointer->coordinate_x - right_run.text_block_pointer->coordinate_x) > 0.001f) {
                            return left_run.text_block_pointer->coordinate_x < right_run.text_block_pointer->coordinate_x;
                        }
                        return left_run.original_index < right_run.original_index;
                    });

                    for (std::size_t pair_index = 1; pair_index < line_runs.size(); ++pair_index) {
                        const CoreLogic::OutputTextBlock& previous_run = *line_runs[pair_index - 1].text_block_pointer;
                        const CoreLogic::OutputTextBlock& next_run = *line_runs[pair_index].text_block_pointer;
                        const float previous_right_edge_x = previous_run.coordinate_x + previous_run.layout_width_in_points;
                        if (next_run.coordinate_x < previous_right_edge_x - PAGE_BOUNDARY_TOLERANCE_IN_POINTS) {
                            append_violation(
                                report,
                                human_page_number,
                                "OutputTextBlock",
                                line_runs[pair_index].original_index,
                                "Chong lan chu theo chieu ngang tren cung dong: '" + previous_run.text_content +
                                    "' (ket thuc tai x=" + std::to_string(previous_right_edge_x) +
                                    ") bi '" + next_run.text_content +
                                    "' (bat dau tai x=" + std::to_string(next_run.coordinate_x) + ") de len."
                            );
                        }
                    }
                }
            }
        }

        return report;
    }

} // namespace VisualHarness
