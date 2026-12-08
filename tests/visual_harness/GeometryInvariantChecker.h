#pragma once

#include "core/d2p/DocumentData.h"

#include <cstddef>
#include <string>
#include <vector>

namespace VisualHarness {

    struct GeometryInvariantViolation {
        std::size_t page_index = 0;
        std::string element_type = "";
        std::size_t element_index = 0;
        std::string violation_message = "";
    };

    struct GeometryInvariantReport {
        bool passed = true;
        std::vector<GeometryInvariantViolation> violations;
    };

    class GeometryInvariantChecker {
    public:
        GeometryInvariantChecker() = default;
        ~GeometryInvariantChecker() = default;

        GeometryInvariantReport validate_document_output(
            const CoreLogic::DocumentDataOutput& document_output,
            bool expect_no_unexpected_critical_errors,
            bool allow_intentional_oversized_overflow = false
        ) const;
    };

} // namespace VisualHarness
