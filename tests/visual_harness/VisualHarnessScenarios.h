#pragma once

#include "core/d2p/DocumentData.h"
#include "core/d2p/IFontMetricsProvider.h"

#include <filesystem>
#include <string>
#include <vector>

namespace VisualHarness {

    struct VisualScenarioDefinition {
        std::string scenario_identifier = "";
        std::string scenario_title = "";
        std::string scenario_description = "";
        CoreLogic::DocumentDataInput input_document;
        CoreLogic::MissingFontPolicy missing_font_policy = CoreLogic::MissingFontPolicy::SubstituteWithWarning;
        bool expect_no_unexpected_critical_errors = true;
        bool allow_intentional_oversized_overflow = false;
        std::vector<CoreLogic::PageSetup> section_page_setups;
    };

    bool generate_valid_sample_png_file(const std::filesystem::path& output_png_path);

    std::vector<VisualScenarioDefinition> build_all_visual_harness_scenarios(
        const std::filesystem::path& valid_sample_image_path
    );

} // namespace VisualHarness
