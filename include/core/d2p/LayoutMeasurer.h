#pragma once

#include "core/d2p/DocumentData.h"
#include "core/d2p/IFontMetricsProvider.h"
#include "core/d2p/MeasuredDocument.h"
#include "core/d2p/NormalizedDocument.h"

#include <string>
#include <unordered_set>
#include <vector>

namespace CoreLogic {

    struct LayoutViewportSandbox {
        bool is_table_cell_viewport = false;
        float maximum_available_width_in_points = 0.0f;
        float maximum_available_height_in_points = 0.0f;
        bool clamp_negative_horizontal_indents = false;
    };

    class LayoutMeasurer {
    private:
        IFontMetricsProvider& font_metrics_provider_reference;
        MissingFontPolicy missing_font_policy;

    public:
        struct MeasurementDiagnosticTracker {
            std::vector<LayoutDiagnosticRecord>& diagnostic_records;
            std::unordered_set<std::string> emitted_diagnostic_keys;

            explicit MeasurementDiagnosticTracker(std::vector<LayoutDiagnosticRecord>& target_records)
                : diagnostic_records(target_records) {
            }

            void record_once(
                const std::string& deduplication_key,
                DiagnosticSeverityLevel severity_level,
                const std::string& component_name,
                const std::string& message
            );

            void record_always(
                DiagnosticSeverityLevel severity_level,
                const std::string& component_name,
                const std::string& message
            );
        };

    private:
        std::vector<MeasuredBlock> measure_blocks_internal(
            const std::vector<NormalizedBlock>& normalized_blocks,
            float available_width_in_points,
            float available_height_in_points,
            MeasurementDiagnosticTracker& diagnostic_tracker,
            const LayoutViewportSandbox& viewport_sandbox = LayoutViewportSandbox{}
        ) const;

        MeasuredParagraph measure_paragraph_internal(
            const NormalizedParagraph& normalized_paragraph,
            float available_width_in_points,
            MeasurementDiagnosticTracker& diagnostic_tracker,
            const LayoutViewportSandbox& viewport_sandbox = LayoutViewportSandbox{}
        ) const;

        MeasuredTable measure_table_internal(
            const NormalizedTable& normalized_table,
            float available_width_in_points,
            float available_height_in_points,
            MeasurementDiagnosticTracker& diagnostic_tracker,
            const LayoutViewportSandbox& viewport_sandbox = LayoutViewportSandbox{}
        ) const;

        MeasuredImage measure_image_internal(
            const NormalizedImage& normalized_image,
            float available_width_in_points,
            float available_height_in_points,
            MeasurementDiagnosticTracker& diagnostic_tracker
        ) const;

    public:
        explicit LayoutMeasurer(
            IFontMetricsProvider& font_metrics_provider,
            MissingFontPolicy policy = MissingFontPolicy::SubstituteWithWarning
        );
        ~LayoutMeasurer() = default;

        MeasuredDocument measure_document(
            const NormalizedDocument& normalized_document
        ) const;

        std::vector<MeasuredBlock> measure_blocks(
            const std::vector<NormalizedBlock>& normalized_blocks,
            float available_width_in_points,
            float available_height_in_points,
            std::vector<LayoutDiagnosticRecord>& output_diagnostics
        ) const;

        MeasuredParagraph measure_paragraph(
            const NormalizedParagraph& normalized_paragraph,
            float available_width_in_points,
            std::vector<LayoutDiagnosticRecord>& output_diagnostics
        ) const;

        MeasuredTable measure_table(
            const NormalizedTable& normalized_table,
            float available_width_in_points,
            float available_height_in_points,
            std::vector<LayoutDiagnosticRecord>& output_diagnostics
        ) const;

        MeasuredImage measure_image(
            const NormalizedImage& normalized_image,
            float available_width_in_points,
            float available_height_in_points,
            std::vector<LayoutDiagnosticRecord>& output_diagnostics
        ) const;
    };

} // namespace CoreLogic