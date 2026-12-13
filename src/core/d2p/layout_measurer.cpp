#include "core/d2p/LayoutMeasurer.h"
#include "core/d2p/LayoutLogger.h"
#include <algorithm>

namespace CoreLogic {

    namespace {

        void log_diagnostic_record(
            DiagnosticSeverityLevel severity_level,
            const std::string& component_name,
            const std::string& message
        ) {
            LayoutLogger& logger_instance = LayoutLogger::get_global_logger_instance();
            switch (severity_level) {
                case DiagnosticSeverityLevel::Information:
                    logger_instance.log_info(component_name, message);
                    break;
                case DiagnosticSeverityLevel::Warning:
                    logger_instance.log_warning(component_name, message);
                    break;
                case DiagnosticSeverityLevel::Error:
                    logger_instance.log_error(component_name, message);
                    break;
                case DiagnosticSeverityLevel::Critical:
                    logger_instance.log_critical(component_name, message);
                    break;
            }
        }

    } // namespace

    void LayoutMeasurer::MeasurementDiagnosticTracker::record_once(
        const std::string& deduplication_key,
        DiagnosticSeverityLevel severity_level,
        const std::string& component_name,
        const std::string& message
    ) {
        if (!deduplication_key.empty() && !emitted_diagnostic_keys.insert(deduplication_key).second) {
            return;
        }
        record_always(severity_level, component_name, message);
    }

    void LayoutMeasurer::MeasurementDiagnosticTracker::record_always(
        DiagnosticSeverityLevel severity_level,
        const std::string& component_name,
        const std::string& message
    ) {
        LayoutDiagnosticRecord record;
        record.severity_level = severity_level;
        record.component_name = component_name;
        record.error_message = message;
        diagnostic_records.push_back(std::move(record));
        log_diagnostic_record(severity_level, component_name, message);
    }

    LayoutMeasurer::LayoutMeasurer(
        IFontMetricsProvider& font_metrics_provider,
        MissingFontPolicy policy
    )
        : font_metrics_provider_reference(font_metrics_provider),
          missing_font_policy(policy) {
    }

    std::vector<MeasuredBlock> LayoutMeasurer::measure_blocks_internal(
        const std::vector<NormalizedBlock>& normalized_blocks,
        float available_width_in_points,
        float available_height_in_points,
        MeasurementDiagnosticTracker& diagnostic_tracker,
        const LayoutViewportSandbox& viewport_sandbox
    ) const {
        std::vector<MeasuredBlock> measured_blocks;
        measured_blocks.reserve(normalized_blocks.size());

        float effective_available_width_in_points = available_width_in_points;
        float effective_available_height_in_points = available_height_in_points;

        if (viewport_sandbox.is_table_cell_viewport &&
            viewport_sandbox.maximum_available_width_in_points > 0.0f) {
            effective_available_width_in_points = std::min(
                effective_available_width_in_points,
                viewport_sandbox.maximum_available_width_in_points
            );
        }
        if (viewport_sandbox.is_table_cell_viewport &&
            viewport_sandbox.maximum_available_height_in_points > 0.0f &&
            effective_available_height_in_points > 0.0f) {
            effective_available_height_in_points = std::min(
                effective_available_height_in_points,
                viewport_sandbox.maximum_available_height_in_points
            );
        }

        for (const NormalizedBlock& current_block : normalized_blocks) {
            if (const auto* paragraph_pointer = std::get_if<NormalizedParagraph>(&current_block.block_element)) {
                const bool is_floating_textbox =
                    paragraph_pointer->extension_attributes.get_boolean_or("is_floating_textbox", false);
                float paragraph_available_width_in_points = effective_available_width_in_points;
                if (is_floating_textbox == true) {
                    const float floating_box_width_in_points =
                        paragraph_pointer->extension_attributes.get_float_or("floating_width_in_points", 0.0f);
                    if (floating_box_width_in_points > 0.0f) {
                        const float floating_inset_left_in_points =
                            paragraph_pointer->extension_attributes.get_float_or("floating_inset_left_in_points", 0.0f);
                        const float floating_inset_right_in_points =
                            paragraph_pointer->extension_attributes.get_float_or("floating_inset_right_in_points", 0.0f);
                        paragraph_available_width_in_points = std::max(
                            1.0f,
                            floating_box_width_in_points
                                - floating_inset_left_in_points
                                - floating_inset_right_in_points
                        );
                        if (viewport_sandbox.is_table_cell_viewport &&
                            effective_available_width_in_points > 0.0f) {
                            paragraph_available_width_in_points = std::min(
                                paragraph_available_width_in_points,
                                effective_available_width_in_points
                            );
                        }
                    }
                }

                MeasuredBlock measured_block;
                measured_block.block_element = measure_paragraph_internal(
                    *paragraph_pointer,
                    paragraph_available_width_in_points,
                    diagnostic_tracker,
                    viewport_sandbox
                );
                measured_blocks.push_back(std::move(measured_block));
            } else if (const auto* image_pointer = std::get_if<NormalizedImage>(&current_block.block_element)) {
                MeasuredBlock measured_block;
                measured_block.block_element = measure_image_internal(
                    *image_pointer,
                    effective_available_width_in_points,
                    effective_available_height_in_points,
                    diagnostic_tracker
                );
                measured_blocks.push_back(std::move(measured_block));
            } else if (const auto* table_pointer = std::get_if<NormalizedTable>(&current_block.block_element)) {
                MeasuredBlock measured_block;
                measured_block.block_element = measure_table_internal(
                    *table_pointer,
                    effective_available_width_in_points,
                    effective_available_height_in_points,
                    diagnostic_tracker,
                    viewport_sandbox
                );
                measured_blocks.push_back(std::move(measured_block));
            }
        }

        return measured_blocks;
    }

    MeasuredDocument LayoutMeasurer::measure_document(const NormalizedDocument& normalized_document) const {
        MeasuredDocument measured_document;
        measured_document.diagnostic_records = normalized_document.diagnostic_records;
        measured_document.has_critical_errors = normalized_document.has_critical_errors;
        measured_document.extension_attributes = normalized_document.extension_attributes;

        MeasurementDiagnosticTracker diagnostic_tracker(measured_document.diagnostic_records);
        measured_document.sections.reserve(normalized_document.sections.size());

        for (const NormalizedSection& section : normalized_document.sections) {
            MeasuredSection measured_section;
            measured_section.section_index = section.section_index;
            measured_section.page_setup = section.page_setup;
            measured_section.content_area_width_in_points = section.content_area_width_in_points;
            measured_section.content_area_height_in_points = section.content_area_height_in_points;
            measured_section.is_section_valid = section.is_section_valid;
            measured_section.header_footer_slots = section.header_footer_slots;
            measured_section.extension_attributes = section.extension_attributes;

            if (section.is_section_valid && section.content_area_width_in_points > 0.0f) {
                measured_section.measured_body_blocks = measure_blocks_internal(
                    section.body_blocks,
                    section.content_area_width_in_points,
                    section.content_area_height_in_points,
                    diagnostic_tracker
                );
            }

            measured_document.sections.push_back(std::move(measured_section));
        }

        return measured_document;
    }

    std::vector<MeasuredBlock> LayoutMeasurer::measure_blocks(
        const std::vector<NormalizedBlock>& normalized_blocks,
        float available_width_in_points,
        float available_height_in_points,
        std::vector<LayoutDiagnosticRecord>& output_diagnostics
    ) const {
        MeasurementDiagnosticTracker diagnostic_tracker(output_diagnostics);
        return measure_blocks_internal(
            normalized_blocks,
            available_width_in_points,
            available_height_in_points,
            diagnostic_tracker
        );
    }

    MeasuredParagraph LayoutMeasurer::measure_paragraph(
        const NormalizedParagraph& normalized_paragraph,
        float available_width_in_points,
        std::vector<LayoutDiagnosticRecord>& output_diagnostics
    ) const {
        MeasurementDiagnosticTracker diagnostic_tracker(output_diagnostics);
        return measure_paragraph_internal(
            normalized_paragraph,
            available_width_in_points,
            diagnostic_tracker
        );
    }

    MeasuredTable LayoutMeasurer::measure_table(
        const NormalizedTable& normalized_table,
        float available_width_in_points,
        float available_height_in_points,
        std::vector<LayoutDiagnosticRecord>& output_diagnostics
    ) const {
        MeasurementDiagnosticTracker diagnostic_tracker(output_diagnostics);
        return measure_table_internal(
            normalized_table,
            available_width_in_points,
            available_height_in_points,
            diagnostic_tracker
        );
    }

    MeasuredImage LayoutMeasurer::measure_image(
        const NormalizedImage& normalized_image,
        float available_width_in_points,
        float available_height_in_points,
        std::vector<LayoutDiagnosticRecord>& output_diagnostics
    ) const {
        MeasurementDiagnosticTracker diagnostic_tracker(output_diagnostics);
        return measure_image_internal(
            normalized_image,
            available_width_in_points,
            available_height_in_points,
            diagnostic_tracker
        );
    }

} // namespace CoreLogic