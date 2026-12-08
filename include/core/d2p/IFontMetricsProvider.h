#pragma once

#include "core/d2p/FontCatalogResolver.h"
#include <cstdint>
#include <string>

namespace CoreLogic {

    enum class MissingFontPolicy {
        SubstituteWithWarning,
        ReserveBlankSpace
    };

    struct FontVerticalMetrics {
        float ascent_in_points = 0.0f;
        float descent_in_points = 0.0f;
        float line_spacing_in_points = 0.0f;
        FontResolutionStatus resolution_status = FontResolutionStatus::NotFound;
        std::string resolved_font_family = "";
        std::string resolved_font_file_path = "";
        bool is_valid = false;
        std::string diagnostic_error_message = "";
    };

    struct TextMeasurementResult {
        float width_in_points = 0.0f;
        FontResolutionStatus resolution_status = FontResolutionStatus::NotFound;
        std::string resolved_font_family = "";
        std::string resolved_font_file_path = "";
        bool is_valid = false;
        std::string diagnostic_error_message = "";
    };

    class IFontMetricsProvider {
    public:
        virtual ~IFontMetricsProvider() = default;

        virtual bool is_font_available(
            const std::string& font_family_name,
            bool is_bold,
            bool is_italic,
            MissingFontPolicy missing_font_policy
        ) = 0;

        virtual FontResolutionResult resolve_font(
            const std::string& font_family_name,
            bool is_bold,
            bool is_italic,
            MissingFontPolicy missing_font_policy
        ) = 0;

        virtual bool does_primary_font_support_code_point(
            std::uint32_t unicode_code_point,
            const std::string& font_family_name,
            bool is_bold,
            bool is_italic,
            MissingFontPolicy missing_font_policy
        ) {
            (void)unicode_code_point;
            (void)font_family_name;
            (void)is_bold;
            (void)is_italic;
            (void)missing_font_policy;
            return true;
        }

        virtual TextMeasurementResult measure_text_width_in_points(
            const std::string& text_content,
            const std::string& font_family_name,
            float font_size_in_points,
            bool is_bold,
            bool is_italic,
            float character_spacing_in_points,
            const std::string& language_tag,
            MissingFontPolicy missing_font_policy
        ) = 0;

        virtual FontVerticalMetrics get_font_vertical_metrics(
            const std::string& font_family_name,
            float font_size_in_points,
            bool is_bold,
            bool is_italic,
            MissingFontPolicy missing_font_policy
        ) = 0;
    };

} // namespace CoreLogic
