#pragma once

#include "core/d2p/DocumentData.h"
#include "core/d2p/IFontMetricsProvider.h"
#include "core/d2p/LayoutMeasurer.h"
#include "core/d2p/MeasuredDocument.h"

#include <string>
#include <vector>

namespace CoreLogic {

    struct MathBoxMeasurementResult {
        float width_in_points = 0.0f;
        float ascent_in_points = 0.0f;
        float descent_in_points = 0.0f;
        std::string serialized_rendered_layout = "";
        bool is_layout_valid = true;
    };

    struct ConstrainedMathMeasurementResult {
        std::vector<MathBoxMeasurementResult> line_segments;
        bool was_wrapped_across_lines = false;
        bool was_scaled_down_to_fit = false;
        float applied_scale_factor = 1.0f;
        bool is_layout_valid = true;
    };

    class MathLayoutEngine {
    public:
        static MathBoxMeasurementResult measure_and_serialize_math_box(
            const std::string& serialized_syntax_ast,
            const std::string& fallback_font_family,
            float base_font_size_in_points,
            const std::string& default_text_color,
            bool is_display_math_mode,
            IFontMetricsProvider& font_metrics_provider,
            MissingFontPolicy missing_font_policy,
            LayoutMeasurer::MeasurementDiagnosticTracker& diagnostic_tracker
        );

        static ConstrainedMathMeasurementResult measure_and_serialize_constrained_math_box(
            const std::string& serialized_syntax_ast,
            const std::string& fallback_font_family,
            float base_font_size_in_points,
            const std::string& default_text_color,
            bool is_display_math_mode,
            float maximum_available_width_in_points,
            bool enforce_strict_width_constraint,
            IFontMetricsProvider& font_metrics_provider,
            MissingFontPolicy missing_font_policy,
            LayoutMeasurer::MeasurementDiagnosticTracker& diagnostic_tracker
        );

        static void emit_rendered_math_primitives(
            const MeasuredTextRunFragment& math_fragment,
            float origin_coordinate_x,
            float baseline_coordinate_y,
            ContentBlockOrigin block_origin,
            OutputPage& target_output_page
        );
    };

} // namespace CoreLogic