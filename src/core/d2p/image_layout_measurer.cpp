#include "core/d2p/LayoutMeasurer.h"

#include <algorithm>

namespace CoreLogic {

    MeasuredImage LayoutMeasurer::measure_image_internal(
        const NormalizedImage& normalized_image,
        float available_width_in_points,
        float available_height_in_points,
        MeasurementDiagnosticTracker& /*diagnostic_tracker*/
    ) const {
        MeasuredImage measured_image;
        measured_image.image_file_path = normalized_image.image_file_path;
        measured_image.space_before_in_points = normalized_image.resolved_space_before_in_points;
        measured_image.space_after_in_points = normalized_image.resolved_space_after_in_points;
        measured_image.rotation_degrees = normalized_image.rotation_degrees;
        measured_image.is_floating = normalized_image.is_floating;
        measured_image.floating_properties = normalized_image.floating_properties;
        measured_image.is_layout_valid = normalized_image.is_layout_valid;
        measured_image.diagnostic_error_message = normalized_image.diagnostic_error_message;
        measured_image.extension_attributes = normalized_image.extension_attributes;

        if (!normalized_image.are_dimensions_valid ||
            normalized_image.resolved_width_in_points <= 0.0f ||
            normalized_image.resolved_height_in_points <= 0.0f) {
            measured_image.measured_width_in_points = 0.0f;
            measured_image.measured_height_in_points = 0.0f;
            measured_image.total_flow_height_in_points = 0.0f;
            measured_image.is_layout_valid = false;
            return measured_image;
        }

        float scaled_width = normalized_image.resolved_width_in_points;
        float scaled_height = normalized_image.resolved_height_in_points;
        float scale_ratio = 1.0f;

        if (available_width_in_points > 0.0f && scaled_width > available_width_in_points) {
            scale_ratio = available_width_in_points / scaled_width;
        }

        const float maximum_allowed_image_height =
            available_height_in_points -
            measured_image.space_before_in_points -
            measured_image.space_after_in_points;

        if (available_height_in_points > 0.0f &&
            maximum_allowed_image_height > 0.0f &&
            (scaled_height * scale_ratio) > maximum_allowed_image_height) {
            scale_ratio = std::min(scale_ratio, maximum_allowed_image_height / scaled_height);
        }

        scaled_width *= scale_ratio;
        scaled_height *= scale_ratio;

        measured_image.measured_width_in_points = scaled_width;
        measured_image.measured_height_in_points = scaled_height;

        if (normalized_image.is_floating) {
            // Do lech ngang cua anh troi nam trong floating_properties.offset_x_in_points
            // va duoc cong dung mot lan tai Pha 4 (LayoutEmitter).
            measured_image.relative_coordinate_x = 0.0f;
            measured_image.total_flow_height_in_points = 0.0f;
        } else {
            if (normalized_image.image_alignment == ParagraphFormat::AlignmentType::Center) {
                measured_image.relative_coordinate_x =
                    std::max(0.0f, (available_width_in_points - scaled_width) * 0.5f);
            } else if (normalized_image.image_alignment == ParagraphFormat::AlignmentType::Right) {
                measured_image.relative_coordinate_x =
                    std::max(0.0f, available_width_in_points - scaled_width);
            } else {
                measured_image.relative_coordinate_x = 0.0f;
            }
            measured_image.total_flow_height_in_points =
                measured_image.space_before_in_points +
                scaled_height +
                measured_image.space_after_in_points;
        }

        return measured_image;
    }

} // namespace CoreLogic
