#pragma once

#include "GeometryInvariantChecker.h"
#include "VisualHarnessScenarios.h"
#include "core/d2p/DocumentData.h"

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

namespace VisualHarness {

    struct ScenarioReportSummary {
        std::string scenario_identifier = "";
        std::string scenario_title = "";
        std::string scenario_description = "";
        std::string html_file_name = "";
        std::size_t page_count = 0;
        std::size_t info_count = 0;
        std::size_t warning_count = 0;
        std::size_t error_count = 0;
        std::size_t critical_count = 0;
        bool geometry_passed = true;
        std::size_t geometry_violation_count = 0;
    };

    class SvgVisualReportWriter {
    public:
        SvgVisualReportWriter() = default;
        ~SvgVisualReportWriter() = default;

        bool write_scenario_html_report(
            const VisualScenarioDefinition& scenario,
            const CoreLogic::DocumentDataOutput& document_output,
            const GeometryInvariantReport& geometry_report,
            const std::filesystem::path& output_html_path,
            ScenarioReportSummary& output_summary
        ) const;

        bool write_index_html_report(
            const std::vector<ScenarioReportSummary>& summaries,
            const std::filesystem::path& output_index_path
        ) const;
    };

} // namespace VisualHarness
